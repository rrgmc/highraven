#include "platform/gui/AppPicture.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>

namespace highraven
{

namespace
{

// The tile is a square of 512 units.
constexpr qreal kTile = 512;
constexpr int kSmall = 32; // the widest tile, in pixels, that gets the simple drawing

constexpr QColor kInk(0x12, 0x16, 0x2b);
constexpr QColor kMoon(0xff, 0xd2, 0x7a);
constexpr QColor kSkyTop(0x20, 0x2a, 0x5c);
constexpr QColor kSkyBottom(0x5b, 0x7c, 0xfa); // the blue of the tray's icons
constexpr QColor kLine(0x3a, 0x4a, 0x94);

void disc(QPainter &painter, QPointF centre, qreal radius, const QColor &colour)
{
    QPainterPath path;
    path.addEllipse(centre, radius, radius);
    painter.fillPath(path, colour);
}

QPen line()
{
    return QPen(kLine, 9, Qt::SolidLine, Qt::RoundCap);
}

QPainterPath summit()
{
    QPainterPath path(QPointF(-10, 530));
    for (const QPointF point :
         {QPointF(66, 470), QPointF(128, 440), QPointF(168, 450), QPointF(252, 388),
          QPointF(306, 432), QPointF(352, 424), QPointF(430, 470), QPointF(522, 530)})
        path.lineTo(point);
    path.closeSubpath();
    return path;
}

QPainterPath raven()
{
    QPainterPath path(QPointF(52, 384)); // the tail's upper corner, then the back and the head
    path.lineTo(190, 246);
    path.cubicTo(200, 182, 240, 138, 294, 138);
    path.cubicTo(322, 138, 342, 148, 355, 166);
    path.cubicTo(392, 168, 424, 184, 442, 216); // the beak
    path.cubicTo(444, 222, 439, 225, 434, 222);
    path.cubicTo(410, 209, 384, 209, 358, 218);
    path.cubicTo(362, 232, 358, 240, 360, 250); // the throat and the breast
    path.cubicTo(356, 300, 322, 342, 272, 356);
    path.lineTo(277, 396); // the legs
    path.lineTo(260, 396);
    path.lineTo(251, 361);
    path.lineTo(236, 362);
    path.lineTo(243, 399);
    path.lineTo(226, 403);
    path.lineTo(214, 360);
    path.cubicTo(200, 358, 188, 354, 178, 348);
    path.lineTo(82, 410); // the tail's feathers
    path.lineTo(86, 388);
    path.lineTo(62, 400);
    path.lineTo(68, 378);
    path.closeSubpath();
    return path;
}

void paintLargeUi(QPainter &painter)
{
    painter.fillPath(summit(), kInk);
    painter.fillPath(raven(), kInk);
    QPainterPath wing(QPointF(204, 262));
    wing.cubicTo(218, 298, 206, 330, 150, 358);
    painter.strokePath(wing, line());
    disc(painter, {316, 180}, 11, kMoon);
}

void paintSmallUi(QPainter &painter)
{
    QPainterPath hill(QPointF(0, 520));
    hill.lineTo(256, 400);
    hill.lineTo(512, 520);
    hill.closeSubpath();
    painter.fillPath(hill, kInk);
    QPainterPath bird(QPointF(28, 400));
    bird.lineTo(176, 250);
    bird.cubicTo(184, 166, 232, 112, 296, 112);
    bird.cubicTo(332, 112, 356, 124, 372, 148);
    bird.cubicTo(420, 150, 462, 172, 488, 216);
    bird.cubicTo(450, 204, 412, 206, 378, 218);
    bird.cubicTo(378, 296, 340, 350, 284, 372);
    bird.lineTo(284, 430); // both legs in one
    bird.lineTo(228, 430);
    bird.lineTo(228, 378);
    bird.cubicTo(208, 376, 194, 372, 180, 364);
    bird.lineTo(72, 440);
    bird.closeSubpath();
    painter.fillPath(bird, kInk);
    disc(painter, {318, 180}, 24, kMoon);
}

void paintLargeReporter(QPainter &painter)
{
    QPainterPath head(QPointF(44, 530));
    head.cubicTo(82, 452, 70, 396, 84, 322);
    head.cubicTo(104, 222, 168, 166, 250, 164);
    head.cubicTo(298, 163, 328, 176, 350, 200);
    head.cubicTo(402, 202, 448, 226, 476, 274); // the beak
    head.cubicTo(479, 282, 472, 287, 464, 283);
    head.cubicTo(428, 264, 386, 262, 336, 282);
    head.lineTo(328, 296);
    head.cubicTo(376, 286, 416, 289, 446, 301); // its lower half
    head.cubicTo(414, 320, 372, 330, 326, 328);
    head.cubicTo(322, 346, 324, 360, 314, 380); // the throat's feathers
    head.lineTo(344, 392);
    head.cubicTo(330, 410, 324, 422, 322, 440);
    head.lineTo(356, 456);
    head.cubicTo(342, 480, 340, 504, 346, 530);
    head.closeSubpath();
    painter.fillPath(head, kInk);
    disc(painter, {288, 232}, 17, kMoon);
}

void paintSmallReporter(QPainter &painter)
{
    QPainterPath head(QPointF(20, 530));
    head.cubicTo(60, 452, 46, 396, 60, 316);
    head.cubicTo(82, 206, 152, 144, 244, 142);
    head.cubicTo(298, 141, 332, 156, 354, 184);
    head.cubicTo(412, 186, 464, 214, 496, 272);
    head.cubicTo(440, 258, 390, 268, 338, 296);
    head.cubicTo(388, 292, 424, 298, 456, 312);
    head.cubicTo(420, 334, 372, 342, 322, 338);
    head.cubicTo(314, 400, 322, 460, 350, 530);
    head.closeSubpath();
    painter.fillPath(head, kInk);
    disc(painter, {280, 230}, 32, kMoon);
}

void bar(QPainter &painter, const QRectF &rect, qreal light, qreal radius)
{
    QPainterPath path;
    path.addRoundedRect(rect, 22, 22);
    painter.fillPath(path, kInk);
    disc(painter, {light, rect.center().y()}, radius, kMoon);
}

void paintLargeCollector(QPainter &painter)
{
    for (const qreal top : {188, 278, 368}) {
        bar(painter, QRectF(96, top, 320, 76), 144, 12);
        QPainterPath slot(QPointF(214, top + 38));
        slot.lineTo(368, top + 38);
        painter.strokePath(slot, line());
    }
}

void paintSmallCollector(QPainter &painter)
{
    // Whole pixels at 16 and 32, so that the gaps stay sharp.
    for (const qreal top : {128, 256, 384})
        bar(painter, QRectF(64, top, 384, 96), 128, 28);
}

void paint(QPainter &painter, App app, bool small)
{
    if (small)
        disc(painter, {296, 208}, 176, kMoon);
    else
        disc(painter, {290, 214}, 150, kMoon);
    switch (app) {
    case App::Ui:
        return small ? paintSmallUi(painter) : paintLargeUi(painter);
    case App::Reporter:
        return small ? paintSmallReporter(painter) : paintLargeReporter(painter);
    case App::Collector:
        return small ? paintSmallCollector(painter) : paintLargeCollector(painter);
    }
}

} // namespace

QImage appPicture(App app, int size, IconGrid grid)
{
    // Whole pixels, so that the tile's sides are sharp. The small ones have none to spare.
    const int margin = grid == IconGrid::Mac ? qRound(size * 100 / 1024.0) : size / 32;
    const int tile = size - 2 * margin;

    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(margin, margin);
    painter.scale(tile / kTile, tile / kTile);

    QLinearGradient sky(0, 0, 0, kTile);
    sky.setColorAt(0, kSkyTop);
    sky.setColorAt(1, kSkyBottom);
    QPainterPath shape;
    shape.addRoundedRect(QRectF(0, 0, kTile, kTile), 114, 114);
    painter.fillPath(shape, sky);

    // Only on the tile. A clip would do too, but its edge is not smooth.
    painter.setCompositionMode(QPainter::CompositionMode_SourceAtop);
    paint(painter, app, tile <= kSmall);
    painter.end();
    return image;
}

QIcon appIcon(App app)
{
    QIcon icon;
    for (const int size : {16, 20, 24, 32, 40, 48, 64, 128, 256})
        icon.addPixmap(QPixmap::fromImage(appPicture(app, size)));
    return icon;
}

} // namespace highraven
