#include "platform/channel/ProgramChannel.h"

#include "platform/channel/Channel.h"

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

constexpr auto kTimeToAsk = 5s;

QByteArray line(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

} // namespace

std::optional<QJsonObject> askProgram(const AppPaths &paths, App app, const QJsonObject &request,
                                      std::chrono::milliseconds limit)
{
    const QDeadlineTimer deadline(limit);
    QLocalSocket socket;
    if (!connectToProgram(socket, paths, app, limit))
        return std::nullopt;
    socket.write(line(request));
    socket.flush();
    while (!socket.canReadLine()) {
        if (socket.bytesAvailable() > kLongestAnswer ||
            !socket.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            return std::nullopt;
    }
    const QJsonDocument answer = QJsonDocument::fromJson(socket.readLine());
    if (!answer.isObject())
        return std::nullopt;
    return answer.object();
}

ProgramChannel::ProgramChannel(const AppPaths &paths, App app, Handler handler, QObject *parent)
    : QObject(parent), m_paths(paths), m_app(app), m_handler(std::move(handler))
{
    connect(&m_server, &QLocalServer::newConnection, this, &ProgramChannel::connected);
}

ProgramChannel::~ProgramChannel()
{
    close();
}

bool ProgramChannel::listen(QString *error)
{
    QString why;
    if (listenForPrograms(m_server, m_paths, m_app, &why))
        return true;
    if (error)
        *error = QStringLiteral("the channel for commands: %1").arg(why);
    return false;
}

void ProgramChannel::close()
{
    stopListening(m_server);
}

void ProgramChannel::setAction(const QString &action, Handler handler)
{
    if (handler)
        m_actions.insert(action, std::move(handler));
    else
        m_actions.remove(action);
}

void ProgramChannel::setKeeper(const QString &action, Keeper keeper)
{
    if (keeper)
        m_keepers.insert(action, std::move(keeper));
    else
        m_keepers.remove(action);
}

void ProgramChannel::connected()
{
    while (QLocalSocket *socket = nextCaller(m_server)) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { read(socket); });
        // A caller that asks nothing does not stay.
        const auto waiting = new QTimer(socket);
        waiting->setSingleShot(true);
        connect(waiting, &QTimer::timeout, socket, &QLocalSocket::abort);
        waiting->start(kTimeToAsk);
        read(socket); // it may be here already
    }
}

void ProgramChannel::read(QLocalSocket *socket)
{
    if (!socket->canReadLine()) {
        if (socket->bytesAvailable() > kLongestRequest)
            socket->abort();
        return;
    }
    const auto waiting = socket->findChild<QTimer *>();
    if (!waiting)
        return; // one request each
    delete waiting;
    const QJsonObject request = QJsonDocument::fromJson(socket->readLine(kLongestRequest)).object();
    const QString action = request.value(QLatin1String("do")).toString();
    if (const Keeper keeper = m_keepers.value(action)) {
        disconnect(socket, &QLocalSocket::readyRead, this, nullptr);
        if (!keeper(socket)) {
            socket->write(line({{QStringLiteral("ok"), false}}));
            socket->disconnectFromServer();
        }
        return;
    }
    const Handler handler = m_actions.value(action, m_handler);
    handler(request, [socket = QPointer(socket)](const QJsonObject &answer) {
        if (!socket)
            return; // it did not wait
        socket->write(line(answer));
        socket->disconnectFromServer(); // after it is written
    });
}

} // namespace highraven
