#include "platform/gui/NoticePicture.h"

#include <QDir>
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>

#include <array>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

enum class Mark { Question, Exclamation, Cross, Tick, Pause, Bar, Dot };

struct Look {
    QLatin1StringView kind;
    QColor colour;
    Mark mark;
};

// The colours of the session rows (ui/rows/RowDrawing.h, rowcolours), which this library cannot
// see.
const QColor kAttention{0xd9, 0x77, 0x06};
const QColor kBad{0xdc, 0x26, 0x26};
const QColor kGood{0x16, 0xa3, 0x4a};
const QColor kMerged{0x93, 0x33, 0xea};
const QColor kUnlanded{0xa1, 0x62, 0x07};
const QColor kNeutral{0x78, 0x78, 0x80};

const std::array kLooks{
    Look{"needs_input"_L1, kAttention, Mark::Question},
    Look{"may_need_input"_L1, kAttention.lighter(125), Mark::Question},
    Look{"error"_L1, kBad, Mark::Exclamation},
    Look{"stuck"_L1, kNeutral, Mark::Pause},
    Look{"ci_failed"_L1, kBad, Mark::Cross},
    Look{"pr_blocked"_L1, kBad, Mark::Bar},
    Look{"pr_merged"_L1, kMerged, Mark::Tick},
    Look{"all_merged"_L1, kMerged, Mark::Tick},
    Look{"ready_to_merge"_L1, kGood, Mark::Tick},
    Look{"not_landed"_L1, kUnlanded, Mark::Exclamation},
    Look{"main_away"_L1, kNeutral, Mark::Bar},
};
const Look kOther{"other"_L1, kNeutral, Mark::Dot};

const Look &lookOf(const QString &kind)
{
    for (const Look &look : kLooks)
        if (kind == look.kind)
            return look;
    return kOther;
}

// The mark, in white, in a square of side `s` centred on the origin.
void drawMark(QPainter &painter, Mark mark, qreal s)
{
    const qreal line = s * 0.11;
    QPen pen(Qt::white, line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    const qreal a = s * 0.17; // half of a mark's size
    switch (mark) {
    case Mark::Question: {
        QFont font;
        font.setBold(true);
        font.setPixelSize(qRound(s * 0.58));
        painter.setFont(font);
        painter.drawText(QRectF(-s / 2, -s / 2, s, s), Qt::AlignCenter, u"?"_s);
        break;
    }
    case Mark::Exclamation:
        painter.drawLine(QPointF(0, -a * 1.3), QPointF(0, a * 0.45));
        painter.drawPoint(QPointF(0, a * 1.3));
        break;
    case Mark::Cross:
        painter.drawLine(QPointF(-a, -a), QPointF(a, a));
        painter.drawLine(QPointF(-a, a), QPointF(a, -a));
        break;
    case Mark::Tick: {
        QPainterPath tick;
        tick.moveTo(-a * 1.15, 0.05 * s);
        tick.lineTo(-a * 0.3, a * 0.95);
        tick.lineTo(a * 1.2, -a * 0.85);
        painter.drawPath(tick);
        break;
    }
    case Mark::Pause:
        painter.drawLine(QPointF(-a * 0.5, -a), QPointF(-a * 0.5, a));
        painter.drawLine(QPointF(a * 0.5, -a), QPointF(a * 0.5, a));
        break;
    case Mark::Bar:
        painter.drawLine(QPointF(-a * 1.1, 0), QPointF(a * 1.1, 0));
        break;
    case Mark::Dot:
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::white);
        painter.drawEllipse(QPointF(0, 0), a * 0.6, a * 0.6);
        break;
    }
}

} // namespace

QImage noticePicture(const QString &kind, int size)
{
    const Look &look = lookOf(kind);
    QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    const QRectF disc(0.5, 0.5, size - 1.0, size - 1.0);
    // Lighter at the top, as if lit from above.
    QLinearGradient fill(disc.topLeft(), disc.bottomLeft());
    fill.setColorAt(0, look.colour.lighter(118));
    fill.setColorAt(1, look.colour.darker(108));
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    painter.drawEllipse(disc);
    painter.translate(size / 2.0, size / 2.0);
    drawMark(painter, look.mark, size);
    return image;
}

QString writeNoticePicture(const QString &folder, const QString &kind)
{
    if (!QDir().mkpath(folder))
        return {};
    // Named after our own list, never after what a collector sent.
    const QString file = QDir(folder).filePath(QString(lookOf(kind).kind) + u".png"_s);
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || !noticePicture(kind, 96).save(&out, "PNG") ||
        !out.commit())
        return {};
    return file;
}

} // namespace highraven
