#pragma once

#include <QWidget>

class QTabBar;

namespace highraven
{

// The pill with a number at the end of a tab: how many sessions the list in it has. The mouse goes
// through it, to the tab.
class TabCount : public QWidget
{
    Q_OBJECT

public:
    // On the tab at `index`, in place of the one that it has. Zero takes that away.
    static void showOn(QTabBar *bar, int index, int count);
    // What the tab shows, or zero.
    static int at(const QTabBar *bar, int index);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    TabCount(QTabBar *bar, int count);

    QTabBar *m_bar;
    int m_count;
};

} // namespace highraven
