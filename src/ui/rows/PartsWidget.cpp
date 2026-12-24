#include "ui/rows/PartsWidget.h"

#include "dialogs/PlainText.h"

#include <QDesktopServices>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include <algorithm>
#include <utility>

namespace highraven
{

PartsWidget::PartsWidget(QWidget *parent)
    : QWidget(parent), m_openLink([](const QUrl &url) { QDesktopServices::openUrl(url); })
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMouseTracking(true);
}

void PartsWidget::setArrange(Arrange arrange)
{
    m_arrange = std::move(arrange);
    updateGeometry();
    update();
}

RowDrawing PartsWidget::drawing(int width) const
{
    return m_arrange ? m_arrange(width, RowStyle(font(), palette())) : RowDrawing();
}

QSize PartsWidget::sizeHint() const
{
    return {240, drawing(std::max(width(), 240)).height};
}

QSize PartsWidget::minimumSizeHint() const
{
    return {60, sizeHint().height()};
}

std::optional<RowPart> PartsWidget::partAt(const QPoint &position) const
{
    const RowDrawing shown = drawing(width());
    const RowPart *part = shown.partAt(position);
    return part ? std::optional(*part) : std::nullopt;
}

bool PartsWidget::event(QEvent *event)
{
    if (event->type() != QEvent::ToolTip)
        return QWidget::event(event);
    const auto *help = static_cast<QHelpEvent *>(event);
    const auto part = partAt(help->pos());
    if (part && !part->toolTip.isEmpty())
        QToolTip::showText(help->globalPos(), dialogs::plainToolTip(part->toolTip), this,
                           part->rect);
    else
        QToolTip::hideText();
    return true;
}

void PartsWidget::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const RowDrawing shown = drawing(width());
    paintRow(painter, shown, {}, RowStyle(font(), palette()));
    m_rings.painted(shown, {});
}

void PartsWidget::timerEvent(QTimerEvent *event)
{
    if (!m_rings.tick(event))
        QWidget::timerEvent(event);
}

void PartsWidget::mouseMoveEvent(QMouseEvent *event)
{
    const auto part = partAt(event->position().toPoint());
    setCursor(part && !part->link.isEmpty() ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void PartsWidget::mouseReleaseEvent(QMouseEvent *event)
{
    const auto part = partAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && part && !part->link.isEmpty())
        m_openLink(part->link);
}

} // namespace highraven
