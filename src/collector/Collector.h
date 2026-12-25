#pragma once

#include "collector/ClaimDesk.h"
#include "collector/PhoneDesk.h"
#include "collector/PrimaryConnection.h"
#include "collector/PrimaryMarks.h"
#include "collector/ReplacedPrimary.h"
#include "collector/StepDown.h"
#include "platform/core/EcAppLog.h"
#include "platform/core/InstanceLock.h"
#include "platform/core/Pace.h"
#include "secure/CollectorIdentity.h"

#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <chrono>
#include <memory>
#include <optional>

namespace highraven
{

class Api;
class Board;
class DiscoveryResponder;
class ForgePoller;
class ForgeSettings;
class HttpServer;
class LiveStream;
class Machines;
class MachinesCopy;
class Ntfy;
class PairingDesk;
class PrimaryCopy;
class ProgramChannel;
class SettingsCopy;
class SettingsDesk;
class Store;
struct CollectorConfig;
struct NtfyAddress;

// Stores what the machines report and serves it. The program is headless: the app starts it, or it
// runs on a server, in a container or as a service.
class Collector : public QObject
{
    Q_OBJECT

public:
    // What it has from the system around it.
    struct Options {
        // How often the poller of GitHub and GitLab ticks by itself.
        std::chrono::milliseconds forgeTick = paced(std::chrono::seconds(15));
        // A secondary's, of its connection to the primary.
        PrimaryConnection::Timing primary = {};
        // And of the marks of sessions that go over it.
        PrimaryMarks::Timing marks = {};
        // Of a primary that steps down, and of one that took another's place
        // (docs/protocol.md, "Stepping down").
        StepDown::Timing stepDown = {};
        ReplacedPrimary::Timing replaced = {};
        // Of which computer shows a notice, and of whether phones get it. The second waits for the
        // others' claims as long as the first, whatever its own `gather` says.
        ClaimDesk::Timing claims = {};
        PhoneDesk::Timing phones = {};
    };

    Collector(const AppPaths &paths, Options options, QObject *parent = nullptr);
    // Ends the streams, waits a moment for them, and closes the database.
    ~Collector() override;

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    // Failed also stands for a wrong config.json, a database or a key that cannot be opened, and a
    // port in use: see errorString(). Needs useSystemTls() first.
    InstanceLock::Result start();
    QString errorString() const { return m_error.isEmpty() ? m_lock.errorString() : m_error; }
    quint16 port() const;
    // What people see for it in lists.
    QString name() const { return m_name; }
    // Where it listens, for the user: "port 47611 of every address".
    QString place() const { return m_place; }

    // They are there once start() has taken the lock.
    Board &board() const { return *m_board; }
    PairingDesk &pairing() const { return *m_pairing; }
    Machines &machines() const { return *m_machines; }
    StepDown &stepDown() const { return *m_stepDown; }

    // What it answers to {"do": "status"}, while it runs.
    QJsonObject status() const;

    // What it runs with, the changes of the API included. While it runs.
    const CollectorConfig &config() const;

private:
    QJsonObject answer(const QJsonObject &request);
    void open(const CollectorConfig &config); // throws a StoreError
    bool listen(const CollectorConfig &config);
    void letLocalProgramsPair();
    QString pairingLink() const;
    void answerDiscovery(const CollectorConfig &config);
    void forgetStoredKey();
    void startClocks();
    void tick();
    void awaitNextMoment();
    void prune();
    void sendToPhone();
    void setPhone(const NtfyAddress &address);
    // Why it could not listen as `config` says, or an empty text. Only for what differs from now.
    QString whyNotAt(const CollectorConfig &config) const;
    // The rules, notify and ntfy of `config`, at once.
    void takeShared(const CollectorConfig &config);
    // A secondary's: the connection to its primary, what it copies over it, and the marks.
    void copyFromPrimary(const CollectorConfig &config);
    // A primary that took another's place: tells that one when it is back.
    void tellReplaced(const CollectorConfig &config);
    void stopCopying();
    // This computer moved from the primary to `to`, which took its place: the collector copies
    // from that one now (docs/protocol.md, "The secondaries move").
    void followPrimary(const KnownCollector &to);

    const AppPaths m_paths;
    const Options m_options;
    InstanceLock m_lock;
    EcAppLogScope m_ecAppLog;
    QString m_error;
    QString m_name;
    QString m_place;
    QString m_listensOn; // an address, or empty for every one
    bool m_localOnly = false;
    QString m_clockError; // what went wrong in the last tick
    QString m_phoneError; // and with the last notice for ntfy
    std::optional<CollectorIdentity> m_identity;
    // Each uses those above it.
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
    std::unique_ptr<Machines> m_machines;
    std::unique_ptr<SettingsDesk> m_settings;
    std::unique_ptr<StepDown> m_stepDown;
    std::unique_ptr<PairingDesk> m_pairing;
    std::unique_ptr<ForgePoller> m_forges;
    std::unique_ptr<ForgeSettings> m_forgeSettings;
    std::unique_ptr<LiveStream> m_stream;
    std::unique_ptr<ClaimDesk> m_claims;
    std::unique_ptr<PhoneDesk> m_phones;
    std::unique_ptr<Api> m_api;
    std::unique_ptr<HttpServer> m_server;
    std::unique_ptr<DiscoveryResponder> m_discovery;
    std::unique_ptr<Ntfy> m_ntfy;
    std::unique_ptr<ProgramChannel> m_channel;
    std::unique_ptr<PrimaryConnection> m_primary;
    std::unique_ptr<SettingsCopy> m_settingsCopy;
    std::unique_ptr<PrimaryCopy> m_primaryCopy;
    std::unique_ptr<PrimaryMarks> m_primaryMarks;
    std::unique_ptr<MachinesCopy> m_machinesCopy;
    std::unique_ptr<ReplacedPrimary> m_replaced; // a primary that took another's place
    qint64 m_sentToPhone = 0;                    // the last notice
    QTimer m_tick;
    QTimer m_moment; // when a silent tool counts as waiting, or a wait is told
    QTimer m_prune;
};

} // namespace highraven
