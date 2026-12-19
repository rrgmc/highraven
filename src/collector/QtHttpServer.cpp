#include "collector/QtHttpServer.h"

#include "collector/SocketOptions.h"

#include <QAbstractHttpServer>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QMetaEnum>
#include <QTcpServer>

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

} // namespace

// Hands out the sockets that Qt makes, so that a stream can watch its own.
class QtHttpServer::Listener : public QTcpServer
{
public:
    explicit Listener(QtHttpServer &owner) : m_owner(owner) {}

    QTcpSocket *nextPendingConnection() override
    {
        QTcpSocket *socket = QTcpServer::nextPendingConnection();
        if (socket)
            m_owner.keep(socket);
        return socket;
    }

private:
    QtHttpServer &m_owner;
};

// Qt's responder tells neither that its client left nor how much is unsent. The socket does.
class QtHttpServer::Stream : public HttpStream
{
public:
    Stream(QHttpServerResponder &&responder, QTcpSocket *socket, const QHttpHeaders &headers,
           QObject *parent)
        : HttpStream(parent), m_responder(std::move(responder)), m_socket(socket)
    {
        setUnacknowledgedLimit(socket->socketDescriptor(), kUnacknowledgedLimit);
        connect(socket, &QIODevice::bytesWritten, this, &HttpStream::progressed);
        connect(socket, &QAbstractSocket::disconnected, this, &Stream::close);
        m_responder->writeBeginChunked(headers);
    }

    void write(const QByteArray &data) override
    {
        if (m_responder)
            m_responder->writeChunk(data);
    }

    qint64 unsent() const override { return m_socket ? m_socket->bytesToWrite() : 0; }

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
    QPointer<QTcpSocket> m_socket;
};

class QtHttpServer::Server : public QAbstractHttpServer
{
public:
    explicit Server(QtHttpServer &owner) : m_owner(owner) {}

    // Qt calls it once the whole body is there.
    bool handleRequest(const QHttpServerRequest &request, QHttpServerResponder &responder) override
    {
        const HttpResponse response =
            m_owner.m_handler({methodOf(request), request.url().path(QUrl::FullyDecoded),
                               request.query(), request.headers(), request.body()});
        const auto status = static_cast<QHttpServerResponder::StatusCode>(response.status);
        QHttpHeaders headers = response.headers;
        if (response.stream) {
            QTcpSocket *socket =
                m_owner.m_sockets.value(keyOf(request.remoteAddress(), request.remotePort()));
            if (!socket) { // it left meanwhile
                responder.write(QHttpServerResponder::StatusCode::InternalServerError);
                return true;
            }
            headers.append(QHttpHeaders::WellKnownHeader::ContentType, "text/event-stream");
            headers.append(QHttpHeaders::WellKnownHeader::CacheControl, "no-cache");
            response.stream(new Stream(std::move(responder), socket, headers, &m_owner));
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

QtHttpServer::QtHttpServer(Handler handler, QObject *parent)
    : HttpServer(parent),
      m_handler(std::move(handler)),
      m_server(std::make_unique<Server>(*this)),
      m_listener(new Listener(*this))
{
    m_listener->setParent(m_server.get());
}

QtHttpServer::~QtHttpServer()
{
    // The streams first: they hold on to what the server owns.
    const QList<HttpStream *> streams = findChildren<HttpStream *>(Qt::FindDirectChildrenOnly);
    for (HttpStream *stream : streams)
        stream->abort();
    qDeleteAll(streams);
    for (const auto &socket : std::as_const(m_sockets)) {
        if (socket)
            socket->disconnect(this);
    }
}

bool QtHttpServer::listen(const QHostAddress &address, quint16 port)
{
    return m_listener->listen(address, port) && m_server->bind(m_listener);
}

quint16 QtHttpServer::port() const
{
    return m_listener->serverPort();
}

QString QtHttpServer::errorString() const
{
    return m_listener->errorString();
}

void QtHttpServer::stopListening()
{
    m_listener->close();
}

void QtHttpServer::keep(QTcpSocket *socket)
{
    const QString key = keyOf(socket->peerAddress(), socket->peerPort());
    m_sockets.insert(key, socket);
    connect(socket, &QObject::destroyed, this, [this, key] {
        // Unless a new connection from the same port took its place.
        if (const auto it = m_sockets.find(key); it != m_sockets.end() && it->isNull())
            m_sockets.erase(it);
    });
}

QString QtHttpServer::keyOf(const QHostAddress &address, quint16 port)
{
    return address.toString() + QLatin1Char('|') + QString::number(port);
}

} // namespace highraven
