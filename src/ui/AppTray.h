#pragma once

#include "platform/core/Autostart.h"
#include "platform/gui/GlobalHotkey.h"
#include "platform/gui/TrayIcon.h"
#include "tray/Tray.h"
#include "ui/UiSettings.h"

#include <QObject>

#include <functional>
#include <memory>

namespace highraven
{

class Notices;

// The icon that the app hides to, and the keys that work in every program: one shows or hides the
// app, one goes to the next session that needs me (docs/design.md, "Hiding to the tray"). The
// window does the hiding.
class AppTray : public QObject
{
    Q_OBJECT

public:
    struct Commands {
        std::function<void()> show;
        std::function<void()> toggle;
        std::function<void()> next;
        std::function<void()> settings;
        std::function<void()> quit;
    };

    // Without `notices` there is no switch for them.
    AppTray(const QString &name, Commands commands, TrayPlace place,
            std::unique_ptr<GlobalHotkey> key, std::unique_ptr<GlobalHotkey> nextKey,
            Autostart *autostart = nullptr, Notices *notices = nullptr, QObject *parent = nullptr);
    ~AppTray() override;

    // Takes the keys, and shows or removes the icon. Gives what is wrong with a key, or an empty
    // text. Then nothing has changed, except with `evenWithoutKey`, for the start of the program.
    QString apply(const UiSettings &settings, bool evenWithoutKey = false);

    // Whether this desktop shows such icons now.
    bool isPossible() const { return m_place.isAvailable(); }
    // Without the icon a hidden window would be lost.
    bool isShown() const { return m_tray && m_tray->isShown(); }
    // Still waiting for the taskbar at sign-in.
    bool isWaiting() const { return m_tray && !m_tray->isShown() && !m_gaveUp; }

signals:
    void gaveUp();

private:
    QString takeKeys(const UiSettings &settings, bool evenWithoutKey);
    Tray::Program program() const;
    void lookAtQuitting() const;

    const QString m_name;
    const Commands m_commands;
    const TrayPlace m_place;
    const std::unique_ptr<GlobalHotkey> m_key;
    const std::unique_ptr<GlobalHotkey> m_nextKey;
    Autostart *const m_autostart = nullptr;
    Notices *const m_notices = nullptr;
    std::unique_ptr<Tray> m_tray;
    bool m_gaveUp = false;
};

} // namespace highraven
