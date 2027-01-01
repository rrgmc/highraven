#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QPointer>

class QMainWindow;

namespace mirante
{
class DashboardPage;
} // namespace mirante

namespace highraven
{

// Paints the frame of the app's windows in the color of the settings: the title bar, the menu bar
// where the window has it, the toolbars and the gaps between the panels. The panels and the dialogs
// keep the system's colors, except a panel whose background follows this one.
class WindowColor : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // A window whose toolbars and menus are there. It is painted now and for as long as it lives.
    void add(QMainWindow *window);
    // A page made for a window that is there already.
    void add(mirante::DashboardPage *page) const;
    // One that is not valid gives the frame back to the system.
    void setColor(const QColor &color);

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void paint(QMainWindow *window) const;

    QColor m_color;
    QList<QPointer<QMainWindow>> m_windows;
};

} // namespace highraven
