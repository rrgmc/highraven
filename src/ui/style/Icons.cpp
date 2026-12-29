#include "ui/style/Icons.h"

#include "dialogs/PaintedIconEngine.h"
#include "ui/style/IconLibrary.h"

#include <QGuiApplication>
#include <QHash>
#include <QPainterPath>
#include <QPalette>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace highraven::icons
{

namespace
{

// Every icon is drawn on a 16 by 16 grid.
constexpr qreal grid = 16;

QPolygonF line(std::initializer_list<QPointF> points)
{
    return QPolygonF(QList<QPointF>(points));
}

void dot(QPainter *p, QPointF center, qreal radius)
{
    p->save();
    p->setBrush(p->pen().color());
    p->setPen(Qt::NoPen);
    p->drawEllipse(center, radius, radius);
    p->restore();
}

// A pencil that points down to the left, with the line where its tip is cut.
void pencil(QPainter *p)
{
    QPainterPath body;
    body.moveTo(2.6, 13.4);
    body.lineTo(3.4, 10);
    body.lineTo(10.8, 2.6);
    body.lineTo(13.4, 5.2);
    body.lineTo(6, 12.6);
    body.closeSubpath();
    p->drawPath(body);
    p->drawLine(QPointF(9, 4.4), QPointF(11.6, 7));
}

// A line of commits, and one that leaves it.
void branch(QPainter *p)
{
    p->drawEllipse(QPointF(4.6, 3.6), 1.7, 1.7);
    p->drawEllipse(QPointF(4.6, 12.4), 1.7, 1.7);
    p->drawEllipse(QPointF(11.6, 5.2), 1.7, 1.7);
    p->drawLine(QPointF(4.6, 5.3), QPointF(4.6, 10.7));
    QPainterPath path;
    path.moveTo(11.6, 6.9);
    path.cubicTo(11.6, 9.6, 4.6, 7.8, 4.6, 10.7);
    p->drawPath(path);
}

// Two lines that join into an arrow. Without circles, so that it is not taken for a branch.
void merge(QPainter *p)
{
    p->drawPolyline(line({{2.4, 3.4}, {4.6, 3.4}, {9, 8}, {13.6, 8}}));
    p->drawPolyline(line({{2.4, 12.6}, {4.6, 12.6}, {9, 8}}));
    p->drawPolyline(line({{10.8, 5.2}, {13.6, 8}, {10.8, 10.8}}));
}

// An arrow that turns back to the left. Mirrored, it is redo.
void undo(QPainter *p)
{
    QPainterPath path;
    path.moveTo(3, 6.2);
    path.lineTo(9.4, 6.2);
    path.arcTo(QRectF(6.1, 6.2, 6.6, 6.6), 90, -180);
    path.lineTo(6, 12.8);
    p->drawPath(path);
    p->drawPolyline(line({{5.9, 3.3}, {3, 6.2}, {5.9, 9.1}}));
}

// A window with an arrow that leaves it, or goes into it.
void window(QPainter *p, bool in)
{
    p->drawPolyline(line({{7.4, 3.4}, {2.6, 3.4}, {2.6, 13.4}, {12.6, 13.4}, {12.6, 8.6}}));
    p->drawLine(QPointF(7, 9), QPointF(13.4, 2.6));
    if (in)
        p->drawPolyline(line({{7, 5.4}, {7, 9}, {10.6, 9}}));
    else
        p->drawPolyline(line({{9.6, 2.6}, {13.4, 2.6}, {13.4, 6.4}}));
}

void draw(QPainter *p, Icon which)
{
    switch (which) {
    case Icon::Plus:
        p->drawLine(QPointF(8, 3.2), QPointF(8, 12.8));
        p->drawLine(QPointF(3.2, 8), QPointF(12.8, 8));
        break;
    case Icon::Branch:
        branch(p);
        break;
    case Icon::Pulls:
        merge(p);
        break;
    case Icon::Undo:
        undo(p);
        break;
    case Icon::Redo:
        p->translate(grid, 0);
        p->scale(-1, 1);
        undo(p);
        break;
    case Icon::Edit:
        pencil(p);
        break;
    case Icon::Duplicate: // a sheet on another
        p->drawRoundedRect(QRectF(5.6, 5.6, 8, 8), 1.4, 1.4);
        p->drawPolyline(line({{3.6, 10.4}, {2.4, 10.4}, {2.4, 2.4}, {10.4, 2.4}, {10.4, 3.6}}));
        break;
    case Icon::Delete: // a bin
        p->drawLine(QPointF(2.6, 4.2), QPointF(13.4, 4.2));
        p->drawPolyline(line({{6, 4.2}, {6, 2.4}, {10, 2.4}, {10, 4.2}}));
        p->drawPolyline(line({{4, 4.2}, {4.7, 13.8}, {11.3, 13.8}, {12, 4.2}}));
        p->drawLine(QPointF(6.8, 6.8), QPointF(7, 11.2));
        p->drawLine(QPointF(9.2, 6.8), QPointF(9, 11.2));
        break;
    case Icon::Default: // a tick
        p->drawPolyline(line({{2.8, 8.6}, {6.4, 12.2}, {13.2, 4.4}}));
        break;
    case Icon::Dashboards:
        p->drawRoundedRect(QRectF(4.6, 2.2, 9.2, 7.6), 1, 1);
        p->drawPolyline(line({{2.2, 5.2}, {2.2, 13.8}, {10.8, 13.8}}));
        p->drawLine(QPointF(8.4, 2.2), QPointF(8.4, 9.8));
        break;
    case Icon::AddPanel:
        p->drawPolyline(line({{8, 13.4}, {2.4, 13.4}, {2.4, 2.8}, {13.6, 2.8}, {13.6, 7.6}}));
        p->drawLine(QPointF(2.4, 5.8), QPointF(13.6, 5.8));
        p->drawLine(QPointF(12, 10), QPointF(12, 15));
        p->drawLine(QPointF(9.5, 12.5), QPointF(14.5, 12.5));
        break;
    case Icon::Maximize:
        p->drawPolyline(line({{9.8, 2.5}, {13.5, 2.5}, {13.5, 6.2}}));
        p->drawLine(QPointF(13.5, 2.5), QPointF(9.2, 6.8));
        p->drawPolyline(line({{6.2, 13.5}, {2.5, 13.5}, {2.5, 9.8}}));
        p->drawLine(QPointF(2.5, 13.5), QPointF(6.8, 9.2));
        break;
    case Icon::Restore:
        p->drawPolyline(line({{9.2, 3.1}, {9.2, 6.8}, {12.9, 6.8}}));
        p->drawLine(QPointF(13.5, 2.5), QPointF(9.2, 6.8));
        p->drawPolyline(line({{6.8, 12.9}, {6.8, 9.2}, {3.1, 9.2}}));
        p->drawLine(QPointF(2.5, 13.5), QPointF(6.8, 9.2));
        break;
    case Icon::More:
        for (const qreal y : {3.4, 8.0, 12.6})
            dot(p, QPointF(8, y), 1.15);
        break;
    case Icon::Detach:
        window(p, false);
        break;
    case Icon::PutBack:
        window(p, true);
        break;
    case Icon::Close:
        p->drawLine(QPointF(4, 4), QPointF(12, 12));
        p->drawLine(QPointF(12, 4), QPointF(4, 12));
        break;
    case Icon::Filter:
    case Icon::FilterOn: {
        const QPolygonF funnel =
            line({{2.4, 3.2}, {13.6, 3.2}, {9.6, 8.4}, {9.6, 12}, {6.4, 13.6}, {6.4, 8.4}});
        if (which == Icon::FilterOn)
            p->setBrush(p->pen().color());
        p->drawPolygon(funnel);
        break;
    }
    case Icon::FilterClear:
        p->drawPolygon(
            line({{1.4, 2.6}, {12, 2.6}, {8.3, 7.4}, {8.3, 11}, {5.1, 12.6}, {5.1, 7.4}}));
        p->drawLine(QPointF(10.8, 10.2), QPointF(14.4, 13.8));
        p->drawLine(QPointF(14.4, 10.2), QPointF(10.8, 13.8));
        break;
    case Icon::Back:
        p->drawPolyline(line({{9.8, 3.6}, {5.4, 8}, {9.8, 12.4}}));
        break;
    case Icon::Forward:
        p->drawPolyline(line({{6.2, 3.6}, {10.6, 8}, {6.2, 12.4}}));
        break;
    case Icon::Reload: // an open circle with an arrow at its end
        p->drawArc(QRectF(3, 3, 10, 10), 60 * 16, 290 * 16);
        p->drawPolyline(line({{10.6, 1.4}, {10.4, 3.8}, {7.9, 4.0}}));
        break;
    case Icon::Search: // a lens
        p->drawEllipse(QPointF(6.8, 6.8), 4.4, 4.4);
        p->drawLine(QPointF(10, 10), QPointF(13.8, 13.8));
        break;
    case Icon::Pause:
        p->drawLine(QPointF(5.6, 3.4), QPointF(5.6, 12.6));
        p->drawLine(QPointF(10.4, 3.4), QPointF(10.4, 12.6));
        break;
    case Icon::Resume:
        p->drawPolygon(line({{4.6, 3}, {12.8, 8}, {4.6, 13}}));
        break;
    case Icon::Category: // a tag
        p->drawPolygon(line({{2.6, 2.6}, {8, 2.6}, {13.6, 8.2}, {8.2, 13.6}, {2.6, 8}}));
        dot(p, QPointF(5.6, 5.6), 1.1);
        break;
    case Icon::Status: // a light
        p->drawEllipse(QPointF(8, 8), 5.4, 5.4);
        dot(p, QPointF(8, 8), 2.2);
        break;
    case Icon::ActiveNow: // a bolt
        p->drawPolygon(
            line({{9.4, 1.8}, {3.4, 9.2}, {7.4, 9.2}, {6.6, 14.2}, {12.6, 6.8}, {8.6, 6.8}}));
        break;
    case Icon::Tasks: // a list with one done and one to do
        p->drawPolyline(line({{2, 4.6}, {3.6, 6.2}, {6.4, 2.8}}));
        p->drawLine(QPointF(9, 4.6), QPointF(14, 4.6));
        p->drawEllipse(QPointF(4.2, 11.6), 1.7, 1.7);
        p->drawLine(QPointF(9, 11.6), QPointF(14, 11.6));
        break;
    case Icon::Summary: // a paragraph
        p->drawLine(QPointF(2.4, 3.8), QPointF(13.6, 3.8));
        p->drawLine(QPointF(2.4, 8), QPointF(13.6, 8));
        p->drawLine(QPointF(2.4, 12.2), QPointF(8.6, 12.2));
        break;
    case Icon::Note: // a sheet with a folded corner
        p->drawPolygon(line({{2.6, 2.6}, {13.4, 2.6}, {13.4, 9.2}, {9.2, 13.4}, {2.6, 13.4}}));
        p->drawPolyline(line({{13.4, 9.2}, {9.2, 9.2}, {9.2, 13.4}}));
        break;
    case Icon::Marks: { // a star
        QPolygonF star;
        for (int point = 0; point < 10; ++point) {
            const double angle = (point * 36 - 90) * std::numbers::pi / 180;
            const double radius = point % 2 == 0 ? 6.6 : 2.9;
            star << QPointF(8 + radius * std::cos(angle), 8.5 + radius * std::sin(angle));
        }
        p->drawPolygon(star);
        break;
    }
    case Icon::Level: // a flag
        p->drawLine(QPointF(4, 2.2), QPointF(4, 14));
        p->drawPolyline(line({{4, 3}, {12.8, 3}, {10.6, 5.9}, {12.8, 8.8}, {4, 8.8}}));
        break;
    case Icon::Pin: // a push pin
        p->drawLine(QPointF(5.4, 2.2), QPointF(10.6, 2.2));
        p->drawPolygon(
            line({{6.6, 2.2}, {9.4, 2.2}, {9.4, 6.6}, {11.8, 9.6}, {4.2, 9.6}, {6.6, 6.6}}));
        p->drawLine(QPointF(8, 9.6), QPointF(8, 14.2));
        break;
    case Icon::Settings: // sliders
        for (const auto &[y, x] : {std::pair{3.6, 10.4}, {8.0, 5.6}, {12.4, 9.2}}) {
            p->drawLine(QPointF(2.2, y), QPointF(13.8, y));
            p->save();
            p->setBrush(p->pen().color());
            p->drawEllipse(QPointF(x, y), 1.5, 1.5);
            p->restore();
        }
        break;
    case Icon::SessionLayout: // the line of a session: its status, its title, and what is below
        p->drawRoundedRect(QRectF(1.8, 2.4, 12.4, 11.2), 1.4, 1.4);
        dot(p, QPointF(4.8, 6.2), 1.15);
        p->drawLine(QPointF(7.4, 6.2), QPointF(11.6, 6.2));
        p->drawLine(QPointF(4.4, 10), QPointF(9.4, 10));
        break;
    case Icon::TitleBar: // a panel with a filled bar over it
        p->drawRoundedRect(QRectF(1.8, 2.4, 12.4, 11.2), 1.4, 1.4);
        for (const qreal y : {4.1, 5.4})
            p->drawLine(QPointF(3.2, y), QPointF(12.8, y));
        p->drawLine(QPointF(1.8, 6.6), QPointF(14.2, 6.6));
        break;
    case Icon::Pills: // two, each with its icon
        for (const auto &[y, width] : {std::pair(2.4, 12.4), std::pair(9.0, 8.6)}) {
            p->drawRoundedRect(QRectF(1.8, y, width, 4.6), 2.3, 2.3);
            dot(p, QPointF(4.4, y + 2.3), 0.9);
        }
        break;
    case Icon::Sessions:
        for (const qreal y : {3.8, 8.0, 12.2}) {
            dot(p, QPointF(3.4, y), 1.15);
            p->drawLine(QPointF(6.6, y), QPointF(13.4, y));
        }
        break;
    case Icon::SessionCounts: // a heading over three boxes
        p->drawLine(QPointF(2.2, 4), QPointF(9.4, 4));
        for (const qreal x : {2.2, 6.5, 10.8})
            p->drawRoundedRect(QRectF(x, 7.4, 3, 5.6), 0.8, 0.8);
        break;
    case Icon::SessionDetails: // a card with a title and its text
        p->drawRoundedRect(QRectF(2.2, 2.6, 11.6, 10.8), 1.8, 1.8);
        dot(p, QPointF(5.2, 5.8), 1.0);
        p->drawLine(QPointF(7.8, 5.8), QPointF(11, 5.8));
        p->drawLine(QPointF(5, 8.6), QPointF(11, 8.6));
        p->drawLine(QPointF(5, 10.9), QPointF(9, 10.9));
        break;
    case Icon::Activity:
        p->drawPolyline(
            line({{1.8, 8.4}, {4.8, 8.4}, {6.6, 3.4}, {9.4, 12.8}, {11.2, 8.4}, {14.2, 8.4}}));
        break;
    case Icon::Notifications: { // a bell
        QPainterPath bell;
        bell.moveTo(2.8, 11.6);
        bell.cubicTo(4.6, 10.2, 4.2, 8.4, 4.4, 6.6);
        bell.cubicTo(4.7, 1.4, 11.3, 1.4, 11.6, 6.6);
        bell.cubicTo(11.8, 8.4, 11.4, 10.2, 13.2, 11.6);
        bell.closeSubpath();
        p->drawPath(bell);
        dot(p, QPointF(8, 13.8), 1.1);
        break;
    }
    case Icon::Hours:
        p->drawEllipse(QPointF(8, 8), 5.8, 5.8);
        p->drawPolyline(line({{8, 4.6}, {8, 8}, {10.4, 9.6}}));
        break;
    case Icon::Usage: // three bars, each filled in part
        for (const auto &[y, filled] :
             {std::pair(4.0, 9.0), std::pair(8.0, 5.0), std::pair(12.0, 11.4)}) {
            p->drawLine(QPointF(2.2, y), QPointF(2.2 + filled, y));
            dot(p, QPointF(13.8, y), 0.8);
        }
        break;
    case Icon::Unknown: {
        QPainterPath mark;
        mark.moveTo(5.4, 5.8);
        mark.cubicTo(5.4, 1.8, 11, 2.2, 10.6, 6);
        mark.cubicTo(10.4, 7.8, 8, 7.8, 8, 10);
        p->drawPath(mark);
        dot(p, QPointF(8, 12.9), 0.9);
        break;
    }
    case Icon::Project:
        p->drawPolygon(
            line({{2.2, 13}, {2.2, 3.4}, {6.4, 3.4}, {8, 5.4}, {13.8, 5.4}, {13.8, 13}}));
        break;
    case Icon::Machine:
        p->drawRoundedRect(QRectF(2, 2.8, 12, 8), 1, 1);
        p->drawLine(QPointF(5.4, 13.6), QPointF(10.6, 13.6));
        break;
    case Icon::Account: {
        p->drawEllipse(QPointF(8, 5.2), 2.8, 2.8);
        QPainterPath shoulders;
        shoulders.moveTo(2.8, 13.8);
        shoulders.cubicTo(3.2, 8.8, 12.8, 8.8, 13.2, 13.8);
        p->drawPath(shoulders);
        break;
    }
    case Icon::Agent: // a small robot
        p->drawRoundedRect(QRectF(2.8, 5.4, 10.4, 7.8), 1.6, 1.6);
        p->drawLine(QPointF(8, 5.4), QPointF(8, 2.6));
        dot(p, QPointF(5.9, 9.2), 1);
        dot(p, QPointF(10.1, 9.2), 1);
        break;
    case Icon::AgentClaude: { // it talks
        QPainterPath bubble;
        bubble.addRoundedRect(QRectF(2.2, 2.8, 11.6, 8), 2, 2);
        p->drawPath(bubble);
        p->drawPolyline(line({{5, 10.8}, {5, 13.6}, {8, 10.8}}));
        break;
    }
    case Icon::AgentCodex: // code
        p->drawPolyline(line({{5, 4.4}, {1.8, 8}, {5, 11.6}}));
        p->drawPolyline(line({{11, 4.4}, {14.2, 8}, {11, 11.6}}));
        p->drawLine(QPointF(9.2, 3.4), QPointF(6.8, 12.6));
        break;
    case Icon::AgentGemini: { // the twins
        QPainterPath twins;
        twins.moveTo(3, 2.8);
        twins.quadTo(8, 5.2, 13, 2.8);
        twins.moveTo(3, 13.2);
        twins.quadTo(8, 10.8, 13, 13.2);
        p->drawPath(twins);
        p->drawLine(QPointF(6.2, 4), QPointF(6.2, 12));
        p->drawLine(QPointF(9.8, 4), QPointF(9.8, 12));
        break;
    }
    case Icon::AgentAntigravity: // up from the ground
        p->drawLine(QPointF(3, 13.4), QPointF(13, 13.4));
        p->drawLine(QPointF(8, 10.6), QPointF(8, 2.8));
        p->drawPolyline(line({{4.6, 6.2}, {8, 2.8}, {11.4, 6.2}}));
        break;
    case Icon::AgentCursor: // of a text
        p->drawLine(QPointF(8, 3.8), QPointF(8, 12.2));
        p->drawPolyline(line({{5.4, 2.6}, {8, 3.8}, {10.6, 2.6}}));
        p->drawPolyline(line({{5.4, 13.4}, {8, 12.2}, {10.6, 13.4}}));
        break;
    case Icon::AgentGrok: // it looks closely
        p->drawEllipse(QPointF(7, 7), 4.2, 4.2);
        p->drawLine(QPointF(10.1, 10.1), QPointF(13.4, 13.4));
        break;
    }
}

class LineIcon : public PaintedIconEngine
{
public:
    explicit LineIcon(Icon which, QString chosen = {}) : m_which(which), m_chosen(std::move(chosen))
    {
    }

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode,
               QIcon::State /*state*/) override
    {
        const auto group = mode == QIcon::Disabled ? QPalette::Disabled : QPalette::Active;
        const auto role =
            mode == QIcon::Selected ? QPalette::HighlightedText : QPalette::WindowText;
        QColor color = QGuiApplication::palette().color(group, role);
        // A little softer than text, which is thinner.
        if (mode != QIcon::Selected)
            color.setAlphaF(color.alphaF() * 0.85f);

        if (!iconlibrary::paint(*painter, rect, m_chosen, color,
                                QGuiApplication::palette().color(group, QPalette::Window)))
            icons::paint(*painter, rect, m_which, color);
    }

    QIconEngine *clone() const override { return new LineIcon(*this); }

private:
    Icon m_which;
    QString m_chosen; // of the icon set
};

} // namespace

Icon forAgent(const QString &agent)
{
    static const QHash<QString, Icon> known{
        {QStringLiteral("claude"), Icon::AgentClaude},
        {QStringLiteral("codex"), Icon::AgentCodex},
        {QStringLiteral("gemini"), Icon::AgentGemini},
        {QStringLiteral("antigravity"), Icon::AgentAntigravity},
        {QStringLiteral("cursor"), Icon::AgentCursor},
        {QStringLiteral("grok"), Icon::AgentGrok},
    };
    return known.value(agent, Icon::Agent);
}

QIcon icon(Icon which)
{
    return QIcon(new LineIcon(which));
}

QIcon chosenIcon(const QString &id, Icon plain)
{
    return QIcon(new LineIcon(plain, id));
}

void paint(QPainter &painter, const QRectF &rect, Icon which, const QColor &color)
{
    const qreal side = std::min(rect.width(), rect.height());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(rect.x() + (rect.width() - side) / 2, rect.y() + (rect.height() - side) / 2);
    painter.scale(side / grid, side / grid);
    painter.setPen(QPen(color, 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    draw(&painter, which);
    painter.restore();
}

} // namespace highraven::icons
