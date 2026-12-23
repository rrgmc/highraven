#include "collector/QtHttpServer.h"

#include "collector/SocketOptions.h"
#include "platform/core/SteadyClock.h"

#include <QAbstractHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QMetaEnum>
#include <QSslServer>
#include <QSslSocket>

#include <algorithm>
#include <optional>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

// How long sent data may stay unacknowledged. Without it a client whose network vanished stays for
// minutes: its streams only show it once the system's buffers are full.
constexpr auto kUnacknowledgedLimit = 30s;

QByteArray methodOf(const QHttpServerRequest &request)
{
    return QByteArray(QMetaEnum::fromType<QHttpServerRequest::Method>().valueToKey(
                          static_cast<int>(request.method())))
        .toUpper();
}

QString keyOf(const QHostAddress &peer, quint16 peerPort, const QHostAddress &own, quint16 ownPort)
{
    return QStringLiteral("%1|%2|%3|%4")
        .arg(peer.toString())
        .arg(peerPort)
        .arg(own.toString())
        .arg(ownPort);
}

} // namespace

// One client, from the moment it connects until its socket is gone.
class QtHttpServer::Connection : public QObject
{
public:
    using Clock = SteadyClock;

    Connection(QtHttpServer &owner, QSslSocket *socket)
        : QObject(socket),
          m_owner(owner),
          m_socket(socket),
          m_peer(socket->peerAddress()),
          m_guard([this](const RequestHead &head) { return admit(head); }),
          m_busySince(Clock::now())
    {
        // Before Qt's server gets the socket and connects to the same signal, so that this one
        // comes first.
        connect(socket, &QIODevice::readyRead, this, &Connection::count);
    }

    QSslSocket *socket() const { return m_socket; }
    const QHostAddress &peer() const { return m_peer; }
    bool isStranger() const { return !m_isKnown; }

    void handled(bool staysOpen)
    {
        m_guard.handled(staysOpen);
        m_busySince.reset();
        m_idleSince = Clock::now();
    }

    void look(const Limits &limits)
    {
        const auto limit = m_isKnown ? limits.silence : limits.strangersRequest;
        // Between two requests one with a token may stay. A stranger's place is for the next one.
        const auto since = m_busySince || m_isKnown ? m_busySince : m_idleSince;
        if (since && Clock::now() - *since >= limit)
            m_socket->abort();
    }

private:
    // Everything that has come since the last time: Qt's server takes it all right after this.
    void count()
    {
        if (m_isRefused) {
            discard();
            return;
        }
        if (!m_busySince || m_isKnown)
            m_busySince = Clock::now();
        const qint64 count = m_socket->bytesAvailable();
        const RequestGuard::Verdict verdict =
            m_guard.isInBody() ? m_guard.takeBody(count) : m_guard.take(m_socket->peek(count));
        switch (verdict) {
        case RequestGuard::Verdict::Pass:
            break;
        case RequestGuard::Verdict::Malformed:
            refuse({400,
                    "application/json",
                    R"({"error":"bad_request","message":"not HTTP that )"
                    R"(this collector takes"})",
                    {},
                    {}});
            break;
        case RequestGuard::Verdict::HeadTooLarge:
            refuse({431, {}, {}, {}, {}});
            break;
        case RequestGuard::Verdict::BodyTooLarge:
            refuse(m_owner.m_handler(requestOf(m_guard.head())));
            break;
        }
    }

    HttpRequest requestOf(const RequestHead &head) const
    {
        const QUrl url = QUrl::fromEncoded(head.target);
        return {head.method, url.path(QUrl::FullyDecoded), QUrlQuery(url), head.headers, {}, m_peer,
                true};
    }

    qint64 admit(const RequestHead &head)
    {
        const Admission admission = m_owner.m_admit(head, m_peer);
        m_isKnown = m_isKnown || admission.isKnown;
        return admission.maxBody;
    }

    // Answers in place of Qt's server, which gets nothing of this client any more. What still comes
    // is thrown away for a while: closing at once would take the answer from a client that is still
    // sending.
    void refuse(const HttpResponse &response)
    {
        m_isRefused = true;
        QObject::disconnect(m_socket, &QIODevice::readyRead, nullptr, nullptr);
        connect(m_socket, &QIODevice::readyRead, this, &Connection::count);
        QByteArray text = "HTTP/1.1 " + QByteArray::number(response.status) + " Refused\r\n";
        for (qsizetype i = 0; i < response.headers.size(); ++i)
            text +=
                QByteArray(response.headers.nameAt(i).data(), response.headers.nameAt(i).size()) +
                ": " + response.headers.valueAt(i) + "\r\n";
        if (!response.type.isEmpty())
            text += "Content-Type: " + response.type + "\r\n";
        text += "Content-Length: " + QByteArray::number(response.body.size()) +
                "\r\nConnection: close\r\n\r\n" + response.body;
        m_socket->write(text);
        discard();
    }

    void discard() { m_socket->skip(m_socket->bytesAvailable()); }

    QtHttpServer &m_owner;
    QSslSocket *const m_socket; // owns this
    const QHostAddress m_peer;
    RequestGuard m_guard;
    std::optional<Clock::time_point> m_busySince; // while something is awaited from the client
    std::optional<Clock::time_point> m_idleSince; // when its last request was answered
    bool m_isKnown = false;
    bool m_isRefused = false;
};

