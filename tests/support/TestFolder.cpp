#include "support/TestFolder.h"

#include "platform/core/AppPaths.h"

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
        m_folder = std::make_unique<QTemporaryDir>();
        const AppPaths::Ports ports =
            AppPaths(data.isEmpty() ? m_folder->path() : m_folder->filePath(data)).ports();
        if (isFree<QUdpSocket>(ports.discovery) && isFree<QTcpSocket>(ports.collector) &&
            isFree<QTcpSocket>(ports.reporter))
            return;
    }
}

} // namespace highraven
