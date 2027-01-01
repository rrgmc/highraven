#pragma once

#include "ui/PageLimits.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QWidget>

class QStackedWidget;

namespace mirante
{
class DashboardTabBar;
} // namespace mirante

namespace highraven
{

// The tabs of the main window that are no dashboards: behind a separator after those, as the
// temporary tabs of Mirante Pages, and gone with the program. Each shows a widget of the caller's.
// Which are loaded is the caller's to decide, by `limits()`, `current()` and `isInSight()`.
class PageTabs : public QObject
{
    Q_OBJECT

public:
    PageTabs(mirante::DashboardTabBar *tabs, QStackedWidget *stack, QObject *parent);

    // Adds a tab at the end, and shows it. It has the title and the icon of the widget's window,
    // and its menu has the widget's actions. The widget is deleted with it.
    void open(const QString &id, QWidget *page);
    // False when there is no such tab.
    bool show(const QString &id);
    // Then the page beside it is shown, or the last dashboard.
    void close(const QString &id);

    QWidget *page(const QString &id) const { return m_pages.value(id); }
    QStringList ids() const;
    QString current() const; // empty while a dashboard is shown

    // Whether the user can see the main window: it is not minimized, and nothing hid it.
    bool isInSight() const { return m_isInSight; }
    PageLimits limits() const { return m_limits; }

    // For the main window
    void setInSight(bool isInSight);
    void setLimits(const PageLimits &limits);
    // The current tab may be another one.
    void look();
    QString lastDashboard() const { return m_lastDashboard; }

signals:
    void frontWanted(); // a page was opened or shown, maybe from another window
    void currentChanged();
    void inSightChanged(bool isInSight);
    void limitsChanged();
    void closed(const QString &id); // the widget goes soon after

private:
    mirante::DashboardTabBar *const m_tabs;
    QStackedWidget *const m_stack;
    QHash<QString, QPointer<QWidget>> m_pages;
    PageLimits m_limits;
    QString m_current;
    QString m_lastDashboard;
    bool m_isInSight = false;
};

} // namespace highraven
