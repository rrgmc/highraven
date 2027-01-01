#include "ui/PanelPopup.h"

#include "mirante/dashboard/panels/PanelType.h"

#include <QAbstractButton>
#include <QLabel>
#include <QMainWindow>
#include <QMouseEvent>
#include <QScreen>
#include <QVBoxLayout>

namespace highraven
{

PanelPopup::PanelPopup(const mirante::PanelType &type, QWidget *button)
    : PopupFrame(button), m_button(button)
{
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

    m_panel = type.createWidget(this);
    m_panel->setSettings({});
    // The filter of a panel is for a dashboard. Here is all of it.
    if (QWidget *filter = m_panel->headerWidget())
        filter->hide();
    column->addWidget(m_panel, 1);
}

void PanelPopup::openWith(QSize size)
{
    resize(size.boundedTo(m_button->screen()->availableGeometry().size()));
    if (m_button->isVisible()) {
        placeUnder(m_button);
    } else {
        const auto *window = qobject_cast<const QMainWindow *>(m_button->window());
        placeAtTopOf(window && window->centralWidget() ? window->centralWidget()
                                                       : m_button->window());
    }
    show();
    m_panel->setFocus(Qt::PopupFocusReason);
}

void PanelPopup::setDown(bool isDown)
{
    if (auto *button = qobject_cast<QAbstractButton *>(m_button))
        button->setDown(isDown);
}

void PanelPopup::showEvent(QShowEvent *event)
{
    setDown(true);
    mirante::PopupFrame::showEvent(event);
}

void PanelPopup::hideEvent(QHideEvent *event)
{
    setDown(false);
    mirante::PopupFrame::hideEvent(event);
}

// A click on the button closes the list. Without this the same click would open it again.
void PanelPopup::mousePressEvent(QMouseEvent *event)
{
    const QPoint at = m_button->mapFromGlobal(event->globalPosition().toPoint());
    setAttribute(Qt::WA_NoMouseReplay, m_button->isVisible() && m_button->rect().contains(at));
    mirante::PopupFrame::mousePressEvent(event);
}

} // namespace highraven
