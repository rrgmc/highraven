#include "platform/core/SystemChanges.h"
#include "platform/terminal/Terminal.h"
#include "platform/terminal/TerminalTab.h"

#include <QList>

#include <windows.h>

#include <objbase.h>
#include <oleauto.h>

#include <uiautomation.h>
#include <wrl/client.h>

#include <vector>

namespace highraven
{

using Microsoft::WRL::ComPtr;
using namespace Qt::StringLiterals;

namespace
{

// For each question to the terminal's window.
constexpr DWORD kAnswerMs = 2000;
constexpr int kFrontMs = 1000;
constexpr DWORD kPauseMs = 20;

QString classOf(HWND window)
{
    wchar_t name[256];
    return QString::fromWCharArray(name, GetClassNameW(window, name, 256));
}

// This process as a member of another one's console, for a moment.
class JoinedConsole
{
public:
    explicit JoinedConsole(DWORD process)
    {
        FreeConsole();
        m_error = AttachConsole(process) ? ERROR_SUCCESS : GetLastError();
    }
    ~JoinedConsole()
    {
        if (m_error == ERROR_SUCCESS)
            FreeConsole();
    }
    Q_DISABLE_COPY_MOVE(JoinedConsole)

    DWORD error() const { return m_error; }
    static HWND window() { return GetConsoleWindow(); }
    static QString title()
    {
        wchar_t text[1024];
        const DWORD size = GetConsoleTitleW(text, 1024);
        return size == 0 ? QString() : QString::fromWCharArray(text);
    }

private:
    DWORD m_error = ERROR_SUCCESS;
};

// What a terminal of its own window gives each console instead of one: an unseen window, which
// belongs to the terminal's.
const QString kUnseenWindow = u"PseudoConsoleWindow"_s;

// The titles of the other consoles in the terminal's window. Nothing when one cannot be read.
std::optional<QStringList> titlesBeside(HWND console, HWND terminal)
{
    struct Search {
        HWND console;
        HWND terminal;
        std::vector<DWORD> processes;
    } search{console, terminal, {}};
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            auto &search = *reinterpret_cast<Search *>(data);
            if (window != search.console && classOf(window) == kUnseenWindow &&
                GetAncestor(window, GA_ROOTOWNER) == search.terminal) {
                // Not the program that made it, but one that runs in this console.
                DWORD process = 0;
                GetWindowThreadProcessId(window, &process);
                search.processes.push_back(process);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    QStringList titles;
    for (const DWORD process : search.processes) {
        const JoinedConsole joined(process);
        if (joined.error() != ERROR_SUCCESS)
            return std::nullopt;
        titles.append(JoinedConsole::title());
    }
    return titles;
}

// The tabs of a window, as Windows tells them to screen readers.
class Tabs
{
public:
    explicit Tabs(HWND window)
    {
        ComPtr<IUIAutomation2> automation;
        ComPtr<IUIAutomationElement> root;
        ComPtr<IUIAutomationCondition> isTab;
        VARIANT type;
        type.vt = VT_I4;
        type.lVal = UIA_TabItemControlTypeId;
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&automation))) ||
            FAILED(automation->put_ConnectionTimeout(kAnswerMs)) ||
            FAILED(automation->put_TransactionTimeout(kAnswerMs)) ||
            FAILED(automation->ElementFromHandle(window, &root)) || !root ||
            FAILED(automation->CreatePropertyCondition(UIA_ControlTypePropertyId, type, &isTab)) ||
            FAILED(root->FindAll(TreeScope_Descendants, isTab.Get(), &m_tabs)))
            m_tabs.Reset();
    }

    QStringList names() const
    {
        QStringList names;
        int count = 0;
        if (m_tabs)
            m_tabs->get_Length(&count);
        for (int i = 0; i < count; ++i) {
            BSTR name = nullptr;
            const auto tab = at(i);
            if (tab && SUCCEEDED(tab->get_CurrentName(&name)))
                names.append(QString::fromWCharArray(name));
            else
                names.append(QString()); // so that the others keep their places
            SysFreeString(name);
        }
        return names;
    }

    // Whether it is selected then.
    bool select(int index) const
    {
        const auto tab = at(index);
        ComPtr<IUIAutomationSelectionItemPattern> item;
        BOOL isSelected = FALSE;
        return tab &&
               SUCCEEDED(
                   tab->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&item))) &&
               item && SUCCEEDED(item->Select()) &&
               SUCCEEDED(item->get_CurrentIsSelected(&isSelected)) && isSelected;
    }

