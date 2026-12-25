#include "ui/rows/RowDelegate.h"

#include "dialogs/PlainText.h"
#include "ui/style/Colours.h"

#include <QAbstractItemView>
#include <QHelpEvent>
#include <QPainter>
#include <QToolTip>

namespace highraven
{

namespace
{

constexpr int kEdge = 3;

} // namespace

const RowStyle &RowDelegate::styleOf(const QWidget &view) const
{
    if (!m_style || !m_style->isFor(view.font(), view.palette()))
        m_style.emplace(view.font(), view.palette());
    return *m_style;
}

std::optional<RowPart> RowDelegate::partAt(const QModelIndex &index, const QRect &rect,
                                           const QPoint &position, const QWidget &view) const
{
    const RowDrawing drawing = arrange(index, rect.width(), view.width(), styleOf(view));
    const RowPart *part = drawing.partAt(position - rect.topLeft());
    return part ? std::optional(*part) : std::nullopt;
}

void RowDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                        const QModelIndex &index) const
{
    const RowStyle &style = styleOf(*option.widget);
    const RowDrawing drawing = arrange(index, option.rect.width(), option.widget->width(), style);
    const QPalette &palette = style.palette();
    const QColor base = palette.color(QPalette::Base);
    const QColor text = palette.color(QPalette::Text);
    const QRect rect = option.rect;

    // Pale fills, so that the colours in the row stay readable on them.
    QColor fill = drawing.fill.isValid() ? drawing.fill
                  : drawing.isHeading
                      ? colours::mix(base, text, rowcolours::headingShade(colours::isDark(palette)))
                      : base;
    if (option.state & QStyle::State_Selected) {
        // Over what is there, so that a coloured group is still told by its colour.
        fill = colours::mix(drawing.fill.isValid() ? fill : base,
                            palette.color(QPalette::Active, QPalette::Highlight),
                            option.state & QStyle::State_Active ? 0.24 : 0.14);
    } else if (option.state & QStyle::State_MouseOver) {
        fill = colours::mix(fill, text, drawing.isHeading ? 0.037 : 0.03);
    }
    if (fill != base)
        painter->fillRect(rect, fill);
    if (drawing.edge.isValid())
        painter->fillRect(QRect(rect.topLeft(), QSize(kEdge, rect.height())), drawing.edge);
    if (drawing.hasLine) {
        painter->fillRect(QRect(rect.left(), rect.bottom(), rect.width(), 1),
                          colours::mix(base, text, 0.09));
    }
    paintRow(*painter, drawing, rect.topLeft(), style);
    if (m_painted)
        m_painted(drawing, rect.topLeft());

    if ((option.state & QStyle::State_HasFocus) &&
        (option.state & QStyle::State_KeyboardFocusChange)) {
        painter->setPen(palette.color(QPalette::Highlight));
        painter->drawRect(rect.adjusted(0, 0, -1, -1));
    }
}

QSize RowDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (!option.widget)
        return QStyledItemDelegate::sizeHint(option, index);
    // As wide as the view gives: a row never asks for more.
    return {1, heightOf(index, option.widget->width(), styleOf(*option.widget))};
}

bool RowDelegate::helpEvent(QHelpEvent *event, QAbstractItemView *view,
                            const QStyleOptionViewItem &option, const QModelIndex &index)
{
    if (event->type() != QEvent::ToolTip || !index.isValid())
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    const auto part = partAt(index, option.rect, event->pos(), *view);
    if (part && !part->toolTip.isEmpty())
        QToolTip::showText(event->globalPos(), dialogs::plainToolTip(part->toolTip),
                           view->viewport(), part->rect.translated(option.rect.topLeft()));
    else
        QToolTip::hideText();
    return true;
}

} // namespace highraven
