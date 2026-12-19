#include "reporter/ReporterChannel.h"

#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QTimer>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

constexpr qint64 kLongestLine = 64 * 1024;
constexpr auto kLongestRequest = 5s;

QByteArray line(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

std::optional<QJsonObject> askReporter(const AppPaths &paths, const QJsonObject &request,
                                       std::chrono::milliseconds limit)
{
    const QDeadlineTimer deadline(limit);
    QLocalSocket socket;
    socket.connectToServer(paths.socketName(App::Reporter));
    if (!socket.waitForConnected(static_cast<int>(deadline.remainingTime())))
        return std::nullopt;
    socket.write(line(request));
    socket.flush();
    while (!socket.canReadLine()) {
        if (!socket.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            return std::nullopt;
    }
    const QJsonDocument answer = QJsonDocument::fromJson(socket.readLine());
    if (!answer.isObject())
        return std::nullopt;
    return answer.object();
}

ReporterChannel::ReporterChannel(const AppPaths &paths, Handler handler, QObject *parent)
    : QObject(parent), m_name(paths.socketName(App::Reporter)), m_handler(std::move(handler))
{
    m_server.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&m_server, &QLocalServer::newConnection, this, &ReporterChannel::connected);
}

bool ReporterChannel::listen(QString *error)
{
    QLocalServer::removeServer(m_name);
    if (m_server.listen(m_name))
        return true;
    if (error)
        *error = QStringLiteral("the channel for commands: %1").arg(m_server.errorString());
    return false;
}

void ReporterChannel::connected()
{
    while (QLocalSocket *socket = m_server.nextPendingConnection()) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
        // A caller that asks nothing does not stay.
        const auto waiting = new QTimer(socket);
        waiting->setSingleShot(true);
        connect(waiting, &QTimer::timeout, socket, &QLocalSocket::abort);
        waiting->start(kLongestRequest);
        read(socket); // it may be here already
    }
}

void ReporterChannel::read(QLocalSocket *socket)
{
    if (!socket->canReadLine()) {
        if (socket->bytesAvailable() > kLongestLine)
            socket->abort();
        return;
    }
    const auto waiting = socket->findChild<QTimer *>();
    if (!waiting)
        return; // one request each
    delete waiting;
    const QJsonObject request = QJsonDocument::fromJson(socket->readLine(kLongestLine)).object();
    m_handler(request, [socket = QPointer(socket)](const QJsonObject &answer) {
        if (!socket)
            return; // it did not wait
        socket->write(line(answer));
        socket->disconnectFromServer(); // after it is written
    });
}

} // namespace highraven
