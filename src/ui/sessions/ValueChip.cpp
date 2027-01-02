#include "ui/sessions/ValueChip.h"

#include "mirante/look/Card.h"
#include "mirante/look/Colors.h"
#include "mirante/look/PlainText.h"
#include "ui/rows/FilterIcons.h"

#include <QPainter>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int kPadding = 10;
constexpr int kMark = 12; // the width of the tick and the cross
constexpr int kWidest = 260;
constexpr int kIconGap = 5;

} // namespace

ValueChip::ValueChip(const QString &value, const QString &text, QWidget *parent)
    : QAbstractButton(parent), m_value(value)
{
    setText(text);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(this, &QAbstractButton::clicked, this, [this] {
        setChoice(m_choice == Choice::Any    ? Choice::Only
                  : m_choice == Choice::Only ? Choice::Not
                                             : Choice::Any);
        emit choiceChanged();
    });
    describe();
}

void ValueChip::setChoice(Choice choice)
{
    m_choice = choice;
    describe();
    update();
}

void ValueChip::setDot(const QColor &color, Symbol symbol)
{
    m_dot = color;
    m_symbol = symbol;
    update();
}

void ValueChip::setPillIcon(const PillFace &face)
{
    m_face = face;
    updateGeometry();
    update();
}

int ValueChip::iconRoom() const
{
    return filtericons::hasIcon(m_face) ? fontMetrics().ascent() + kIconGap : 0;
}

void ValueChip::setFullText(const QString &text)
{
    m_fullText = text;
    describe();
}

void ValueChip::setGone(bool isGone)
{
    m_isGone = isGone;
    describe();
    update();
}

void ValueChip::describe()
{
    const QString state = m_choice == Choice::Only  ? tr("%1: shown")
                          : m_choice == Choice::Not ? tr("%1: left out")
                                                    : tr("%1: not filtered");
    QString description = state.arg(m_fullText.isEmpty() ? text() : m_fullText);
    setAccessibleName(description);
    if (m_isGone)
        description += QLatin1Char('\n') + tr("No session has it any more.");
    setToolTip(
        mirante::plainToolTip(description + QLatin1Char('\n') +
                              (m_choice == Choice::Any    ? tr("Click to show only these")
                               : m_choice == Choice::Only ? tr("Click to leave these out")
                                                          : tr("Click to filter by it no more"))));
}

// With room for the mark in every state, so that a click moves nothing.
QSize ValueChip::sizeHint() const
{
    const int width =
        fontMetrics().horizontalAdvance(text()) + iconRoom() + 2 * kPadding + kMark + 4;
    return {std::min(width, kWidest), fontMetrics().height() + 10};
}

QSize ValueChip::minimumSizeHint() const
{
    return {40, sizeHint().height()};
}

void ValueChip::paintEvent(QPaintEvent * /*event*/)
{
    const RowStyle style(font(), palette());
    const QColor surface = mirante::Card::fillOf(palette());
    const QColor ink = palette().color(QPalette::Active, QPalette::WindowText);
    const QColor accent = m_choice == Choice::Only  ? rowcolors::busy
                          : m_choice == Choice::Not ? rowcolors::bad
                                                    : QColor();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
        painter.setOpacity(0.45);

    QPen border(accent.isValid() ? mirante::colors::mix(surface, accent, 0.55)
                                 : mirante::colors::mix(surface, ink, underMouse() ? 0.26 : 0.16));
    if (m_isGone)
        border.setStyle(Qt::DashLine);
    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange))
        border = QPen(palette().color(QPalette::Active, QPalette::Accent), 2);
    painter.setPen(border);
    const qreal tint = (accent.isValid() ? 0.13 : 0.025) + (underMouse() ? 0.05 : 0);
    painter.setBrush(mirante::colors::mix(surface, accent.isValid() ? accent : ink, tint));
    const QRectF edge = QRectF(rect()).adjusted(1, 1, -1, -1);
    painter.drawRoundedRect(edge, edge.height() / 2, edge.height() / 2);

    const QColor text = accent.isValid()
                            ? style.inked(accent)
                            : (m_isGone ? mirante::colors::mix(surface, ink, 0.6) : ink);
    const QPointF mark(kPadding + kMark / 2.0 - 1, height() / 2.0);
    const bool hasMark = m_choice != Choice::Any || m_dot.isValid();
    if (m_choice == Choice::Any && m_dot.isValid()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_dot);
        paintSymbol(painter, QRectF(mark - QPointF(4, 4), QSizeF(8, 8)), m_symbol);
    }
    painter.setPen(QPen(text, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    if (m_choice == Choice::Only) {
        painter.drawPolyline(
            QPolygonF{mark + QPointF(-4, 0), mark + QPointF(-1.3, 2.8), mark + QPointF(4, -3)});
    } else if (m_choice == Choice::Not) {
        painter.drawLine(mark + QPointF(-3, -3), mark + QPointF(3, 3));
        painter.drawLine(mark + QPointF(-3, 3), mark + QPointF(3, -3));
    }
    // In the middle while there is no mark.
    QRect room = hasMark ? rect().adjusted(kPadding + kMark + 3, 0, -kPadding + 2, 0)
                         : rect().adjusted(kPadding - 2, 0, -kPadding + 2, 0);
    if (const int iconWidth = iconRoom(); iconWidth > 0) {
        const int side = iconWidth - kIconGap;
        const int whole = iconWidth + fontMetrics().horizontalAdvance(this->text());
        if (!hasMark)
            room.adjust(std::max(0, (room.width() - whole) / 2), 0, 0, 0);
        const QColor own = m_face.color.isValid() && !accent.isValid() && !m_isGone
                               ? style.inked(m_face.color)
                               : text;
        filtericons::paint(painter, QRectF(room.x(), (height() - side) / 2.0, side, side), m_face,
                           own, style);
        room.adjust(iconWidth, 0, 0, 0);
    }
    const bool isLeft = hasMark || iconRoom() > 0;
    QFont strike = font();
    strike.setStrikeOut(m_choice == Choice::Not);
    painter.setFont(strike);
    painter.setPen(text);
    painter.drawText(
        room, Qt::AlignVCenter | Qt::TextSingleLine | (isLeft ? Qt::AlignLeft : Qt::AlignHCenter),
        fontMetrics().elidedText(this->text(), Qt::ElideMiddle, room.width()));
}

} // namespace highraven
