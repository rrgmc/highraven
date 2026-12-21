#pragma once

#include <QStringList>

#include <optional>

namespace highraven
{

class AppPaths;

// `pair [address]`: "Connect to a collector…" in a terminal. Without an address it looks for the
// collectors of the network and lets the user pick one. It asks on stdin.
int pairWithACollector(const AppPaths &paths, const QString &address);

// `move [address]`: the question of a computer moving to a collector that took the place of one it
// is paired with (docs/protocol.md, "A computer moving"), in a terminal. The running Reporter looks
// for them, at the address too when there is one, and makes the move after a yes on stdin.
int moveToACollector(const AppPaths &paths, const QString &address);

// How the rest of `collectors …` is used, for the usage line.
extern const char kCollectorsUsage[];

// `collectors …`: the list of paired collectors, their order, their addresses, and taking one off.
// Nothing when the arguments are wrong. These and pairing work with and without a running Reporter,
// which sees every change.
std::optional<int> runCollectorsCommand(const AppPaths &paths, const QStringList &arguments);

} // namespace highraven
