#include "ui/style/CommandButton.h"

#include "ui/style/Card.h"
#include "ui/style/Colours.h"

#include <QPainter>
#include <QStyleOptionToolButton>

namespace highraven
{

namespace
{

constexpr qreal kRadius = 5;
constexpr int kPadding = 12;
constexpr int kArrow = 8;      // the width of one
constexpr int kMenuWidth = 26; // the part that opens the menu beside a command

void drawArrow(QPainter &painter, const QPointF &at)
{
    painter.drawPolyline(
        QPolygonF{at + QPointF(-3.2, -1.6), at + QPointF(0, 1.6), at + QPointF(3.2, -1.6)});
}

} // namespace

CommandButton::CommandButton(Kind kind, QWidget *parent) : QToolButton(parent), m_kind(kind)
{
    setAutoRaise(true); // flat for the style, which is asked only where the menu's part is
    setFocusPolicy(Qt::TabFocus);
    setAttribute(Qt::WA_Hover);
}

QSize CommandButton::sizeHint() const
{
    const int text = fontMetrics().size(Qt::TextShowMnemonic, this->text()).width();
    const int forMenu = !menu() ? 0 : popupMode() == MenuButtonPopup ? kMenuWidth : kArrow + 6;
    return {text + 2 * kPadding + forMenu, fontMetrics().height() + 12};
}

void CommandButton::paintEvent(QPaintEvent * /*event*/)
{
    QStyleOptionToolButton option;
    initStyleOption(&option);
    const QPalette::ColorGroup group = isEnabled() ? QPalette::Active : QPalette::Disabled;
    const QColor surface = Card::fillOf(palette());
    const QColor ink = palette().color(group, QPalette::WindowText);
    const bool isPrimary = m_kind == Kind::Primary && isEnabled();
    const QColor accent = palette().color(QPalette::Active, QPalette::Accent);
    const bool isPressed = option.state & (QStyle::State_Sunken | QStyle::State_On);
    const bool isOver = isEnabled() && (option.state & QStyle::State_MouseOver);
    const QColor text = isPrimary ? colours::inkOn(accent) : ink;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    if (isPrimary) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(colours::mix(accent, surface, isPressed ? 0.25 : isOver ? 0.12 : 0));
    } else {
        painter.setPen(colours::mix(surface, ink, 0.2));
        painter.setBrush(colours::mix(surface, ink, isPressed ? 0.12 : isOver ? 0.06 : 0));
    }
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);

    QRect label = rect();
    const QPen arrow(text, 1.3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (menu() && popupMode() == MenuButtonPopup) {
        // Where the style has it, since that is where a click opens the menu.
        const QRect part = style()->subControlRect(QStyle::CC_ToolButton, &option,
                                                   QStyle::SC_ToolButtonMenu, this);
        label.setRight(part.left() - 1);
        painter.setPen(colours::mix(isPrimary ? accent : surface, text, isPrimary ? 0.4 : 0.2));
        painter.drawLine(QPointF(part.left() + 0.5, 6), QPointF(part.left() + 0.5, height() - 6));
        painter.setPen(arrow);
        drawArrow(painter, QRectF(part).center());
    } else if (menu()) {
        label.adjust(kPadding, 0, -kPadding - kArrow - 6, 0);
        painter.setPen(arrow);
        drawArrow(painter, QPointF(width() - kPadding - kArrow / 2.0, height() / 2.0));
    }
    painter.setPen(text);
    painter.drawText(label, Qt::AlignCenter | Qt::TextShowMnemonic | Qt::TextSingleLine,
                     this->text());

    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        painter.setPen(QPen(isPrimary ? text : accent, 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(rect()).adjusted(2, 2, -2, -2), kRadius - 1, kRadius - 1);
    }
}

} // namespace highraven
