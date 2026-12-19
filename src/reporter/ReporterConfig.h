#pragma once

#include "platform/core/AppPaths.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <chrono>
#include <optional>

namespace highraven
{

// Reporter's config.json, which its settings window changes (tray/ReporterSettingsDialog.h), and
// which can be written by hand:
//
//   {
//     "machine": "laptop",
//     "accounts": {"<config folder>": "work"},
//     "heartbeat_seconds": 30,
//     "summaries": {"automatic": true, "interval_minutes": 15, "model": "haiku", "claude": "",
//                   "prompts": 5},
//     "notifications": {"machines": ["laptop"]}
//   }
//
// The collectors are not in it: pairing puts them into a file of their own (paired/PairedList.h).
struct ReporterConfig {
    // The label of the account whose config folder this is.
    struct Account {
        QString folder; // absolute, clean
        QString label;

        bool operator==(const Account &) const = default;
    };
    struct Summaries {
        bool automatic = false;            // they use the account's allowance
        std::chrono::minutes interval{15}; // between two of a session; 0 for no limit
        QString model = QStringLiteral("haiku");
        QString claude;  // the program; empty looks for it
        int prompts = 5; // how many are kept for a summary; 0 keeps none

        bool operator==(const Summaries &) const = default;
    };

    struct Notifications {
        QStringList machines; // whose sessions' notices show here; empty for all

        bool operator==(const Notifications &) const = default;
    };

    QString machine; // the same that pairing tells the collector
    QList<Account> accounts;
    std::chrono::seconds heartbeat{30}; // between two tool events of a session; 0 sends all
    Summaries summaries;
    Notifications notifications;

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<ReporterConfig> load(const AppPaths &paths, QString &error);
    // Writes what differs between the two, and leaves the rest of the file as it is: also what was
    // edited by hand since `before` was read, and what this version does not know. On failure
    // gives false, says why in `error`, and has changed nothing. The accounts and the machine's
    // name are not written.
    static bool change(const AppPaths &paths, const ReporterConfig &before,
                       const ReporterConfig &after, QString &error);

    bool operator==(const ReporterConfig &) const = default;

    // The label for a session of an agent that keeps its files in `configFolder`, or whose
    // transcript is inside one of the folders. Either may be empty, and so may the label.
    QString accountOf(const QString &configFolder, const QString &transcript) const;
};

} // namespace highraven
