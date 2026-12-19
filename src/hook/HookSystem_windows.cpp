#include "hook/HookSystem.h"

#include <windows.h>

#include <sddl.h>

#include <array>
#include <cstdlib>
#include <memory>
#include <system_error>

namespace highraven
{

namespace
{

struct HandleCloser {
    void operator()(HANDLE handle) const { CloseHandle(handle); }
};
using Handle = std::unique_ptr<void, HandleCloser>;

// Empty for INVALID_HANDLE_VALUE, which CreateFile gives when it fails.
Handle openFile(const std::filesystem::path &path, DWORD access, DWORD share, DWORD disposition)
{
    const HANDLE file = CreateFileW(path.c_str(), access, share, nullptr, disposition,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    return Handle(file == INVALID_HANDLE_VALUE ? nullptr : file);
}

std::int64_t toMicroseconds(const FILETIME &time)
{
    const std::int64_t ticks =
        (static_cast<std::int64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
    return ticks / 10 - 11644473600000000LL;
}

std::string toUtf8(std::wstring_view text)
{
    const int length = static_cast<int>(text.size());
    const int size =
        WideCharToMultiByte(CP_UTF8, 0, text.data(), length, nullptr, 0, nullptr, nullptr);
    std::string bytes(static_cast<std::size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), length, bytes.data(), size, nullptr, nullptr);
    return bytes;
}

bool writeAll(HANDLE file, std::string_view data)
{
    while (!data.empty()) {
        DWORD written = 0;
        const DWORD part = static_cast<DWORD>(data.size() < (1u << 30) ? data.size() : 1u << 30);
        if (!WriteFile(file, data.data(), part, &written, nullptr) || written == 0)
            return false;
        data.remove_prefix(written);
    }
    return true;
}

// Reads `file` to its end. Goes on past the limit without keeping what it reads, so that whoever
// writes is not cut off.
std::optional<std::string> readAll(HANDLE file, std::size_t limit)
{
    std::string data;
    bool tooLong = false;
    static char buffer[65536];
    DWORD count = 0;
    while (ReadFile(file, buffer, sizeof buffer, &count, nullptr) && count > 0) {
        tooLong = tooLong || data.size() + count > limit;
        if (!tooLong)
            data.append(buffer, count);
    }
    if (tooLong)
        return std::nullopt;
    return data;
}

// A command line that CommandLineToArgvW and the C runtime read back as the same arguments.
void appendQuoted(std::wstring &line, const std::wstring &argument)
{
    if (!line.empty())
        line += L' ';
    line += L'"';
    std::size_t backslashes = 0;
    for (const wchar_t c : argument) {
        if (c == L'\\') {
            ++backslashes;
            continue;
        }
        line.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
        line += c;
        backslashes = 0;
    }
    line.append(backslashes * 2, L'\\');
    line += L'"';
}

std::wstring environmentWithoutSession()
{
    std::wstring block;
    wchar_t *all = GetEnvironmentStringsW();
    for (const wchar_t *entry = all; entry && *entry; entry += wcslen(entry) + 1) {
        const std::wstring_view text = entry;
        // From 1: the entries for each drive's folder start with "=".
        std::string name = toUtf8(text.substr(0, text.find(L'=', 1)));
        for (char &c : name)
            c = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        if (!hookIsSessionVariable(name))
            block.append(text).push_back(L'\0');
    }
    if (all)
        FreeEnvironmentStringsW(all);
    if (block.empty())
        block.push_back(L'\0');
    return block; // and the string's own zero ends it
}

// The desktop shell, Explorer, to be used as a parent; empty in a session without a desktop.
Handle shellProcess()
{
    DWORD id = 0;
    if (const HWND shell = GetShellWindow())
        GetWindowThreadProcessId(shell, &id);
    return Handle(id ? OpenProcess(PROCESS_CREATE_PROCESS, FALSE, id) : nullptr);
}

} // namespace

std::filesystem::path hookHomeFolder()
{
    const wchar_t *profile = _wgetenv(L"USERPROFILE");
    return profile ? std::filesystem::path(profile) : std::filesystem::path();
}

std::filesystem::path hookProgramFolder()
{
    std::wstring name(32768, L'\0');
    const DWORD size = GetModuleFileNameW(nullptr, name.data(), static_cast<DWORD>(name.size()));
    if (size == 0 || size >= name.size())
        return {};
    name.resize(size);
    return std::filesystem::path(name).parent_path();
}

std::optional<std::string> hookVariable(const char *name)
{
    const std::wstring wide(name, name + std::char_traits<char>::length(name));
    const wchar_t *value = _wgetenv(wide.c_str());
    if (!value || !*value)
        return std::nullopt;
    return toUtf8(value);
}

void hookIgnoreSignals() {}

void hookEndAfter(unsigned seconds)
{
    const Handle thread(CreateThread(
        nullptr, 0,
        [](void *milliseconds) -> DWORD {
            Sleep(static_cast<DWORD>(reinterpret_cast<std::uintptr_t>(milliseconds)));
            ExitProcess(0);
        },
        reinterpret_cast<void *>(static_cast<std::uintptr_t>(seconds) * 1000), 0, nullptr));
}

std::optional<std::string> hookReadInput(std::size_t limit)
{
    return readAll(GetStdHandle(STD_INPUT_HANDLE), limit);
}

std::int64_t hookNow()
{
    FILETIME now;
    GetSystemTimePreciseAsFileTime(&now);
    return toMicroseconds(now);
}

std::int64_t hookProcessStart()
{
    FILETIME created, ended, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &ended, &kernel, &user))
        return hookNow();
    return toMicroseconds(created);
}

