#include "ui/style/PopupFrame.h"

#include "ui/style/Colors.h"

#include <QPainter>
#include <QScreen>

namespace highraven
{

PopupFrame::PopupFrame(QWidget *parent) : QWidget(parent, Qt::Popup) {}

void PopupFrame::placeUnder(const QWidget *button)
{
    const QRect area = button->screen()->availableGeometry();
    const QWidget *window = button->window();
    QPoint at = button->mapToGlobal(QPoint(0, button->height() + 2));
    const int inWindow = window->mapToGlobal(QPoint(window->width(), 0)).x() - width();
    const int onScreen = area.right() + 1 - width();
    at.setX(qMax(area.left(), qMin(at.x(), qMin(inWindow, onScreen))));
    at.setY(qMax(area.top(), qMin(at.y(), area.bottom() + 1 - height())));
    move(at);
}

void PopupFrame::placeAtTopOf(const QWidget *area)
{
    const QRect screen = area->screen()->availableGeometry();
    const QPoint at = area->mapToGlobal(QPoint((area->width() - width()) / 2, 0));
    move(qMax(screen.left(), qMin(at.x(), screen.right() + 1 - width())),
         qMax(screen.top(), qMin(at.y(), screen.bottom() + 1 - height())));
}

void PopupFrame::paintEvent(QPaintEvent * /*event*/)
{
    QPainter painter(this);
    painter.fillRect(rect(), palette().color(QPalette::Window));
    painter.setPen(colors::mix(palette().color(QPalette::Window),
                               palette().color(QPalette::WindowText), 0.25));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

} // namespace highraven