class QtHttpServer::Listener : public QSslServer
{
public:
    explicit Listener(QtHttpServer &owner) : m_owner(owner)
    {
        // Qt counts those that have not finished their handshake, and by default takes no more at
        // 30. Then a new client would hang until one of them is given up. hasRoomFor() decides.
        setMaxPendingConnections(4 * owner.m_limits.strangers);
    }

protected:
    void incomingConnection(qintptr handle) override
    {
        const QSslSocket *before = newest();
        QSslServer::incomingConnection(handle);
        // Qt gives it out only once TLS is there. Should it make none, then the newest one is
        // another client's.
        QSslSocket *socket = newest();
        if (socket && socket != before)
            m_owner.watch(socket);
    }

private:
    QSslSocket *newest() const
    {
        const auto sockets = findChildren<QSslSocket *>(Qt::FindDirectChildrenOnly);
        return sockets.isEmpty() ? nullptr : sockets.last();
    }

    QtHttpServer &m_owner;
};

// Qt's responder tells neither that its client left nor how much is unsent. The socket does.
class QtHttpServer::Stream : public HttpStream
{
public:
    Stream(QHttpServerResponder &&responder, QSslSocket *socket, const QHttpHeaders &headers,
           QObject *parent)
        : HttpStream(parent), m_responder(std::move(responder)), m_socket(socket)
    {
        setUnacknowledgedLimit(socket->socketDescriptor(), kUnacknowledgedLimit);
        // The first one says that TLS took it, the second one that the system did.
        connect(socket, &QIODevice::bytesWritten, this, &HttpStream::progressed);
        connect(socket, &QSslSocket::encryptedBytesWritten, this, &HttpStream::progressed);
        connect(socket, &QAbstractSocket::disconnected, this, &Stream::close);
        m_responder->writeBeginChunked(headers);
    }

    void write(const QByteArray &data) override
    {
        if (m_responder)
            m_responder->writeChunk(data);
    }

    qint64 unsent() const override
    {
        return m_socket ? m_socket->bytesToWrite() + m_socket->encryptedBytesToWrite() : 0;
    }

    void end() override
    {
        if (!m_responder || !m_socket)
            return;
        // Qt warns about an empty last chunk. An empty line says nothing to a reader of events.
        m_responder->writeEndChunked("\n");
        m_socket->disconnectFromHost();
    }

    void abort() override
    {
        if (m_socket)
            m_socket->abort();
    }

private:
    void close()
    {
        if (!m_responder)
            return;
        m_responder.reset();
        // Qt keeps the socket of a stream whose client left, for as long as the server lives.
        if (m_socket)
            m_socket->deleteLater();
        emit closed();
        deleteLater();
    }

    std::optional<QHttpServerResponder> m_responder;
    QPointer<QSslSocket> m_socket;
};

class QtHttpServer::Server : public QAbstractHttpServer
{
public:
    explicit Server(QtHttpServer &owner) : m_owner(owner) {}

