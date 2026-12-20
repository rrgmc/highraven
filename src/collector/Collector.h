#pragma once

#include "platform/channel/UiOpener.h"
#include "platform/core/Autostart.h"
#include "platform/core/EcAppLog.h"
#include "platform/core/InstanceLock.h"
#include "secure/CollectorIdentity.h"

#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <memory>
#include <optional>

namespace highraven
{

class Api;
class Board;
class ClaimDesk;
class DiscoveryResponder;
class ForgePoller;
class ForgeSettings;
class HttpServer;
class LiveStream;
class Machines;
class Ntfy;
class PairingDesk;
class ProgramChannel;
class Store;
struct CollectorConfig;
struct NtfyAddress;

// Stores what the machines report and serves it, with or without an icon.
class Collector : public QObject
{
    Q_OBJECT

public:
    // What it has from the system around it.
    struct Options {
        bool tray = false;                    // it has an icon
        std::unique_ptr<Autostart> autostart; // null stays off the logon entries
        UiOpener::Start startUi;              // empty for the real one
    };
    // The real ones, as far as this copy may have them.
    static Options systemOptions(const AppPaths &paths, bool tray);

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

    // For the tray menu. Both are there once start() has taken the lock.
    PairingDesk &pairing() const { return *m_pairing; }
    Machines &machines() const { return *m_machines; }

    // For the icon's menu, while it runs.
    QJsonObject status() const;
    // Null for a copy that stays off the logon entries.
    Autostart *autostart() const { return m_options.autostart.get(); }
    void openUi();

    // What it runs with. While it runs.
    const CollectorConfig &config() const { return *m_config; }
    // Why it could not listen as `config` says, or an empty text. Only for what differs from now.
    QString whyNotAt(const CollectorConfig &config) const;
    // Whether what `config` says counts only after a restart: the name, the address and the port.
    bool needsRestart(const CollectorConfig &config) const;
    // Writes what differs between the two to config.json. All but the above counts at once. On
    // failure gives false and says why in `error`.
    bool changeConfig(const CollectorConfig &before, const CollectorConfig &after, QString *error);
    void restart() { emit restartWanted(); }

signals:
    // Its program is to end and to start again.
    void restartWanted();

private:
    QJsonObject answer(const QJsonObject &request);
    void open(const CollectorConfig &config); // throws a StoreError
    bool listen(const CollectorConfig &config);
    void letLocalProgramsPair();
    void answerDiscovery(const CollectorConfig &config);
    void forgetStoredKey();
    void startClocks();
    void tick();
    void awaitNextGuess();
    void prune();
    void sendToPhone();
    void setPhone(const NtfyAddress &address);

    const AppPaths m_paths;
    const Options m_options;
    InstanceLock m_lock;
    EcAppLogScope m_ecAppLog;
    QString m_error;
    QString m_name;
    QString m_place;
    QString m_clockError; // what went wrong in the last tick
    QString m_phoneError; // and with the last notice for ntfy
    std::unique_ptr<CollectorConfig> m_config;
    std::optional<CollectorIdentity> m_identity;
    // Each uses those above it.
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
    std::unique_ptr<Machines> m_machines;
    std::unique_ptr<PairingDesk> m_pairing;
    std::unique_ptr<ForgePoller> m_forges;
    std::unique_ptr<ForgeSettings> m_forgeSettings;
    std::unique_ptr<LiveStream> m_stream;
    std::unique_ptr<ClaimDesk> m_claims;
    std::unique_ptr<Api> m_api;
    std::unique_ptr<HttpServer> m_server;
    std::unique_ptr<DiscoveryResponder> m_discovery;
    std::unique_ptr<Ntfy> m_ntfy;
    std::unique_ptr<UiOpener> m_ui;
    std::unique_ptr<ProgramChannel> m_channel;
    qint64 m_sentToPhone = 0; // the last notice
    QTimer m_tick;
    QTimer m_guess; // for the moment at which a silent tool counts as waiting
    QTimer m_prune;
};

} // namespace highraven
