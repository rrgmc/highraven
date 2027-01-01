#include "ui/rows/PartsWidget.h"

#include "mirante/look/PlainText.h"

#include <QDesktopServices>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPaintEvent>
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
    m_dots.forget();
    updateGeometry();
    update();
}

const RowStyle &PartsWidget::style() const
{
    if (!m_style || !m_style->isFor(font(), palette()))
        m_style.emplace(font(), palette());
    return *m_style;
}

RowDrawing PartsWidget::drawing(int width) const
{
    return m_arrange ? m_arrange(width, style()) : RowDrawing();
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
    switch (event->type()) {
    case QEvent::Resize:
    case QEvent::FontChange:
    case QEvent::PaletteChange:
        m_dots.forget();
        break;
    default:
        break;
    }
    if (event->type() != QEvent::ToolTip)
        return QWidget::event(event);
    const auto *help = static_cast<QHelpEvent *>(event);
    const auto part = partAt(help->pos());
    if (part && !part->toolTip.isEmpty())
        QToolTip::showText(help->globalPos(), mirante::plainToolTip(part->toolTip), this,
                           part->rect);
    else
        QToolTip::hideText();
    return true;
}

void PartsWidget::paintEvent(QPaintEvent *event)
{
    if (m_dots.paintStep(event->region(), style()))
        return;
    QPainter painter(this);
    RowDrawing shown = drawing(width());
    shown.hasLine = false; // only the lists have one
    shown.fill = shown.edge = QColor();
    paintRow(painter, shown, {}, style());
    m_dots.painted(shown, {});
}

void PartsWidget::timerEvent(QTimerEvent *event)
{
    if (!m_dots.tick(event))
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
