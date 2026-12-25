#pragma once

#include <QWidget>

namespace highraven
{

// A window that opens under a button and closes at a click outside of it, with a thin edge. What is
// in it is up to the one that makes it, or to a class of its own.
class PopupFrame : public QWidget
{
    Q_OBJECT

public:
    explicit PopupFrame(QWidget *parent);

protected:
    // Under the button, inside of its window where that is wide enough, and always on the screen.
    // Shows nothing.
    void placeUnder(const QWidget *button);
    // For when there is no button in sight: in the middle of the top of `area`.
    void placeAtTopOf(const QWidget *area);

    void paintEvent(QPaintEvent *event) override;
};

} // namespace highraven
