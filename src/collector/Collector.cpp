#include "collector/Collector.h"

#include "collector/Api.h"
#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/LiveStream.h"
#include "collector/QtHttpServer.h"
#include "platform/core/PrivateFiles.h"

#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLoggingCategory>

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

} // namespace

Collector::Collector(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_paths(paths), m_lock(paths, App::Collector)
{
}

Collector::~Collector()
{
    m_tick.stop();
    m_prune.stop();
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
    // Only this computer, until M4 has HTTPS and paired machines.
    const quint16 port = config->port.value_or(m_paths.ports().collector);
    if (!m_server->listen(QHostAddress::LocalHost, port)) {
        m_error = u"cannot listen on port %1: %2"_s.arg(port).arg(m_server->errorString());
        return fail();
    }
    if (config->token.isEmpty()) {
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
    m_board = std::make_unique<Board>(*m_store, settings);
    m_forges = std::make_unique<ForgePoller>(*m_board, *m_store,
                                             ForgePoller::Settings{config.forges, config.notices,
                                                                   config.rules.keepEvents,
                                                                   settings.clock});
    m_stream = std::make_unique<LiveStream>(*m_board, LiveStream::Timing());
    m_api = std::make_unique<Api>(*m_board, *m_stream, AccessList(config.token));
    m_server = std::make_unique<QtHttpServer>(
        [this](const HttpRequest &request) { return m_api->answer(request); });
}

void Collector::startClocks(const CollectorConfig &config)
{
    connect(&m_tick, &QTimer::timeout, this, [this] {
        try {
            m_board->tick();
        } catch (const StoreError &error) {
            qWarning("cannot archive: %s", qPrintable(error.message()));
        }
    });
    m_tick.start(config.rules.tickInterval());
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

QString Collector::address() const
{
    return m_server ? u"http://127.0.0.1:%1"_s.arg(m_server->port()) : QString();
}

} // namespace highraven
