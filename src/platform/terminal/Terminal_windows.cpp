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

// Tells a console from every other one, also from a later one: its window, with a program that runs
// in it and when that was started.
QString idOf(HWND console)
{
    DWORD process = 0;
    GetWindowThreadProcessId(console, &process);
    const QString started = process == 0 ? QString() : lookAtProcess(process).started;
    return started.isEmpty() ? QString()
                             : u"%1 %2 %3"_s.arg(quintptr(console)).arg(process).arg(started);
}

// The other consoles in the terminal's window. Nothing when the title of one cannot be read.
std::optional<QList<TitledConsole>> consolesBeside(HWND console, HWND terminal)
{
    struct Search {
        HWND console;
        HWND terminal;
        std::vector<HWND> windows;
    } search{console, terminal, {}};
    EnumWindows(
        [](HWND window, LPARAM data) -> BOOL {
            auto &search = *reinterpret_cast<Search *>(data);
            if (window != search.console && classOf(window) == kUnseenWindow &&
                GetAncestor(window, GA_ROOTOWNER) == search.terminal)
                search.windows.push_back(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    QList<TitledConsole> consoles;
    for (const HWND window : search.windows) {
        // Not the program that made it, but one that runs in this console.
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        const QString id = idOf(window); // before this program is one of those in it
        const JoinedConsole joined(process);
        if (joined.error() != ERROR_SUCCESS)
            return std::nullopt;
        consoles.append({id, JoinedConsole::title()});
    }
    return consoles;
}

// The tabs of a window, as Windows tells them to screen readers.
class Tabs
{
public:
    explicit Tabs(HWND window) : m_window(window)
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

    QList<NamedTab> list() const
    {
        QList<NamedTab> tabs;
        int count = 0;
        if (m_tabs)
            m_tabs->get_Length(&count);
        for (int i = 0; i < count; ++i) {
            BSTR name = nullptr;
            const auto tab = at(i);
            if (tab && SUCCEEDED(tab->get_CurrentName(&name)))
                tabs.append({idOf(tab.Get()), QString::fromWCharArray(name)});
            else
                tabs.append(NamedTab()); // so that the others keep their places
            SysFreeString(name);
        }
        return tabs;
    }

    // Whether it is selected then. One that is already stays as it is: selecting it again would
    // take the keyboard from the terminal to the row of tabs.
    bool select(int index) const
    {
        const auto tab = at(index);
        ComPtr<IUIAutomationSelectionItemPattern> item;
        BOOL isSelected = FALSE;
        if (!tab ||
            FAILED(tab->GetCurrentPatternAs(UIA_SelectionItemPatternId, IID_PPV_ARGS(&item))) ||
            !item)
            return false;
        if (SUCCEEDED(item->get_CurrentIsSelected(&isSelected)) && isSelected)
            return true;
        return SUCCEEDED(item->Select()) && SUCCEEDED(item->get_CurrentIsSelected(&isSelected)) &&
               isSelected;
    }

private:
    // Windows' own number for it, which it keeps while it is open in this window.
    QString idOf(IUIAutomationElement *tab) const
    {
        SAFEARRAY *numbers = nullptr;
        if (FAILED(tab->GetRuntimeId(&numbers)) || !numbers)
            return {};
        QStringList parts;
        LONG first = 0;
        LONG last = -1;
        if (SUCCEEDED(SafeArrayGetLBound(numbers, 1, &first)) &&
            SUCCEEDED(SafeArrayGetUBound(numbers, 1, &last))) {
            for (LONG i = first; i <= last; ++i) {
                int number = 0;
                if (FAILED(SafeArrayGetElement(numbers, &i, &number))) {
                    parts.clear();
                    break;
                }
                parts.append(QString::number(number));
            }
        }
        SafeArrayDestroy(numbers);
        return parts.isEmpty() ? QString()
                               : u"%1 %2"_s.arg(quintptr(m_window)).arg(parts.join(u'.'));
    }

    ComPtr<IUIAutomationElement> at(int index) const
    {
        ComPtr<IUIAutomationElement> tab;
        if (FAILED(m_tabs->GetElement(index, &tab)))
            tab.Reset();
        return tab;
    }

    HWND m_window;
    ComPtr<IUIAutomationElementArray> m_tabs;
};

// Selects the tab of the console with this title. Gives why not, or nothing.
QString selectTab(HWND console, const QString &title, HWND terminal, const QString &tabsFile)
{
    const auto others = consolesBeside(console, terminal);
    const Tabs tabs(terminal);
    const QList<NamedTab> list = tabs.list();
    // A window without a row of tabs, or with a single one, which can have several panes.
    if (list.size() == 1 || (list.isEmpty() && others && others->isEmpty()))
        return {};
    if (list.isEmpty())
        return u"its tabs could not be read"_s;
    TabMemory memory = TabMemory::load(tabsFile);
    const auto tab = findTab({idOf(console), title}, others, list, memory);
    if (!memory.save(tabsFile))
        qWarning("terminal: the tabs that were found could not be kept");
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

ShownTerminal showTerminal(const ProcessIdentity &process, const QString &tabsFile)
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
        why = selectTab(console, title, window, tabsFile);
        if (SUCCEEDED(started))
            CoUninitialize();
    }
    if (!bringToFront(window))
        return nothing(u"Windows did not let the terminal come to the front"_s);
    return why.isEmpty() ? ShownTerminal{ShownTerminal::What::Tab}
                         : ShownTerminal{ShownTerminal::What::Window, why};
}

} // namespace highraven
