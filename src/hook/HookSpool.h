#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace highraven
{

// How much the spool holds before the oldest events go: some hours of work on a busy machine, in
// which Reporter was stopped on purpose.
constexpr std::uint64_t kSpoolLimit = 256ull * 1024 * 1024;

// The name of an event's spool file: its time with leading zeros, so that a plain sort gives the
// order the events came in, and its ID. Reporter reads both from it (reporter/Spool.h).
std::string spoolFileName(std::int64_t at, const std::string &id);

// This event's file in the spool folder.
class HookSpool
{
public:
    HookSpool(const std::filesystem::path &folder, std::int64_t at, const std::string &id);

    // Writes it under another name and renames it, so that Reporter never sees half of one.
    bool write(std::string_view body);
    bool written() const { return m_written; }
    void remove();
    // Deletes the oldest files while the folder holds more than `limit` bytes, but never this one.
    void trim(std::uint64_t limit = kSpoolLimit) const;

private:
    std::filesystem::path m_folder;
    std::filesystem::path m_file;
    bool m_written = false;
};

} // namespace highraven
