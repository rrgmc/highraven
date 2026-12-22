#include "platform/channel/Channel.h"

#include "platform/core/AccessList_windows.h"

#include <QDeadlineTimer>
#include <QLocalSocket>
#include <QRandomGenerator>

#include <windows.h>

#include <aclapi.h>

#include <algorithm>
#include <array>

namespace highraven
{

namespace
{

HANDLE handleOf(const QLocalSocket &socket)
{
    return reinterpret_cast<HANDLE>(socket.socketDescriptor());
}

} // namespace

namespace channel
{

QString newName(const QString & /*folder*/, Place place)
{
    if (place != Place::Usual)
        return {};
    std::array<quint32, 4> random;
    QRandomGenerator::system()->fillRange(random.data(), random.size());
    return QStringLiteral("highraven-") +
           QString::fromLatin1(
               QByteArray(reinterpret_cast<const char *>(random.data()), sizeof random).toHex());
}

// A pipe goes with its program.
void removeName(const QString & /*name*/) {}

// Not QLocalSocket's own way: that waits for a pipe that is busy without an end, which another user
// could keep it so.
bool connectTo(QLocalSocket &socket, const QString &name, std::chrono::milliseconds limit)
{
    const QString path = QStringLiteral("\\\\.\\pipe\\") + name;
    const auto wide = reinterpret_cast<const wchar_t *>(path.utf16());
    const QDeadlineTimer deadline(limit);
    while (true) {
        // The other end may learn who this is, and not act as this user.
        const HANDLE pipe = CreateFileW(
            wide, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) {
            if (socket.setSocketDescriptor(reinterpret_cast<qintptr>(pipe)))
                return true;
            CloseHandle(pipe);
            return false;
        }
        if (GetLastError() != ERROR_PIPE_BUSY || deadline.hasExpired())
            return false;
        // 0 would be the server's own choice.
        WaitNamedPipeW(wide, static_cast<DWORD>(std::max<qint64>(1, deadline.remainingTime())));
    }
}

// By the owner of the pipe, which Windows lets nobody set to an account that is not theirs. The ID
// of the process would need its token, which a program may not be allowed to read of an elevated
// one.
bool isOurs(const QLocalSocket &socket, const QString & /*folder*/)
{
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetSecurityInfo(handleOf(socket), SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, nullptr,
                        nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS)
        return false;
    const LocalMemory owned(descriptor);
    return ownerIs(descriptor) == OwnerIs::Ours;
}

} // namespace channel

qint64 serverProcessOf(const QLocalSocket &socket)
{
    ULONG process = 0;
    return GetNamedPipeServerProcessId(handleOf(socket), &process) ? process : 0;
}

} // namespace highraven
