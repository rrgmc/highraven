// Copied from src/platform/GlobalHotkey_win.cpp of favdir (https://github.com/rrgmc/favdir), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/GlobalHotkey.h"

#include <QAbstractNativeEventFilter>
#include <QCoreApplication>

#include <windows.h>

namespace highraven
{

namespace
{

// The first one's. Each key has a number of its own, up to 0xBFFF.
constexpr int FirstHotkeyId = 0x4A7D;

UINT virtualKey(Qt::Key key, Qt::KeyboardModifiers *modifiers)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return 'A' + (key - Qt::Key_A);
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return '0' + (key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return VK_F1 + (key - Qt::Key_F1);

    switch (key) {
    case Qt::Key_Space:
        return VK_SPACE;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return VK_RETURN;
    case Qt::Key_Tab:
        return VK_TAB;
    case Qt::Key_Backspace:
        return VK_BACK;
    case Qt::Key_Escape:
        return VK_ESCAPE;
    case Qt::Key_Insert:
        return VK_INSERT;
    case Qt::Key_Delete:
        return VK_DELETE;
    case Qt::Key_Home:
        return VK_HOME;
    case Qt::Key_End:
        return VK_END;
    case Qt::Key_PageUp:
        return VK_PRIOR;
    case Qt::Key_PageDown:
        return VK_NEXT;
    case Qt::Key_Left:
        return VK_LEFT;
    case Qt::Key_Right:
        return VK_RIGHT;
    case Qt::Key_Up:
        return VK_UP;
    case Qt::Key_Down:
        return VK_DOWN;
    case Qt::Key_Pause:
        return VK_PAUSE;
    case Qt::Key_Print:
        return VK_SNAPSHOT;
    default:
        break;
    }

    // Punctuation depends on the keyboard layout. Qt leaves Shift out of a key that needs it, such
    // as "@", so it is added again.
    if (key < 0x10000) {
        const SHORT scan = VkKeyScanW(static_cast<WCHAR>(key));
        if (scan != -1) {
            if (HIBYTE(scan) & 1)
                *modifiers |= Qt::ShiftModifier;
            return LOBYTE(scan);
        }
    }
    return 0;
}

class WinBackend final : public GlobalHotkey::Backend, public QAbstractNativeEventFilter
{
public:
    WinBackend()
    {
        static int last = FirstHotkeyId;
        m_id = last++;
        QCoreApplication::instance()->installNativeEventFilter(this);
    }

    ~WinBackend() override
    {
        unregisterKey();
        if (QCoreApplication::instance())
            QCoreApplication::instance()->removeNativeEventFilter(this);
    }

    bool registerKey(Qt::Key key, Qt::KeyboardModifiers modifiers, QString *error) override
    {
        const UINT vk = virtualKey(key, &modifiers);
        if (vk == 0) {
            *error = GlobalHotkey::tr("this key is not supported.");
            return false;
        }
        UINT mods = MOD_NOREPEAT;
        if (modifiers & Qt::ControlModifier)
            mods |= MOD_CONTROL;
        if (modifiers & Qt::AltModifier)
            mods |= MOD_ALT;
        if (modifiers & Qt::ShiftModifier)
            mods |= MOD_SHIFT;
        if (modifiers & Qt::MetaModifier)
            mods |= MOD_WIN;

        // A null window posts WM_HOTKEY to this thread's queue, where the filter sees it.
        if (!RegisterHotKey(nullptr, m_id, mods, vk)) {
            *error = GetLastError() == ERROR_HOTKEY_ALREADY_REGISTERED
                         ? GlobalHotkey::tr("another program already uses it.")
                         : GlobalHotkey::tr("Windows refused it.");
            return false;
        }
        m_registered = true;
        return true;
    }

    void unregisterKey() override
    {
        if (m_registered) {
            UnregisterHotKey(nullptr, m_id);
            m_registered = false;
        }
    }

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *) override
    {
        if (eventType != "windows_generic_MSG")
            return false;
        const MSG *msg = static_cast<const MSG *>(message);
        if (msg->message == WM_HOTKEY && msg->wParam == static_cast<WPARAM>(m_id)) {
            activated();
            return true;
        }
        return false;
    }

private:
    int m_id = 0;
    bool m_registered = false;
};

} // namespace

std::unique_ptr<GlobalHotkey::Backend> GlobalHotkey::systemBackend()
{
    return std::make_unique<WinBackend>();
}

} // namespace highraven
