// Copied from src/ui/Desktop_win.cpp of rrapps, the author's own and not public, and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/rrapps.txt
#include "platform/gui/Desktop.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QWindow>

#include <dwmapi.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <windows.h>
#include <wrl/client.h>

namespace
{

using Microsoft::WRL::ComPtr;

// --- Virtual desktops --------------------------------------------------------------------------
// A window hidden to the tray keeps the virtual desktop it was on, so showing it again from
// another desktop would leave it, and the dialogs it opens, out of sight there.

ComPtr<IVirtualDesktopManager> desktopManager()
{
    ComPtr<IVirtualDesktopManager> manager;
    if (FAILED(CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&manager))))
        return nullptr;
    return manager;
}

bool desktopOf(IVirtualDesktopManager *manager, HWND hwnd, GUID *id)
{
    return hwnd && SUCCEEDED(manager->GetWindowDesktopId(hwnd, id)) && !IsEqualGUID(*id, GUID_NULL);
}

bool isOwnWindow(HWND hwnd)
{
    DWORD process = 0;
    GetWindowThreadProcessId(hwnd, &process);
    return process == GetCurrentProcessId();
}

// A visible, uncloaked window of another application on the current desktop, and its desktop.
bool currentDesktopOf(IVirtualDesktopManager *manager, HWND hwnd, GUID *id)
{
    if (!hwnd || isOwnWindow(hwnd) || !IsWindowVisible(hwnd))
        return false;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked)
        return false;
    BOOL onCurrent = FALSE;
    return SUCCEEDED(manager->IsWindowOnCurrentVirtualDesktop(hwnd, &onCurrent)) && onCurrent &&
           desktopOf(manager, hwnd, id);
}

struct Search {
    IVirtualDesktopManager *manager;
    GUID id;
    bool found = false;
};

BOOL CALLBACK searchWindow(HWND hwnd, LPARAM param)
{
    auto *search = reinterpret_cast<Search *>(param);
    search->found = currentDesktopOf(search->manager, hwnd, &search->id);
    return !search->found;
}

// Windows puts a new window on the current desktop. Used on a desktop with no other window.
bool probeCurrentDesktop(IVirtualDesktopManager *manager, GUID *id)
{
    const HWND probe = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED,
                                       L"STATIC", L"", WS_POPUP, -32000, -32000, 1, 1, nullptr,
                                       nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!probe)
        return false;
    SetLayeredWindowAttributes(probe, 0, 0, LWA_ALPHA);
    ShowWindow(probe, SW_SHOWNOACTIVATE);
    const bool found = desktopOf(manager, probe, id);
    DestroyWindow(probe);
    return found;
}

// Windows shows every virtual desktop on all monitors at once, so there is one current desktop.
// It is read from another application's window on it: the foreground window, else the topmost
// visible one, else a window made for the purpose.
bool currentDesktop(IVirtualDesktopManager *manager, GUID *id)
{
    if (currentDesktopOf(manager, GetForegroundWindow(), id))
        return true;
    Search search{manager, {}};
    EnumWindows(searchWindow, reinterpret_cast<LPARAM>(&search));
    if (search.found) {
        *id = search.id;
        return true;
    }
    return probeCurrentDesktop(manager, id);
}

// Moves `window` to `target` and, when it moved and shows, activates it there.
void moveTo(IVirtualDesktopManager *manager, QWidget *window, const GUID &target)
{
    const auto hwnd = reinterpret_cast<HWND>(window->winId());
    GUID current;
    if (desktopOf(manager, hwnd, &current) && IsEqualGUID(current, target))
        return;
    if (SUCCEEDED(manager->MoveWindowToDesktop(hwnd, target)) && window->isVisible()) {
        window->raise();
        window->activateWindow();
    }
}

// --- Dialogs -----------------------------------------------------------------------------------

// Marks a dialog this filter placed, until it hides.
constexpr char placedProperty[] = "highraven_placedOnWindowScreen";

// Qt centers a dialog on its parent window, then keeps it inside the screen it has on record for
// that window. That record can be stale: a window created while Windows reported one screen, as
// at sign-in before a monitor wakes, keeps the wrong one, and the dialog opens on another
// monitor. Placed here on the Show event, before Qt's own placement and before the native window
// appears, so the move is never seen.
void placeOnWindowScreen(QDialog *dialog)
{
    // A dialog that placed itself is left where it is.
    if (!dialog->isWindow() || dialog->testAttribute(Qt::WA_Moved) || !dialog->parentWidget())
        return;
    const QWidget *owner = dialog->parentWidget()->window();
    if (!owner->isVisible() || owner->isMinimized())
        return;
    // When Qt's record is right, its own placement is right too.
    QScreen *screen = QGuiApplication::screenAt(owner->frameGeometry().center());
    if (!screen || screen == owner->screen())
        return;
    const QRect window = owner->frameGeometry();
    const QRect inner = owner->geometry();
    // The dialog has no frame before its first show; its window's frame is the closest guess.
    const QMargins frame(inner.left() - window.left(), inner.top() - window.top(),
                         window.right() - inner.right(), window.bottom() - inner.bottom());
    if (QWindow *handle = dialog->windowHandle())
        handle->setScreen(screen);
    // move() sets WA_Moved, so QDialog::showEvent leaves the place alone.
    dialog->move(highraven::desktop::centeredOnWindow(window, dialog->size(), frame,
                                                      screen->availableGeometry()));
    dialog->setProperty(placedProperty, true);
}

