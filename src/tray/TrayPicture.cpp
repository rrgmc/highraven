#include "tray/TrayPicture.h"

#include <QPainter>
#include <QPainterPath>
#include <QPen>

namespace highraven
{

namespace
{

using Health = TrayView::Health;

// In a square of 16 units. These colours stand out on a dark and on a light taskbar.
constexpr QColor kBlue(0x5b, 0x7c, 0xfa);
constexpr QColor kGrey(0x8a, 0x93, 0xa5);
constexpr QColor kAmber(0xf5, 0x9e, 0x0b);
constexpr QColor kRed(0xe1, 0x3c, 0x3c);

QPainterPath disc(qreal x, qreal y, qreal radius)
{
    QPainterPath path;
    path.addEllipse(QPointF(x, y), radius, radius);
    return path;
}

// A hole. Joining or subtracting paths would do too, but turns their curves into corners.
void clear(QPainter &painter, const QPainterPath &path)
{
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.fillPath(path, Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
}

QPainterPath ravenHead()
{
    // The parts overlap and all go round the same way, so together they are one shape.
    QPainterPath shape = disc(7, 6.4, 4.9);
    shape.setFillRule(Qt::WindingFill);
    QPainterPath beak(QPointF(9.6, 2.6));
    beak.quadTo(14.2, 3.8, 15.6, 8.4);
    beak.quadTo(12.6, 8.2, 9.4, 9.6);
    beak.closeSubpath();
    shape.addPath(beak);
    QPainterPath neck(QPointF(11.6, 7.6));
    neck.quadTo(10.2, 11.6, 11, 15.2);
    neck.lineTo(0.8, 15.2);
    neck.quadTo(2.6, 11, 2.1, 6.4);
    neck.closeSubpath();
    shape.addPath(neck);
    return shape;
}

void paintRaven(QPainter &painter, const QColor &colour)
{
    painter.fillPath(ravenHead(), colour);
    clear(painter, disc(8.3, 5.6, 1.15));
}

// Reporter's raven over a server, as one app is both.
void paintRavenOnServer(QPainter &painter, const QColor &colour)
{
    // Whole pixels at 16 and 32, so that the gap stays sharp.
    for (const qreal top : {9.0, 13.0}) {
        QPainterPath bar;
        bar.addRoundedRect(QRectF(1, top, 14, 3), 1, 1);
        painter.fillPath(bar, colour);
        clear(painter, disc(12.5, top + 1.5, 0.75));
    }
    painter.save();
    painter.translate(0.3, -0.9);
    painter.scale(0.8, 0.8);
    const QPainterPath raven = ravenHead();
    clear(painter, raven);
    painter.setCompositionMode(QPainter::CompositionMode_Clear);
    painter.strokePath(raven, QPen(Qt::black, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    paintRaven(painter, colour);
    painter.restore();
}

// The small drawing of the app icon (paintSmallUi() in AppPicture.cpp), without its sky.
void paintRavenOnSummit(QPainter &painter, const QColor &colour)
{
    painter.save();
    painter.translate(0, -1.6);
    painter.scale(16 / 496.0, 16 / 496.0);
    // Both parts go round the same way, so together they are one shape.
    QPainterPath shape(QPointF(0, 540));
    shape.setFillRule(Qt::WindingFill);
    shape.lineTo(256, 410);
    shape.lineTo(496, 540);
    shape.closeSubpath();
    QPainterPath bird(QPointF(8, 400));
    bird.lineTo(166, 240);
    bird.cubicTo(174, 146, 226, 84, 298, 84);
    bird.cubicTo(336, 84, 362, 98, 380, 124);
    bird.cubicTo(430, 126, 470, 150, 496, 198);
    bird.cubicTo(456, 186, 418, 188, 384, 202);
    bird.cubicTo(384, 290, 344, 348, 284, 372);
    bird.lineTo(284, 430); // both legs in one
    bird.lineTo(228, 430);
    bird.lineTo(228, 378);
    bird.cubicTo(208, 376, 194, 372, 180, 364);
    bird.lineTo(60, 446);
    bird.closeSubpath();
    shape.addPath(bird);
    painter.fillPath(shape, colour);
    clear(painter, disc(312, 166, 32));
    painter.restore();
}

void paintBadge(QPainter &painter, Health health, bool oneColour)
{
    clear(painter, disc(12, 12, 4.9)); // a gap around it, so that it stands apart
    if (health == Health::Waiting) {
        painter.fillPath(disc(12, 12, 3.2), oneColour ? QColor(Qt::black) : kAmber);
        return;
    }
    painter.fillPath(disc(12, 12, 4), oneColour ? QColor(Qt::black) : kRed);
    QPainterPath mark;
    mark.addRect(QRectF(11.3, 9.4, 1.4, 3.2));
    mark.addRect(QRectF(11.3, 13.2, 1.4, 1.4));
    if (oneColour)
        clear(painter, mark);
    else
        painter.fillPath(mark, Qt::white);
}

} // namespace

void paintTrayPicture(QPainter &painter, qreal size, App app, Health health, bool oneColour)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 16, size / 16);
    QColor colour = oneColour ? QColor(Qt::black) : health == Health::Starting ? kGrey : kBlue;
    if (oneColour && health == Health::Starting)
        colour.setAlphaF(0.45F);
    switch (app) {
    case App::Ui:
        paintRavenOnSummit(painter, colour);
        break;
    case App::Reporter:
        paintRaven(painter, colour);
        break;
    case App::Collector:
        paintRavenOnServer(painter, colour);
        break;
    }
    if (health == Health::Waiting || health == Health::Trouble)
        paintBadge(painter, health, oneColour);
    painter.restore();
}

QIcon trayPicture(App app, Health health, bool oneColour)
{
    QIcon icon;
    // What the systems ask for, at their scales.
    for (const int size : {16, 18, 20, 22, 24, 32, 36, 40, 48, 64}) {
        QPixmap pixmap(size, size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paintTrayPicture(painter, size, app, health, oneColour);
        painter.end();
        icon.addPixmap(pixmap);
    }
    icon.setIsMask(oneColour);
    return icon;
}

} // namespace highraven
