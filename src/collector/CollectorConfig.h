#pragma once

#include "collector/NoticeRules.h"
#include "collector/Rules.h"
#include "forge/ForgeConfig.h"
#include "platform/core/AppPaths.h"

#include <optional>

namespace highraven
{

// The collector's config.json, which nobody has to write:
//   {"name": "Home", "listen": "127.0.0.1", "port": 47611, "rules": {"stuck": "20m"},
//    "notify": {"ci_failed": true},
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
    ForgeConfig forges;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<CollectorConfig> load(const AppPaths &paths, QString &error);
};

} // namespace highraven
