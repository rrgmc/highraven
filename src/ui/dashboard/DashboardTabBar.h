// Copied from src/ui/RootTabBar.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QTabBar>
#include <QTimer>

namespace highraven
{

struct Dashboard;

// The row of dashboards. Its owner does what it asks, and keeps its tabs.
class DashboardTabBar : public QTabBar
{
    Q_OBJECT

public:
    explicit DashboardTabBar(QWidget *parent = nullptr);

    int insertDashboard(int index, const Dashboard &dashboard);
    void showDetails(int index, const Dashboard &dashboard); // the name and the colour
    QString dashboardAt(int index) const;                    // empty for no tab
    int indexOf(const QString &dashboard) const;             // -1 for none
    QStringList dashboards() const;
    // Whether their menu offers the filter of a dashboard: only with a collector's sessions.
    void setFilterable(bool isFilterable) { m_isFilterable = isFilterable; }

    QSize minimumSizeHint() const override;

signals:
    void newRequested();
    void newStandardRequested();
    void detailsRequested(int index); // also a double click
    void filterRequested(int index);
    void duplicateRequested(int index);
    void detachRequested(int index);
    void exportRequested(int index);
    void listRequested();

protected:
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    // A panel held over a tab opens its dashboard, to drop it there.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;

private:
    QTimer m_open;
    int m_held = -1; // the tab under the drag
    bool m_isFilterable = false;
};

} // namespace highraven
