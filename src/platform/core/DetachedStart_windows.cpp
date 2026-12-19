#include "platform/core/DetachedStart.h"

#include "platform/core/SessionVariables.h"

#include <QDir>

#include <windows.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace highraven
{

namespace
{

// Quoted as the C runtime reads a command line.
void appendQuoted(std::wstring &line, const QString &argument)
{
    if (!line.empty())
        line += L' ';
    line += L'"';
    std::size_t slashes = 0;
    for (const wchar_t c : argument.toStdWString()) {
        if (c == L'\\') {
            ++slashes;
            continue;
        }
        line.append(c == L'"' ? 2 * slashes + 1 : slashes, L'\\');
        line += c;
        slashes = 0;
    }
    line.append(2 * slashes, L'\\');
    line += L'"';
}

// Names and values, each ended by a zero, in the order that the system wants, and one more zero.
std::wstring environmentBlock()
{
    const QProcessEnvironment environment = environmentWithoutSession();
    QStringList names = environment.keys();
    std::sort(names.begin(), names.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    std::wstring block;
    for (const QString &name : std::as_const(names)) {
        block += (name + u'=' + environment.value(name)).toStdWString();
        block += L'\0';
    }
    block += L'\0';
    return block;
}

HANDLE shellProcess()
{
    DWORD id = 0;
    if (const HWND shell = GetShellWindow())
        GetWindowThreadProcessId(shell, &id);
    return id ? OpenProcess(PROCESS_CREATE_PROCESS, FALSE, id) : nullptr;
}

} // namespace

bool startDetached(const QString &program, const QStringList &arguments, const QString &folder,
                   QString *error)
{
    const std::wstring file = QDir::toNativeSeparators(program).toStdWString();
    const std::wstring where = QDir::toNativeSeparators(folder).toStdWString();
    std::wstring line;
    appendQuoted(line, QDir::toNativeSeparators(program));
    for (const QString &argument : arguments)
        appendQuoted(line, argument);
    std::wstring environment = environmentBlock();

    STARTUPINFOEXW startup = {};
    startup.StartupInfo.cb = sizeof startup;
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES; // and none of the three given
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> memory(size);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
    if (!InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size)) {
        if (error)
            *error = qt_error_string(static_cast<int>(GetLastError()));
        return false;
    }
    HANDLE parent = shellProcess(); // none without a desktop, such as over ssh
    if (parent)
        UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PARENT_PROCESS,
                                  &parent, sizeof parent, nullptr, nullptr);

    PROCESS_INFORMATION process = {};
    const BOOL started =
        CreateProcessW(file.c_str(), line.data(), nullptr, nullptr, FALSE,
                       DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP | CREATE_UNICODE_ENVIRONMENT |
                           EXTENDED_STARTUPINFO_PRESENT,
                       environment.data(), where.c_str(), &startup.StartupInfo, &process);
    if (!started && error)
        *error = qt_error_string(static_cast<int>(GetLastError()));
    DeleteProcThreadAttributeList(startup.lpAttributeList);
    if (parent)
        CloseHandle(parent);
    if (!started)
        return false;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

} // namespace highraven
