#include "ui/NotificationsButton.h"

#include "mirante/dashboard/panels/PanelRegistry.h"
#include "ui/PanelPopup.h"
#include "ui/panels/ActivityPanel.h"
#include "ui/style/Icons.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kPanel = "notifications"_L1;
constexpr QSize kSize{460, 480};

} // namespace

bool NotificationsButton::isPossible(const mirante::PanelRegistry &registry)
{
    return registry.contains(kPanel);
}

NotificationsButton::NotificationsButton(const mirante::PanelRegistry &registry, QWidget *parent)
    : QToolButton(parent), m_registry(registry)
{
    setObjectName(u"notificationsButton"_s);
    setIcon(icons::icon(icons::Icon::Notifications));
    setIconSize(QSize(18, 18));
    setAutoRaise(true);
    setFocusPolicy(Qt::TabFocus);
    setToolTip(tr("Notifications"));
    setAccessibleName(toolTip());
    connect(this, &QToolButton::clicked, this, &NotificationsButton::open);
}

void NotificationsButton::open()
{
    if (!m_popup) {
        m_popup = new PanelPopup(m_registry.type(kPanel), this);
        m_popup->setObjectName(u"notificationsPopup"_s);
        // One click on a notification opens its session.
        if (auto *panel = qobject_cast<ActivityPanel *>(m_popup->panel())) {
            panel->openAtOneClick();
            // Closed first, so that the window of the session has the keyboard.
            connect(panel, &ActivityPanel::opening, m_popup, &QWidget::close);
        }
    }
    if (auto *panel = qobject_cast<ActivityPanel *>(m_popup->panel()))
        panel->goToStart();
    m_popup->openWith(kSize);
}

// With its window, such as when that goes to the tray.
void NotificationsButton::hideEvent(QHideEvent *event)
{
    if (m_popup)
        m_popup->close();
    QToolButton::hideEvent(event);
}

} // namespace highraven
