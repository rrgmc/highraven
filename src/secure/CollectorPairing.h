#pragma once

#include "platform/core/SteadyClock.h"
#include "secure/Fingerprint.h"
#include "secure/SecureRandom.h"
#include "secure/Tokens.h"

#include <QJsonObject>
#include <QString>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

// What a collector keeps of a machine it has paired with, or of a viewer: a phone or tablet, which
// has a token of its own kind and none of a machine's.
struct PairedMachine {
    QString name;
    TokenHash watcherToken;
    TokenHash uiToken;
    bool isLocal = false; // the collector's own machine
    // Of its collector, when the owner let it work as a secondary (docs/protocol.md, "A secondary's
    // token"). Null for none.
    TokenHash collectorToken{};
    // A viewer's only token (docs/protocol.md, "A viewer's token"). Null for a machine.
    TokenHash viewerToken{};
    // The UI's token that the collector's own machine had until now, whose entry this one takes the
    // place of, also when that was made as another computer's. Empty for none.
    QByteArray replacedToken{};

    bool isViewer() const { return !viewerToken.isNull(); }
};

// The collector's side of pairing (docs/protocol.md, "Pairing"): the answers to POST /pair, and
// what the user does on this side. It does no input or output and has no clock: every call says
// what time it is, and whoever owns it calls tick() about once a second while pairing is open.
class CollectorPairing
{
public:
    using Clock = SteadyClock;
    using Time = Clock::time_point;

    static constexpr auto kOpenFor = std::chrono::minutes(5);
    // Machines that may start in one opening. Each gives a program in between one chance in a
    // million.
    static constexpr int kTries = 5;
    // Between the first message and the second, which no person has a part in.
    static constexpr auto kRevealWithin = std::chrono::seconds(10);
    // A machine asks about once a second, so one that is silent for this long has left.
    static constexpr auto kQuietFor = std::chrono::seconds(20);
    // From Allow until the user of the machine has agreed too and the machine has its tokens.
    static constexpr auto kCollectWithin = std::chrono::minutes(2);

    // Keeps the machine for good, and gives false when that failed. It then gets no tokens.
    using Store = std::function<bool(const PairedMachine &machine)>;

    CollectorPairing(const Fingerprint &own, const QString &name, Store store,
                     RandomSource random = secureRandom);

    // What a program of the same user on this machine shows instead of a number
    // (secure/LocalPairing.h). Without one it cannot pair this way.
    void setLocalSecret(const QByteArray &secret) { m_localSecret = secret; }

    // "Pair a machine…": five minutes from now, and new tries. Drops a request that is under way.
    void open(Time now);
    void close(Time now);
    // Whether a machine may start, also while another one is being handled. Discovery tells it.
    bool isOpen(Time now);
    // What is left of the five minutes; zero when not open.
    std::chrono::milliseconds remaining(Time now);

    enum class WhyClosed { NotOpened, ByUser, Expired, TooManyTries, Paired };
    WhyClosed whyClosed() const { return m_whyClosed; }

    // The request to show to the user, once its number is known.
    struct Request {
        QString id;
        QString machine;
        QString number;
        bool isAllowed = false;     // and now waits for the machine to collect its tokens
        bool asksSecondary = false; // to work as a secondary, which the user may allow too
        bool isViewer = false;      // a phone or tablet, which is never a secondary
    };
    std::optional<Request> request(Time now);
    // The user's answer to the request with that ID: the one that was on the screen, which may be
    // gone and replaced by another at the moment of the click. False when it is gone. With
    // `secondary`, a machine that asked for it gets the token of a secondary too.
    bool allow(const QString &id, Time now, bool secondary = false);
    bool refuse(const QString &id, Time now);

    // Applies what only depends on the time.
    void tick(Time now);

    struct Answer {
        int status = 200; // of HTTP
        QJsonObject body;
    };
    // `isFromHere` is whether the request came over loopback.
    Answer handle(const QJsonObject &message, bool isFromHere, Time now);

private:
    enum class Phase { Committed, Shown, Allowed, Collected };
    struct Session {
        QString id;
        Phase phase = Phase::Committed;
        QString machine;
        QByteArray machineKey;
        QByteArray commitment;
        QByteArray collectorRandom;
        QByteArray machineRandom;
        QString number;
        Time started;
        Time lastHeard;
        Time allowed;
        bool asksSecondary = false;
        bool isSecondary = false; // allowed as one
        bool isViewer = false;    // and then viewerToken is the only one it gets
        QByteArray watcherToken;
        QByteArray uiToken;
        QByteArray collectorToken;
        QByteArray viewerToken;
    };

    Answer start(const QJsonObject &message, Time now);
    Answer reveal(const QJsonObject &message);
    Answer collect(const QJsonObject &message);
    // Makes the tokens of the session, and stores what the collector keeps of them.
    bool giveTokens(Session &session);
    Answer pairLocally(const QJsonObject &message, bool isFromHere);
    Answer over(const QString &id) const;
    void endSession(const char *reason);
    void closeBecause(WhyClosed why);

    const Fingerprint m_own;
    const QString m_name;
    const Store m_store;
    const RandomSource m_random;
    QByteArray m_localSecret;

    std::optional<Time> m_openUntil;
    int m_tries = 0;
    WhyClosed m_whyClosed = WhyClosed::NotOpened;
    std::optional<Session> m_session;
    // So that the machine of the last session can be told why it ended.
    QString m_endedId;
    QString m_endedReason;
};

} // namespace highraven
