#include "collector/Collector.h"

#include "collector/Api.h"
#include "collector/Board.h"
#include "collector/CollectorConfig.h"
#include "collector/ForgePoller.h"
#include "collector/ForgeSettings.h"
#include "collector/LiveStream.h"
#include "collector/Machines.h"
#include "collector/MachinesCopy.h"
#include "collector/Ntfy.h"
#include "collector/PairingDesk.h"
#include "collector/PrimaryCopy.h"
#include "collector/PrimaryMarks.h"
#include "collector/QtHttpServer.h"
#include "collector/SettingsCopy.h"
#include "collector/SettingsDesk.h"
#include "discovery/DiscoveryResponder.h"
#include "discovery/OwnAddresses.h"
#include "paired/PairedList.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/core/PrivateFiles.h"
#include "secure/LocalPairing.h"
#include "secure/PairingLink.h"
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
// At least, between two looks at what is due at a moment of its own.
constexpr auto kMomentStep = 50ms;
// At most, as a timer takes no time of many days.
constexpr auto kMomentLimit = 24h;
// How long stopping waits for the clients to take the end of their streams.
constexpr auto kGoodbye = 1s;
constexpr auto kNtfyLimit = 10s;

// Only the primary sends to ntfy (docs/one-app.md, "What is copied"): its server is usually on the
// home network, and two collectors would both send. A secondary keeps its own address, unused.
NtfyAddress phoneOf(const CollectorConfig &config)
{
    return config.isSecondary() ? NtfyAddress() : config.ntfy;
}

} // namespace

