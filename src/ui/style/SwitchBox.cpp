#include "ui/style/SwitchBox.h"

#include "ui/style/Card.h"
#include "ui/style/Colours.h"

#include <QPainter>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int kWidth = 38;
constexpr int kHeight = 20;
constexpr int kGap = 12;

} // namespace

SwitchBox::SwitchBox(const QString &text, QWidget *parent) : QCheckBox(text, parent)
{
    setAttribute(Qt::WA_Hover);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

QSize SwitchBox::sizeHint() const
{
    return {fontMetrics().horizontalAdvance(text()) + kGap + kWidth,
            std::max(kHeight, fontMetrics().height()) + 2};
}

QSize SwitchBox::minimumSizeHint() const
{
    return {120, sizeHint().height()};
}

void SwitchBox::paintEvent(QPaintEvent * /*event*/)
{
    const QPalette::ColorGroup group = isEnabled() ? QPalette::Active : QPalette::Disabled;
    // Not from its own palette: in the dark Windows gives check boxes the accent as their base.
    const QColor surface = Card::fillOf(parentWidget() ? parentWidget()->palette() : palette());
    const QColor ink = palette().color(group, QPalette::WindowText);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRect room = rect().adjusted(0, 0, -kWidth - kGap, 0);
    painter.setPen(ink);
    painter.drawText(room, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                     fontMetrics().elidedText(text(), Qt::ElideRight, room.width()));

    const QRectF track = QRectF(width() - kWidth, (height() - kHeight) / 2.0, kWidth, kHeight)
                             .adjusted(1, 1, -1, -1);
    const qreal radius = track.height() / 2;
    // The macOS style has the same accent for what is disabled, which would look as if it could be
    // changed (Qt 6.10).
    const QColor accent =
        isEnabled() ? palette().color(group, QPalette::Accent) : colours::mix(surface, ink, 0.25);
    const bool isOver = isEnabled() && underMouse();
    if (isChecked()) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(isOver ? colours::mix(accent, surface, 0.12) : accent);
    } else {
        painter.setPen(colours::mix(surface, ink, 0.5));
        painter.setBrush(colours::mix(surface, ink, isOver ? 0.1 : 0.04));
    }
    painter.drawRoundedRect(track, radius, radius);
    painter.setPen(Qt::NoPen);
    if (isChecked())
        painter.setBrush(isEnabled() ? colours::inkOn(accent) : surface);
    else
        painter.setBrush(colours::mix(surface, ink, 0.6));
    const qreal x = isChecked() ? track.right() - radius : track.left() + radius;
    painter.drawEllipse(QPointF(x, track.center().y()), radius - 3.5, radius - 3.5);

    if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
        painter.setPen(QPen(ink, 1.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(track, radius, radius);
    }
}

} // namespace highraven
