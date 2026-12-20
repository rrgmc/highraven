#include "hook.h"

#include "hook/HandOver.h"
#include "hook/HookAncestors.h"
#include "hook/HookJson.h"
#include "hook/HookOptions.h"
#include "hook/HookOutput.h"
#include "hook/HookPaths.h"
#include "hook/HookSettings.h"
#include "hook/HookSpool.h"
#include "hook/HookSystem.h"

#include <highraven/Version.h>

#include <cstdio>

using namespace highraven;

namespace
{

constexpr std::int64_t kSecond = 1000000;
// The whole hand-over, from the connection to the answer.
constexpr std::int64_t kHandOverTime = kSecond / 5;
// At most one start of Reporter a minute, whatever the number of hooks.
constexpr std::int64_t kStartInterval = 60 * kSecond;
// The hooks of an event that is spooled first share 1.5 s, so Reporter is started only before this.
constexpr std::int64_t kHurriedStartTime = kSecond;
// An input this long is not worth a session's time: 100 times the longest one seen.
constexpr std::size_t kInputLimit = 16 * 1024 * 1024;
// Nothing here takes long except an agent that never closes stdin.
constexpr unsigned kLifetimeSeconds = 30;

void complain(const char *what)
{
    std::fprintf(stderr, "highraven-hook: %s\n", what);
}

// The program of the logon entry, when there is one (reporter/ReporterStart.h). Otherwise the
// headless Reporter from the folder the hook is in, and on macOS the version with an icon, which
// alone shows notifications there.
void startReporter(const HookPaths &paths, const HookOptions &options)
{
    std::filesystem::path program = hookReporterToStart(paths.reporterStartFile());
#ifdef __APPLE__
    if (program.empty()) {
        // Installed, the hook is in the same bundle. In the build folder it is beside it.
        const std::filesystem::path folder = hookProgramFolder();
        const std::filesystem::path name = "highraven-reporter-tray";
        for (const auto &place : {folder / name, folder / "highraven-reporter-tray.app" /
                                                     "Contents" / "MacOS" / name}) {
            std::error_code error;
            if (std::filesystem::is_regular_file(place, error)) {
                program = place;
                break;
            }
        }
    }
#endif
    std::vector<std::filesystem::path> arguments;
    if (options.testMode)
        arguments = {"--data", paths.root()};
    if (program.empty()) {
#ifdef _WIN32
        program = hookProgramFolder() / "highraven-reporter.exe";
#else
        program = hookProgramFolder() / "highraven-reporter";
#endif
        arguments.push_back("run");
    }
    if (!hookStartDetached(program, arguments, paths.root()))
        complain("cannot start Reporter");
}

void handOverEvent(const HookOptions &options)
{
    const HookPaths paths(options);
    if (paths.root().empty())
        return;
    const HookSettings settings = HookSettings::read(paths.settingsFile());
    if (!settings.isReadable)
        complain("hook.json cannot be read, so it counts for nothing");
    if (settings.disabled) {
        hookReadInput(kInputLimit); // or the agent could fail to write it
        return;
    }
    const std::int64_t at = hookProcessStart();
    const std::string id = hookRandomId();
    // Before the wait for the input: what started the hook can end at any moment.
    const std::vector<HookProcess> ancestors = hookAncestors();
    const auto input = hookReadInput(kInputLimit);
    if (!input) {
        complain("the input is too long");
        return;
    }
    const std::string_view object = jsonObject(*input); // a part of it, not a copy
    if (object.empty()) {
        complain("the input is not a JSON object");
        return;
    }

    const std::string body = handOverBody(options, id, at, ancestors, object);
    HookSpool spool(paths.spoolFolder(), at, id);
    if (options.spoolFirst)
        spool.write(body);

    const HookEndpoint endpoint = HookEndpoint::read(paths);
    int status = 0;
    // After a crash endpoint.json still names the old port, which any program can have taken since.
    // So nothing is sent unless Reporter's lock says that it runs.
    const HandOverResult result = hookLockIsHeld(paths.reporterLockFile())
                                      ? handOver(endpoint, body, hookNow() + kHandOverTime, &status)
                                      : HandOverResult::NoAnswer;
    if (result == HandOverResult::Taken) {
        if (spool.written())
            spool.remove();
        return;
    }
    if (result == HandOverResult::Refused)
        std::fprintf(stderr, "highraven-hook: Reporter refused an event (status %d)\n", status);

    if (!spool.written() && !spool.write(body))
        complain("cannot write to the spool");
    const bool inTime = !options.spoolFirst || hookNow() - at < kHurriedStartTime;
    if (result == HandOverResult::NoAnswer && !endpoint.stopped && inTime &&
        hookClaim(paths.spoolFolder() / "started", hookNow(), kStartInterval))
        startReporter(paths, options);
    if (inTime)
        spool.trim();
}

} // namespace

void runHook(const std::vector<std::string> &arguments) noexcept
{
    hookIgnoreSignals();
    try {
        const HookOptions options = HookOptions::parse(arguments);
        if (options.version) {
            hookPrintLine(std::string("highraven-hook ") + kVersion);
            return;
        }
        // Reporter's own `claude -p`, which writes a summary, is not a session to watch.
        if (hookVariable("HIGHRAVEN_SUMMARY"))
            return;
        hookEndAfter(kLifetimeSeconds);
        handOverEvent(options);
    } catch (...) {
        // Nobody to tell: stdout is the agent's, and the session goes on.
    }
}
