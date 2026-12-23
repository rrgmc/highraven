#pragma once

#include "discovery/CollectorSeeker.h"
#include "paired/HostPort.h"
#include "paired/PairedList.h"
#include "paired/Successors.h"
#include "platform/core/Pace.h"
#include "platform/core/SteadyClock.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <memory>

namespace highraven
{

class CollectorLink;
class CollectorWatch;
class PinnedClient;
class PinnedReply;
struct PinnedAnswer;

// Moves this computer to a collector that took the place of one it is paired with
// (docs/protocol.md, "A computer moving"), without pairing again: Laptop in place of Home.
//
// It trusts a new primary only on the old one's word: Home's list of successors, or the one that
// Home names when it says "moved". While Home is silent, as the main collector counts silence, or
// once it said "moved", it looks for those by their keys, at their addresses, Home's, those that
// discovery finds and those that the user typed, and asks each for /healthz. One whose "replaces"
// names Home is a claim, which the user is asked about. With the yes, noted in the list for every
// program of this computer, it sends POST /move with Home's tokens, and Laptop takes Home's place
// in the list with new ones. Home is kept aside for 30 days.
//
// Only Watcher runs one: the UI follows the list.
class CollectorMover : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // How often it sees whether a collector has become silent, and tries a move again.
        std::chrono::milliseconds checkEvery = paced(std::chrono::seconds(5));
        // How often it looks for the collectors that may have taken a silent one's place.
        std::chrono::milliseconds lookEvery = paced(std::chrono::minutes(1));
        std::chrono::milliseconds answerLimit = std::chrono::seconds(10);
        // How long one that was moved away from is kept aside.
        std::chrono::milliseconds keepAside = std::chrono::days(30);
    };

    // A collector that says that it took the place of one on the list.
    struct Claim {
        Fingerprint from; // the one on the list
        QString fromName;
        Successor to;    // with the name that `from` gave it, never its own word
        HostPort place;  // where it answered
        QDateTime since; // when it took the place
        // The one that it says it replaces: `from`, or the one that this computer moved away from
        // to `from`, when `from` stepped down in turn.
        Fingerprint replaces;

        bool operator==(const Claim &) const = default;
    };
    // What the user is asked: the first claim by the rule for two new primaries, the earlier
    // `since` and then the smaller key (docs/protocol.md, "Two secondaries that both became the
    // primary"), with the others.
    struct Offer {
        Claim claim;
        QList<Claim> others;
    };

    // `machine` is the name that this computer sends with a move.
    CollectorMover(CollectorWatch &watch, const QString &machine, const Options &options,
                   QObject *parent = nullptr);
    CollectorMover(CollectorWatch &watch, const QString &machine, QObject *parent = nullptr)
        : CollectorMover(watch, machine, Options(), parent)
    {
    }
    ~CollectorMover() override;

    void start();

    // Only while the old one is silent or has said "moved", and has no yes yet.
    QList<Offer> offers() const;
    // The user's yes, which the list keeps until the move is made: also by this object, when
    // another program noted it. False with the reason when the list could not be changed.
    bool accept(const Fingerprint &from, const Fingerprint &to, QString *error);
    // An address that the user typed, which is tried for every collector that may have taken a
    // silent one's place, from now on. Looks at once.
    void lookAt(const HostPort &place);
    // Looks for those that may have taken a silent one's place at once. isLooking() then says
    // whether looked() is to come.
    void lookNow();
    bool isLooking() const { return !m_looks.isEmpty(); }
    // Why the last move was not made, such as a computer that has moved already. Empty when it
    // was, or none was tried.
    QString lastError() const { return m_error; }

    // For Watcher's status: the offers, and the moves that wait.
    QJsonObject status() const;

signals:
    void offersChanged();
    // A round of looks has ended.
    void looked();
    void moved(const QString &from, const QString &to);
    // The new primary refused the move, which is over: lastError() says why.
    void failed(const QString &from, const QString &error);

private:
    // A collector of the list that others may have taken the place of.
    struct Old {
        const CollectorLink *link = nullptr;
        QList<Successor> candidates;
        bool mayOffer = false; // silent, or it said "moved"
    };
    struct Look {
        int waiting = 0;
        QList<Claim> found;
    };

    QList<Old> olds() const;
    QList<HostPort> placesOf(const Old &old, const Fingerprint &candidate) const;
    void reconsider();
    void reconsiderSoon();
    void look(const Old &old);
    void heard(const Fingerprint &from, const Claim &claim, const PinnedAnswer &answer);
    void lookEnded(const Fingerprint &from);
    void perform();
    void send(const Claim &claim, const PairedList::Moving &moving);
    void answered(const Claim &claim, const PinnedAnswer &answer);
    void dropYes(const Fingerprint &from);
    void forgetOldAside();

    CollectorWatch &m_watch;
    const QString m_machine;
    const Options m_options;
    QTimer m_check;
    QTimer m_soon;
    // By the key of `from`, as text.
    QHash<QString, QList<Claim>> m_claims; // first by the rule
    QHash<QString, Look> m_looks;
    QHash<QString, SteadyClock::time_point> m_looked;
    QSet<QString> m_lookAgain; // at once, as something new is known
    QList<FoundCollector> m_found;
    QList<HostPort> m_typed;
    QList<QPointer<PinnedClient>> m_clients;
    bool m_isSending = false;
    QString m_error;
    bool m_started = false;
};

} // namespace highraven