private:
    ComPtr<IUIAutomationElement> at(int index) const
    {
        ComPtr<IUIAutomationElement> tab;
        if (FAILED(m_tabs->GetElement(index, &tab)))
            tab.Reset();
        return tab;
    }

    ComPtr<IUIAutomationElementArray> m_tabs;
};

// Selects the tab of the console with this title. Gives why not, or nothing.
QString selectTab(HWND console, const QString &title, HWND terminal)
{
    const auto others = titlesBeside(console, terminal);
    const Tabs tabs(terminal);
    const QStringList names = tabs.names();
    // A window without a row of tabs, or with a single one, which can have several panes.
    if (names.size() == 1 || (names.isEmpty() && others && others->isEmpty()))
        return {};
    if (names.isEmpty())
        return u"its tabs could not be read"_s;
    const auto tab = others ? tabOfTitle(title, *others, names) : std::nullopt;
    if (!tab) {
        return title.trimmed().isEmpty()
                   ? u"the session's terminal has no title to find its tab by"_s
                   : u"no tab, or more than one, can be the one titled \"%1\""_s.arg(title);
    }
    return tabs.select(int(*tab)) ? QString() : u"its tab could not be selected"_s;
}

bool bringToFront(HWND window)
{
    // Not ShowWindow(), which waits for the other program.
    if (IsIconic(window) || !IsWindowVisible(window))
        ShowWindowAsync(window, SW_RESTORE);
    SetForegroundWindow(window);
    for (int waited = 0; waited < kFrontMs; waited += int(kPauseMs)) {
        if (GetForegroundWindow() == window && !IsIconic(window))
            return true;
        Sleep(kPauseMs);
    }
    return false;
}

ShownTerminal nothing(const QString &why)
{
    return {ShownTerminal::What::Nothing, why};
}

} // namespace

ShownTerminal showTerminal(const ProcessIdentity &process)
{
    if (!maySetUpSystem())
        return nothing(u"this copy leaves the desktop alone"_s);
    HWND console = nullptr;
    QString title;
    {
        const JoinedConsole joined(static_cast<DWORD>(process.id));
        // Only now: while this one is in the console of the process, no other gets its ID and that
        // console.
        const ProcessState state = stateOf(process);
        if (state == ProcessState::Gone)
            return nothing(u"the session's process has ended"_s);
        if (state != ProcessState::Running || joined.error() == ERROR_ACCESS_DENIED)
            return nothing(u"the session runs as an administrator, or as another user"_s);
        if (joined.error() != ERROR_SUCCESS)
            return nothing(u"the session does not run in a terminal"_s);
        console = JoinedConsole::window();
        title = JoinedConsole::title();
    }
    const HWND window = console ? GetAncestor(console, GA_ROOTOWNER) : nullptr;
    // A program such as an editor gives its consoles no window that leads to its own.
    if (!window || classOf(window) == kUnseenWindow)
        return nothing(u"the session's terminal has no window that can be found"_s);
    QString why;
    // One that is not in another window is the terminal itself, with nothing to choose in it.
    if (window != console) {
        const HRESULT started = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        why = selectTab(console, title, window);
        if (SUCCEEDED(started))
            CoUninitialize();
    }
    if (!bringToFront(window))
        return nothing(u"Windows did not let the terminal come to the front"_s);
    return why.isEmpty() ? ShownTerminal{ShownTerminal::What::Tab}
                         : ShownTerminal{ShownTerminal::What::Window, why};
}

} // namespace highraven