    // Qt calls it once the whole body is there.
    bool handleRequest(const QHttpServerRequest &request, QHttpServerResponder &responder) override
    {
        const HttpResponse response = m_owner.m_handler(
            {methodOf(request), request.url().path(QUrl::FullyDecoded), request.query(),
             request.headers(), request.body(), request.remoteAddress()});
        const QPointer<Connection> connection =
            m_owner.m_connections.value(keyOf(request.remoteAddress(), request.remotePort(),
                                              request.localAddress(), request.localPort()));
        if (connection)
            connection->handled(bool(response.stream));
        const auto status = static_cast<QHttpServerResponder::StatusCode>(response.status);
        QHttpHeaders headers = response.headers;
        if (response.stream) {
            if (!connection) { // it left meanwhile
                responder.write(QHttpServerResponder::StatusCode::InternalServerError);
                return true;
            }
            headers.append(QHttpHeaders::WellKnownHeader::ContentType, "text/event-stream");
            headers.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache");
            response.stream(
                new Stream(std::move(responder), connection->socket(), headers, &m_owner));
            return true;
        }
        if (response.type.isEmpty()) {
            responder.write(headers, status);
            return true;
        }
        headers.append(QHttpHeaders::WellKnownHeader::ContentType, response.type);
        responder.write(response.body, headers, status);
        return true;
    }

    void missingHandler(const QHttpServerRequest &, QHttpServerResponder &responder) override
    {
        responder.write(QHttpServerResponder::StatusCode::NotFound);
    }

private:
    QtHttpServer &m_owner;
};

QtHttpServer::QtHttpServer(Handler handler, Admit admit, const QSslConfiguration &tls,
                           const Limits &limits, QObject *parent)
    : HttpServer(parent),
      m_handler(std::move(handler)),
      m_admit(std::move(admit)),
      m_tls(tls),
      m_limits(limits),
      m_server(std::make_unique<Server>(*this))
{
    m_look.setInterval(
        std::clamp(std::min(limits.strangersRequest, limits.silence) / 10, 10ms, 1000ms));
    connect(&m_look, &QTimer::timeout, this, &QtHttpServer::look);
}

QtHttpServer::~QtHttpServer()
{
    // The streams first: they hold on to what the server owns.
    const QList<HttpStream *> streams = findChildren<HttpStream *>(Qt::FindDirectChildrenOnly);
    for (HttpStream *stream : streams)
        stream->abort();
    qDeleteAll(streams);
    for (const auto &connection : std::as_const(m_connections)) {
        if (connection)
            connection->disconnect(this);
    }
}

bool QtHttpServer::listen(const QHostAddress &address, quint16 port)
{
    auto listener = std::make_unique<Listener>(*this);
    listener->setSslConfiguration(m_tls);
    if (!listener->listen(address, port)) {
        m_error = listener->errorString();
        return false;
    }
    if (!m_server->bind(listener.get())) {
        m_error = QStringLiteral("Qt's HTTP server does not take it");
        return false;
    }
    m_listeners.push_back(listener.release());
    return true;
}

quint16 QtHttpServer::port() const
{
    return m_listeners.empty() ? quint16(0) : m_listeners.front()->serverPort();
}

void QtHttpServer::stopListening()
{
    for (Listener *listener : m_listeners)
        listener->close();
}

bool QtHttpServer::hasRoomFor(const QHostAddress &address) const
{
    const bool isFromHere = address.isLoopback();
    int all = 0;
    int same = 0;
    int withToken = 0; // from there
    for (const auto &connection : m_connections) {
        if (!connection || connection->peer().isLoopback() != isFromHere)
            continue;
        const bool isSame = connection->peer() == address;
        if (connection->isStranger()) {
            ++all;
            same += isSame ? 1 : 0;
        } else {
            withToken += isSame ? 1 : 0;
        }
    }
    return all < m_limits.strangers && (isFromHere || (same < m_limits.strangersOfOneAddress &&
                                                       same + withToken < m_limits.ofOneAddress));
}

void QtHttpServer::watch(QSslSocket *socket)
{
    if (!hasRoomFor(socket->peerAddress())) {
        socket->abort();
        socket->deleteLater();
        return;
    }
    const QString key = keyOf(socket->peerAddress(), socket->peerPort(), socket->localAddress(),
                              socket->localPort());
    auto *connection = new Connection(*this, socket);
    m_connections.insert(key, connection);
    connect(connection, &QObject::destroyed, this, [this, key] {
        // Unless a new connection from the same port took its place.
        if (const auto it = m_connections.find(key); it != m_connections.end() && it->isNull())
            m_connections.erase(it);
        if (m_connections.isEmpty())
            m_look.stop();
    });
    if (!m_look.isActive())
        m_look.start();
}

void QtHttpServer::look()
{
    const auto connections = m_connections.values(); // aborting one can take it out of the list
    for (const auto &connection : connections) {
        if (connection)
            connection->look(m_limits);
    }
}

} // namespace highraven
