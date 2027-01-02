#include "ui/WindowColor.h"

#include "mirante/dashboard/DashboardPage.h"
#include "mirante/look/FrameColor.h"
#include "platform/gui/Desktop.h"
#include "ui/AppToolBar.h"

#include <QEvent>
#include <QMainWindow>
#include <QMenuBar>
#include <QTimer>
#include <QToolBar>

namespace highraven
{

void WindowColor::add(QMainWindow *window)
{
    m_windows.removeAll(nullptr);
    m_windows.append(window);
    window->installEventFilter(this);
    if (m_color.isValid())
        paint(window);
}

void WindowColor::setColor(const QColor &color)
{
    if (color == m_color)
        return;
    m_color = color;
    for (const QPointer<QMainWindow> &window : m_windows) {
        if (window)
            paint(window);
    }
}

bool WindowColor::eventFilter(QObject *watched, QEvent *event)
{
    const QEvent::Type type = event->type();
    // The system's window can be a new one, and another palette of the system goes into this one.
    if (m_color.isValid() && (type == QEvent::Show || type == QEvent::WinIdChange ||
                              type == QEvent::ApplicationPaletteChange)) {
        auto *window = qobject_cast<QMainWindow *>(watched);
        if (!window) // it is being destroyed, and only a QWidget by now
            return QObject::eventFilter(watched, event);
        if (type != QEvent::WinIdChange)
            paint(window);
        else // once it is shown
            QTimer::singleShot(0, window, [this, window] { paint(window); });
    }
    return QObject::eventFilter(watched, event);
}

void WindowColor::add(mirante::DashboardPage *page) const
{
    page->setFrameColor(m_color);
}

void WindowColor::paint(QMainWindow *window) const
{
    const bool hasColor = m_color.isValid();
    const auto bars = window->findChildren<QToolBar *>(Qt::FindDirectChildrenOnly);
    for (QToolBar *bar : bars) {
        mirante::framecolor::setColor(bar, m_color);
        bar->setAutoFillBackground(hasColor);
        if (auto *appBar = qobject_cast<AppToolBar *>(bar))
            appBar->setFieldColor(hasColor ? mirante::framecolor::fieldColor(m_color) : QColor());
    }
    // On macOS it is the system's, over the screen.
    if (auto *menu = qobject_cast<QMenuBar *>(window->menuWidget())) {
        mirante::framecolor::setColor(menu, m_color);
        menu->setAutoFillBackground(hasColor);
    }
    // What is on neither a panel nor a gap, such as the text of a window with no dashboard. The
    // title bar's color would show through it on macOS.
    window->centralWidget()->setAutoFillBackground(hasColor);
    const auto pages = window->findChildren<mirante::DashboardPage *>();
    for (mirante::DashboardPage *page : pages)
        add(page);
    desktop::setTitleBarColor(window, m_color,
                              hasColor ? mirante::framecolor::textOn(m_color) : QColor());
}

} // namespace highraven
