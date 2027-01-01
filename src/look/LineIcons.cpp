#include "look/LineIcons.h"

#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>

#include <algorithm>

namespace highraven::icons
{

namespace
{

class OwnLineIcon : public LineIconEngine
{
public:
    explicit OwnLineIcon(LineIcon which) : m_which(which) {}

    QIconEngine *clone() const override { return new OwnLineIcon(*this); }

protected:
    void paintIn(QPainter &painter, const QRect &rect, const QColor &color,
                 const QColor & /*background*/) override
    {
        paintLines(painter, rect, color, [this](QPainter *p) { draw(p, m_which); });
    }

private:
    LineIcon m_which;
};

} // namespace

QIcon icon(LineIcon which)
{
    return QIcon(new OwnLineIcon(which));
}

void draw(QPainter *p, LineIcon which)
{
    switch (which) {
    case LineIcon::AddPanel:
        p->drawPolyline(line({{8, 13.4}, {2.4, 13.4}, {2.4, 2.8}, {13.6, 2.8}, {13.6, 7.6}}));
        p->drawLine(QPointF(2.4, 5.8), QPointF(13.6, 5.8));
        p->drawLine(QPointF(12, 10), QPointF(12, 15));
        p->drawLine(QPointF(9.5, 12.5), QPointF(14.5, 12.5));
        break;
    case LineIcon::Menu:
        for (const qreal y : {3.4, 8.0, 12.6})
            dot(p, QPointF(8, y), 1.15);
        break;
    case LineIcon::Maximize:
        p->drawPolyline(line({{9.8, 2.5}, {13.5, 2.5}, {13.5, 6.2}}));
        p->drawLine(QPointF(13.5, 2.5), QPointF(9.2, 6.8));
        p->drawPolyline(line({{6.2, 13.5}, {2.5, 13.5}, {2.5, 9.8}}));
        p->drawLine(QPointF(2.5, 13.5), QPointF(6.8, 9.2));
        break;
    case LineIcon::Restore:
        p->drawPolyline(line({{9.2, 3.1}, {9.2, 6.8}, {12.9, 6.8}}));
        p->drawLine(QPointF(13.5, 2.5), QPointF(9.2, 6.8));
        p->drawPolyline(line({{6.8, 12.9}, {6.8, 9.2}, {3.1, 9.2}}));
        p->drawLine(QPointF(2.5, 13.5), QPointF(6.8, 9.2));
        break;
    case LineIcon::Unknown: {
        QPainterPath mark;
        mark.moveTo(5.4, 5.8);
        mark.cubicTo(5.4, 1.8, 11, 2.2, 10.6, 6);
        mark.cubicTo(10.4, 7.8, 8, 7.8, 8, 10);
        p->drawPath(mark);
        dot(p, QPointF(8, 12.9), 0.9);
        break;
    }
    }
}

void dot(QPainter *p, QPointF center, qreal radius)
{
    p->save();
    p->setBrush(p->pen().color());
    p->setPen(Qt::NoPen);
    p->drawEllipse(center, radius, radius);
    p->restore();
}

QPolygonF line(std::initializer_list<QPointF> points)
{
    return QPolygonF(QList<QPointF>(points));
}

void paintLines(QPainter &painter, const QRectF &rect, const QColor &color,
                const std::function<void(QPainter *)> &draw)
{
    const qreal side = std::min(rect.width(), rect.height());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(rect.x() + (rect.width() - side) / 2, rect.y() + (rect.height() - side) / 2);
    painter.scale(side / grid, side / grid);
    painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    draw(&painter);
    painter.restore();
}

void LineIconEngine::paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
                           QIcon::State /*state*/)
{
    const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
    const auto role = mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::WindowText;
    QColor color = QGuiApplication::palette().color(group, role);
    // A little softer than text, which is thinner.
    if (mode != QIcon::Selected)
        color.setAlphaF(color.alphaF() * 0.85f);
    paintIn(*painter, rect, color, QGuiApplication::palette().color(group, QPalette::Window));
}

} // namespace highraven::icons
