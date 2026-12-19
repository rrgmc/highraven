#include "platform/core/ProcessIdentity.h"

#include <QFile>
#include <QList>

#include <cerrno>
#include <csignal>

#include <unistd.h>

namespace highraven
{

namespace
{

// A file in /proc says that it has no size.
QByteArray lineOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly | QIODevice::Unbuffered) ? file.read(4096).trimmed()
                                                                  : QByteArray();
}

} // namespace

QString processPlace()
{
    static const QString place = [] {
        char space[256];
        const ssize_t size = ::readlink("/proc/self/ns/pid", space, sizeof space);
        return QString::fromUtf8(lineOf(QStringLiteral("/etc/machine-id"))) + u' ' +
               QString::fromUtf8(space, size > 0 ? size : 0);
    }();
    return place;
}

ProcessLook lookAtProcess(qint64 id)
{
    static const QByteArray boot = lineOf(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    const QByteArray text = lineOf(QStringLiteral("/proc/%1/stat").arg(id));
    // Fields 3, 20 and 22, behind a name that can hold anything.
    const QList<QByteArray> fields = text.mid(text.lastIndexOf(')') + 2).split(' ');
    if (text.isEmpty() || fields.size() < 20) {
        // /proc can hide the processes of others, and may not be there at all.
        const bool isGone = ::kill(static_cast<pid_t>(id), 0) != 0 && errno == ESRCH;
        return {isGone ? ProcessState::Gone : ProcessState::Unknown};
    }
    // Its parent has not asked yet how it ended. With other threads it only lost its first one.
    const bool isOver = fields[0] == "X" || (fields[0] == "Z" && fields[17].toInt() <= 1);
    if (isOver)
        return {ProcessState::Gone};
    if (boot.isEmpty())
        return {};
    return {ProcessState::Running, QString::fromLatin1(fields[19] + '@' + boot)};
}

} // namespace highraven
