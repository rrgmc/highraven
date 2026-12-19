#pragma once

#include "protocol/Notice.h"
#include "secure/Fingerprint.h"

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class CollectorLink;
class PinnedReply;
struct PinnedAnswer;

// Asks the collector that told of a notice whether this computer is the one to show it
// (docs/protocol.md, "Claiming a notice"). Better twice than never: without an answer that makes
// sense within the limit, this computer shows it.
class NoticeClaim : public QObject
{
    Q_OBJECT

public:
    // How long ago this computer was used; nothing when it cannot tell.
    using Idle = std::function<std::optional<std::chrono::milliseconds>()>;

    // `wait` names what the notice is about, for the caller.
    NoticeClaim(CollectorLink &link, const Notice &notice, const QString &wait, Idle idle,
                QObject *parent = nullptr);
    // Without a word to anybody.
    ~NoticeClaim() override;

    void start(std::chrono::milliseconds limit);

    const Notice &notice() const { return m_notice; }
    const QString &wait() const { return m_wait; }
    const Fingerprint &collector() const { return m_collector; }

    // This wait was shown already, so no other computer needs to. Nothing is waited for.
    static void tellShown(CollectorLink &link, const Notice &notice);

signals:
    // Once, and last.
    void decided(bool show);

private:
    void ask();
    void take(const PinnedAnswer &answer);
    void decide(bool show);
    void drop();

    const QPointer<CollectorLink> m_link; // it goes when the collector is taken off the list
    const Fingerprint m_collector;
    const Notice m_notice;
    const QString m_wait;
    const Idle m_idle;
    QPointer<PinnedReply> m_reply;
    QTimer m_again;
    QTimer m_limit;
};

} // namespace highraven
