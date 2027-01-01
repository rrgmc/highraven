#pragma once

#include <QToolButton>

class QTabBar;
class QTabWidget;

namespace highraven
{

// A button at the end of a row of tabs that lists all of them. It shows only while they do not all
// fit, which is when the row has arrows to scroll it.
class TabList : public QToolButton
{
    Q_OBJECT

public:
    TabList(QTabBar *bar, QWidget *parent);

    // At the right end of its tabs.
    static void addTo(QTabWidget *tabs);

signals:
    void neededChanged(bool isNeeded);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void look();
    void openList();

    QTabBar *m_bar;
    bool m_isNeeded = false;
    bool m_willLook = false;
};

} // namespace highraven
