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
//    "other_computers": true, "replaces": {"name": "Home", "fingerprint": "…", "since": "…"}}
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
    // The primary that this one took the place of, with Make This the Primary (docs/protocol.md,
    // "A computer moving"): its computers move here.
    struct Replaces {
        QString name;
        Fingerprint fingerprint;
        Time since = kNoTime; // when this one took its place

        QJsonObject toJson() const;
        bool operator==(const Replaces &) const = default;
    };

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
    // Only a primary takes the computers of the one it replaces.
    std::optional<Replaces> replaces;

    bool isSecondary() const { return role == Role::Secondary; }
    // Whether other computers may report to it: a primary always, a secondary with its switch.
    bool takesOthers() const { return !isSecondary() || otherComputers; }
    // Where it listens, as `listen` says it: a secondary that takes no other computers on this
    // computer alone, whatever `listen` says (docs/one-app.md, "Security").
    QString listensOn() const;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<CollectorConfig> load(const AppPaths &paths, QString &error);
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

private:
    static CollectorConfig defaults(const AppPaths &paths);
    // What `json` says, over `config`.
    static std::optional<CollectorConfig> parsed(const QJsonObject &json, CollectorConfig config,
                                                 QString &error);
};

} // namespace highraven
