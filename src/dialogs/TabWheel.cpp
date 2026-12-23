// After TabStrip::wheelEvent of mirantepages and TabWidget::scrollTabBar of ecapplog, both mine.
#include "dialogs/TabWheel.h"

#include <QTabBar>
#include <QToolButton>
#include <QWheelEvent>

#include <cstdlib>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kNotch = QWheelEvent::DefaultDeltasPerStep;

} // namespace

void TabWheel::scroll(QTabBar *bar)
{
    if (!bar->findChild<TabWheel *>(Qt::FindDirectChildrenOnly))
        new TabWheel(bar);
}

TabWheel::TabWheel(QTabBar *bar) : QObject(bar), m_bar(bar)
{
    bar->installEventFilter(this);
}

bool TabWheel::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::Wheel)
        return QObject::eventFilter(watched, event);
    turn(*static_cast<QWheelEvent *>(event));
    event->accept();
    return true; // also when nothing moved, or QTabBar would go to another tab
}

// QTabBar scrolls in no public way, but its two arrow buttons do it, a tab for each click. Should a
// later Qt name them otherwise, the wheel does nothing.
void TabWheel::turn(const QWheelEvent &event)
{
    const QPoint angle = event.angleDelta();
    const int delta = std::abs(angle.x()) > std::abs(angle.y()) ? angle.x() : angle.y();
    if (delta == 0)
        return;
    // Another movement, or a turn the other way, starts again.
    if (event.phase() == Qt::ScrollBegin || (delta < 0) != (m_rest < 0))
        m_rest = 0;
    m_rest += delta;
    const int notches = m_rest / kNotch;
    m_rest %= kNotch;
    auto *button = m_bar->findChild<QToolButton *>(
        notches < 0 ? u"ScrollRightButton"_s : u"ScrollLeftButton"_s, Qt::FindDirectChildrenOnly);
    for (int i = 0; i < std::abs(notches); ++i) {
        if (!button || !button->isVisible() || !button->isEnabled())
            return; // all tabs show, or it is at the end
        button->click();
    }
}

} // namespace highraven
