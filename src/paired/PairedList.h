#pragma once

#include "paired/HostPort.h"
#include "paired/Successors.h"
#include "platform/core/AppPaths.h"
#include "secure/Fingerprint.h"
#include "secure/Tokens.h"

#include <QDateTime>
#include <QList>
#include <QString>

#include <functional>
#include <optional>

namespace highraven
{

// A collector that this computer is paired with.
struct KnownCollector {
    Fingerprint id;
    QString name;
    bool isLocal = false; // it paired as the collector of this computer
    QByteArray watcherToken;
    QByteArray uiToken;
    // For this computer's collector, when it may be a secondary of that one (docs/protocol.md, "A
    // secondary's token"). Empty for none.
    QByteArray collectorToken{};
    std::optional<HostPort> last; // where it answered last
    QList<HostPort> byHand;       // told by the user, such as a Tailscale name
    // Its secondaries, as it said last, which may take its place (docs/protocol.md, "Moving to a
    // new primary"). Watcher asks for them when /healthz says a greater revision; the rest only
    // read them.
    Successors successors{};

    const QByteArray &token(TokenKind kind) const
    {
        switch (kind) {
        case TokenKind::Watcher:
            return watcherToken;
        case TokenKind::Ui:
            return uiToken;
        case TokenKind::Collector:
            return collectorToken;
        case TokenKind::Viewer:
            break; // a phone's, never a computer's
        }
        static const QByteArray kNone;
        return kNone;
    }

    bool operator==(const KnownCollector &) const = default;
};

// The collectors that this computer is paired with, the main one first. Watcher, the UI and
// the commands share the one file, so pairing in any of them is pairing for all, and the collector
// knows this computer as one machine.
//
// Only its owner can read it: it holds the tokens. Every change is made under a lock to what the
// file holds then, and replaces it whole.
class PairedList
{
public:
    // The user's word to use another collector while the main one is away.
    struct StandIn {
        Fingerprint id;
        Fingerprint insteadOf; // the main one then; with another main one it counts no more

        bool operator==(const StandIn &) const = default;
    };
    // A collector that this computer has moved away from, to the one that took its place
    // (docs/protocol.md, "A computer moving"). Its tokens and successors are kept aside for 30
    // days, for two new primaries, and used for nothing else.
    struct Moved {
        KnownCollector collector; // as it was in the list
        Fingerprint to;
        QDateTime at;

        bool operator==(const Moved &) const = default;
    };
    // The user's yes to move from one collector to another, until it is done. The key is sent with
    // each try, so that one whose answer was lost gets the same tokens.
    struct Moving {
        Fingerprint from;
        Fingerprint to;
        QByteArray key; // 32 random bytes as hexadecimal

        bool operator==(const Moving &) const = default;
    };
    struct Content {
        QList<KnownCollector> collectors;
        std::optional<StandIn> standIn;
        // Collectors of this computer that the user has taken off the list, so that it is not
        // paired with them by itself again.
        QList<Fingerprint> declined;
        QList<Moved> moved;
        QList<Moving> moving;

        const KnownCollector *find(const Fingerprint &id) const;
        KnownCollector *find(const Fingerprint &id);
        // In place of the one with the same key, with its rank and its addresses. A new one goes to
        // the end, but before the collectors of this computer: one elsewhere normally has every
        // machine, and one's own only this.
        void add(const KnownCollector &collector);
        // Takes it off the list. False when it is not on it.
        bool remove(const Fingerprint &id);
        // Puts it first. False when it is not on the list.
        bool makeMain(const Fingerprint &id);
        // Uses it until the main one is back. False when it is not on the list, or the main one.
        bool useInstead(const Fingerprint &id);
        // `to` takes the place of `from` in the list, the main one when that was, and `from` is
        // kept aside. When `to` is on the list already, it keeps its tokens, but for a token for
        // its collector that `to` has, and its addresses. The yes for `from` is done. False when
        // `from` is not on the list.
        bool moveTo(const Fingerprint &from, const KnownCollector &to, const QDateTime &at);
        // The collector on the list that took the place of `from`, which is no longer on it,
        // through each move this computer made since (docs/protocol.md, "The secondaries move").
        // Nothing while `from` is on the list, or when there was no such move.
        const KnownCollector *movedTo(const Fingerprint &from) const;

        bool operator==(const Content &) const = default;
    };

    explicit PairedList(const AppPaths &paths) : m_path(paths.collectorsFile()) {}

    QString path() const { return m_path; }
    // Empty without a file. Nothing for one that cannot be read, or is damaged, or that others can
    // read, and says why in `error`.
    std::optional<Content> load(QString *error) const;
    // False, with the reason, when nothing was changed.
    bool change(const std::function<void(Content &)> &change, QString *error) const;

private:
    QString m_path;
};

// What this computer calls itself to a collector: the name in Watcher's config.json, or the
// system's.
QString machineName(const AppPaths &paths);

} // namespace highraven
