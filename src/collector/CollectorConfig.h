#pragma once

#include "forge/ForgeConfig.h"
#include "platform/core/AppPaths.h"
#include "platform/core/EcAppLog.h"
#include "protocol/NoticeRules.h"
#include "protocol/NtfyAddress.h"
#include "protocol/Rules.h"
#include "protocol/Time.h"
#include "secure/Fingerprint.h"

#include <QJsonObject>

#include <optional>

namespace highraven
{

// The collector's config.json, which nobody has to write, and which the API changes
// (collector/SettingsDesk.h):
//   {"name": "Home", "listen": "127.0.0.1", "port": 47611, "rules": {"stuck": "20m"},
//    "notify": {"error": true}, "ntfy": {"address": "http://ntfy.example/topic", "token": "…"},
//    "forges": [{"host": "github.com", "kind": "github", "token": "…"}],
//    "role": "secondary", "primary": {"name": "Home", "fingerprint": "…", "copied_at": "…"},
//    "other_computers": true,
//    "replaces": {"name": "Home", "fingerprint": "…", "since": "…"},
//    "replaced_by": {"name": "Laptop", "fingerprint": "…", "since": "…", "at": "…"}}
// It can hold tokens, so only its owner may read it: reading it sees to that.
struct CollectorConfig {
    // docs/one-app.md, "Primary and secondary". The one app keeps it, and starts no collector while
    // it is Off; one that is started all the same works as a primary.
    enum class Role {
        Primary, // also for a file without a role, so that servers and containers stay as they are
        Secondary,
        Off,
    };
    // The collector that a secondary copies its settings from, and from no other.
    struct Primary {
        Fingerprint fingerprint;
        QString name;
        Time copiedAt = kNoTime; // when its settings were copied last; never yet
    };
    // One collector in place of another (docs/protocol.md, "Moving to a new primary").
    struct Replacement {
        QString name;
        Fingerprint fingerprint;
        Time since = kNoTime; // when it took the other one's place
        // Of `replaced_by` alone: when this one stepped down. The machines that were paired then
        // are told that it has moved; those paired since, as its own computer pairing again, are
        // not.
        Time at = kNoTime;

        QJsonObject toJson() const;
        bool operator==(const Replacement &) const = default;
    };
    // The primary that this one took the place of (docs/protocol.md, "A computer moving").
    using Replaces = Replacement;

    QString name; // what machines show for it; the computer's name by default
    // The one address to listen on, besides this computer's own. Empty for every address. A test
    // copy listens on this computer only, unless the file says another.
    QString listen;
    std::optional<quint16> port; // in place of AppPaths::ports(); 0 takes a free one
    Rules rules;
    NoticeRules notices;
    NtfyAddress ntfy; // empty sends nothing there
    ForgeConfig forges;
    EcAppLogSettings ecapplog; // off by default
    Role role = Role::Primary;
    std::optional<Primary> primary; // always there for a secondary
    // A secondary's switch "Let other computers report to this one" (docs/one-app.md, "A secondary
    // for other computers"), off at first. A primary always takes them, and has no such switch.
    bool otherComputers = false;
    // The old primary that this one took the place of, with Make This the Primary (docs/one-app.md,
    // "When the primary is gone for good"). A primary tells it when it is back.
    std::optional<Replacement> replaces;
    // The one that took this collector's place, once it stepped down (docs/protocol.md, "Stepping
    // down"). It answers the tokens of its machines with 401 `moved` from then on.
    std::optional<Replacement> replacedBy;

    bool isSecondary() const { return role == Role::Secondary; }
    // Whether other computers may report to it: a primary always, a secondary with its switch.
    bool takesOthers() const { return !isSecondary() || otherComputers; }
    // Where it listens, as `listen` says it: a secondary that takes no other computers on this
    // computer alone, whatever `listen` says (docs/one-app.md, "Security").
    QString listensOn() const;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<CollectorConfig> load(const AppPaths &paths, QString &error);
    // What the file has that this version does not know, one line for each: a mistyped name, or one
    // of a newer version. It is not used, and no reason not to start.
    static QStringList warnings(const QJsonObject &json);
    // Writes what differs between the two, and leaves the rest of the file as it is: also what was
    // edited by hand since `before` was read. The forges are not written (ForgeSettings). On
    // failure gives false, says why in `error`, and has changed nothing.
    static bool change(const AppPaths &paths, const CollectorConfig &before,
                       const CollectorConfig &after, QString &error);
    // The file itself, empty when there is none. Gives nothing for one that is not JSON.
    static std::optional<QJsonObject> read(const AppPaths &paths, QString &error);
    // Takes "name", "listen" and "port" from `json` into `config`, where they are there. Gives
    // false for a wrong one, and says which in `error`.
    static bool readOwn(const QJsonObject &json, CollectorConfig &config, QString &error);
    // What a file with this content would say, as load() reads it. Gives nothing for one with a
    // mistake in it, and says why in `error`.
    static std::optional<CollectorConfig> fromJson(const AppPaths &paths, const QJsonObject &json,
                                                   QString &error);
    // Steps down for `by` (docs/protocol.md, "Stepping down"): writes `replaced_by`, and makes this
    // collector a secondary of `by` with `toSecondary`, or else Off. Leaves the rest of the file as
    // it is. On failure gives false, says why in `error`, and has changed nothing.
    static bool stepDown(const AppPaths &paths, const Replacement &by, bool toSecondary,
                         QString &error);

private:
    static CollectorConfig defaults(const AppPaths &paths);
    // What `json` says, over `config`.
    static std::optional<CollectorConfig> parsed(const QJsonObject &json, CollectorConfig config,
                                                 QString &error);
};

} // namespace highraven
