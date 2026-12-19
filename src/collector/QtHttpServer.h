#pragma once

#include "collector/HttpServer.h"

#include <QHash>
#include <QPointer>
#include <QTcpSocket>

#include <memory>

namespace highraven
{

// HttpServer on Qt's HTTP server (docs/platforms.md, "The HTTP server"), over plain HTTP until M4.
class QtHttpServer : public HttpServer
{
    Q_OBJECT

public:
    explicit QtHttpServer(Handler handler, QObject *parent = nullptr);
    ~QtHttpServer() override;

    bool listen(const QHostAddress &address, quint16 port) override;
    quint16 port() const override;
    QString errorString() const override;
    void stopListening() override;
    int connectionCount() const override { return static_cast<int>(m_sockets.size()); }

private:
    class Listener;
    class Server;
    class Stream;

    void keep(QTcpSocket *socket);
    static QString keyOf(const QHostAddress &address, quint16 port);

    Handler m_handler;
    // By the client's address and port: Qt gives a request those, and not its socket.
    QHash<QString, QPointer<QTcpSocket>> m_sockets;
    std::unique_ptr<Server> m_server;
    Listener *m_listener; // m_server owns it
};

} // namespace highraven
