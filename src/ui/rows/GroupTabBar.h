#pragma once

#include "ui/rows/SessionDelegate.h"

#include <QTabBar>

#include <vector>

namespace highraven
{

// The tabs of a session list that shows one group of its first level at a time. Each is the heading
// that its group has in the list, with the same parts, menu and place to drop a session. They look
// like the index tabs of a binder, so that nobody takes them for those of dashboards or panels.
class GroupTabBar : public QTabBar
{
    Q_OBJECT

public:
    GroupTabBar(SessionListModel &whole, const SessionContext &context, QWidget *parent = nullptr);

    // Shows the groups with these headings, rows of the whole list, and tells nothing.
    void take(const std::vector<int> &headings, int front);

    // What the tabs are on, which goes on beside them.
    static void paintBand(QPainter &painter, const QRect &rect, const QPalette &palette);

signals:
    // Of a heading in the whole list.
    void menuWanted(const QModelIndex &heading, const QPoint &globalPosition);

protected:
    QSize tabSizeHint(int index) const override;
    void paintEvent(QPaintEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QModelIndex headingAt(int tab) const; // invalid for none
    void paintTab(QPainter &painter, int tab) const;
    void setDropTarget(int tab);

    SessionListModel &m_whole;
    SessionDelegate m_delegate;
    std::vector<int> m_headings;
    std::vector<int> m_widths; // as they were laid out
    int m_dropTarget = -1;
};

} // namespace highraven
