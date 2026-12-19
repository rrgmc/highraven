#include "ui/Banner.h"

#include "ui/style/Colours.h"
#include "ui/style/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QToolButton>

namespace highraven
{

Banner::Banner(QWidget *parent) : QFrame(parent), m_text(new QLabel(this))
{
    setObjectName(QStringLiteral("banner"));
    m_text->setTextFormat(Qt::PlainText);
    m_text->setWordWrap(true);
    m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *close = new QToolButton(this);
    close->setIcon(icons::icon(icons::Icon::Close));
    close->setToolTip(tr("Dismiss"));
    close->setAccessibleName(close->toolTip());
    close->setAutoRaise(true);
    connect(close, &QToolButton::clicked, this, [this] {
        hide();
        emit dismissed();
    });
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(10, 4, 4, 4);
    row->addWidget(m_text, 1);
    row->addWidget(close);
    hide();
}

void Banner::say(const QString &text, const QString &details)
{
    m_text->setText(text);
    m_text->setToolTip(details);
    show();
}

QString Banner::text() const
{
    return m_text->text();
}

void Banner::paintEvent(QPaintEvent * /*event*/)
{
    // Amber, over the window's own colour, so the text stays readable in both themes.
    QPainter painter(this);
    painter.fillRect(
        rect(), colours::mix(palette().color(QPalette::Window), QColor(0xf5, 0x9e, 0x0b), 0.25));
}

} // namespace highraven
