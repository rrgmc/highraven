// Copied from src/ui/DetachedWindow.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "ui/dashboard/DashboardPage.h"

#include <QMainWindow>

namespace highraven
{

class DashboardActions;

// A dashboard in a window of its own. Closing it, or "Put Back", puts the dashboard back in the
// main window.
class DetachedWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Takes the page. `quit` and `about` are the main window's, for the menu.
    DetachedWindow(const DashboardServices &services, DashboardPage *page, QAction *quit,
                   QAction *about);

    QString dashboard() const { return m_dashboard; }
    DashboardPage *takePage(); // before the window goes

signals:
    // The user closed the window. Its owner takes the page and deletes the window.
    void closed(const QString &dashboard);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    QString m_dashboard;
    DashboardActions *m_actions = nullptr;
    QPointer<DashboardPage> m_page;
};

} // namespace highraven
