#include "hook/HookSpool.h"

#include "hook/HookSystem.h"

#include <algorithm>
#include <cstdio>
#include <system_error>
#include <vector>

namespace highraven
{

std::string spoolFileName(std::int64_t at, const std::string &id)
{
    char time[24];
    std::snprintf(time, sizeof time, "%020lld", static_cast<long long>(at));
    return time + ('-' + id) + ".json";
}

HookSpool::HookSpool(const std::filesystem::path &folder, std::int64_t at, const std::string &id)
    : m_folder(folder), m_file(folder / spoolFileName(at, id))
{
}

bool HookSpool::write(std::string_view body)
{
    std::filesystem::path unfinished = m_file;
    unfinished += ".tmp";
    if (!hookMakePrivateFolder(m_folder) || !hookWriteFile(unfinished, body))
        return false;
    std::error_code error;
    std::filesystem::rename(unfinished, m_file, error);
    m_written = !error;
    return m_written;
}

void HookSpool::remove()
{
    std::error_code error;
    std::filesystem::remove(m_file, error); // Reporter may have been faster
    m_written = false;
}

void HookSpool::trim(std::uint64_t limit) const
{
    struct File {
        std::filesystem::path path;
        std::uint64_t size;
    };
    std::vector<File> files;
    std::uint64_t total = 0;
    std::error_code error;
    std::filesystem::directory_iterator entry(m_folder, error);
    for (; !error && entry != std::filesystem::directory_iterator(); entry.increment(error)) {
        std::error_code gone;
        const std::uint64_t size = entry->file_size(gone);
        // Only events: the folder also holds the time of the last start.
        if (gone ||
            entry->path().filename().native().find('-') == std::filesystem::path::string_type::npos)
            continue;
        files.push_back({entry->path(), size});
        total += size;
    }
    if (total <= limit)
        return;
    std::sort(files.begin(), files.end(),
              [](const File &a, const File &b) { return a.path < b.path; });
    for (const File &file : files) {
        if (total <= limit)
            return;
        if (file.path == m_file)
            continue;
        std::error_code failed;
        std::filesystem::remove(file.path, failed);
        total -= file.size;
    }
}

} // namespace highraven
