#pragma once

#include "discovery/DiscoveryMessage.h"
#include "discovery/DiscoveryScope.h"
#include "platform/core/SteadyClock.h"

#include <QHash>
#include <QObject>
#include <QUdpSocket>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

// How often a responder answers: each sender at most once a second, as its requests to several
// addresses arrive together, the programs of one address at most 8 times, so that one computer
// cannot keep the others from an answer, and all of them at most 32 times, whatever arrives.
class AnswerLimiter
{
public:
    using Time = SteadyClock::time_point;

    static constexpr auto kPerSender = std::chrono::seconds(1);
    static constexpr int kPerAddress = 8;
    static constexpr int kPerSecond = 32;

    bool allows(const QHostAddress &address, quint16 port, Time now);
    // Those it remembers: no more than it answered in the last second.
    qsizetype remembered() const { return m_last.size(); }

private:
    QHash<std::pair<quint32, quint16>, Time> m_last;
};

// The collector's side of discovery.
class DiscoveryResponder : public QObject
{
    Q_OBJECT

public:
    // Asked for each answer, as whether pairing is open changes.
    using Answer = std::function<DiscoveryAnswer()>;

    DiscoveryResponder(const DiscoveryScope &scope, Answer answer, QObject *parent = nullptr);

    // Port 0 takes a free one. On failure gives false and says why in `error`.
    bool listen(quint16 port, QString *error);
    quint16 port() const { return m_socket.localPort(); }

    // For the tests, in place of localAddresses().
    void setAddresses(std::function<QList<InterfaceAddress>()> addresses);

private:
    void answerAll();
    const QList<InterfaceAddress> &addresses();

    const DiscoveryScope m_scope;
    const Answer m_answer;
    QUdpSocket m_socket;
    AnswerLimiter m_limiter;
    std::function<QList<InterfaceAddress>()> m_lookUp = localAddresses;
    QList<InterfaceAddress> m_addresses;
    std::optional<AnswerLimiter::Time> m_lookedUp;
};

} // namespace highraven
