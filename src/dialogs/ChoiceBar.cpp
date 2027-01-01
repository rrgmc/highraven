#include "dialogs/ChoiceBar.h"

#include "mirante/look/Card.h"
#include "mirante/look/Colors.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QRadioButton>

namespace highraven
{

namespace
{

constexpr int kPadding = 12;
constexpr int kLeastPadding = 4;
constexpr int kEdge = 2; // of the field around the chosen part
constexpr qreal kRadius = 6;

// The color of what is behind the field. Not from its own palette, as in SwitchBox.
QColor surfaceOf(const QWidget *widget)
{
    return mirante::Card::fillOf(widget->parentWidget() ? widget->parentWidget()->palette()
                                                        : widget->palette());
}

// One of the choices: the chosen one is filled.
class Part : public QRadioButton
{
public:
    using QRadioButton::QRadioButton;

    QSize sizeHint() const override
    {
        return {fontMetrics().horizontalAdvance(text()) + 2 * kPadding, fontMetrics().height() + 6};
    }
    // It gives up its padding first, and then the end of its text.
    QSize minimumSizeHint() const override { return {30, sizeHint().height()}; }

protected:
    bool hitButton(const QPoint &position) const override { return rect().contains(position); }

    void paintEvent(QPaintEvent * /*event*/) override
    {
        const QPalette::ColorGroup group = isEnabled() ? QPalette::Active : QPalette::Disabled;
        const QColor surface = surfaceOf(parentWidget());
        const QColor ink = palette().color(group, QPalette::WindowText);
        // As in SwitchBox: the macOS style has the same accent for what is disabled.
        const QColor accent = isEnabled() ? palette().color(group, QPalette::Accent)
                                          : mirante::colors::mix(surface, ink, 0.25);
        const bool isOver = isEnabled() && underMouse();
        const QRectF edge = QRectF(rect());
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        if (isChecked())
            painter.setBrush(isOver ? mirante::colors::mix(accent, surface, 0.12) : accent);
        else if (isOver)
            painter.setBrush(mirante::colors::mix(surface, ink, 0.13));
        painter.drawRoundedRect(edge, kRadius - kEdge, kRadius - kEdge);

        painter.setPen(!isChecked() ? ink : isEnabled() ? mirante::colors::inkOn(accent) : surface);
        const QRect room = rect().adjusted(kLeastPadding, 0, -kLeastPadding, 0);
        painter.drawText(room, Qt::AlignCenter | Qt::TextSingleLine,
                         fontMetrics().elidedText(text(), Qt::ElideRight, room.width()));

        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
            painter.setPen(QPen(ink, 1.5));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(edge.adjusted(1, 1, -1, -1), kRadius - kEdge, kRadius - kEdge);
        }
    }
};

} // namespace

ChoiceBar::ChoiceBar(QWidget *parent)
    : QWidget(parent), m_choices(new QButtonGroup(this)), m_row(new QHBoxLayout(this))
{
    m_row->setContentsMargins(kEdge, kEdge, kEdge, kEdge);
    m_row->setSpacing(kEdge);
    m_row->addStretch(1); // at the left of a wider place
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    connect(m_choices, &QButtonGroup::idToggled, this, [this](int value, bool isChosen) {
        if (!isChosen)
            return;
        setFocusProxy(m_choices->button(value));
        emit currentChanged(value);
    });
}

void ChoiceBar::addChoice(const QString &text, int value)
{
    auto *part = new Part(text, this);
    part->setAttribute(Qt::WA_Hover);
    part->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    part->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_choices->addButton(part, value);
    m_row->insertWidget(m_row->count() - 1, part);
    if (m_choices->checkedId() < 0)
        part->setChecked(true);
}

int ChoiceBar::current() const
{
    return m_choices->checkedId();
}

void ChoiceBar::setCurrent(int value)
{
    if (QAbstractButton *part = m_choices->button(value))
        part->setChecked(true);
}

void ChoiceBar::paintEvent(QPaintEvent * /*event*/)
{
    // Around the parts, and not over the room that is left at their right.
    QRect parts;
    const auto buttons = m_choices->buttons();
    for (const QAbstractButton *part : buttons)
        parts |= part->geometry();
    const QColor surface = surfaceOf(this);
    const QColor ink = palette().color(QPalette::Active, QPalette::WindowText);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(mirante::colors::mix(surface, ink, 0.08));
    painter.drawRoundedRect(QRectF(parts.adjusted(-kEdge, -kEdge, kEdge, kEdge)), kRadius, kRadius);
}

} // namespace highraven
