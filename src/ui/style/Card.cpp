#include "ui/style/Card.h"

#include "ui/style/Colours.h"

#include <QLabel>
#include <QPainter>
#include <QResizeEvent>
#include <QVBoxLayout>

namespace highraven
{

namespace
{

constexpr qreal kRadius = 8;
constexpr int kNameWidth = 88; // the same in every form, so that the fields of two line up
constexpr int kBesideAt = 360; // the names are beside the fields from this width on

} // namespace

Card::Card(QWidget *parent) : QWidget(parent) {}

void Card::setTint(const QColor &colour)
{
    m_tint = colour;
    update();
}

// As the lists have it, since a card can hold one.
QColor Card::fillOf(const QPalette &palette)
{
    return palette.color(QPalette::Active, QPalette::Base);
}

QColor Card::lineOf(const QPalette &palette)
{
    return colours::mix(fillOf(palette), palette.color(QPalette::Active, QPalette::WindowText),
                        0.11);
}

QLabel *Card::makeHeading(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setTextFormat(Qt::PlainText);
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

void Card::paintEvent(QPaintEvent * /*event*/)
{
    QColor fill = fillOf(palette());
    QColor line = lineOf(palette());
    if (m_tint.isValid()) {
        fill = colours::mix(fill, m_tint, colours::isDark(palette()) ? 0.16 : 0.09);
        line = colours::mix(fill, m_tint, 0.4);
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(line);
    painter.setBrush(fill);
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);
}

Hairline::Hairline(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(1);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void Hairline::paintEvent(QPaintEvent * /*event*/)
{
    QPainter(this).fillRect(rect(), Card::lineOf(palette()));
}

CardForm::CardForm(QWidget *parent) : Card(parent), m_column(new QVBoxLayout(this))
{
    m_column->setContentsMargins(14, 10, 14, 10);
    m_column->setSpacing(9);
}

void CardForm::addLine()
{
    if (m_column->count() > 0)
        m_column->addWidget(new Hairline(this));
}

QLabel *CardForm::addRow(const QString &name, QWidget *field)
{
    addLine();
    auto *label = new QLabel(name, this);
    label->setTextFormat(Qt::PlainText);
    label->setBuddy(field);
    label->setMinimumWidth(kNameWidth);
    // Beside the first line of a field that wraps: its size hint has the height of all of them.
    label->setFixedHeight(field->layout() ? field->layout()->minimumSize().height()
                                          : field->sizeHint().height());
    auto *row = new QBoxLayout(QBoxLayout::LeftToRight);
    row->setSpacing(4);
    row->addWidget(label, 0, Qt::AlignTop);
    const bool isFixed = field->sizePolicy().horizontalPolicy() == QSizePolicy::Fixed;
    row->addWidget(field, 1, isFixed ? Qt::AlignLeft : Qt::Alignment());
    m_column->addLayout(row);
    m_rows.append(row);
    return label;
}

void CardForm::addRow(QWidget *whole)
{
    addLine();
    m_column->addWidget(whole);
}

void CardForm::resizeEvent(QResizeEvent *event)
{
    Card::resizeEvent(event);
    const auto wanted =
        event->size().width() >= kBesideAt ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    for (QBoxLayout *row : std::as_const(m_rows))
        row->setDirection(wanted);
}

} // namespace highraven
