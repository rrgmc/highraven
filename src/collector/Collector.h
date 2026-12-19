#pragma once

#include "platform/core/InstanceLock.h"

#include <QObject>
#include <QTimer>

#include <memory>

namespace highraven
{

class Api;
class Board;
class HttpServer;
class LiveStream;
class Ntfy;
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
    // Failed also stands for a wrong config.json, a database that cannot be opened, and a port in
    // use: see errorString().
    InstanceLock::Result start();
    QString errorString() const { return m_error.isEmpty() ? m_lock.errorString() : m_error; }
    // Where it listens, such as "http://127.0.0.1:47611".
    QString address() const;

private:
    void open(const CollectorConfig &config); // throws a StoreError
    void startClocks();
    void prune();
    void sendToPhone();

    const AppPaths m_paths;
    InstanceLock m_lock;
    QString m_error;
    // Each uses those above it.
    std::unique_ptr<Store> m_store;
    std::unique_ptr<Board> m_board;
    std::unique_ptr<LiveStream> m_stream;
    std::unique_ptr<Api> m_api;
    std::unique_ptr<HttpServer> m_server;
    std::unique_ptr<Ntfy> m_ntfy;
    qint64 m_sentToPhone = 0; // the last notice
    QTimer m_tick;
    QTimer m_prune;
};

} // namespace highraven
