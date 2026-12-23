#pragma once

#include <QObject>

class QTabBar;
class QWheelEvent;

namespace highraven
{

// The mouse wheel and a touchpad scroll the tabs of a bar that do not all fit, one tab for each
// notch, and never change the current tab. Qt alone does something else in each style: that of
// macOS ignores the wheel, and the others go to the next tab.
class TabWheel : public QObject
{
    Q_OBJECT

public:
    // Does nothing for a bar that has it already.
    static void scroll(QTabBar *bar);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    explicit TabWheel(QTabBar *bar);
    void turn(const QWheelEvent &event);

    QTabBar *m_bar;
    int m_rest = 0; // of a notch: a touchpad sends many small movements
};

} // namespace highraven
