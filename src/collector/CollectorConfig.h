#pragma once

#include "forge/ForgeConfig.h"
#include "platform/core/AppPaths.h"
#include "platform/core/EcAppLog.h"
#include "protocol/NoticeRules.h"
#include "protocol/NtfyAddress.h"
#include "protocol/Rules.h"

#include <QJsonObject>

#include <optional>

namespace highraven
{

// The collector's config.json, which nobody has to write, and which the API changes
// (collector/SettingsDesk.h):
//   {"name": "Home", "listen": "127.0.0.1", "port": 47611, "rules": {"stuck": "20m"},
//    "notify": {"error": true}, "ntfy": {"address": "http://ntfy.example/topic", "token": "…"},
//    "forges": [{"host": "github.com", "kind": "github", "token": "…"}]}
// It can hold tokens, so only its owner may read it: reading it sees to that.
struct CollectorConfig {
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

private:
    static CollectorConfig defaults(const AppPaths &paths);
    // What `json` says, over `config`.
    static std::optional<CollectorConfig> parsed(const QJsonObject &json, CollectorConfig config,
                                                 QString &error);
};

} // namespace highraven
