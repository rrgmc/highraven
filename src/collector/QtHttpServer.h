#pragma once

#include "collector/HttpServer.h"

#include <QHash>
#include <QPointer>
#include <QSslConfiguration>
#include <QTimer>

#include <chrono>
#include <memory>
#include <vector>

class QSslSocket;

namespace highraven
{

// HttpServer on Qt's HTTP server (docs/platforms.md, "The HTTP server"), over HTTPS only.
//
// Anyone on the network can reach it, so what a client may use before it has shown a token is
// limited: how many connections there are, how long a request may take, and through RequestGuard
// how much it may send.
class QtHttpServer : public HttpServer
{
    Q_OBJECT

public:
    struct Limits {
        // Connections that have not shown a token yet. Those of this computer are counted apart, so
        // that nobody on the network can keep out its own programs.
        int strangers = 64;
        int strangersOfOneAddress = 16;
        // With or without one. Many computers can be behind one address, but not this many.
        int ofOneAddress = 256;
        // For a request of a stranger as a whole, the connection and TLS included, and for the next
        // one on the same connection to begin; and for the next bytes of one with a token.
        std::chrono::milliseconds strangersRequest = std::chrono::seconds(10);
        std::chrono::milliseconds silence = std::chrono::seconds(60);
    };

    // `tls` is the collector's own (secure/Tls.h). `admit` says how large a request's body may be.
    QtHttpServer(Handler handler, Admit admit, const QSslConfiguration &tls, const Limits &limits,
                 QObject *parent = nullptr);
    ~QtHttpServer() override;

    bool listen(const QHostAddress &address, quint16 port) override;
    quint16 port() const override;
    QString errorString() const override { return m_error; }
    void stopListening() override;
    int connectionCount() const override { return static_cast<int>(m_connections.size()); }

private:
    class Connection;
    class Listener;
    class Server;
    class Stream;

    void watch(QSslSocket *socket);
    bool hasRoomFor(const QHostAddress &address) const;
    void look(); // at the clock

    const Handler m_handler;
    const Admit m_admit;
    const QSslConfiguration m_tls;
    const Limits m_limits;
    // By the addresses and ports of both ends: Qt gives a request those, and not its socket.
    QHash<QString, QPointer<Connection>> m_connections;
    std::unique_ptr<Server> m_server;
    std::vector<Listener *> m_listeners; // m_server owns them
    QTimer m_look;
    QString m_error;
};

} // namespace highraven
