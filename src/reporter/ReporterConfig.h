#pragma once

#include "platform/core/AppPaths.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <chrono>
#include <optional>

namespace highraven
{

// Reporter's config.json, which is written by hand until M4 pairs collectors:
//
//   {
//     "machine": "laptop",
//     "collectors": [{"name": "home", "address": "http://127.0.0.1:47611", "token": "…"}],
//     "accounts": {"<config folder>": "work"},
//     "heartbeat_seconds": 30,
//     "summaries": {"automatic": true, "interval_minutes": 15, "model": "haiku", "claude": "",
//                   "prompts": 5},
//     "notifications": {"machines": ["laptop"]}
//   }
struct ReporterConfig {
    struct Collector {
        QString name; // also the folder of its queue: small letters, digits and "-"
        QUrl address;
        QString token;
    };
    // The label of the account whose config folder this is.
    struct Account {
        QString folder; // absolute, clean
        QString label;
    };
    struct Summaries {
        bool automatic = false;            // they use the account's allowance
        std::chrono::minutes interval{15}; // between two of a session; 0 for no limit
        QString model = QStringLiteral("haiku");
        QString claude;  // the program; empty looks for it
        int prompts = 5; // how many are kept for a summary; 0 keeps none
    };

    struct Notifications {
        QStringList machines; // whose sessions' notices show here; empty for all
    };

    QString machine; // the host's name when the file has none
    QList<Collector> collectors;
    QList<Account> accounts;
    std::chrono::seconds heartbeat{30}; // between two tool events of a session; 0 sends all
    Summaries summaries;
    Notifications notifications;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<ReporterConfig> load(const AppPaths &paths, QString &error);

    // The label for a session of an agent that keeps its files in `configFolder`, or whose
    // transcript is inside one of the folders. Either may be empty, and so may the label.
    QString accountOf(const QString &configFolder, const QString &transcript) const;
};

} // namespace highraven