bool hookMakePrivateFolder(const std::filesystem::path &path)
{
    std::error_code error;
    if (std::filesystem::is_directory(path, error))
        return true;
    if (const std::filesystem::path parent = path.parent_path();
        parent == path || !hookMakePrivateFolder(parent))
        return false;

    // The same access as ensurePrivateFolder() of platform/core gives: the user, SYSTEM and
    // Administrators, inherited by the files.
    HANDLE opened = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &opened))
        return false;
    const Handle token(opened);
    alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> buffer;
    DWORD size = 0;
    wchar_t *user = nullptr;
    if (!GetTokenInformation(token.get(), TokenUser, buffer.data(),
                             static_cast<DWORD>(buffer.size()), &size) ||
        !ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER *>(buffer.data())->User.Sid, &user))
        return false;
    const std::wstring list =
        std::wstring(L"D:P(A;OICI;FA;;;") + user + L")(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";
    LocalFree(user);
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(list.c_str(), SDDL_REVISION_1,
                                                              &descriptor, nullptr))
        return false;
    SECURITY_ATTRIBUTES attributes{sizeof(attributes), descriptor, FALSE};
    const bool made =
        CreateDirectoryW(path.c_str(), &attributes) || GetLastError() == ERROR_ALREADY_EXISTS;
    LocalFree(descriptor);
    return made;
}

bool hookWriteFile(const std::filesystem::path &path, std::string_view data)
{
    Handle file = openFile(path, GENERIC_WRITE, FILE_SHARE_READ, CREATE_NEW);
    if (!file)
        return false;
    const bool written = writeAll(file.get(), data);
    file.reset();
    if (!written)
        DeleteFileW(path.c_str());
    return written;
}

std::optional<std::string> hookReadFile(const std::filesystem::path &path, std::size_t limit)
{
    const Handle file = openFile(
        path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING);
    if (!file)
        return std::nullopt;
    return readAll(file.get(), limit);
}

bool hookLockIsHeld(const std::filesystem::path &path)
{
    const Handle file = openFile(
        path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, OPEN_EXISTING);
    if (!file)
        return false;
    // Shared, so that hooks never take each other for Reporter.
    OVERLAPPED where = {};
    if (!LockFileEx(file.get(), LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &where))
        return GetLastError() == ERROR_LOCK_VIOLATION || GetLastError() == ERROR_IO_PENDING;
    UnlockFileEx(file.get(), 0, 1, 0, &where); // now, and not when the system gets to it
    return false;
}

bool hookClaim(const std::filesystem::path &path, std::int64_t now, std::int64_t interval)
{
    // Opened for this process alone, which is the lock.
    const Handle file = openFile(path, GENERIC_READ | GENERIC_WRITE, 0, OPEN_ALWAYS);
    if (!file)
        return false;
    char text[32] = {};
    DWORD size = 0;
    if (!ReadFile(file.get(), text, sizeof text - 1, &size, nullptr))
        return false;
    const std::int64_t last = std::strtoll(text, nullptr, 10);
    // A time in the future comes from a clock that was set back.
    if (last > 0 && last <= now && now - last < interval)
        return false;
    return SetFilePointer(file.get(), 0, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER &&
           SetEndOfFile(file.get()) && writeAll(file.get(), std::to_string(now));
}

// With the desktop shell as its parent the program is in neither the hook's job nor its process
// tree, which Claude Code both ends with the session (docs/platforms.md).
bool hookStartDetached(const std::filesystem::path &program,
                       const std::vector<std::filesystem::path> &arguments,
                       const std::filesystem::path &folder)
{
    std::wstring line;
    appendQuoted(line, program.native());
    for (const std::filesystem::path &argument : arguments)
        appendQuoted(line, argument.native());
    std::wstring environment = environmentWithoutSession();

    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES; // and none of the three given
    DWORD flags = DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_UNICODE_ENVIRONMENT |
                  EXTENDED_STARTUPINFO_PRESENT;

    const Handle parent = shellProcess();
    HANDLE parentValue = parent.get();
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> memory(size);
    const auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
    if (!InitializeProcThreadAttributeList(list, 1, 0, &size))
        return false;
    if (parent)
        UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS, &parentValue,
                                  sizeof parentValue, nullptr, nullptr);
    startup.lpAttributeList = list;

    PROCESS_INFORMATION process = {};
    const BOOL started =
        CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, flags,
                       environment.data(), folder.c_str(), &startup.StartupInfo, &process);
    DeleteProcThreadAttributeList(list);
    if (!started)
        return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

} // namespace highraven
