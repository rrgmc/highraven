#pragma once

#include "dashboard/DashboardPage.h"

#include <QMainWindow>

#include <map>

class QStackedWidget;
class QToolButton;

namespace highraven
{
class DashboardTabBar;
class EditBar;
} // namespace highraven

namespace example
{

class ExampleDashboards;

// A row of tabs, one for each dashboard, over the dashboard of the current tab.
class ExampleWindow : public QMainWindow
{
    Q_OBJECT

public:
    // Makes a first dashboard when there is none. `dashboards` must outlive the window.
    explicit ExampleWindow(ExampleDashboards &dashboards, QWidget *parent = nullptr);

private:
    void buildTabs();
    void buildEditBar();

    void newDashboard();
    void addTab(const QString &dashboard); // and goes to it
    void showCurrent();
    void showEditing();
    void chooseNewPanel();

    QString current() const; // the ID of the dashboard in sight

    highraven::DashboardServices m_services;
    std::map<QString, highraven::DashboardPage *> m_pages; // those that were shown so far
    highraven::DashboardTabBar *m_tabs = nullptr;
    highraven::EditBar *m_editBar = nullptr;
    QStackedWidget *m_stack = nullptr;
    QToolButton *m_edit = nullptr;
    QToolButton *m_add = nullptr;
};

} // namespace example
