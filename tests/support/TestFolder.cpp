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

constexpr int kAttempts = 20;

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

// The lock that keeps the ports of the data folder `data` for this process, or none when another
// folder's, of any test, has them, or they are not free. Free ones can be another test's that has
// not started its program yet. The lock also tells two folders of one test apart.
std::unique_ptr<QLockFile> keepPorts(const QString &data)
{
    const AppPaths::Ports ports = AppPaths(data).ports();
    auto lock = std::make_unique<QLockFile>(
        QDir::temp().filePath(QStringLiteral("highraven-test-ports-%1").arg(ports.discovery)));
    lock->setStaleLockTime(0); // only with the process that has it
    if (!lock->tryLock(0))
        return nullptr;
    if (!isUdpFree(ports.discovery) || !isTcpFree(ports.collector) || !isTcpFree(ports.reporter))
        return nullptr;
    return lock;
}

} // namespace

TestFolder::TestFolder(const QString &data)
{
    for (int attempt = 0; attempt < kAttempts; ++attempt) {
        m_folder = std::make_unique<QTemporaryDir>();
        const QString folder = data.isEmpty() ? m_folder->path() : m_folder->filePath(data);
        if (auto lock = keepPorts(folder)) {
            m_ports.push_back(std::move(lock));
            m_data.insert(data, folder);
            return;
        }
    }
    qFatal("no free ports for a test copy");
}

QString TestFolder::data(const QString &name) const
{
    if (const auto known = m_data.constFind(name); known != m_data.cend())
        return *known;
    QString folder;
    std::unique_ptr<QLockFile> lock;
    for (int attempt = 0; !lock && attempt < kAttempts; ++attempt) {
        // The name stays the same: a test may show it.
        folder = attempt == 0
                     ? m_folder->filePath(name)
                     : m_folder->filePath(QStringLiteral("more-%1/%2").arg(attempt).arg(name));
        lock = keepPorts(folder);
    }
    if (!lock)
        qFatal("no free ports for test copy %s", qPrintable(name));
    m_ports.push_back(std::move(lock));
    m_data.insert(name, folder);
    return folder;
}

TestFolder::~TestFolder()
{
    m_ports.clear();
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
