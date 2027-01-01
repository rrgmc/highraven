#include "ui/rows/GroupTabBar.h"

#include "mirante/look/Colors.h"
#include "mirante/look/PlainText.h"
#include "ui/data/Texts.h"

#include <QContextMenuEvent>
#include <QCursor>
#include <QDropEvent>
#include <QMimeData>
#include <QPainter>
#include <QSignalBlocker>
#include <QToolButton>

#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kEdge = 3; // the color along the top
constexpr int kLine = 1; // between two tabs, and under those that are not in front

// All of a heading in words, as a tab can have no room for a long name.
QString toolTipOf(const SessionRow &heading, const QString &name)
{
    QStringList said{name};
    if (heading.needsInput > 0)
        said << texts::needInput(heading.needsInput);
    if (heading.stuck > 0)
        said << texts::possiblyStuck(heading.stuck);
    return said.join(u" · "_s);
}

} // namespace

GroupTabBar::GroupTabBar(SessionListModel &whole, const SessionContext &context, QWidget *parent)
    : QTabBar(parent), m_whole(whole), m_delegate(whole, context)
{
    setObjectName(u"groupTabs"_s);
    setAccessibleName(tr("Groups"));
    setDrawBase(false);
    setExpanding(false);
    setUsesScrollButtons(true);
    setElideMode(Qt::ElideNone);
    setFocusPolicy(Qt::TabFocus);
    setAcceptDrops(true);
}

void GroupTabBar::take(const std::vector<int> &headings, int front)
{
    const QSignalBlocker quiet(this);
    m_headings = headings;
    while (count() > int(headings.size()))
        removeTab(count() - 1);
    while (count() < int(headings.size()))
        addTab(QString());

    std::vector<int> widths;
    for (int i = 0; i < count(); ++i) {
        const SessionRow *heading = m_whole.at(headingAt(i));
        if (!heading)
            continue;
        // Not drawn: for the list of all tabs, and for who reads the screen.
        if (const QString text = QString(heading->label).replace(u'&', "&&"_L1); tabText(i) != text)
            setTabText(i, text);
        const QString name = headingAt(i).data(Qt::AccessibleTextRole).toString();
        setAccessibleTabName(i, name);
        setTabToolTip(i, mirante::plainToolTip(toolTipOf(*heading, name)));
        widths.push_back(tabSizeHint(i).width());
    }
    if (std::exchange(m_widths, widths) != widths)
        setElideMode(elideMode()); // it lays the tabs out again
    setCurrentIndex(front);
    update();
}

QModelIndex GroupTabBar::headingAt(int tab) const
{
    return tab >= 0 && size_t(tab) < m_headings.size() ? m_whole.index(m_headings[size_t(tab)])
                                                       : QModelIndex();
}

QSize GroupTabBar::tabSizeHint(int index) const
{
    const SessionDelegate::Tab tab =
        m_delegate.arrangeTab(headingAt(index), m_delegate.styleOf(*this));
    return {tab.width + kLine, kEdge + tab.drawing.height + kLine};
}

void GroupTabBar::paintBand(QPainter &painter, const QRect &rect, const QPalette &palette)
{
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    painter.fillRect(
        rect, mirante::colors::mix(base, text,
                                   rowcolors::headingShade(mirante::colors::isDark(palette))));
    painter.fillRect(QRect(rect.left(), rect.bottom() + 1 - kLine, rect.width(), kLine),
                     mirante::colors::mix(base, text, 0.18));
}

void GroupTabBar::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    paintBand(painter, rect(), palette());
    for (int i = 0; i < count(); ++i) {
        if (tabRect(i).intersects(event->rect()))
            paintTab(painter, i);
    }
    // The arrows that scroll the tabs are see-through.
    for (const auto *arrow : findChildren<QToolButton *>(Qt::FindDirectChildrenOnly)) {
        if (arrow->isVisible())
            paintBand(painter, QRect(arrow->x(), 0, arrow->width(), height()), palette());
    }
}