// Puts a dialog on its window's virtual desktop once it is visible: Windows assigns a window
// to a desktop only then, after the Show event.
void keepOnOwnerDesktop(QDialog *dialog)
{
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        return;
    QTimer::singleShot(0, dialog, [child = QPointer<QDialog>(dialog)] {
        if (!child || !child->isVisible() || !child->parentWidget())
            return;
        const auto manager = desktopManager();
        GUID target;
        const auto owner = reinterpret_cast<HWND>(child->parentWidget()->window()->winId());
        if (manager && desktopOf(manager.Get(), owner, &target))
            moveTo(manager.Get(), child, target);
    });
}

class DialogFilter : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *dialog = qobject_cast<QDialog *>(watched);
        if (!dialog)
            return false;
        if (event->type() == QEvent::Show && !event->spontaneous()) {
            placeOnWindowScreen(dialog);
            if (dialog->isWindow() && dialog->parentWidget())
                keepOnOwnerDesktop(dialog);
        } else if (event->type() == QEvent::Hide && dialog->property(placedProperty).toBool()) {
            // As Qt does after its own placement, so the next show places the dialog again.
            dialog->setAttribute(Qt::WA_Moved, false);
            dialog->setProperty(placedProperty, QVariant());
        }
        return false;
    }
};

} // namespace

namespace highraven::desktop
{

void install()
{
    qApp->installEventFilter(new DialogFilter(qApp));
}

void bringToCurrentDesktop(QWidget *window)
{
    // The offscreen platform of the tests has no real window behind winId().
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        return;
    const auto manager = desktopManager();
    GUID target;
    if (manager && currentDesktop(manager.Get(), &target))
        moveTo(manager.Get(), window, target);
}

void followToCurrentSpace(QWidget * /*window*/) {}

void changeStaysOnTop(QWidget *window, bool isOnTop)
{
    // The offscreen platform of the tests has no real window behind winId().
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        return;
    // The dialogs that the window owns go with it.
    SetWindowPos(reinterpret_cast<HWND>(window->winId()), isOnTop ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void setTitleBarColor(QWidget *window, const QColor &color, const QColor &text)
{
    if (QGuiApplication::platformName() != QLatin1String("windows") ||
        !window->testAttribute(Qt::WA_WState_Created))
        return;
    // DWMWA_CAPTION_COLOR, DWMWA_TEXT_COLOR and DWMWA_COLOR_DEFAULT, which only the SDK of Windows
    // 11 names. Older systems refuse them, without harm.
    constexpr DWORD kCaption = 35;
    constexpr DWORD kText = 36;
    constexpr COLORREF kOfSystem = 0xFFFFFFFF;
    const auto set = [hwnd = reinterpret_cast<HWND>(window->winId())](DWORD part,
                                                                      const QColor &chosen) {
        const COLORREF value =
            chosen.isValid() ? RGB(chosen.red(), chosen.green(), chosen.blue()) : kOfSystem;
        DwmSetWindowAttribute(hwnd, part, &value, sizeof value);
    };
    set(kCaption, color);
    set(kText, color.isValid() ? text : QColor());
}

bool canStayOnTop()
{
    return true;
}

bool isInFront()
{
    if (QGuiApplication::platformName() != QLatin1String("windows"))
        return QApplication::activeWindow() != nullptr;
    return isOwnWindow(GetForegroundWindow());
}

bool tellsBeforeMinimizing()
{
    // The offscreen platform of the tests has no such messages.
    return QGuiApplication::platformName() == QLatin1String("windows");
}

bool asksToMinimize(const QByteArray &eventType, const void *message)
{
    if (eventType != "windows_generic_MSG")
        return false;
    const auto *msg = static_cast<const MSG *>(message);
    // The system uses the last four bits of the command itself.
    return msg->message == WM_SYSCOMMAND && (msg->wParam & 0xFFF0) == SC_MINIMIZE;
}

void setInDock(bool /*isThere*/) {}

void setDockCounts(int /*left*/, int /*right*/) {}

void whenAppHides(QObject * /*context*/, std::function<void(bool isHidden)> /*changed*/) {}

void whenReopened(std::function<void()> /*show*/) {}

bool macLook()
{
    return false;
}

void zoom(QWidget * /*window*/) {}

void bringAllToFront() {}

bool systemIsDark()
{
    DWORD light = 1;
    DWORD size = sizeof(light);
    const LSTATUS status = RegGetValueW(
        HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size);
    return status == ERROR_SUCCESS && light == 0;
}

bool wantsLessMotion()
{
    BOOL animates = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animates, 0) && !animates;
}

bool hasProgramFor(const QString &scheme)
{
    // Not ASSOCSTR_COMMAND: it fails for every scheme on Windows 11 (build 26300).
    DWORD size = 0;
    return SUCCEEDED(AssocQueryStringW(ASSOCF_IS_PROTOCOL, ASSOCSTR_PROGID,
                                       reinterpret_cast<const wchar_t *>(scheme.utf16()), nullptr,
                                       nullptr, &size)) &&
           size > 1;
}

} // namespace highraven::desktop
