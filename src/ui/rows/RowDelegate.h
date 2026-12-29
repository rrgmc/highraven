#pragma once

#include "ui/rows/RowDrawing.h"

#include <QStyledItemDelegate>

#include <functional>
#include <optional>
#include <utility>

namespace highraven
{

// Draws the rows of a list from their parts, and shows the parts' tooltips. What is in a row is up
// to each kind of list.
class RowDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    using QStyledItemDelegate::QStyledItemDelegate;

    // The parts of a row that is `width` wide. `viewWidth` does not change when the scroll bar
    // comes and goes, so whatever changes a row's height must depend on that one only.
    virtual RowDrawing arrange(const QModelIndex &index, int width, int viewWidth,
                               const RowStyle &style) const = 0;
    // The height that arrange() gives, without measuring a text: it is asked for every row of the
    // list whenever one changes.
    virtual int heightOf(const QModelIndex &index, int viewWidth, const RowStyle &style) const = 0;

    const RowStyle &styleOf(const QWidget &view) const;
    // What is under the mouse, with a tooltip or a link.
    std::optional<RowPart> partAt(const QModelIndex &index, const QRect &rect,
                                  const QPoint &position, const QWidget &view) const;

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    bool helpEvent(QHelpEvent *event, QAbstractItemView *view, const QStyleOptionViewItem &option,
                   const QModelIndex &index) override;

    // Told of every row that it paints, with its place. For the view.
    using Painted = std::function<void(const RowDrawing &drawing, const QPoint &at)>;
    void setPainted(Painted painted) { m_painted = std::move(painted); }

    // Asked for every row: the color that is laid over its background now, as strong as its alpha.
    // An invalid one for none.
    using Flash = std::function<QColor(const QModelIndex &index)>;
    void setFlash(Flash flash) { m_flash = std::move(flash); }

private:
    Painted m_painted;
    Flash m_flash;
    mutable std::optional<RowStyle> m_style;
};

} // namespace highraven
