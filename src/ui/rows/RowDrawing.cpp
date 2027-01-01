#include "ui/rows/RowDrawing.h"

#include "mirante/look/Colors.h"
#include "ui/rows/BusyMotion.h"
#include "ui/rows/NoticePicture.h"
#include "ui/style/IconLibrary.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <optional>
#include <utility>

namespace highraven
{

namespace
{

constexpr int kEdge = 3; // at the left of a row
constexpr int kBadgePadding = 5;
constexpr int kBusyGap = 4; // after the dot of a badge
constexpr int kPillPadding = 7;
constexpr int kPillIconGap = 3;

// As high as a small capital letter and a little more.
int pillIconSize(const RowStyle &style)
{
    return style.metrics(Look::Small).ascent();
}

QFont scaled(const QFont &font, qreal factor)
{
    QFont result = font;
    if (font.pointSizeF() > 0)
        result.setPointSizeF(font.pointSizeF() * factor);
    else
        result.setPixelSize(std::max(1, int(font.pixelSize() * factor)));
    return result;
}

QFont weighted(QFont font, QFont::Weight weight)
{
    font.setWeight(weight);
    return font;
}

} // namespace

RowStyle::RowStyle(const QFont &font, const QPalette &palette)
    : m_asked(font),
      m_palette(palette),
      m_font(font),
      m_strong(weighted(font, QFont::DemiBold)),
      m_bold(weighted(font, QFont::Bold)),
      m_small(scaled(font, 0.9)),
      m_smallStrong(weighted(m_small, QFont::DemiBold)),
      m_metrics(m_font),
      m_strongMetrics(m_strong),
      m_boldMetrics(m_bold),
      m_smallMetrics(m_small),
      m_smallStrongMetrics(m_smallStrong),
      m_lineHeight(m_metrics.height() + 4),
      m_smallLineHeight(m_smallMetrics.height() + 4)
{
    // Not every font has digits of one width: the system font of macOS does not.
    for (char16_t digit = u'0'; digit <= u'9'; ++digit) {
        const QString two(2, QChar(digit));
        m_clockWidth = std::max(m_clockWidth, width(two + u':' + two, Look::Small));
    }
}

bool RowStyle::isFor(const QFont &font, const QPalette &palette) const
{
    return palette.cacheKey() == m_palette.cacheKey() && font == m_asked;
}

const QFont &RowStyle::font(Look look) const
{
    switch (look) {
    case Look::Strong:
        return m_strong;
    case Look::Bold:
        return m_bold;
    case Look::SmallStrong:
        return m_smallStrong;
    case Look::Small:
    case Look::SmallDim:
    case Look::SmallFaint:
        return m_small;
    case Look::Plain:
    case Look::Dim:
        break;
    }
    return m_font;
}

const QFontMetrics &RowStyle::metrics(Look look) const
{
    const QFont &its = font(look);
    return &its == &m_strong        ? m_strongMetrics
           : &its == &m_bold        ? m_boldMetrics
           : &its == &m_small       ? m_smallMetrics
           : &its == &m_smallStrong ? m_smallStrongMetrics
                                    : m_metrics;
}

QColor RowStyle::color(Look look) const
{
    const QColor text = m_palette.color(QPalette::Active, QPalette::Text);
    const QColor base = m_palette.color(QPalette::Active, QPalette::Base);
    switch (look) {
    case Look::Dim:
    case Look::SmallDim:
        return mirante::colors::mix(base, text, 0.68);
    case Look::SmallFaint:
        return mirante::colors::mix(base, text, 0.5);
    case Look::Plain:
    case Look::Strong:
    case Look::Bold:
    case Look::Small:
    case Look::SmallStrong:
        break;
    }
    return text;
}

int RowStyle::width(const QString &text, Look look) const
{
    return metrics(look).horizontalAdvance(text) + 1;
}

QColor RowStyle::inked(const QColor &color) const
{
    return mirante::colors::mix(color, m_palette.color(QPalette::Active, QPalette::Text),
                                mirante::colors::isDark(m_palette) ? 0.45 : 0.25);
}

QColor RowStyle::fill(const QColor &color) const
{
    return mirante::colors::mix(m_palette.color(QPalette::Active, QPalette::Base), color,
                                mirante::colors::isDark(m_palette) ? 0.32 : 0.16);
}

QColor RowStyle::tint(const QColor &color) const
{
    QColor tint = color;
    tint.setAlphaF(mirante::colors::isDark(m_palette) ? 0.16f : 0.08f);
    return tint;
}

const RowPart *RowDrawing::partAt(const QPoint &position) const
{
    for (const RowPart &part : parts) {
        // Small ones are hard to hit.
        if (part.rect.adjusted(-2, -3, 2, 3).contains(position) &&
            (!part.toolTip.isEmpty() || !part.link.isEmpty()))
            return &part;
    }
    return nullptr;
}

QColor colorOf(SessionState state)
{
    switch (state) {
    case SessionState::NeedsInput:
        return rowcolors::attention;
    case SessionState::Working:
        return rowcolors::busy;
    case SessionState::Background:
        return {0x0d, 0x94, 0x88};
    case SessionState::Error:
        return rowcolors::bad;
    case SessionState::Finished:
        return rowcolors::good;
    case SessionState::Idle:
    case SessionState::Ended:
    case SessionState::Unknown:
        break;
    }
    return rowcolors::neutral;
}

QColor colorOf(SessionStatus::Kind kind)
{
    using Kind = SessionStatus::Kind;
    switch (kind) {
    case Kind::NeedsYou:
        return colorOf(SessionState::NeedsInput);
    case Kind::Failed:
        return colorOf(SessionState::Error);
    case Kind::Working:
        return colorOf(SessionState::Working);
    case Kind::Background:
        return colorOf(SessionState::Background);
    case Kind::Waiting:
        return rowcolors::waiting;
    case Kind::Finished:
        return colorOf(SessionState::Finished);
    case Kind::SetAside: // it is not to stand out
    case Kind::Idle:
    case Kind::Ended:
    case Kind::Unknown:
        break;
    }
    return rowcolors::neutral;
}

RowLine::RowLine(RowDrawing &drawing, const RowStyle &style, int left, int right, int top,
                 int height)
    : m_drawing(drawing), m_style(style), m_left(left), m_right(right), m_top(top), m_height(height)
{
}

RowPart *RowLine::place(RowPart part, int width, int height, bool fromRight)
{
    if (width <= 0 || width > room())
        return nullptr;
    const int left = fromRight ? m_right - width : m_left;
    part.rect = QRect(left, m_top + (m_height - height) / 2, width, height);
    if (fromRight)
        m_right -= width + kGap;
    else
        m_left += width + kGap;
    return &m_drawing.parts.emplace_back(std::move(part));
}

RowPart *RowLine::text(const QString &text, Look look, int maxWidth)
{
    if (text.isEmpty())
        return nullptr;
    const int most = maxWidth < 0 ? room() : std::min(room(), maxWidth);
    const int width = std::min(m_style.width(text, look), most);
    // A letter and "…" say nothing.
    if (width < m_style.metrics(look).averageCharWidth() * 3 && width < m_style.width(text, look))
        return nullptr;
    RowPart part;
    part.text = text;
    part.look = look;
    return place(std::move(part), width, m_height);
}

int RowLine::badgeWidth(const QString &text) const
{
    return m_style.width(text, Look::Small) + 2 * kBadgePadding;
}

RowPart *RowLine::badge(const QString &text, const QColor &color, Symbol symbol)
{
    return placeBadge(text, color, false, symbol);
}

RowPart *RowLine::busyBadge(const QString &text, const QColor &color)
{
    RowPart part;
    part.kind = RowPart::Kind::Badge;
    part.text = text;
    part.look = Look::Small;
    part.color = color;
    part.isBusy = true;
    return place(std::move(part), badgeWidth(text) + kDot + kBusyGap,
                 std::min(m_height, m_style.metrics(Look::Small).height() + 2));
}

RowPart *RowLine::busy(const QColor &color, int size)
{
    RowPart *part = shape(RowPart::Kind::Busy, size, size);
    if (part)
        part->color = color;
    return part;
}

RowPart *RowLine::badgeAtEnd(const QString &text, const QColor &color)
{
    return placeBadge(text, color, true);
}

RowPart *RowLine::placeBadge(const QString &text, const QColor &color, bool fromRight,
                             Symbol symbol)
{
    RowPart part;
    part.kind = RowPart::Kind::Badge;
    part.text = text;
    part.look = Look::Small;
    part.color = color;
    part.symbol = symbol;
    const int before = symbol == Symbol::Lock ? kDot + kBusyGap : 0;
    return place(std::move(part), badgeWidth(text) + before,
                 std::min(m_height, m_style.metrics(Look::Small).height() + 2), fromRight);
}

int RowLine::solidBadgeWidth(const QString &text) const
{
    return m_style.width(text, Look::SmallStrong) + 2 * kBadgePadding;
}

RowPart *RowLine::solidBadge(const QString &text, const QColor &color, Symbol symbol)
{
    RowPart part;
    part.kind = RowPart::Kind::Badge;
    part.text = text;
    part.look = Look::SmallStrong;
    part.color = color;
    part.isSolid = true;
    part.symbol = symbol;
    const int before = symbol == Symbol::Lock ? kDot + kBusyGap : 0;
    return place(std::move(part), solidBadgeWidth(text) + before,
                 std::min(m_height, m_style.metrics(Look::Small).height() + 2));
}

int RowLine::pillWidth(const QString &text) const
{
    const int icon = pillIconSize(m_style) + 2 * kPillPadding;
    return text.isEmpty() ? icon : icon + kPillIconGap + m_style.width(text, Look::Small);
}

int RowLine::leastPillWidth() const
{
    return pillWidth({}) + kPillIconGap + 8 * m_style.metrics(Look::Small).averageCharWidth();
}

RowPart *RowLine::pill(const PillFace &face, int maxWidth)
{
    const int whole = pillWidth(face.text);
    const int width = std::min(whole, maxWidth < 0 ? room() : std::min(room(), maxWidth));
    if (width < whole && width < leastPillWidth())
        return nullptr;
    return place(pillPart(face), width, pillHeight());
}

RowPart *RowLine::pillInColumn(const PillFace &face, int width, bool fromRight)
{
    RowPart *part = place(pillPart(face), width, pillHeight(), fromRight);
    if (part)
        part->rect.setWidth(std::min(width, pillWidth(face.text)));
    return part;
}

RowPart RowLine::pillPart(const PillFace &face) const
{
    RowPart part;
    part.kind = RowPart::Kind::Pill;
    part.text = face.text;
    part.look = Look::Small;
    part.color = face.color;
    part.icon = face.icon;
    part.chosenIcon = face.chosenIcon;
    return part;
}

int RowLine::pillHeight() const
{
    return std::min(m_height, m_style.metrics(Look::Small).height() + 2);
}

RowPart *RowLine::dot(const QColor &color, Symbol symbol, int size)
{
    RowPart *part = shape(RowPart::Kind::Dot, size, size);
    if (part) {
        part->color = color;
        part->symbol = symbol;
    }
    return part;
}

RowPart *RowLine::icon(icons::Icon icon, Look look)
{
    const int side = iconSize();
    RowPart *part = shape(RowPart::Kind::Icon, side, side);
    if (part) {
        part->icon = icon;
        part->look = look;
    }
    return part;
}

RowPart *RowLine::shape(RowPart::Kind kind, int width, int height)
{
    RowPart part;
    part.kind = kind;
    return place(std::move(part), width, height);
}

RowPart *RowLine::column(const QString &text, Look look, int width)
{
    RowPart part;
    part.text = text;
    part.look = look;
    part.isRight = true;
    return place(std::move(part), width, m_height, true);
}

RowPart *RowLine::columnShape(RowPart::Kind kind, int width, int height)
{
    RowPart part;
    part.kind = kind;
    return place(std::move(part), width, height, true);
}

namespace
{

// The chosen one, or its own when none was, or when this version does not know it.
void paintIcon(QPainter &painter, const QRectF &rect, const RowPart &part, const QColor &ink,
               const RowStyle &style)
{
    if (!iconlibrary::paint(painter, rect, part.chosenIcon, ink,
                            style.palette().color(QPalette::Base)))
        icons::paint(painter, rect, part.icon, ink);
}

void paintText(QPainter &painter, const RowPart &part, const QRect &rect, const RowStyle &style,
               const QColor &color, int flags)
{
    QFont font = style.font(part.look);
    font.setItalic(part.isItalic);
    painter.setFont(font);
    painter.setPen(color);
    painter.drawText(rect, flags | Qt::AlignVCenter | Qt::TextSingleLine,
                     style.metrics(part.look).elidedText(part.text, Qt::ElideRight, rect.width()));
}

// A dot whose color fades down and up.
void paintBusy(QPainter &painter, const QRectF &rect, QColor color)
{
    color.setAlphaF(float(color.alphaF() * busymotion::strength()));
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(rect);
}

// A light band that glides along a bar, from before its start to after its end.
void paintSweep(QPainter &painter, const QRectF &rect, const RowStyle &style)
{
    const std::optional<qreal> done = busymotion::sweep();
    if (!done)
        return;
    const qreal width = std::clamp(rect.width() * 0.4, 24.0, 80.0);
    const QRectF band(rect.x() - width + (rect.width() + width) * *done, rect.y(), width,
                      rect.height());
    const auto light = [&](float alpha) {
        QColor color(Qt::white);
        color.setAlphaF(alpha);
        return color;
    };
    QLinearGradient gradient(band.topLeft(), band.topRight());
    gradient.setColorAt(0, light(0));
    gradient.setColorAt(0.5, light(mirante::colors::isDark(style.palette()) ? 0.4F : 0.65F));
    gradient.setColorAt(1, light(0));
    painter.fillRect(band, gradient);
}

void paintArrow(QPainter &painter, const QRectF &rect, qreal share, const QColor &color)
{
    const QPointF c = rect.center();
    const qreal r = 3.2;
    QPolygonF line;
    if (share < 0)
        line << c + QPointF(-r, r / 2) << c + QPointF(0, -r / 2) << c + QPointF(r, r / 2);
    else if (share > 0)
        line << c + QPointF(-r, -r / 2) << c + QPointF(0, r / 2) << c + QPointF(r, -r / 2);
    else
        line << c + QPointF(-r / 2, -r) << c + QPointF(r / 2, 0) << c + QPointF(-r / 2, r);
    painter.setPen(QPen(color, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    painter.drawPolyline(line);
}

// What is not filled of a meter or a pie.
QColor trackColor(const RowStyle &style)
{
    return mirante::colors::mix(style.palette().color(QPalette::Base),
                                style.palette().color(QPalette::Text), 0.16);
}

void paintChart(QPainter &painter, const QRectF &rect, const RowPart &part, const RowStyle &style)
{
    QPainterPath shape;
    shape.addRoundedRect(rect, 2, 2);
    QColor ground = trackColor(style);
    ground.setAlphaF(ground.alphaF() * 0.5F); // it is much larger than that of a meter
    painter.fillPath(shape, ground);
    painter.save();
    painter.setClipPath(shape, Qt::IntersectClip);
    const QRectF plot = rect.adjusted(1, 1, -1, -1); // room for the line at 0 and at 1
    QColor under = part.color;
    under.setAlphaF(0.3F);
    painter.setPen(QPen(part.color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    for (const std::vector<QPointF> &run : part.runs) {
        QPolygonF line;
        for (const QPointF &point : run) {
            line << QPointF(plot.left() + point.x() * plot.width(),
                            plot.bottom() - point.y() * plot.height());
        }
        if (line.size() < 2) {
            painter.drawPoints(line);
            continue;
        }
        QPainterPath area;
        area.addPolygon(line);
        area.lineTo(line.last().x(), rect.bottom());
        area.lineTo(line.first().x(), rect.bottom());
        area.closeSubpath();
        painter.fillPath(area, under);
        painter.drawPolyline(line);
    }
    painter.restore();
}

// Every part of a bar shows, even one check of hundreds.
void paintSegments(QPainter &painter, const QRectF &rect, const RowPart &part)
{
    const std::vector<std::pair<QColor, int>> &segments = part.segments;
    constexpr qreal gap = 1;
    constexpr qreal least = 2;
    qreal total = 0;
    for (const auto &[color, size] : segments)
        total += size;
    if (total <= 0)
        return;
    const qreal room =
        rect.width() - gap * qreal(segments.size() - 1) - least * qreal(segments.size());
    qreal x = rect.x();
    painter.setPen(Qt::NoPen);
    for (size_t i = 0; i < segments.size(); ++i) {
        const auto &[color, size] = segments[i];
        const qreal width = least + std::max<qreal>(0, room) * size / total;
        painter.fillRect(QRectF(x, rect.y(), width, rect.height()), color);
        if (i < part.fills.size() && part.fills[i] > 0)
            painter.fillRect(QRectF(x, rect.y(), width * part.fills[i], rect.height()), part.fill);
        x += width + gap;
    }
}

} // namespace

namespace
{

// Full, as its lines would be too thin at this size.
QPainterPath lockIn(const QRectF &rect)
{
    // In a square of 10.
    QPainterPath bow;
    bow.moveTo(2.9, 5);
    bow.lineTo(2.9, 3);
    bow.arcTo(QRectF(2.9, 0.9, 4.2, 4.2), 180, -180);
    bow.lineTo(7.1, 5);
    QPainterPathStroker stroker;
    stroker.setWidth(1.6);
    stroker.setCapStyle(Qt::FlatCap);
    QPainterPath body;
    body.addRoundedRect(QRectF(1, 4.4, 8, 5.6), 1.2, 1.2);
    const QTransform place =
        QTransform::fromTranslate(rect.x(), rect.y()).scale(rect.width() / 10, rect.height() / 10);
    return place.map(stroker.createStroke(bow).united(body));
}

} // namespace

void paintSymbol(QPainter &painter, const QRectF &rect, Symbol symbol)
{
    switch (symbol) {
    case Symbol::Circle:
        painter.drawEllipse(rect);
        break;
    case Symbol::Square:
        painter.drawRoundedRect(rect, 1.5, 1.5);
        break;
    case Symbol::Lock:
        painter.drawPath(lockIn(rect));
        break;
    }
}

void paintUnderRow(QPainter &painter, const RowDrawing &drawing, const QRect &rect,
                   const RowStyle &style)
{
    const QColor base = style.palette().color(QPalette::Base);
    if (drawing.fill.isValid() && drawing.fill != base)
        painter.fillRect(rect, drawing.fill);
    if (drawing.edge.isValid())
        painter.fillRect(QRect(rect.topLeft(), QSize(kEdge, rect.height())), drawing.edge);
    if (drawing.hasLine) {
        painter.fillRect(QRect(rect.left(), rect.bottom(), rect.width(), 1),
                         mirante::colors::mix(base, style.palette().color(QPalette::Text), 0.09));
    }
}

void paintRow(QPainter &painter, const RowDrawing &drawing, const QPoint &at, const RowStyle &style)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    if (drawing.isFaded)
        painter.setOpacity(0.55);
    for (const RowPart &part : drawing.parts) {
        const QRect rect = part.rect.translated(at);
        switch (part.kind) {
        case RowPart::Kind::Text:
            paintText(painter, part, rect, style,
                      part.color.isValid() ? style.inked(part.color) : style.color(part.look),
                      part.isRight ? Qt::AlignRight : Qt::AlignLeft);
            break;
        case RowPart::Kind::Badge: {
            if (part.isGuess) {
                QPen pen(style.inked(part.color), 1);
                pen.setDashPattern({3, 2});
                painter.setPen(pen);
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
            } else {
                painter.setPen(Qt::NoPen);
                painter.setBrush(part.isSolid ? part.color : style.fill(part.color));
                painter.drawRoundedRect(rect, 4, 4);
            }
            const QColor ink = part.isSolid ? QColor(Qt::white) : style.inked(part.color);
            const int padding = kBadgePadding - 1;
            const bool isLocked = part.symbol == Symbol::Lock;
            const int before = part.isBusy || isLocked ? RowLine::kDot + kBusyGap : 0;
            const QRectF dot(rect.x() + kBadgePadding,
                             rect.y() + (rect.height() - RowLine::kDot) / 2.0, RowLine::kDot,
                             RowLine::kDot);
            if (part.isBusy) {
                paintBusy(painter, dot, style.inked(part.color));
            } else if (isLocked) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(ink);
                paintSymbol(painter, dot, part.symbol);
            }
            paintText(painter, part, rect.adjusted(padding + before, 0, -padding, 0), style, ink,
                      Qt::AlignHCenter);
            break;
        }
        case RowPart::Kind::Icon:
            paintIcon(painter, rect, part,
                      part.color.isValid() ? style.inked(part.color) : style.color(part.look),
                      style);
            break;
        case RowPart::Kind::Picture:
            part.picture.paint(&painter, rect);
            break;
        case RowPart::Kind::Project:
            NoticePicture::paintProject(painter, rect, part.text, part.chosenIcon);
            break;
        case RowPart::Kind::Pill: {
            if (!part.isPlain) {
                QColor outline = part.color;
                outline.setAlphaF(0.5f); // also over a selected row
                painter.setPen(outline);
                painter.setBrush(style.tint(part.color));
                const QRectF edge = QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5);
                painter.drawRoundedRect(edge, edge.height() / 2, edge.height() / 2);
            }
            const int side = pillIconSize(style);
            const QRectF icon(rect.x() + kPillPadding, rect.y() + (rect.height() - side) / 2.0,
                              side, side);
            paintIcon(painter, icon, part, style.inked(part.color), style);
            if (part.text.isEmpty())
                break;
            paintText(painter, part,
                      rect.adjusted(kPillPadding + side + kPillIconGap, 0, -kPillPadding, 0), style,
                      style.color(part.look), Qt::AlignLeft);
            break;
        }
        case RowPart::Kind::Dot:
            if (part.isGuess || part.isOutline) {
                QPen pen(part.color, 1.6);
                if (part.isGuess && part.isOutline) {
                    pen.setCapStyle(Qt::FlatCap);
                    pen.setDashPattern({1.8, 1.2});
                }
                painter.setPen(pen);
                painter.setBrush(style.palette().color(QPalette::Base));
                paintSymbol(painter, QRectF(rect).adjusted(0.8, 0.8, -0.8, -0.8), part.symbol);
            } else {
                painter.setPen(Qt::NoPen);
                painter.setBrush(part.color);
                paintSymbol(painter, rect, part.symbol);
            }
            break;
        case RowPart::Kind::Busy:
            paintBusy(painter, rect, part.color);
            break;
        case RowPart::Kind::Done:
        case RowPart::Kind::Failed: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(style.fill(part.color));
            painter.drawEllipse(rect);
            const QPointF middle = QRectF(rect).center();
            const qreal unit = rect.width() / 12.0;
            painter.setPen(QPen(style.inked(part.color), 1.5 * unit, Qt::SolidLine, Qt::RoundCap,
                                Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            const auto draw = [&](std::initializer_list<QPointF> points) {
                QPolygonF line;
                for (const QPointF &point : points)
                    line.append(middle + point * unit);
                painter.drawPolyline(line);
            };
            if (part.kind == RowPart::Kind::Done) {
                draw({{-2.6, 0.2}, {-0.7, 2.1}, {2.8, -1.9}});
            } else {
                draw({{-2.0, -2.0}, {2.0, 2.0}});
                draw({{-2.0, 2.0}, {2.0, -2.0}});
            }
            break;
        }
        case RowPart::Kind::Rail:
            painter.fillRect(rect, trackColor(style));
            break;
        case RowPart::Kind::Arrow:
            paintArrow(painter, rect, part.share, style.color(Look::Dim));
            break;
        case RowPart::Kind::Steps: {
            QRectF steps(rect);
            QPainterPath shape;
            if (part.stepsHeight > 0) {
                steps.setTop(rect.y() + rect.height() - part.stepsHeight);
                const QRectF meter(rect.x(), rect.y(), rect.width(),
                                   rect.height() - part.stepsHeight - part.stepsGap);
                shape.addRoundedRect(meter, 2, 2);
                painter.fillPath(shape, trackColor(style));
                painter.save();
                painter.setClipPath(shape);
                painter.fillRect(
                    QRectF(meter.x(), meter.y(), meter.width() * part.share, meter.height()),
                    part.color);
                painter.restore();
            }
            const qreal round = std::min<qreal>(2, steps.height() / 2);
            shape.addRoundedRect(steps, round, round);
            painter.save();
            painter.setClipPath(shape);
            paintSegments(painter, steps, part);
            if (part.isBusy)
                paintSweep(painter, rect, style);
            painter.restore();
            break;
        }
        case RowPart::Kind::Pie: {
            constexpr int whole = 360 * 16;
            painter.setPen(Qt::NoPen);
            painter.setBrush(trackColor(style));
            painter.drawEllipse(rect);
            painter.setBrush(part.color);
            // From the top, and against the direction in which angles grow.
            painter.drawPie(rect, whole / 4, -qRound(whole * part.share));
            break;
        }
        case RowPart::Kind::Ring: {
            constexpr int whole = 360 * 16;
            constexpr qreal thick = 3;
            const QRectF middle =
                QRectF(rect).adjusted(thick / 2, thick / 2, -thick / 2, -thick / 2);
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(trackColor(style), thick));
            painter.drawEllipse(middle);
            if (part.share > 0) {
                painter.setPen(QPen(part.color, thick, Qt::SolidLine, Qt::FlatCap));
                painter.drawArc(middle, whole / 4, -qRound(whole * part.share));
            }
            break;
        }
        case RowPart::Kind::Meter: {
            painter.setPen(Qt::NoPen);
            painter.setBrush(trackColor(style));
            painter.drawRoundedRect(rect, 2, 2);
            QPainterPath shape;
            shape.addRoundedRect(rect, 2, 2);
            painter.save();
            painter.setClipPath(shape);
            painter.fillRect(QRectF(rect.x(), rect.y(), rect.width() * part.share, rect.height()),
                             part.color);
            if (part.isBusy)
                paintSweep(painter, rect, style);
            painter.restore();
            break;
        }
        case RowPart::Kind::Chart:
            paintChart(painter, rect, part, style);
            break;
        case RowPart::Kind::Segments:
            paintSegments(painter, rect, part);
            if (part.isBusy) {
                painter.save();
                painter.setClipRect(rect, Qt::IntersectClip);
                paintSweep(painter, rect, style);
                painter.restore();
            }
            break;
        case RowPart::Kind::Question:
        case RowPart::Kind::Failure:
            painter.setPen(Qt::NoPen);
            painter.setBrush(style.fill(part.color));
            painter.drawEllipse(rect);
            painter.setPen(style.inked(part.color));
            painter.setFont(style.font(Look::Small));
            painter.drawText(rect, Qt::AlignCenter,
                             part.kind == RowPart::Kind::Failure ? QStringLiteral("!")
                                                                 : QStringLiteral("?"));
            break;
        }
    }
    painter.restore();
}

} // namespace highraven
