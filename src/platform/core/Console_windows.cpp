#include "platform/core/Console.h"

#include <windows.h>

#include <shellapi.h>

namespace highraven
{

namespace
{

// What the program was started with: handles, or nullptr where there is nothing to write to. Looked
// up once, since borrowing a console replaces them, and giving it back leaves them invalid.
struct StandardHandles {
    HANDLE out = lookUp(STD_OUTPUT_HANDLE);
    HANDLE error = lookUp(STD_ERROR_HANDLE);

    static HANDLE lookUp(DWORD stream)
    {
        const HANDLE handle = GetStdHandle(stream);
        return handle != INVALID_HANDLE_VALUE && GetFileType(handle) != FILE_TYPE_UNKNOWN ? handle
                                                                                          : nullptr;
    }
};

const StandardHandles &standardHandles()
{
    static const StandardHandles handles;
    return handles;
}

void writeTo(HANDLE handle, const QString &line)
{
    const QString text = line + QStringLiteral("\r\n");
    DWORD mode = 0;
    DWORD written = 0;
    if (GetConsoleMode(handle, &mode)) {
        WriteConsoleW(handle, text.utf16(), static_cast<DWORD>(text.size()), &written, nullptr);
    } else {
        const QByteArray bytes = text.toUtf8();
        WriteFile(handle, bytes.constData(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    }
}

void print(HANDLE handle, const QString &line)
{
    if (handle) {
        writeTo(handle, line);
        return;
    }
    // A program without a console, started from a terminal: borrow the terminal's for this line
    // only. Staying attached would end the program when the terminal closes.
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    const HANDLE console =
        CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                    nullptr, OPEN_EXISTING, 0, nullptr);
    if (console != INVALID_HANDLE_VALUE) {
        writeTo(console, line);
        CloseHandle(console);
    }
    FreeConsole();
}

// Has a console take ANSI codes while this lives. It may be shared with a shell that does not
// expect them.
class TerminalCodes
{
public:
    explicit TerminalCodes(HANDLE console) : m_console(console)
    {
        m_areTaken = console && GetConsoleMode(console, &m_before) &&
                     SetConsoleMode(console, m_before | ENABLE_PROCESSED_OUTPUT |
                                                 ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    ~TerminalCodes()
    {
        if (m_areTaken)
            SetConsoleMode(m_console, m_before);
    }
    Q_DISABLE_COPY_MOVE(TerminalCodes)

    bool areTaken() const { return m_areTaken; }

private:
    HANDLE m_console;
    DWORD m_before = 0;
    bool m_areTaken = false;
};

} // namespace

QStringList programArguments(int, char *[])
{
    // argv is in the system's old code page, which loses characters.
    QStringList arguments;
    int count = 0;
    if (wchar_t **wide = CommandLineToArgvW(GetCommandLineW(), &count)) {
        for (int i = 0; i < count; ++i)
            arguments.append(QString::fromWCharArray(wide[i]));
        LocalFree(wide);
    }
    return arguments;
}

void printLine(const QString &line)
{
    print(standardHandles().out, line);
}

void printErrorLine(const QString &line)
{
    print(standardHandles().error, line);
}

std::optional<int> terminalColumns()
{
    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (!TerminalCodes(standardHandles().out).areTaken() ||
        !GetConsoleScreenBufferInfo(standardHandles().out, &info))
        return std::nullopt;
    return info.srWindow.Right - info.srWindow.Left + 1;
}

void printTerminalLines(const QStringList &lines)
{
    const TerminalCodes codes(standardHandles().out);
    for (const QString &line : lines)
        printLine(line);
}

} // namespace highraven
