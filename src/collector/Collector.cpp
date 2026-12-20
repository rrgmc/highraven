#include "collector/Collector.h"

#include "collector/Api.h"
#include "collector/Board.h"
#include "collector/ClaimDesk.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/ForgeSettings.h"
#include "collector/LiveStream.h"
#include "collector/Machines.h"
#include "collector/Ntfy.h"
#include "collector/PairingDesk.h"
#include "collector/QtHttpServer.h"
#include "discovery/DiscoveryResponder.h"
#include "platform/channel/AutostartCommand.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/PrivateFiles.h"
#include "secure/LocalPairing.h"
#include "secure/StoredKey.h"
#include "secure/Tls.h"

#include <highraven/Version.h>

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLoggingCategory>
#include <QNetworkInterface>
#include <QTcpServer>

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
// At least, between two looks at the silent tools.
constexpr auto kGuessStep = 50ms;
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
    m_guess.stop();
    m_prune.stop();
    if (m_channel)
        m_channel->close();
    m_discovery.reset();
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
    forgetStoredKey(); // now that the last connection is closed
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
        m_claims.reset();
        m_stream.reset();
        m_pairing.reset();
        m_machines.reset();
        m_forgeSettings.reset();
        m_forges.reset();
        m_board.reset();
        m_store.reset();
        m_ecAppLog.reset();
        m_lock.release();
        return InstanceLock::Result::Failed;
    };

    const auto config = CollectorConfig::load(m_paths, m_error);
    if (!config)
        return fail();
    m_ecAppLog.start(config->ecapplog, u"highraven-collector"_s, u"collector"_s);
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
    if (!listen(*config))
        return fail();
    letLocalProgramsPair();
    answerDiscovery(*config);
    startClocks();
    return taken;
}

void Collector::open(const CollectorConfig &config)
{
    m_name = config.name;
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
    m_machines = std::make_unique<Machines>(*m_store, settings.clock);

    // A lost key would make this another collector, so with machines that know it nothing starts.
    const auto whenMissing = m_machines->isEmpty() ? CollectorIdentity::WhenMissing::Create
                                                   : CollectorIdentity::WhenMissing::Refuse;
    m_identity = CollectorIdentity::open(m_paths.dataFolder(App::Collector), whenMissing, &error);
    if (!m_identity)
        throw StoreError(u"the collector's key: "_s + error);
    forgetStoredKey(); // what a crash may have left behind

    m_pairing = std::make_unique<PairingDesk>(m_identity->fingerprint(), config.name, *m_machines);
    m_forges = std::make_unique<ForgePoller>(*m_board, *m_store,
                                             ForgePoller::Settings{config.forges, config.notices,
                                                                   config.rules.keepEvents,
                                                                   settings.clock});
    m_forgeSettings = std::make_unique<ForgeSettings>(m_paths, *m_forges);
    m_stream = std::make_unique<LiveStream>(*m_board, LiveStream::Timing());
    connect(m_machines.get(), &Machines::removed, m_stream.get(), &LiveStream::dismiss);
    m_claims = std::make_unique<ClaimDesk>(ClaimDesk::Timing());
    m_api = std::make_unique<Api>(*m_board, *m_stream, *m_machines, *m_pairing, *m_claims,
                                  *m_forgeSettings, config.name);
    m_server = std::make_unique<QtHttpServer>(
        [this](const HttpRequest &request) { return m_api->answer(request); },
        [this](const RequestHead &head, const QHostAddress &from) {
            return m_api->admit(head, from);
        },
        serverTls(*m_identity), QtHttpServer::Limits());
    connect(m_board.get(), &Board::noticeAdded, this, &Collector::sendToPhone);
    setPhone(config.ntfy);
    m_config = std::make_unique<CollectorConfig>(config);
}

void Collector::setPhone(const NtfyAddress &address)
{
    m_ntfy.reset();
    m_phoneError.clear();
    if (!address.isSet())
        return;
    m_ntfy = std::make_unique<Ntfy>(address, kNtfyLimit);
    m_sentToPhone = m_board->newestNoticeId();
    connect(m_ntfy.get(), &Ntfy::done, this, [this](qint64, bool arrived) {
        m_phoneError = arrived ? QString() : u"the last notice did not reach ntfy"_s;
    });
}

QString Collector::whyNotAt(const CollectorConfig &config) const
{
    const QHostAddress address =
        config.listen.isEmpty() ? QHostAddress(QHostAddress::Any) : QHostAddress(config.listen);
    if (config.listen != m_config->listen && !config.listen.isEmpty() && !address.isLoopback() &&
        !QNetworkInterface::allAddresses().contains(address))
        return u"this computer has no address %1"_s.arg(config.listen);
    const quint16 wanted = config.port.value_or(m_paths.ports().collector);
    if (config.port == m_config->port || wanted == 0 || wanted == port())
        return {};
    QTcpServer probe;
    return probe.listen(address, wanted)
               ? QString()
               : u"cannot listen on port %1: %2"_s.arg(wanted).arg(probe.errorString());
}

bool Collector::needsRestart(const CollectorConfig &config) const
{
    return config.name != m_config->name || config.listen != m_config->listen ||
           config.port != m_config->port;
}

bool Collector::changeConfig(const CollectorConfig &before, const CollectorConfig &after,
                             QString *error)
{
    QString why = whyNotAt(after);
    const bool isWritten = why.isEmpty() && CollectorConfig::change(m_paths, before, after, why);
    const auto now = isWritten ? CollectorConfig::load(m_paths, why) : std::nullopt;
    if (now) {
        try {
            m_board->setRules(now->rules, now->notices);
            m_forges->setRules(now->notices, now->rules.keepEvents);
            m_config->rules = now->rules;
            m_config->notices = now->notices;
            m_tick.start(m_board->tickInterval());
            awaitNextGuess();
            if (now->ntfy != m_config->ntfy)
                setPhone(now->ntfy);
            m_config->ntfy = now->ntfy;
            return true;
        } catch (const StoreError &problem) {
            why = problem.message();
        }
    }
    if (error)
        *error = why;
    return false;
}

