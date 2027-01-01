// Copied from src/ui/RootTabBar.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QTabBar>
#include <QTimer>

class QMenu;

namespace highraven
{

struct Dashboard;

// The row of dashboards, and of the pages that the app shows beside them, which come after them
// behind a line. Fainter lines part the tabs that nothing else does. Its owner does what it asks,
// and keeps its tabs. The menu offers only the commands whose signal the owner has connected, so an
// app leaves out what it does not have.
class DashboardTabBar : public QTabBar
{
    Q_OBJECT

public:
    explicit DashboardTabBar(QWidget *parent = nullptr);

    // Sends no currentChanged(), also for the first tab, which becomes the current one.
    int insertDashboard(int index, const Dashboard &dashboard);
    void showDetails(int index, const Dashboard &dashboard); // the name and the color
    QString dashboardAt(int index) const;                    // empty for no tab, or a page's
    int indexOf(const QString &dashboard) const;             // -1 for none
    QStringList dashboards() const;

    int addPage(const QString &id); // at the end
    void showPageDetails(int index, const QString &title, const QIcon &icon);
    QString pageAt(int index) const; // empty for no tab, or a dashboard's
    int indexOfPage(const QString &id) const;
    QStringList pages() const;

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
    // To fill it, before it opens.
    void pageMenuWanted(int index, QMenu *menu);

protected:
    QSize tabSizeHint(int index) const override;
    void initStyleOption(QStyleOptionTab *option, int tabIndex) const override;
    void tabRemoved(int index) override;
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    // A panel held over a tab opens its dashboard, to drop it there.
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;

private:
    bool startsPages(int index) const; // the strong line is at its left
    // Marked by the style, so that it needs no line beside it.
    bool standsOut(int index) const;
    void updateSeparator();
    void putPagesLast();

    QTimer m_open;
    int m_held = -1;        // the tab under the drag
    int m_hovered = -1;     // the tab under the mouse, where the style marks it
    int m_separatorAt = -1; // the tab right of the line, as last laid out
};

} // namespace highraven
