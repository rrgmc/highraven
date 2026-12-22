#include "ui/dashboard/EditBar.h"

#include "ui/style/Colours.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>

namespace highraven
{

namespace
{

constexpr qreal kStrength = 0.25; // how much of the accent colour is in it

// Gives way to the buttons where the window is narrow.
class Hint : public QLabel
{
public:
    using QLabel::QLabel;

    QSize minimumSizeHint() const override { return {0, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.drawText(rect(), Qt::AlignVCenter | Qt::AlignLeft,
                         fontMetrics().elidedText(text(), Qt::ElideRight, width()));
    }
};

} // namespace

EditBar::EditBar(QWidget *parent) : QWidget(parent), m_row(new QHBoxLayout(this))
{
    setObjectName(QStringLiteral("editBar"));
    m_row->setContentsMargins(12, 4, 8, 4);
    m_row->setSpacing(2);
    auto *title = new QLabel(tr("Editing the layout"), this);
    QFont bold;
    bold.setBold(true);
    title->setFont(bold);
    m_row->addWidget(title);
    m_row->addSpacing(8);
    m_row->addWidget(new Hint(tr("Drag a panel by its header to move it."), this), 1);
    hide();
}

void EditBar::paintEvent(QPaintEvent * /*event*/)
{
    // Also while another window is in front: the layout is still being edited.
    const QColor accent = palette().color(QPalette::Active, QPalette::Accent);
    QPainter painter(this);
    painter.fillRect(rect(), colours::mix(palette().color(QPalette::Window), accent, kStrength));
    painter.fillRect(QRect(0, height() - 2, width(), 2), accent);
}

} // namespace highraven