bool Collector::listen(const CollectorConfig &config)
{
    const quint16 port = config.port.value_or(m_paths.ports().collector);
    const QHostAddress address =
        config.listen.isEmpty() ? QHostAddress(QHostAddress::Any) : QHostAddress(config.listen);
    const QHostAddress here(QHostAddress::LocalHost);
    // The programs of this computer always come over loopback. First, so that a free port is one
    // that both have.
    const bool isEnough = config.listen.isEmpty() || address == here;
    if (!m_server->listen(isEnough ? address : here, port) ||
        (!isEnough && !m_server->listen(address, m_server->port()))) {
        m_error = u"cannot listen on port %1: %2"_s.arg(port).arg(m_server->errorString());
        return false;
    }
    m_place = config.listen.isEmpty() ? u"port %1 of every address"_s.arg(m_server->port())
                                      : u"%1, port %2"_s.arg(config.listen).arg(m_server->port());
    return true;
}

void Collector::letLocalProgramsPair()
{
    QString error;
    const auto local = LocalPairing::write(m_paths.dataFolder(App::Collector), m_server->port(),
                                           m_identity->fingerprint(), &error);
    if (!local) {
        // Other machines do not need it.
        qWarning("this computer's own programs cannot pair: %s", qPrintable(error));
        return;
    }
    m_pairing->setLocalSecret(local->secret);
    m_machines->setOwner(TokenHash::of(local->ownerToken()));
}

void Collector::answerDiscovery(const CollectorConfig &config)
{
    const DiscoveryScope scope(config.listen);
    if (scope.bindAddress().isNull()) {
        qWarning("%s", qPrintable(scope.note()));
        return;
    }
    m_discovery = std::make_unique<DiscoveryResponder>(scope, [this, name = config.name] {
        return DiscoveryAnswer{m_server->port(), m_identity->fingerprint(), QLatin1String(kVersion),
                               name, m_pairing->isOpen()};
    });
    QString error;
    // Machines that know the address, and those told it by hand, still find it.
    if (!m_discovery->listen(m_paths.ports().discovery, &error))
        qWarning("cannot be discovered: %s", qPrintable(error));
}

void Collector::forgetStoredKey()
{
    QString error;
    if (m_identity && !removeStoredKey(*m_identity, &error))
        qWarning("a copy of the collector's key is left in the key store: %s", qPrintable(error));
}

void Collector::startClocks()
{
    connect(&m_tick, &QTimer::timeout, this, &Collector::tick);
    m_tick.start(m_board->tickInterval());
    m_guess.setSingleShot(true);
    // The usual kind comes up to 5% early, when nothing is due yet. Looked at again in any case:
    // the timer and the clock need not agree.
    m_guess.setTimerType(Qt::PreciseTimer);
    connect(&m_guess, &QTimer::timeout, this, [this] {
        tick();
        awaitNextGuess();
    });
    connect(m_board.get(), &Board::sessionsChanged, this, &Collector::awaitNextGuess);
    awaitNextGuess();
    m_prune.setSingleShot(true);
    connect(&m_prune, &QTimer::timeout, this, &Collector::prune);
    m_prune.start(kFirstPrune);

    m_forges->start();
}

void Collector::tick()
{
    try {
        m_board->tick();
        m_clockError.clear();
    } catch (const StoreError &error) {
        m_clockError = error.message();
        qWarning("cannot archive or notify: %s", qPrintable(error.message()));
    }
}

void Collector::awaitNextGuess()
{
    if (const auto next = m_board->untilNextGuess())
        m_guess.start(std::max<std::chrono::milliseconds>(*next, kGuessStep));
    else
        m_guess.stop();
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
    if (!m_ntfy)
        return;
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
    if (action == "stop"_L1 || action == "giveWay"_L1) {
        // The latter to the version with an icon, which waits for the lock. Once the answer is on
        // its way.
        QTimer::singleShot(50ms, this, [] { QCoreApplication::quit(); });
        return {{"ok"_L1, true}};
    }
    // Only the version with an icon starts itself again (apps/highraven-collector-tray).
    if (action == "restart"_L1 && m_options.tray) {
        QTimer::singleShot(50ms, this, &Collector::restart);
        return {{"ok"_L1, true}};
    }
    if (action == "autostart"_L1)
        return answerAutostart(request, m_options.autostart.get());
    return {{"ok"_L1, false}, {"error"_L1, u"unknown"_s}};
}

QJsonObject Collector::status() const
{
    const QList<Machine> machines = m_machines->list();
    QJsonObject status{{"ok"_L1, true},
                       {"tray"_L1, m_options.tray},
                       {"version"_L1, QLatin1StringView(kVersion)},
                       {"pid"_L1, QCoreApplication::applicationPid()},
                       {"place"_L1, m_place},
                       {"machines"_L1, machines.size()},
                       // that report to it, besides its own
                       {"other_machines"_L1, qint64(std::count_if(machines.begin(), machines.end(),
                                                                  [](const Machine &machine) {
                                                                      return !machine.isLocal;
                                                                  }))},
                       {"pairing"_L1, m_pairing->isOpen()},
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

quint16 Collector::port() const
{
    return m_server ? m_server->port() : quint16(0);
}

} // namespace highraven
