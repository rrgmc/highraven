#pragma once

#include "platform/core/InstanceLock.h"
#include "secure/CollectorIdentity.h"

#include <QObject>
#include <QTimer>

#include <memory>
#include <optional>

namespace highraven
{

class Api;
class Board;
class DiscoveryResponder;
class ForgePoller;
class HttpServer;
class LiveStream;
class Machines;
class PairingDesk;
class Store;
struct CollectorConfig;

// Stores what the machines report and serves it, with or without an icon.
class Collector : public QObject
{
    Q_OBJECT

public:
    explicit Collector(const AppPaths &paths, QObject *parent = nullptr);
    // Ends the streams, waits a moment for them, and closes the database.
    ~Collector() override;

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    // Failed also stands for a wrong config.json, a database or a key that cannot be opened, and a
    // port in use: see errorString(). Needs useSystemTls() first.
    InstanceLock::Result start();
    QString errorString() const { return m_error.isEmpty() ? m_lock.errorString() : m_error; }
    quint16 port() const;
    // Where it listens, for the user: "port 47611 of every address".
    QString place() const { return m_place; }

    // For the tray menu. Both are there once start() has taken the lock.
    PairingDesk &pairing() const { return *m_pairing; }
    Machines &machines() const { return *m_machines; }

private:
    void open(const CollectorConfig &config); // throws a StoreError
    bool listen(const CollectorConfig &config);
    void letLocalProgramsPair();
    void answerDiscovery(const CollectorConfig &config);
    void forgetStoredKey();
    void startClocks(const CollectorConfig &config);
    void prune();

    const AppPaths m_paths;
    InstanceLock m_lock;
    QString m_error;
    QString m_place;
    std::optional<CollectorIdentity> m_identity;
    // Each uses those above it.
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
    std::unique_ptr<Machines> m_machines;
    std::unique_ptr<PairingDesk> m_pairing;
    std::unique_ptr<ForgePoller> m_forges;
    std::unique_ptr<LiveStream> m_stream;
    std::unique_ptr<Api> m_api;
    std::unique_ptr<HttpServer> m_server;
    std::unique_ptr<DiscoveryResponder> m_discovery;
    QTimer m_tick;
    QTimer m_prune;
};

} // namespace highraven
