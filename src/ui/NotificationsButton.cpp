#include "ui/NotificationsButton.h"

#include "ui/panels/ActivityPanel.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/style/Icons.h"
#include "ui/style/PopupFrame.h"

#include <QLabel>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr auto kPanel = "notifications"_L1;
constexpr QSize kSize{460, 480};

} // namespace

// The Notifications panel in a pop-up. One click on a notification opens its session.
class NotificationsPopup : public PopupFrame
{
public:
    NotificationsPopup(const PanelRegistry &registry, QToolButton *button)
        : PopupFrame(button), m_button(button)
    {
        const PanelType &type = registry.type(kPanel);
        setObjectName(u"notificationsPopup"_s);
        setWindowTitle(type.name());
        auto *column = new QVBoxLayout(this);
        column->setContentsMargins(1, 8, 1, 1); // the edge
        column->setSpacing(6);
        auto *title = new QLabel(type.name(), this);
        title->setTextFormat(Qt::PlainText);
        title->setContentsMargins(10, 0, 10, 0);
        QFont bold = title->font();
        bold.setWeight(QFont::DemiBold);
        title->setFont(bold);
        column->addWidget(title);

        PanelWidget *panel = type.createWidget(this);
        panel->setSaved({});
        panel->setSettings({});
        // The filter of a panel is for a dashboard. Here are all of them.
        if (QWidget *filter = panel->headerWidget())
            filter->hide();
        column->addWidget(panel, 1);
        m_panel = qobject_cast<ActivityPanel *>(panel);
        if (m_panel) {
            m_panel->openAtOneClick();
            // Closed first, so that the window of the session has the keyboard.
            connect(m_panel, &ActivityPanel::opening, this, &QWidget::close);
        }
    }

    void open()
    {
        resize(kSize.boundedTo(m_button->screen()->availableGeometry().size()));
        placeUnder(m_button);
        if (m_panel)
            m_panel->goToStart();
        show();
        if (m_panel)
            m_panel->setFocus(Qt::PopupFocusReason);
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        m_button->setDown(true);
        PopupFrame::showEvent(event);
    }

    void hideEvent(QHideEvent *event) override
    {
        m_button->setDown(false);
        PopupFrame::hideEvent(event);
    }

    // A click on the button closes the list. Without this the same click would open it again.
    void mousePressEvent(QMouseEvent *event) override
    {
        const QPoint at = m_button->mapFromGlobal(event->globalPosition().toPoint());
        setAttribute(Qt::WA_NoMouseReplay, m_button->rect().contains(at));
        PopupFrame::mousePressEvent(event);
    }

private:
    QToolButton *m_button;
    ActivityPanel *m_panel = nullptr;
};

bool NotificationsButton::isPossible(const PanelRegistry &registry)
{
    return registry.contains(kPanel);
}

NotificationsButton::NotificationsButton(const PanelRegistry &registry, QWidget *parent)
    : QToolButton(parent), m_registry(registry)
{
    setObjectName(u"notificationsButton"_s);
    setIcon(icons::icon(icons::Icon::Notifications));
    setIconSize(QSize(18, 18));
    setAutoRaise(true);
    setFocusPolicy(Qt::TabFocus);
    setToolTip(tr("The last notifications"));
    setAccessibleName(tr("Notifications"));
    connect(this, &QToolButton::clicked, this, &NotificationsButton::open);
}

void NotificationsButton::open()
{
    if (!m_popup)
        m_popup = new NotificationsPopup(m_registry, this);
    m_popup->open();
}

// With its window, such as when that goes to the tray.
void NotificationsButton::hideEvent(QHideEvent *event)
{
    if (m_popup)
        m_popup->close();
    QToolButton::hideEvent(event);
}

} // namespace highraven
