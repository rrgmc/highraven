#pragma once

#include "hook/HookAncestors.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace highraven
{

class HookPaths;
struct HookOptions;

// What the running Reporter says of itself in endpoint.json.
struct HookEndpoint {
    std::uint16_t port = 0; // 0 when it does not run
    std::string token;
    bool stopped = false; // on purpose: hooks do not start it again

    static HookEndpoint read(const HookPaths &paths);
};

// The program that start.json names (reporter/ReporterStart.h). Empty when there is none, or it is
// not there any more.
std::filesystem::path hookReporterToStart(const std::filesystem::path &file);

// The body of the request, which is also the content of a spool file (docs/reporter.md, "The
// hand-over"). `ancestors` are the processes above the hook, the nearest first, and `input` is the
// agent's JSON, put in unchanged.
std::string handOverBody(const HookOptions &options, const std::string &id, std::int64_t at,
                         const std::vector<HookProcess> &ancestors, std::string_view input);

// "2026-12-18T10:30:00.123456Z"
std::string isoTime(std::int64_t microseconds);

enum class HandOverResult {
    Taken,    // Reporter answered 202
    NoAnswer, // it does not run, or took too long
    Refused   // it answered something else
};

// Posts `body` to Reporter. The whole of it ends at `deadline` (hookNow()'s clock). `status` is
// what Reporter answered, or 0.
HandOverResult handOver(const HookEndpoint &endpoint, std::string_view body, std::int64_t deadline,
                        int *status);

} // namespace highraven
