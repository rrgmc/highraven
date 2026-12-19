#include "collector/Collector.h"

#include "collector/Api.h"
#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/LiveStream.h"
#include "collector/Ntfy.h"
#include "collector/QtHttpServer.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/PrivateFiles.h"

#include <highraven/Version.h>

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kPruneEvery = 1h;
// Between two steps of the pruning, for the requests that wait.
constexpr auto kPruneStep = 100ms;
constexpr auto kFirstPrune = 1min;
// How long stopping waits for the clients to take the end of their streams.
constexpr auto kGoodbye = 1s;
constexpr auto kNtfyLimit = 10s;

} // namespace

Collector::Options Collector::systemOptions(const AppPaths &paths, bool tray)
{
    return {.tray = tray, .autostart = systemAutostart(paths, App::Collector), .startUi = {}};
}

Collector::Collector(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(std::move(options)), m_lock(paths, App::Collector)
{
}

Collector::~Collector()
{
    m_tick.stop();
    m_prune.stop();
    if (m_channel)
        m_channel->close();
    if (m_forges)
        m_forges->stop();
    if (!m_server)
        return;
    // Every stream first, or the clients would keep the server busy.
    m_server->stopListening();
    m_stream->end();
    if (m_stream->clientCount() > 0) {
        QEventLoop loop;
        connect(m_stream.get(), &LiveStream::clientLeft, &loop, [this, &loop] {
            if (m_stream->clientCount() == 0)
                loop.quit();
        });
        QTimer::singleShot(kGoodbye, &loop, &QEventLoop::quit);
        loop.exec();
    }
    m_server.reset();
}

InstanceLock::Result Collector::start()
{
    const InstanceLock::Result taken = m_lock.take();
    if (taken != InstanceLock::Result::Taken)
        return taken;
    const auto fail = [this] {
        m_channel.reset();
        m_ui.reset();
        m_ntfy.reset();
        m_server.reset();
        m_api.reset();
        m_stream.reset();
        m_forges.reset();
        m_board.reset();
        m_store.reset();
        m_lock.release();
        return InstanceLock::Result::Failed;
    };

    const auto config = CollectorConfig::load(m_paths, m_error);
    if (!config)
        return fail();
    try {
        open(*config);
    } catch (const StoreError &error) {
        m_error = error.message();
        return fail();
    }
    m_ui = std::make_unique<UiOpener>(m_paths, m_options.startUi);
    connect(m_ui.get(), &UiOpener::failed, this,
            [](const QString &why) { qWarning("cannot open the UI: %s", qPrintable(why)); });
    m_channel = std::make_unique<ProgramChannel>(
        m_paths, App::Collector,
        [this](const QJsonObject &request, const ProgramChannel::Answer &done) {
            done(answer(request));
        });
    if (!m_channel->listen(&m_error))
        return fail();
    // Only this computer, until M4 has HTTPS and paired machines.
    const quint16 port = config->port.value_or(m_paths.ports().collector);
    if (!m_server->listen(QHostAddress::LocalHost, port)) {
        m_error = u"cannot listen on port %1: %2"_s.arg(port).arg(m_server->errorString());
        return fail();
    }
    m_hasToken = !config->token.isEmpty();
    if (!m_hasToken) {
        qWarning("no \"token\" in %s: every request is refused",
                 qPrintable(QDir::toNativeSeparators(m_paths.configFile(App::Collector))));
    }
    startClocks(*config);
    return taken;
}

void Collector::open(const CollectorConfig &config)
{
    const QString file = QDir(m_paths.dataFolder(App::Collector)).filePath(u"collector.db"_s);
    // Before SQLite makes it, readable by all. Its -wal and -shm files get the same mode.
    QFile database(file);
    if (!database.open(QIODevice::ReadWrite))
        throw StoreError(u"%1: %2"_s.arg(file, database.errorString()));
    database.close();
    QString error;
    if (!makePrivate(file, &error))
        throw StoreError(error);
    m_store = std::make_unique<Store>(file);
    Board::Settings settings = Board::defaultSettings();
    settings.rules = config.rules;
    settings.notices = config.notices;
    m_board = std::make_unique<Board>(*m_store, settings);
    m_forges = std::make_unique<ForgePoller>(*m_board, *m_store,
                                             ForgePoller::Settings{config.forges, config.notices,
                                                                   config.rules.keepEvents,
                                                                   settings.clock});
    m_stream = std::make_unique<LiveStream>(*m_board, LiveStream::Timing());
    m_api = std::make_unique<Api>(*m_board, *m_stream, AccessList(config.token));
    m_server = std::make_unique<QtHttpServer>(
        [this](const HttpRequest &request) { return m_api->answer(request); });
    if (config.ntfy.isSet()) {
        m_ntfy = std::make_unique<Ntfy>(config.ntfy, kNtfyLimit);
        m_sentToPhone = m_board->newestNoticeId();
        connect(m_board.get(), &Board::noticeAdded, this, &Collector::sendToPhone);
        connect(m_ntfy.get(), &Ntfy::done, this, [this](qint64, bool arrived) {
            m_phoneError = arrived ? QString() : u"the last notice did not reach ntfy"_s;
        });
    }
}

void Collector::startClocks(const CollectorConfig &config)
{
    connect(&m_tick, &QTimer::timeout, this, [this] {
        try {
            m_board->tick();
            m_clockError.clear();
        } catch (const StoreError &error) {
            m_clockError = error.message();
            qWarning("cannot archive or notify: %s", qPrintable(error.message()));
        }
    });
    m_tick.start(m_board->tickInterval());
    m_prune.setSingleShot(true);
    connect(&m_prune, &QTimer::timeout, this, &Collector::prune);
    m_prune.start(kFirstPrune);

    for (const ForgeEntry &entry : config.forges.entries()) {
        if (entry.api.startsWith("http:"_L1)) {
            qWarning("%s: its \"api\" is plain HTTP, so anybody on the way can read the token",
                     qPrintable(entry.name()));
        }
    }
    m_forges->start();
}

void Collector::prune()
{
    bool hasMore = false;
    try {
        hasMore = m_board->prune();
    } catch (const StoreError &error) {
        qWarning("cannot delete old events: %s", qPrintable(error.message()));
    }
    if (hasMore)
        m_prune.start(kPruneStep);
    else
        m_prune.start(kPruneEvery);
}

void Collector::sendToPhone()
{
    try {
        const QList<Notice> news = m_board->noticesAfter(m_sentToPhone);
        for (const Notice &notice : news) {
            m_ntfy->send(notice);
            m_sentToPhone = notice.id;
        }
    } catch (const StoreError &error) {
        qWarning("cannot read a notice for ntfy: %s", qPrintable(error.message()));
    }
}

QJsonObject Collector::answer(const QJsonObject &request)
{
    const QString action = request.value("do"_L1).toString();
    if (action == "status"_L1)
        return status();
    if (action == "giveWay"_L1) {
        // To the version with an icon, which waits for the lock. Once the answer is on its way.
        QTimer::singleShot(50ms, this, [] { QCoreApplication::quit(); });
        return {{"ok"_L1, true}};
    }
    if (action == "autostart"_L1)
        return answerAutostart(request, m_options.autostart.get());
    return {{"ok"_L1, false}, {"error"_L1, u"unknown"_s}};
}

QJsonObject Collector::status() const
{
    QJsonObject status{{"ok"_L1, true},
                       {"tray"_L1, m_options.tray},
                       {"version"_L1, QLatin1StringView(kVersion)},
                       {"pid"_L1, QCoreApplication::applicationPid()},
                       {"address"_L1, address()},
                       {"has_token"_L1, m_hasToken},
                       {"ntfy_error"_L1, m_phoneError}};
    QString error = m_clockError;
    try {
        const QList<Session> sessions = m_board->sessions(false);
        status.insert("sessions"_L1, sessions.size());
        status.insert(
            "waiting"_L1,
            qint64(std::count_if(sessions.begin(), sessions.end(), [](const Session &session) {
                return session.state == SessionState::NeedsInput;
            })));
    } catch (const StoreError &problem) {
        error = problem.message();
    }
    status.insert("last_error"_L1, error);
    return status;
}

void Collector::openUi()
{
    if (m_ui)
        m_ui->open();
}

QString Collector::address() const
{
    return m_server ? u"http://127.0.0.1:%1"_s.arg(m_server->port()) : QString();
}

} // namespace highraven
