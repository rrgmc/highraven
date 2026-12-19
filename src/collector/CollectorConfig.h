#pragma once

#include "collector/NoticeRules.h"
#include "collector/Ntfy.h"
#include "collector/Rules.h"
#include "forge/ForgeConfig.h"
#include "platform/core/AppPaths.h"

#include <optional>

namespace highraven
{

// The collector's config.json, which is written by hand until M4:
//   {"token": "…", "rules": {"stuck": "20m"}, "notify": {"error": true},
//    "ntfy": {"address": "http://ntfy.example/topic", "token": "…"},
//    "forges": [{"host": "github.com", "kind": "github", "token": "…"}]}
// It holds tokens, so only its owner may read it: reading it sees to that.
struct CollectorConfig {
    QString token;               // empty lets nobody in
    std::optional<quint16> port; // in place of AppPaths::ports(); 0 takes a free one
    Rules rules;
    NoticeRules notices;
    NtfyAddress ntfy; // empty sends nothing there
    ForgeConfig forges;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<CollectorConfig> load(const AppPaths &paths, QString &error);
};

} // namespace highraven