void GroupTabBar::paintTab(QPainter &painter, int tab) const
{
    const RowStyle &style = m_delegate.styleOf(*this);
    const SessionDelegate::Tab arranged = m_delegate.arrangeTab(headingAt(tab), style);
    const QColor base = palette().color(QPalette::Base);
    const QColor text = palette().color(QPalette::Text);
    const bool isDark = mirante::colors::isDark(palette());
    const bool isFront = tab == currentIndex();
    const QColor color = arranged.drawing.edge; // of the group
    const QColor line = mirante::colors::mix(base, text, 0.18);
    const QRect all = tabRect(tab);
    const QRect inside = all.adjusted(0, 0, -kLine, isFront ? 0 : -kLine);

    // The one in front has the background of the list, which it is a part of, or its heading's.
    QColor fill =
        isFront ? base : mirante::colors::mix(base, text, rowcolors::headingShade(isDark));
    if (color.isValid())
        fill = mirante::colors::mix(base, color,
                                    isFront ? (isDark ? 0.36 : 0.28) : (isDark ? 0.16 : 0.1));
    if (!isFront && underMouse() && all.contains(mapFromGlobal(QCursor::pos())))
        fill = mirante::colors::mix(fill, text, 0.05);
    painter.fillRect(inside, fill);
    painter.fillRect(QRect(all.right(), all.top(), kLine, all.height()), line);
    const QRect edge(inside.left(), inside.top(), inside.width(), kEdge);
    if (isFront)
        painter.fillRect(edge, color.isValid() ? color : mirante::colors::mix(base, text, 0.55));
    else if (color.isValid())
        painter.fillRect(edge, mirante::colors::mix(base, color, 0.45));
    paintRow(painter, arranged.drawing, all.topLeft() + QPoint(0, kEdge), style);

    if (tab == m_dropTarget || (isFront && hasFocus())) {
        painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
        painter.drawRect(inside.adjusted(1, 1, -1, -1));
    }
}

void GroupTabBar::contextMenuEvent(QContextMenuEvent *event)
{
    const bool isByKey = event->reason() == QContextMenuEvent::Keyboard;
    const int tab = isByKey ? currentIndex() : tabAt(event->pos());
    if (tab >= 0)
        emit menuWanted(headingAt(tab),
                        isByKey ? mapToGlobal(tabRect(tab).bottomLeft()) : event->globalPos());
}

void GroupTabBar::setDropTarget(int tab)
{
    if (std::exchange(m_dropTarget, tab) != tab)
        update();
}

void GroupTabBar::dragEnterEvent(QDragEnterEvent *event)
{
    for (const QString &type : m_whole.mimeTypes()) {
        if (event->mimeData()->hasFormat(type))
            event->accept(); // where it can go is told while it moves
    }
}

void GroupTabBar::dragMoveEvent(QDragMoveEvent *event)
{
    const int tab = tabAt(event->position().toPoint());
    const QModelIndex heading = headingAt(tab);
    const bool canDrop =
        heading.isValid() &&
        m_whole.canDropMimeData(event->mimeData(), Qt::MoveAction, -1, -1, heading);
    setDropTarget(canDrop ? tab : -1);
    event->setDropAction(Qt::MoveAction);
    event->setAccepted(canDrop);
}

void GroupTabBar::dragLeaveEvent(QDragLeaveEvent * /*event*/)
{
    setDropTarget(-1);
}

void GroupTabBar::dropEvent(QDropEvent *event)
{
    setDropTarget(-1);
    const QModelIndex heading = headingAt(tabAt(event->position().toPoint()));
    event->setDropAction(Qt::MoveAction);
    event->setAccepted(heading.isValid() &&
                       m_whole.dropMimeData(event->mimeData(), Qt::MoveAction, -1, -1, heading));
}

} // namespace highraven