Collector::Collector(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(std::move(options)), m_lock(paths, App::Collector)
{
}

Collector::~Collector()
{
    m_replaced.reset();
    stopCopying(); // before what it copies into
    m_tick.stop();
    m_moment.stop();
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
        m_replaced.reset();
        stopCopying();
        m_channel.reset();
        m_ntfy.reset();
        m_server.reset();
        m_api.reset();
        m_phones.reset();
        m_claims.reset();
        m_stream.reset();
        m_pairing.reset();
        m_stepDown.reset();
        m_settings.reset();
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
    if (const auto file = CollectorConfig::read(m_paths, m_error)) {
        const QStringList warnings = CollectorConfig::warnings(*file);
        for (const QString &warning : warnings)
            qWarning("%s", qPrintable(warning));
    }
    try {
        open(*config);
    } catch (const StoreError &error) {
        m_error = error.message();
        return fail();
    }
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
    if (config->isSecondary())
        copyFromPrimary(*config);
    else if (config->role == CollectorConfig::Role::Primary && config->replaces &&
             !config->replacedBy)
        tellReplaced(*config);
    return taken;
}

void Collector::copyFromPrimary(const CollectorConfig &config)
{
    // The primary's token for this collector is in this computer's list of collectors, which
    // Watcher's app keeps, beside its addresses (collector/PrimaryConnection.h).
    m_primary = std::make_unique<PrimaryConnection>(m_paths, config.primary->fingerprint,
                                                    config.primary->name, m_options.primary);
    m_settingsCopy = std::make_unique<SettingsCopy>(m_paths, config.primary->fingerprint, *m_board,
                                                    *m_settings, *m_forges);
    const auto clock = Board::defaultSettings().clock;
    m_primaryCopy = std::make_unique<PrimaryCopy>(*m_primary, *m_settingsCopy, *m_settings,
                                                  config.primary->name, clock);
    // The primary knows this computer by the name that it paired with: the one that its Watcher
    // has in its config.json, beside the list of collectors, or else the system's. Its Watcher
    // names the sessions' machine so too.
    m_primaryMarks = std::make_unique<PrimaryMarks>(
        *m_primary, *m_board, config.primary->fingerprint.toString(), config.primary->name,
        machineName(m_paths), m_options.marks, clock);
    connect(m_primaryCopy.get(), &PrimaryCopy::answered, m_primaryMarks.get(),
            &PrimaryMarks::syncNow);
    // And what it needs to take the primary's place one day (docs/protocol.md, "Moving to a new
    // primary").
    m_machinesCopy = std::make_unique<MachinesCopy>(
        *m_primary, *m_machines, Successor{config.name, m_identity->fingerprint()},
        config.primary->fingerprint, config.primary->name);
    // Once what told it has ended, as it goes then.
    connect(m_primary.get(), &PrimaryConnection::moved, this, [this](const KnownCollector &to) {
        QTimer::singleShot(0, this, [this, to] { followPrimary(to); });
    });
    m_primary->start();
}

// docs/protocol.md, "Stepping down": the old primary, when it is back, is told.
void Collector::tellReplaced(const CollectorConfig &config)
{
    m_replaced =
        std::make_unique<ReplacedPrimary>(m_paths, *config.replaces, m_identity->fingerprint(),
                                          Board::defaultSettings().clock, m_options.replaced);
    connect(m_replaced.get(), &ReplacedPrimary::stateChanged, this, [this] {
        qInfo("telling \"%s\" that this collector took its place: %s",
              qPrintable(m_replaced->status().value("name"_L1).toString()),
              qPrintable(m_replaced->status().value("state"_L1).toString()));
    });
    m_replaced->start();
}

void Collector::stopCopying()
{
    m_primaryMarks.reset();
    m_machinesCopy.reset();
    m_primaryCopy.reset();
    m_primary.reset();
    m_settingsCopy.reset();
}

void Collector::followPrimary(const KnownCollector &to)
{
    const CollectorConfig &running = m_settings->running();
    if (!m_primary || !running.isSecondary() || !running.primary ||
        running.primary->fingerprint == to.id || to.id == m_identity->fingerprint())
        return;
    const QString from = running.primary->name;
    qInfo("this computer moved from \"%s\" to \"%s\", and its collector copies from that one now",
          qPrintable(from), qPrintable(to.name));
    stopCopying();
    // Its categories are those of the old one, with their IDs, which the new one took over. The
    // list of the old one's machines is no use any more: the new one gives its own.
    try {
        m_board->followCopy(running.primary->fingerprint.toString(), to.id.toString());
        m_machines->dropPrimaryMachines();
    } catch (const StoreError &error) {
        // Its first copy then keeps the categories by their names, and asks for every mark.
        qWarning("cannot note that it copies from \"%s\" now: %s", qPrintable(to.name),
                 qPrintable(error.message()));
    }
    QString error;
    if (!m_settings->followPrimary(to.id, to.name, error)) {
        // The message can hold paths of this machine.
        qWarning("copies from \"%s\" until it starts again, as its config.json cannot be "
                 "changed: %s",
                 qPrintable(to.name), qPrintable(error));
    }
    copyFromPrimary(m_settings->running());
}

void Collector::open(const CollectorConfig &config)
{
    m_name = config.name;
    const QString file = QDir(m_paths.dataFolder(App::Collector)).filePath(u"collector.db"_s);
    // Before SQLite makes it, readable by all. Its -wal and -shm files get the same mode.
    QFile database;
    QString error;
    if (!openPrivate(database, file, QIODevice::ReadWrite, &error))
        throw StoreError(error);
    database.close();
    m_store = std::make_unique<Store>(file);
    Board::Settings settings = Board::defaultSettings();
    settings.rules = config.rules;
    settings.notices = config.notices;
    m_board = std::make_unique<Board>(*m_store, settings);
    // Made the primary since it last ran: what it kept for the one that it copied from goes. Not
    // for one that is off, which may be a secondary again.
    if (config.role == CollectorConfig::Role::Primary && m_board->leaveCopy())
        qInfo("was a secondary, and is the primary now: its categories are its own, and its marks "
              "go to no other collector");
    m_machines = std::make_unique<Machines>(*m_store, settings.clock);
    m_settings = std::make_unique<SettingsDesk>(
        m_paths, *m_board, *m_store, config,
        SettingsDesk::Hooks{
            .whyNotAt = [this](const CollectorConfig &wanted) { return whyNotAt(wanted); },
            .apply = [this](const CollectorConfig &now) { takeShared(now); }});

    // A lost key would make this another collector, so with machines that know it nothing starts.
    const auto whenMissing = m_machines->isEmpty() ? CollectorIdentity::WhenMissing::Create
                                                   : CollectorIdentity::WhenMissing::Refuse;
    m_identity = CollectorIdentity::open(m_paths.dataFolder(App::Collector), whenMissing, &error);
    if (!m_identity)
        throw StoreError(u"the collector's key: "_s + error);
    forgetStoredKey(); // what a crash may have left behind

    m_pairing = std::make_unique<PairingDesk>(m_identity->fingerprint(), config.name, *m_machines);
    m_pairing->setLinkSource([this] { return pairingLink(); });
    m_forges = std::make_unique<ForgePoller>(*m_board, *m_store,
                                             ForgePoller::Settings{.config = config.forges,
                                                                   .keep = config.rules.keepEvents,
                                                                   .clock = settings.clock,
                                                                   .tick = m_options.forgeTick});
    m_forgeSettings = std::make_unique<ForgeSettings>(m_paths, *m_forges);
    m_stream = std::make_unique<LiveStream>(*m_board, LiveStream::Timing());
    // A secondary asks GitHub and GitLab only while somebody follows it, or every token would be
    // used twice (docs/one-app.md, "When it works, and when it is quiet"). Its role stays as it is
    // until a restart.
    if (config.isSecondary()) {
        m_forges->setQuiet(true);
        connect(m_stream.get(), &LiveStream::followersChanged, m_forges.get(),
                [this] { m_forges->setQuiet(m_stream->followerCount() == 0); });
    }
    connect(m_machines.get(), &Machines::removed, m_stream.get(), &LiveStream::dismiss);
    connect(m_machines.get(), &Machines::removed, &m_board->usage(), &AccountUsage::forget);
    connect(m_machines.get(), &Machines::secondaryRevoked, m_stream.get(), &LiveStream::revoke);
    connect(m_machines.get(), &Machines::successorsChanged, m_stream.get(),
            &LiveStream::tellSuccessors);
    connect(m_settings.get(), &SettingsDesk::changed, m_stream.get(), &LiveStream::tellSettings);
    m_claims = std::make_unique<ClaimDesk>(m_options.claims);
    PhoneDesk::Timing phones = m_options.phones;
    phones.gather = m_options.claims.gather;
    m_phones = std::make_unique<PhoneDesk>(*m_board, config.notices, phones);
    m_stepDown = std::make_unique<StepDown>(m_paths, *m_machines, config, settings.clock,
                                            m_options.stepDown);
    connect(m_stepDown.get(), &StepDown::steppedDown, m_stream.get(),
            [this] { m_stream->moveAway(m_stepDown->movedTo()); });
    m_api =
        std::make_unique<Api>(*m_board, *m_stream, *m_machines, *m_pairing, *m_claims, *m_phones,
                              *m_forgeSettings, *m_settings, *m_stepDown, config.name);
    m_server = std::make_unique<QtHttpServer>(
        [this](const HttpRequest &request) { return m_api->answer(request); },
        [this](const RequestHead &head, const QHostAddress &from) {
            return m_api->admit(head, from);
        },
        serverTls(*m_identity), QtHttpServer::Limits());
    connect(m_board.get(), &Board::noticeAdded, this, &Collector::sendToPhone);
    connect(m_board.get(), &Board::phonesDecided, this, &Collector::sendToPhone);
    setPhone(phoneOf(config));
}

const CollectorConfig &Collector::config() const
{
    return m_settings->running();
}

void Collector::setPhone(const NtfyAddress &address)
{
    m_ntfy.reset();
    m_phoneError.clear();
    if (!address.isSet())
        return;
    m_ntfy = std::make_unique<Ntfy>(address, kNtfyLimit);
    m_sentToPhone = m_board->newestPhoneNoticeId(); // so what is undecided still comes
    connect(m_ntfy.get(), &Ntfy::done, this, [this](qint64, bool arrived) {
        m_phoneError = arrived ? QString() : u"the last notice did not reach ntfy"_s;
    });
}

QString Collector::whyNotAt(const CollectorConfig &config) const
{
    const CollectorConfig &now = this->config();
    // As a secondary's switch says it, too.
    const QString listen = config.listensOn();
    const QHostAddress address =
        listen.isEmpty() ? QHostAddress(QHostAddress::Any) : QHostAddress(listen);
    if (listen != now.listensOn() && !listen.isEmpty() && !address.isLoopback() &&
        !QNetworkInterface::allAddresses().contains(address))
        return u"this computer has no address %1"_s.arg(listen);
    const quint16 wanted = config.port.value_or(m_paths.ports().collector);
    if (config.port == now.port || wanted == 0 || wanted == port())
        return {};
    QTcpServer probe;
    return probe.listen(address, wanted)
               ? QString()
               : u"cannot listen on port %1: %2"_s.arg(wanted).arg(probe.errorString());
}

void Collector::takeShared(const CollectorConfig &config)
{
    m_board->setRules(config.rules, config.notices);
    m_forges->setKeep(config.rules.keepEvents);
    m_tick.start(m_board->tickInterval());
    awaitNextMoment();
    if (config.ntfy != this->config().ntfy)
        setPhone(phoneOf(config));
    m_phones->setRules(config.notices); // what goes now, goes to the new address
}

bool Collector::listen(const CollectorConfig &config)
{
    const quint16 port = config.port.value_or(m_paths.ports().collector);
    const QString listen = config.listensOn();
    const QHostAddress address =
        listen.isEmpty() ? QHostAddress(QHostAddress::Any) : QHostAddress(listen);
    const QHostAddress here(QHostAddress::LocalHost);
    // The programs of this computer always come over loopback. First, so that a free port is one
    // that both have.
    const bool isEnough = listen.isEmpty() || address == here;
    if (!m_server->listen(isEnough ? address : here, port) ||
        (!isEnough && !m_server->listen(address, m_server->port()))) {
        m_error = u"cannot listen on port %1: %2"_s.arg(port).arg(m_server->errorString());
        return false;
    }
    m_place = listen.isEmpty() ? u"port %1 of every address"_s.arg(m_server->port())
                               : u"%1, port %2"_s.arg(listen).arg(m_server->port());
    m_listensOn = listen;
    m_localOnly = !listen.isEmpty() && address.isLoopback();
    if (config.listen != listen) {
        qInfo("a secondary that takes no other computers listens on this computer only, whatever "
              "\"listen\" says");
    }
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

// Of where it listens now, which a change of its settings only moves at the next start.
QString Collector::pairingLink() const
{
    if (isInAContainersNetwork())
        return {};
    return PairingLink{addressesForOthers(m_listensOn, ownAddresses()), port(), m_name,
                       m_identity->fingerprint()}
        .toString();
}

void Collector::answerDiscovery(const CollectorConfig &config)
{
    const DiscoveryScope scope(config.listensOn());
    if (scope.bindAddress().isNull()) {
        qWarning("%s", qPrintable(scope.note()));
        return;
    }
    // A secondary says whose it is, so that the list that a new machine picks from can tell
    // (docs/one-app.md, "A secondary for other computers").
    m_discovery = std::make_unique<DiscoveryResponder>(scope, [this, name = config.name] {
        DiscoveryAnswer answer{m_server->port(), m_identity->fingerprint(), QLatin1String(kVersion),
                               name, m_pairing->isOpen()};
        // Its primary changes when its computer moves.
        const CollectorConfig &running = m_settings->running();
        if (running.isSecondary() && running.primary)
            answer.secondaryOf = running.primary->name;
        return answer;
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
    m_moment.setSingleShot(true);
    // The usual kind comes up to 5% early, when nothing is due yet. Looked at again in any case:
    // the timer and the clock need not agree.
    m_moment.setTimerType(Qt::PreciseTimer);
    connect(&m_moment, &QTimer::timeout, this, [this] {
        tick();
        awaitNextMoment();
    });
    connect(m_board.get(), &Board::sessionsChanged, this, &Collector::awaitNextMoment);
    awaitNextMoment();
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

void Collector::awaitNextMoment()
{
    const auto guess = m_board->untilNextGuess();
    const auto wait = m_board->untilNextWait();
    if (!guess && !wait) {
        m_moment.stop();
        return;
    }
    const auto next = std::min(guess.value_or(std::chrono::milliseconds::max()),
                               wait.value_or(std::chrono::milliseconds::max()));
    m_moment.start(std::clamp<std::chrono::milliseconds>(next, kMomentStep, kMomentLimit));
}

void Collector::prune()
{
    bool hasMore = false;
    try {
        hasMore = m_board->prune();
    } catch (const StoreError &error) {
        qWarning("cannot delete old events and sessions: %s", qPrintable(error.message()));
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
        const QList<Notice> news = m_board->phoneNoticesAfter(m_sentToPhone);
        // Asked each time, as a viewer can be paired or removed at any moment.
        const Ntfy::Tap tap =
            m_machines->hasViewer() ? Ntfy::Tap::OpensTheSession : Ntfy::Tap::OpensNtfy;
        for (const Notice &notice : news) {
            m_ntfy->send(notice, tap);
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
    if (action == "stop"_L1) {
        // Once the answer is on its way.
        QTimer::singleShot(50ms, this, [] { QCoreApplication::quit(); });
        return {{"ok"_L1, true}};
    }
    // "giveWay", from the collector's own app of 0.4.0 (platform/channel/TakeOver.h), is unknown:
    // so that app ends, and leaves the collector that the one app keeps running.
    return {{"ok"_L1, false}, {"error"_L1, u"unknown"_s}};
}

QJsonObject Collector::status() const
{
    const QList<Machine> machines = m_machines->list();
    // Those that report to it, besides its own computer: a viewer reports nothing, and a secondary
    // may keep some on its list that it takes nothing from now.
    const qint64 others =
        m_settings->running().takesOthers()
            ? std::ranges::count_if(
                  machines,
                  [](const Machine &machine) { return !machine.isLocal && !machine.isViewer; })
            : 0;
    QJsonObject status{{"ok"_L1, true},
                       {"tray"_L1, false}, // it has no icon
                       {"version"_L1, QLatin1StringView(kVersion)},
                       {"pid"_L1, QCoreApplication::applicationPid()},
                       {"place"_L1, m_place},
                       // no other computer can reach it, nor pair with it
                       {"local_only"_L1, m_localOnly},
                       {"machines"_L1, machines.size()},
                       {"other_machines"_L1, others},
                       {"pairing"_L1, m_pairing->isOpen()},
                       // the programs that follow it, and whether it asks GitHub and GitLab
                       {"following"_L1, m_stream->followerCount()},
                       {"asks_forges"_L1, !m_forges->isQuiet()},
                       {"ntfy_error"_L1, m_phoneError}};
    // A secondary's copy of its primary's settings.
    if (m_primaryCopy) {
        QJsonObject copy = m_primaryCopy->status();
        copy.insert("machines"_L1, m_machinesCopy->status());
        status.insert("copy"_L1, copy);
    }
    // And of its marks of sessions.
    if (m_primaryMarks)
        status.insert("marks"_L1, m_primaryMarks->status());
    // A secondary that asks this one to step down, or the one that it stepped down for
    // (docs/protocol.md, "Stepping down").
    if (const QJsonObject stepDown = m_stepDown->status(); !stepDown.isEmpty())
        status.insert("step_down"_L1, stepDown);
    if (m_replaced)
        status.insert("replaces"_L1, m_replaced->status());
    QString error = m_clockError;
    try {
        const QList<Session> sessions = m_board->sessions(false);
        status.insert("sessions"_L1, sessions.size());
        // What waits for a decision of mine. A pull request to merge does not count.
        status.insert("depend_on_you"_L1,
                      qint64(std::count_if(sessions.begin(), sessions.end(), dependsOnMe)));
    } catch (const StoreError &problem) {
        error = problem.message();
    }
    status.insert("last_error"_L1, error);
    return status;
}

quint16 Collector::port() const
{
    return m_server ? m_server->port() : quint16(0);
}

} // namespace highraven
