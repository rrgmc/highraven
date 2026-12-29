#include "ui/style/MessageView.h"

#include "dialogs/FrameColor.h"

#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int iconSize = 32;
constexpr int widest = 360; // easier to read than one long line
constexpr int roomForIcon = 170;

// Paints the icon each time, so that it follows a change between light and dark.
class IconView : public QWidget
{
public:
    IconView(const QIcon &icon, QWidget *parent) : QWidget(parent), m_icon(icon)
    {
        setFixedHeight(iconSize);
    }

protected:
    void paintEvent(QPaintEvent * /*event*/) override
    {
        QPainter painter(this);
        painter.setOpacity(0.6);
        // On a color of the user's, the system's may not show.
        const QIcon icon = framecolor::isFramed(this)
                               ? framecolor::readableIcon(m_icon, QSize(iconSize, iconSize),
                                                          devicePixelRatioF(), palette())
                               : m_icon;
        icon.paint(&painter, rect());
    }

private:
    QIcon m_icon;
};

} // namespace

MessageView::MessageView(const QIcon &icon, const QString &title, const QString &text,
                         QWidget *parent)
    : QWidget(parent), m_column(new QWidget(this))
{
    m_layout = new QVBoxLayout(m_column);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(6);

    m_icon = new IconView(icon, m_column);
    m_layout->addWidget(m_icon);

    auto *heading = new QLabel(title, m_column);
    heading->setObjectName(QStringLiteral("messageTitle"));
    heading->setTextFormat(Qt::PlainText);
    heading->setAlignment(Qt::AlignCenter);
    heading->setWordWrap(true);
    QFont bold = heading->font();
    bold.setBold(true);
    heading->setFont(bold);
    m_layout->addWidget(heading);

    auto *body = new QLabel(text, m_column);
    body->setObjectName(QStringLiteral("messageText"));
    body->setAlignment(Qt::AlignCenter);
    body->setWordWrap(true);
    body->setTextFormat(Qt::PlainText);
    body->setForegroundRole(QPalette::PlaceholderText);
    body->setVisible(!text.isEmpty());
    m_layout->addWidget(body);
}

void MessageView::addWidget(QWidget *widget)
{
    m_layout->addWidget(widget, 0, Qt::AlignHCenter);
    widget->show();
    fit();
}

QSize MessageView::minimumSizeHint() const
{
    return {80, 40};
}

void MessageView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    fit();
}

// Not a layout: wrapped text needs the height for the width it really gets.
void MessageView::fit()
{
    const int columnWidth = std::min(std::max(0, width() - 24), widest);
    m_icon->setVisible(height() >= roomForIcon);
    m_layout->invalidate();
    const int hint = m_layout->hasHeightForWidth() ? m_layout->totalHeightForWidth(columnWidth)
                                                   : m_layout->totalSizeHint().height();
    const int columnHeight = std::min(hint, height());
    m_column->setGeometry((width() - columnWidth) / 2, (height() - columnHeight) / 2, columnWidth,
                          columnHeight);
}

} // namespace highraven
