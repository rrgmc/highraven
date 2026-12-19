#include "support/TestFolder.h"

#include "platform/core/AppPaths.h"

#include <QDir>
#include <QTcpSocket>
#include <QUdpSocket>

namespace highraven
{

namespace
{

// Only bound, and never listening, which would make a firewall ask.
template <typename Socket>
bool isFree(quint16 port)
{
    return Socket().bind(QHostAddress::LocalHost, port, QAbstractSocket::DontShareAddress) &&
           Socket().bind(QHostAddress::AnyIPv4, port, QAbstractSocket::DontShareAddress);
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
        if (isFree<QUdpSocket>(ports.discovery) && isFree<QTcpSocket>(ports.collector) &&
            isFree<QTcpSocket>(ports.reporter))
            return;
    }
}

} // namespace highraven
