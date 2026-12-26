#pragma once

#include <QString>

#include <optional>

namespace highraven
{

class AppPaths;

// The two parts of a computer's collector (docs/one-app.md, "The two parts"). Each is a process of
// its own when both run, and either can be missing: a server has no agents to watch, and most
// computers store nothing.
struct CollectorParts {
    bool watching = false; // the agents of this computer
    bool storing = false;  // the board, for this computer and others

    friend bool operator==(const CollectorParts &, const CollectorParts &) = default;
};

// What `run` and `start` begin when nobody names a part.
//
// The board is stored as `role` in the collector's config.json says. Without a role it is where
// there is one already, as on a server that was only started, and where there is nothing to watch.
// The agents are watched where that part has files: our hooks, a paired collector or settings of
// its own, or an event that a hook left. Not while tracking is paused, unless nothing else would
// run.
CollectorParts partsToRun(const AppPaths &paths);

// Whether that part has files.
bool hasAgentsToWatch(const AppPaths &paths);

// "watching" or "storing" on the command line; nothing for another word.
std::optional<CollectorParts> partNamed(const QString &word);

} // namespace highraven
