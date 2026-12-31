#include "dashboard/layout/TabCount.h"

#include "look/FrameColor.h"

#include <QPainter>
#include <QTabBar>
#include <QToolButton>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int kPadding = 6;
constexpr int kFillAlpha = 36;
constexpr int kFillAlphaOnCurrent = 72;

TabCount *pillOf(const QTabBar *bar, int index)
{
    return qobject_cast<TabCount *>(bar->tabButton(index, QTabBar::RightSide));
}

} // namespace

TabCount::TabCount(QTabBar *bar, int count) : QWidget(bar), m_bar(bar), m_count(count)
{
    setObjectName(QStringLiteral("tabCount"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFont(bar->font());
    resize(sizeHint());
}

void TabCount::showOn(QTabBar *bar, int index, int count)
{
    if (at(bar, index) == count)
        return;
    // Another one each time: Qt gives the tab its width when it gets one.
    TabCount *old = pillOf(bar, index);
    bar->setTabButton(index, QTabBar::RightSide, count > 0 ? new TabCount(bar, count) : nullptr);
    if (old)
        old->deleteLater();
    bar->setAccessibleTabName(
        index,
        count > 0 ? QStringLiteral("%1 (%2)").arg(bar->tabText(index)).arg(count) : QString());
}

int TabCount::at(const QTabBar *bar, int index)
{
    const TabCount *pill = pillOf(bar, index);
    return pill ? pill->m_count : 0;
}

QSize TabCount::sizeHint() const
{
    const QFontMetrics metrics = fontMetrics();
    const int height = metrics.height() + 2;
    return {std::max(height, metrics.horizontalAdvance(QString::number(m_count)) + 2 * kPadding),
            height};
}

void TabCount::paintEvent(QPaintEvent * /*event*/)
{
    // The arrows that scroll the tabs are see-through.
    const auto buttons = m_bar->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly);
    if (std::ranges::any_of(buttons, [this](const QToolButton *button) {
            return button->isVisible() && button->geometry().intersects(geometry());
        }))
        return;

    // As AppStyle draws the name of the tab. The macOS style gives a tab bar a dark text color in
    // the dark too.
    const bool isCurrent = m_bar->tabButton(m_bar->currentIndex(), QTabBar::RightSide) == this;
    const QPalette around = framecolor::isFramed(m_bar) || !m_bar->parentWidget()
                                ? m_bar->palette()
                                : m_bar->parentWidget()->palette();
    const QColor text = around.color(QPalette::Active,
                                     isCurrent ? QPalette::HighlightedText : QPalette::WindowText);
    QColor fill = text;
    fill.setAlpha(isCurrent ? kFillAlphaOnCurrent : kFillAlpha);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    const qreal radius = std::min(height() / 2.0, 6.0);
    painter.drawRoundedRect(rect(), radius, radius);
    painter.setPen(text);
    painter.drawText(rect(), Qt::AlignCenter, QString::number(m_count));
}

} // namespace highraven
