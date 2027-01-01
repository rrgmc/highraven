#include "ui/style/PinnedBar.h"

#include "mirante/look/Colors.h"
#include "ui/style/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kIcon = 14;
constexpr int kEdge = 3; // at the left, in the full color

} // namespace

PinnedBar::PinnedBar(const QString &text, const QString &toolTip, QWidget *parent) : QWidget(parent)
{
    setObjectName(u"pinnedBar"_s);
    setToolTip(toolTip);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(kEdge + 7 + kIcon + 6, 3, 6, 3);
    row->setSpacing(6);
    auto *label = new QLabel(text, this);
    label->setObjectName(u"pinnedText"_s);
    label->setTextFormat(Qt::PlainText);
    QFont font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    label->setMinimumWidth(1); // a narrow panel cuts it, and keeps the button
    row->addWidget(label, 1);
    auto *unpin = new QToolButton(this);
    unpin->setObjectName(u"unpinSession"_s);
    unpin->setText(tr("Unpin"));
    unpin->setToolButtonStyle(Qt::ToolButtonTextOnly);
    unpin->setFocusPolicy(Qt::TabFocus);
    row->addWidget(unpin);
    connect(unpin, &QToolButton::clicked, this, &PinnedBar::unpinned);
    hide();
}

void PinnedBar::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    const QColor accent = palette().color(QPalette::Highlight);
    painter.fillRect(rect(), mirante::colors::mix(palette().color(QPalette::Base), accent, 0.22));
    painter.fillRect(QRect(0, 0, kEdge, height()), accent);
    icons::paint(painter, QRectF(kEdge + 7, (height() - kIcon) / 2.0, kIcon, kIcon),
                 icons::Icon::Pin, palette().color(QPalette::Text));
}

} // namespace highraven
