#include "collector/Collector.h"

#include "collector/Api.h"
#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/LiveStream.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "collector/QtHttpServer.h"
#include "discovery/DiscoveryResponder.h"
#include "platform/core/PrivateFiles.h"
#include "secure/LocalPairing.h"
#include "secure/StoredKey.h"
#include "secure/Tls.h"

#include <highraven/Version.h>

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
        m_server.reset();
        m_api.reset();
        m_stream.reset();
        m_pairing.reset();
        m_machines.reset();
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
    if (!listen(*config))
        return fail();
    letLocalProgramsPair();
    answerDiscovery(*config);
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
    m_stream = std::make_unique<LiveStream>(*m_board, LiveStream::Timing());
    connect(m_machines.get(), &Machines::removed, m_stream.get(), &LiveStream::dismiss);
    m_api = std::make_unique<Api>(*m_board, *m_stream, *m_machines, *m_pairing, config.name);
    m_server = std::make_unique<QtHttpServer>(
        [this](const HttpRequest &request) { return m_api->answer(request); },
        [this](const RequestHead &head, const QHostAddress &from) {
            return m_api->admit(head, from);
        },
        serverTls(*m_identity), QtHttpServer::Limits());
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

quint16 Collector::port() const
{
    return m_server ? m_server->port() : quint16(0);
}

} // namespace highraven
