#include "platform/channel/UiChannel.h"

#include "platform/channel/Channel.h"
#include "platform/channel/Foreground.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QThread>
#include <QTimer>

namespace highraven
{

namespace
{

constexpr int longestRequestMs = 5000;
constexpr unsigned long retryMs = 50;

const QString kApp = QStringLiteral("app");
const QString kPid = QStringLiteral("pid");
const QString kDo = QStringLiteral("do");
const QString kOk = QStringLiteral("ok");
const QString kError = QStringLiteral("error");

QByteArray line(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

// The next line, or an empty object when none came in time.
QJsonObject readLine(QLocalSocket &socket, const QDeadlineTimer &deadline)
{
    while (!socket.canReadLine()) {
        if (socket.bytesAvailable() > kLongestAnswer ||
            !socket.waitForReadyRead(int(deadline.remainingTime())))
            return {};
    }
    return QJsonDocument::fromJson(socket.readLine()).object();
}

} // namespace

namespace uichannel
{

QJsonObject request(const char *action, QJsonObject arguments)
{
    arguments.insert(kDo, QLatin1String(action));
    return arguments;
}

Answer send(const AppPaths &paths, const QJsonObject &request, int timeoutMs)
{
    const QDeadlineTimer deadline(timeoutMs);
    do {
        QLocalSocket socket;
        if (connectToProgram(socket, paths, App::Ui,
                             std::chrono::milliseconds(deadline.remainingTime()))) {
            const QJsonObject hello = readLine(socket, deadline);
            if (!hello.isEmpty()) {
                allowForeground(serverProcessOf(socket));
                socket.write(line(request));
                socket.flush();
                const QJsonObject answer = readLine(socket, deadline);
                if (!answer.isEmpty())
                    return answer.value(kOk).toBool() ? Answer::Done : Answer::Refused;
            }
        }
        QThread::msleep(retryMs);
    } while (!deadline.hasExpired());
    return Answer::NoUi;
}

} // namespace uichannel

UiChannelServer::UiChannelServer(const AppPaths &paths, Handler handler, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_handler(std::move(handler)),
      m_server(std::make_unique<QLocalServer>())
{
    connect(m_server.get(), &QLocalServer::newConnection, this, &UiChannelServer::connected);
}

UiChannelServer::~UiChannelServer()
{
    stopListening(*m_server);
}

bool UiChannelServer::listen()
{
    return listenForPrograms(*m_server, m_paths, App::Ui, &m_error);
}

void UiChannelServer::connected()
{
    while (QLocalSocket *socket = nextCaller(*m_server)) {
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        // A caller that says nothing does not stay.
        QTimer::singleShot(longestRequestMs, socket, [socket] { socket->abort(); });
        socket->write(line(
            {{kApp, QStringLiteral("highraven")}, {kPid, QCoreApplication::applicationPid()}}));

        connect(socket, &QLocalSocket::readyRead, this, [this, socket] {
            if (!socket->canReadLine()) {
                if (socket->bytesAvailable() > kLongestRequest)
                    socket->abort();
                return;
            }
            disconnect(socket, &QLocalSocket::readyRead, this, nullptr);
            const QJsonObject request =
                QJsonDocument::fromJson(socket->readLine(kLongestRequest)).object();
            const QString action = request.value(kDo).toString();
            const bool done = action == QLatin1String(uichannel::ping) ||
                              (!action.isEmpty() && m_handler(action, request));
            QJsonObject answer{{kOk, done}};
            if (!done)
                answer.insert(kError, QStringLiteral("unknown"));
            socket->write(line(answer));
            socket->disconnectFromServer(); // after it is written
        });
    }
}

} // namespace highraven
