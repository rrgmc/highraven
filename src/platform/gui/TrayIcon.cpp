// Copied from src/ui/TrayIcon.cpp of favdir (https://github.com/rrgmc/favdir), and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/TrayIcon.h"

#include <QIcon>
#include <QMenu>
#include <QSystemTrayIcon>

namespace highraven
{

namespace
{

class QtTrayIcon : public TrayIcon
{
public:
    QtTrayIcon(const QIcon &icon, QMenu *menu) : m_icon(icon)
    {
        m_icon.setContextMenu(menu);
        connect(&m_icon, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    if (reason == QSystemTrayIcon::Trigger)
                        emit triggered();
                });
        m_icon.show();
    }

    void setIcon(const QIcon &icon) override { m_icon.setIcon(icon); }
    void setToolTip(const QString &text) override { m_icon.setToolTip(text); }

private:
    QSystemTrayIcon m_icon;
};

} // namespace

TrayPlace systemTray()
{
    return {.isAvailable = [] { return QSystemTrayIcon::isSystemTrayAvailable(); },
            .show = [](const QIcon &icon, QMenu *menu) -> std::unique_ptr<TrayIcon> {
                return std::make_unique<QtTrayIcon>(icon, menu);
            }};
}

} // namespace highraven
