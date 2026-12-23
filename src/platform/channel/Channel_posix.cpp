#include "platform/channel/Channel.h"
#include "platform/channel/PeerUser.h"

#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>
#include <QRandomGenerator>

#include <cstddef>
#include <cstdlib>

#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace highraven
{

namespace
{

// Not from TMPDIR, which can differ between two programs of one user. mkdtemp() fills in the end.
constexpr char kElsewhere[] = "/tmp/highraven-XXXXXX";
constexpr qsizetype kElsewhereStart = sizeof kElsewhere - 1 - 6;

// QLocalServer wants room for two more.
bool fits(const QString &path)
{
    return static_cast<std::size_t>(QFile::encodeName(path).size()) + 2 <=
           sizeof(sockaddr_un::sun_path);
}

} // namespace

namespace channel
{

QString newName(const QString &folder, Place place)
{
    // QLocalServer makes it as "XXXXXX/s" in the folder first, which is shorter.
    const QString file =
        QStringLiteral("/c%1").arg(QRandomGenerator::system()->generate(), 8, 16, QLatin1Char('0'));
    if (place == Place::Usual)
        return fits(folder + file) ? folder + file : QString();
    QByteArray elsewhere(kElsewhere);
    // Mode 700, and with a name that nobody had.
    return ::mkdtemp(elsewhere.data()) ? QFile::decodeName(elsewhere) + file : QString();
}

void removeName(const QString &name)
{
    struct stat info = {};
    const QByteArray file = QFile::encodeName(name);
    if (::lstat(file.constData(), &info) == 0 && S_ISSOCK(info.st_mode))
        ::unlink(file.constData());
    // Another user can have made this one again since.
    const QByteArray folder = QFile::encodeName(QFileInfo(name).path());
    if (folder.startsWith(QByteArray(kElsewhere, kElsewhereStart)) &&
        ::lstat(folder.constData(), &info) == 0 && S_ISDIR(info.st_mode) &&
        info.st_uid == ::geteuid())
        ::rmdir(folder.constData());
}

bool connectTo(QLocalSocket &socket, const QString &name, std::chrono::milliseconds limit)
{
    socket.connectToServer(name);
    return socket.waitForConnected(static_cast<int>(limit.count()));
}

bool isOurs(const QLocalSocket &socket, const QString &folder)
{
    const auto user = peerUser(static_cast<int>(socket.socketDescriptor()));
    if (!user)
        return false;
    // The superuser may ask the program of another user, whose folder it is.
    return *user == ::geteuid() || *user == 0 ||
           (::geteuid() == 0 && *user == QFileInfo(folder).ownerId());
}

} // namespace channel

qint64 serverProcessOf(const QLocalSocket & /*socket*/)
{
    return 0;
}

} // namespace highraven
