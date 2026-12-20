#pragma once

#include "secure/CollectorIdentity.h"
#include "secure/PinnedClient.h"

#include <QAbstractHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QPointer>
#include <QSslServer>
#include <QSslSocket>

#include <functional>
#include <vector>

namespace highraven
{

// An identity that is made once for each name in a test program: making a key takes a while.
const CollectorIdentity &testIdentity(const QString &name = QStringLiteral("home"));

// Gives a collector whose data folder has no identity yet the one with this name. No two that run
// at once may have the same: on Windows each takes its key out of the user's key store at its end.
void putTestIdentity(const QString &folder, const QString &name);

// Takes the copies of their keys out of the user's key store again (secure/StoredKey.h). Done by
// itself when the application goes.
void forgetTestIdentities();

// Waits for the end of a request, and gives its answer.
PinnedAnswer waitFor(PinnedReply *reply);

// Qt's HTTP server behind the collector's TLS, on a free port of 127.0.0.1.
class TlsTestServer : public QAbstractHttpServer
{
public:
    using Handler = std::function<void(const QHttpServerRequest &, QHttpServerResponder &&)>;

    TlsTestServer(const CollectorIdentity &identity, Handler handler);

    quint16 port() const { return m_server->serverPort(); }
    int requests() const { return m_requests; }

protected:
    bool handleRequest(const QHttpServerRequest &request, QHttpServerResponder &responder) override;
    void missingHandler(const QHttpServerRequest &, QHttpServerResponder &) override {}

private:
    QSslServer *m_server; // this owns it
    Handler m_handler;
    int m_requests = 0;
};

// A TLS server that keeps what it is sent, decrypted, and answers nothing.
class ListeningServer : public QObject
{
public:
    explicit ListeningServer(const QSslConfiguration &tls);

    quint16 port() const { return m_server.serverPort(); }
    int connections() const { return m_connections; }
    QByteArray received() const { return m_received; }
    QSslSocket *socket() const { return m_socket; }

private:
    QSslServer m_server;
    QPointer<QSslSocket> m_socket;
    QByteArray m_received;
    int m_connections = 0;
};

} // namespace highraven
