#include "support/TestFolder.h"

#include "platform/core/AppPaths.h"

#include <QDir>
#include <QDirIterator>
#include <QStringList>
#include <QTcpSocket>
#include <QUdpSocket>

namespace highraven
{

namespace
{

template <typename Socket>
bool isFree(const QHostAddress &address, quint16 port)
{
    Socket socket;
    return socket.bind(address, port, QAbstractSocket::DontShareAddress);
}

// Windows asks about the firewall, for each test in each folder, once a UDP port is bound on every
// address. Loopback is enough: it is taken too when another program has the port on every one.
bool isUdpFree(quint16 port)
{
    return isFree<QUdpSocket>(QHostAddress::LocalHost, port);
}

// Only bound, and never listening, which would make Windows ask. One after the other: the first one
// would keep the port from the second.
bool isTcpFree(quint16 port)
{
    return isFree<QTcpSocket>(QHostAddress::LocalHost, port) &&
           isFree<QTcpSocket>(QHostAddress::AnyIPv4, port);
}

} // namespace

TestFolder::TestFolder(const QString &data)
{
    for (int attempt = 0; attempt < 20; ++attempt) {
        m_ports.reset();
        m_folder = std::make_unique<QTemporaryDir>();
        const AppPaths::Ports ports =
            AppPaths(data.isEmpty() ? m_folder->path() : m_folder->filePath(data)).ports();
        // Free ones can be another test's that has not started its program yet.
        m_ports = std::make_unique<QLockFile>(
            QDir::temp().filePath(QStringLiteral("highraven-test-ports-%1").arg(ports.discovery)));
        m_ports->setStaleLockTime(0); // only with the process that has it
        if (!m_ports->tryLock(0))
            continue;
        if (isUdpFree(ports.discovery) && isTcpFree(ports.collector) && isTcpFree(ports.reporter))
            return;
    }
    qFatal("no free ports for a test copy");
}

TestFolder::~TestFolder()
{
    if (m_folder->remove())
        return;
    QStringList left;
    QDirIterator files(m_folder->path(), QDir::Files | QDir::Hidden | QDir::System,
                       QDirIterator::Subdirectories);
    while (files.hasNext())
        left << QDir(m_folder->path()).relativeFilePath(files.next());
    qWarning("TestFolder: cannot remove %s, open still: %s", qPrintable(m_folder->path()),
             qPrintable(left.join(QStringLiteral(", "))));
}

} // namespace highraven
