#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace highraven
{

// What the hook asks of the system, one file for each. Nothing here throws on its own account, and
// nothing writes to stdout.

// The user's home folder, or an empty path. The same as homeFolder() of platform/core.
std::filesystem::path hookHomeFolder();
// The folder of the running program, or an empty path.
std::filesystem::path hookProgramFolder();
// A variable of the environment in UTF-8, or nothing when it is not set or empty.
std::optional<std::string> hookVariable(const char *name);

// `claude -p` sends its hooks SIGTERM as soon as it has what it needs, and SIGKILL 1.5 s later. The
// hook goes on until its event is safe. Does nothing on Windows, which has no such signals.
void hookIgnoreSignals();
// Ends the process with exit code 0 after `seconds`, whatever it is doing: an agent that never
// closes the hook's stdin must not leave it behind.
void hookEndAfter(unsigned seconds);

// Reads stdin to its end. Gives nothing when it holds more than `limit` bytes.
std::optional<std::string> hookReadInput(std::size_t limit);

// Microseconds since 1970.
std::int64_t hookNow();
// When the system made this process, or now where it does not say.
std::int64_t hookProcessStart();
// 32 random hexadecimal digits.
std::string hookRandomId();

// Makes a folder that only the user can read, and the missing ones above it the same way. A folder
// that is there keeps its access. The same as ensurePrivateFolder() of platform/core, except that
// this one does not repair the folder itself. True when it is there.
bool hookMakePrivateFolder(const std::filesystem::path &path);
// Writes a new file that only the user can read.
bool hookWriteFile(const std::filesystem::path &path, std::string_view data);
// Reads a small file. A reader never stops Reporter from replacing it.
std::optional<std::string> hookReadFile(const std::filesystem::path &path, std::size_t limit);

// Whether another process holds the lock of `file`, as an InstanceLock of platform/core takes it.
// The system gives a lock back when its process ends, however it ends. Never waits.
bool hookLockIsHeld(const std::filesystem::path &file);

// Whether this process may do what `file` guards, which happens at most once in `interval`
// microseconds for all processes together. The time goes into the file, under a lock that is never
// waited for: who finds it taken is refused.
bool hookClaim(const std::filesystem::path &file, std::int64_t now, std::int64_t interval);

// Whether a variable belongs to the session that runs the hook, and not to Reporter, which serves
// every session. `name` in capitals.
bool hookIsSessionVariable(std::string_view name);
// Starts a program that outlives the hook, its session, and the way the agent ends its hooks: with
// no console and no standard streams, in `folder`, and without the session's variables.
bool hookStartDetached(const std::filesystem::path &program,
                       const std::vector<std::filesystem::path> &arguments,
                       const std::filesystem::path &folder);

} // namespace highraven
