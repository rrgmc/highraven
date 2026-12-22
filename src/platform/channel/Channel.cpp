#include "platform/channel/Channel.h"

#include "platform/core/InstanceLock.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QDeadlineTimer>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>

namespace highraven
{

namespace
{

constexpr qint64 kLongestName = 1024;
// Each is a program of the user, which asks one thing and goes.
constexpr qsizetype kMostCallers = 64;

QString readName(const AppPaths &paths, App app)
{
    QFile file(paths.channelFile(app));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.read(kLongestName)).trimmed()
                                          : QString();
}

bool connectToOurs(QLocalSocket &socket, const QString &name, const QString &folder,
                   const QDeadlineTimer &deadline)
{
    if (name.isEmpty())
        return false;
    const auto left =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline.remainingTimeAsDuration());
    if (channel::connectTo(socket, name, left) && channel::isOurs(socket, folder))
        return true;
    socket.abort();
    return false;
}

} // namespace

bool listenForPrograms(QLocalServer &server, const AppPaths &paths, App app, QString *error)
{
    if (!ensurePrivateFolder(paths.dataFolder(app), error))
        return false;
    if (const QString left = readName(paths, app); !left.isEmpty())
        channel::removeName(left);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    QString why;
    for (const auto place : {channel::Place::Usual, channel::Place::Elsewhere}) {
        const QString name = channel::newName(paths.dataFolder(app), place);
        if (name.isEmpty())
            continue;
        if (!server.listen(name)) {
            why = server.errorString();
            channel::removeName(name);
        } else if (writePrivateFile(paths.channelFile(app), name.toUtf8() + '\n', &why)) {
            return true;
        } else {
            stopListening(server);
        }
    }
    if (error)
        *error = why.isEmpty() ? QStringLiteral("there is no place for a socket") : why;
    return false;
}

void stopListening(QLocalServer &server)
{
    if (!server.isListening())
        return;
    const QString name = server.fullServerName();
    server.close();
    channel::removeName(name);
}

QLocalSocket *nextCaller(QLocalServer &server)
{
    while (QLocalSocket *socket = server.nextPendingConnection()) {
        // They are the server's children until they are deleted.
        if (server.findChildren<QLocalSocket *>(Qt::FindDirectChildrenOnly).size() <=
            kMostCallers) {
            socket->setReadBufferSize(kLongestRequest + 1); // one more shows that it is too long
            return socket;
        }
        delete socket;
    }
    return nullptr;
}

bool connectToProgram(QLocalSocket &socket, const AppPaths &paths, App app,
                      std::chrono::milliseconds limit)
{
    const QDeadlineTimer deadline(limit);
    const QString folder = paths.dataFolder(app);
    socket.setReadBufferSize(kLongestAnswer + 1);
    if (connectToOurs(socket, readName(paths, app), folder, deadline))
        return true;
    // One of 1.0.0 or before can still run when this version is started, installed or told to stop
    // it, and it knows only the old name. Tried only while one does run and has not answered above,
    // as anybody can have taken that name.
    return InstanceLock::isTaken(paths, app) &&
           connectToOurs(socket, paths.oldSocketName(app), folder, deadline);
}

} // namespace highraven
