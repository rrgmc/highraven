#include "discovery/DiscoveryResponder.h"

#include "platform/core/SteadyClock.h"

#include <QNetworkDatagram>

#include <utility>

namespace highraven
{

namespace
{

// A machine that changes its network is found again after this, without looking for every request.
constexpr auto kLookUpEvery = std::chrono::seconds(30);

} // namespace

bool AnswerLimiter::allows(const QHostAddress &address, quint16 port, Time now)
{
    m_last.removeIf([now](const auto &entry) { return now - entry.value() >= kPerSender; });
    const std::pair sender(address.toIPv4Address(), port);
    if (m_last.size() >= kPerSecond || m_last.contains(sender))
        return false;
    qsizetype ofAddress = 0;
    for (auto one = m_last.keyBegin(); one != m_last.keyEnd(); ++one)
        ofAddress += one->first == sender.first ? 1 : 0;
    if (ofAddress >= kPerAddress)
        return false;
    m_last.insert(sender, now);
    return true;
}

DiscoveryResponder::DiscoveryResponder(const DiscoveryScope &scope, Answer answer, QObject *parent)
    : QObject(parent), m_scope(scope), m_answer(std::move(answer))
{
    connect(&m_socket, &QUdpSocket::readyRead, this, &DiscoveryResponder::answerAll);
}

void DiscoveryResponder::setAddresses(std::function<QList<InterfaceAddress>()> addresses)
{
    m_lookUp = std::move(addresses);
    m_lookedUp.reset();
}

bool DiscoveryResponder::listen(quint16 port, QString *error)
{
    if (m_scope.bindAddress().isNull()) {
        *error = m_scope.note();
        return false;
    }
    // Not shared: on Windows another program could otherwise take the port as well, and the
    // requests with it.
    if (!m_socket.bind(m_scope.bindAddress(), port, QAbstractSocket::DontShareAddress)) {
        *error = QStringLiteral("UDP port %1: %2").arg(port).arg(m_socket.errorString());
        return false;
    }
    return true;
}

void DiscoveryResponder::answerAll()
{
    while (m_socket.hasPendingDatagrams()) {
        // One byte more than the request shows that it is longer.
        const QNetworkDatagram request = m_socket.receiveDatagram(kDiscoveryRequest.size() + 1);
        if (!request.isValid() || request.data() != kDiscoveryRequest)
            continue;
        const QHostAddress source = request.senderAddress();
        const auto port = static_cast<quint16>(request.senderPort());
        if (port == 0 || !m_scope.allows(source, addresses()) ||
            !m_limiter.allows(source, port, SteadyClock::now()))
            continue;
        if (const std::optional<QByteArray> answer = m_answer().toDatagram())
            m_socket.writeDatagram(*answer, source, port);
    }
}

const QList<InterfaceAddress> &DiscoveryResponder::addresses()
{
    const auto now = SteadyClock::now();
    if (!m_lookedUp || now - *m_lookedUp >= kLookUpEvery) {
        m_addresses = m_lookUp();
        m_lookedUp = now;
    }
    return m_addresses;
}

} // namespace highraven
