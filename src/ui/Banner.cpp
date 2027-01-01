#include "ui/Banner.h"

#include "mirante/look/Colors.h"
#include "mirante/look/PlainText.h"
#include "ui/style/Icons.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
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
    m_row = new QHBoxLayout(this);
    m_row->setContentsMargins(10, 4, 4, 4);
    m_row->addWidget(m_text, 1);
    m_row->addWidget(close);
    hide();
}

void Banner::say(const QString &text, const QString &details)
{
    m_text->setText(text);
    m_text->setToolTip(mirante::plainToolTip(details));
    show();
}

QString Banner::text() const
{
    return m_text->text();
}

QPushButton *Banner::addButton(const QString &text)
{
    auto *button = new QPushButton(text, this);
    m_row->insertWidget(m_row->count() - 1, button);
    return button;
}

void Banner::paintEvent(QPaintEvent * /*event*/)
{
    // Amber, over the window's own color, so the text stays readable in both themes.
    QPainter painter(this);
    painter.fillRect(rect(), mirante::colors::mix(palette().color(QPalette::Window),
                                                  QColor(0xf5, 0x9e, 0x0b), 0.25));
}

} // namespace highraven
