#include "discovery/CollectorSeeker.h"

#include "discovery/LocalNetworks.h"

#include <QNetworkDatagram>

#include <algorithm>
#include <utility>

namespace highraven
{

CollectorSeeker::CollectorSeeker(quint16 port, QObject *parent) : QObject(parent), m_port(port)
{
    m_again.setSingleShot(true);
    m_end.setSingleShot(true);
    setWait(std::chrono::seconds(1));
    connect(&m_socket, &QUdpSocket::readyRead, this, &CollectorSeeker::readAll);
    connect(&m_again, &QTimer::timeout, this, &CollectorSeeker::ask);
    connect(&m_end, &QTimer::timeout, this, [this] { end({}); });
}

void CollectorSeeker::setTargets(const QHostAddress &from, const QList<QHostAddress> &targets)
{
    m_from = from;
    m_targets = targets;
}

void CollectorSeeker::setWait(std::chrono::milliseconds wait)
{
    // Once more, as a datagram may be lost. Whoever answered already does not answer again.
    m_again.setInterval(wait / 3);
    m_end.setInterval(wait);
}

void CollectorSeeker::start()
{
    cancel();
    m_found.clear();
    m_asked = m_targets.isEmpty() ? discoveryTargets(localAddresses()) : m_targets;
    m_end.start();
    if (m_socket.bind(m_from, 0) && ask()) {
        m_again.start();
        return;
    }
    // finished() never comes from inside this call.
    const QString error = m_socket.errorString();
    QTimer::singleShot(0, &m_end, [this, error] {
        if (m_end.isActive())
            end(error);
    });
}

void CollectorSeeker::cancel()
{
    m_again.stop();
    m_end.stop();
    m_socket.close();
}

bool CollectorSeeker::ask()
{
    // One of them may have no route, such as the broadcasts of a machine with no network.
    qsizetype sent = 0;
    for (const QHostAddress &target : std::as_const(m_asked)) {
        if (m_socket.writeDatagram(kDiscoveryRequest.toByteArray(), target, m_port) > 0)
            ++sent;
    }
    return sent > 0;
}

void CollectorSeeker::readAll()
{
    while (m_socket.hasPendingDatagrams()) {
        const QNetworkDatagram datagram = m_socket.receiveDatagram(kLargestDiscoveryAnswer + 1);
        // Invalid where the system reports that a target has no such port.
        if (!datagram.isValid() || datagram.senderPort() != m_port)
            continue;
        // A collector answers only its own network and its own computer (DiscoveryScope), so none
        // is lost.
        const QHostAddress sender = datagram.senderAddress();
        if (!sender.isLoopback() && !isOfALocalNetwork(sender))
            continue;
        const std::optional<DiscoveryAnswer> answer = DiscoveryAnswer::parse(datagram.data());
        if (!answer)
            continue;
        const FoundCollector found{*answer, sender};
        const auto known = std::ranges::find_if(m_found, [&](const FoundCollector &other) {
            return other.address == found.address && other.answer.port == found.answer.port &&
                   other.answer.fingerprint == found.answer.fingerprint;
        });
        if (known != m_found.end())
            *known = found;
        else if (m_found.size() < kMost &&
                 std::ranges::count(m_found, sender, &FoundCollector::address) < kMostOfOne)
            m_found.append(found);
        if (m_isFirstEnough) {
            end({});
            return;
        }
    }
}

void CollectorSeeker::end(const QString &error)
{
    cancel();
    emit finished(std::exchange(m_found, {}), error);
}

} // namespace highraven
