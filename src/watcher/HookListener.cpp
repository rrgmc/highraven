#include "watcher/HookListener.h"

#include "secure/Tokens.h"

#include <QHostAddress>
#include <QTcpSocket>
#include <QTimer>

namespace highraven
{

namespace
{

constexpr int kMaxWaiting = 1024;
constexpr qsizetype kMaxHeader = 16 * 1024;
// Read before the token is seen. More than a header has, as what is left unread would take our
// answer with it.
constexpr qint64 kMaxUnseen = 64 * 1024;
// The hook takes an input of 16 MB at most.
constexpr qsizetype kMaxBody = 17 * 1024 * 1024;
// A hook gives up after 200 ms. Anything slower is not one.
constexpr int kRequestTime = 10000;
// And its header comes at once. Until then it can be anyone's connection.
constexpr int kHeaderTime = 5000;
// Of those without a header yet, and of all. One more is dropped, and its hook spools.
constexpr qsizetype kMaxStrangers = 512;
constexpr qsizetype kMaxOpen = 2048;

QByteArray reason(int status)
{
    switch (status) {
    case 202:
        return "Accepted";
    case 401:
        return "Unauthorized";
    case 404:
        return "Not Found";
    case 413:
        return "Content Too Large";
    default:
        return "Bad Request";
    }
}

} // namespace

HookListener::HookListener(const QByteArray &token, QObject *parent)
    : QObject(parent), m_authorization("Bearer " + token), m_server(this)
{
    // Many sessions can have hooks at the same moment.
    m_server.setListenBacklogSize(kMaxWaiting);
    m_server.setMaxPendingConnections(kMaxWaiting);
    connect(&m_server, &QTcpServer::newConnection, this, &HookListener::accept);
}

bool HookListener::listen(quint16 port)
{
    return m_server.listen(QHostAddress::LocalHost, port) ||
           m_server.listen(QHostAddress::LocalHost, 0);
}

void HookListener::close()
{
    m_server.close();
    const QList<QTcpSocket *> sockets = m_requests.keys();
    m_requests.clear();
    m_strangers = 0;
    for (QTcpSocket *socket : sockets)
        socket->abort();
}

void HookListener::accept()
{
    while (QTcpSocket *socket = m_server.nextPendingConnection()) {
        if (m_requests.size() >= kMaxOpen || m_strangers >= kMaxStrangers) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        m_requests.insert(socket, {});
        ++m_strangers;
        socket->setReadBufferSize(kMaxUnseen);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            forget(socket);
            socket->deleteLater();
        });
        QTimer::singleShot(kHeaderTime, socket, [this, socket] {
            if (const auto found = m_requests.constFind(socket);
                found != m_requests.constEnd() && found->bodyStart < 0)
                socket->abort();
        });
        QTimer::singleShot(kRequestTime, socket, [socket] { socket->abort(); });
        read(socket); // what came with the connection
    }
}

void HookListener::forget(QTcpSocket *socket)
{
    const auto found = m_requests.constFind(socket);
    if (found == m_requests.constEnd())
        return;
    if (found->bodyStart < 0)
        --m_strangers;
    m_requests.erase(found);
}

void HookListener::read(QTcpSocket *socket)
{
    const auto found = m_requests.find(socket);
    if (found == m_requests.end())
        return; // answered already
    Request &request = *found;
    request.data += socket->readAll();
    if (request.bodyStart < 0) {
        const qsizetype end = request.data.indexOf("\r\n\r\n");
        if (end > kMaxHeader || (end < 0 && request.data.size() > kMaxHeader)) {
            answer(socket, 400);
            return;
        }
        if (end < 0)
            return;
        request.bodyStart = end + 4;
        --m_strangers;
        if (const int status = checkHeader(request)) {
            answer(socket, status);
            return;
        }
        request.data.reserve(request.bodyStart + request.bodySize);
        socket->setReadBufferSize(0);
        request.data += socket->readAll();
    }
    if (request.data.size() < request.bodyStart + request.bodySize)
        return;
    const QDateTime arrived = QDateTime::currentDateTimeUtc();
    const QByteArray body = request.data.mid(request.bodyStart, request.bodySize);
    answer(socket, 202);
    emit received(body, arrived);
}

int HookListener::checkHeader(Request &request) const
{
    const QList<QByteArray> lines = request.data.left(request.bodyStart - 4).split('\n');
    const QList<QByteArray> first = lines.first().trimmed().split(' ');
    QByteArray authorization;
    qsizetype length = -1;
    for (qsizetype i = 1; i < lines.size(); ++i) {
        const qsizetype colon = lines[i].indexOf(':');
        if (colon <= 0)
            return 400;
        const QByteArray name = lines[i].left(colon).trimmed().toLower();
        const QByteArray value = lines[i].mid(colon + 1).trimmed();
        if (name == "authorization") {
            if (!authorization.isEmpty())
                return 400; // two of them can be read in two ways
            authorization = value;
        } else if (name == "content-length") {
            if (length != -1)
                return 400;
            bool ok = false;
            length = value.toLongLong(&ok);
            if (!ok || length < 0)
                return 400;
        }
    }
    if (first.size() != 3 || !first[2].startsWith("HTTP/1."))
        return 400;
    if (!isSameSecret(authorization, m_authorization))
        return 401;
    if (first[0] != "POST" || first[1] != "/hook")
        return 404;
    if (length < 0)
        return 400;
    if (length > kMaxBody)
        return 413;
    request.bodySize = length;
    return 0;
}

void HookListener::answer(QTcpSocket *socket, int status)
{
    forget(socket);
    socket->write("HTTP/1.1 " + QByteArray::number(status) + ' ' + reason(status) +
                  "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    socket->flush(); // before any work on what came
    socket->disconnectFromHost();
}

} // namespace highraven
