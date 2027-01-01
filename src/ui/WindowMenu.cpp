#include "ui/WindowMenu.h"

#include "mirante/look/MacLook.h"
#include "platform/gui/Desktop.h"

#include <QAction>
#include <QCoreApplication>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>

namespace highraven
{

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("WindowMenu", text);
}

} // namespace

void addMacWindowMenu(QMainWindow *window)
{
    if (!mirante::macLook())
        return;
    QMenu *menu = window->menuBar()->addMenu(tr("&Window"));
    menu->setObjectName(QStringLiteral("windowMenu"));
    QAction *minimize = menu->addAction(tr("Minimize"), window, &QWidget::showMinimized);
    minimize->setShortcut(Qt::CTRL | Qt::Key_M); // Qt's Ctrl is the Command key
    menu->addAction(tr("Zoom"), window, [window] { desktop::zoom(window); });
    menu->addSeparator();
    menu->addAction(tr("Bring All to Front"), window, [] { desktop::bringAllToFront(); });
}

void addMacMenus(QMainWindow *window, QAction *close, const QList<QAction *> &appActions)
{
    if (!mirante::macLook())
        return;
    QMenu *file = window->menuBar()->addMenu(tr("&File"));
    file->addAction(close);
    file->addActions(appActions);
    addMacWindowMenu(window);
}

} // namespace highraven
