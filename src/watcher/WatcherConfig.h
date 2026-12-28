#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/EcAppLog.h"

#include <QString>

#include <algorithm>
#include <chrono>
#include <optional>

namespace highraven
{

// Watcher's config.json, which its settings window changes (tray/WatcherSettingsDialog.h), and
// which can be written by hand:
//
//   {
//     "machine": "laptop",
//     "heartbeat_seconds": 30,
//     "summaries": {"automatic": true, "interval_minutes": 15, "model": "haiku", "claude": "",
//                   "prompts": 5},
//     "progress": {"automatic": true},
//     "usage": {"read": true, "interval_minutes": 10},
//     "send_load": true
//   }
//
// The collectors are not in it: pairing puts them into a file of their own (paired/PairedList.h).
struct WatcherConfig {
    struct Summaries {
        bool automatic = false;            // they use the account's allowance
        std::chrono::minutes interval{15}; // between two of a session; 0 for no limit
        QString model = QStringLiteral("haiku");
        QString claude;  // the program; empty looks for it
        int prompts = 5; // how many are kept for a summary; 0 keeps none

        bool operator==(const Summaries &) const = default;
    };

    // How far the sessions are, written the same way: with the interval, the model and the program
    // of the summaries.
    struct ProgressReports {
        bool automatic = false;

        bool operator==(const ProgressReports &) const = default;
    };

    // Asking the agents how much of the accounts' plans is used.
    struct Usage {
        static constexpr int kLeastMinutes = 5;
        static constexpr int kMostMinutes = 60;

        bool read = true; // it uses no tokens
        std::chrono::minutes interval{10};

        bool operator==(const Usage &) const = default;
    };

    QString machine;                    // the same that pairing tells the collector
    std::chrono::seconds heartbeat{30}; // between two tool events of a session; 0 sends all
    Summaries summaries;
    ProgressReports progress;
    // Between two reports of progress of a session: never without one, as they are not only written
    // after a turn.
    std::chrono::minutes progressInterval() const
    {
        return std::max(summaries.interval, std::chrono::minutes(1));
    }
    Usage usage;
    bool sendLoad = true;      // how busy this computer is (LoadWatch)
    EcAppLogSettings ecapplog; // off by default

    // Without a file, what it would say by default. Gives nothing for one that cannot be read or
    // holds something wrong, and says why in `error`: a mistake must show, not half work.
    static std::optional<WatcherConfig> load(const AppPaths &paths, QString &error);
    // Writes what differs between the two, and leaves the rest of the file as it is: also what was
    // edited by hand since `before` was read, and what this version does not know. On failure
    // gives false, says why in `error`, and has changed nothing. The machine's name is not
    // written.
    static bool change(const AppPaths &paths, const WatcherConfig &before,
                       const WatcherConfig &after, QString &error);

    bool operator==(const WatcherConfig &) const = default;
};

} // namespace highraven
