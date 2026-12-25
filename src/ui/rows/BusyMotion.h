#pragma once

#include <QBasicTimer>
#include <QRegion>

#include <optional>

class QObject;
class QTimerEvent;
class QWidget;

namespace highraven
{

struct RowDrawing;

// The dots and progress bars of what is at work. All dots fade together, and a light band glides
// along all bars together, so that several are as calm as one.
namespace busymotion
{

// How much of their colour shows: 1 is all of it. Always 1 while nothing may move.
qreal strength();
// How far the light band is along a bar, from 0 to 1. Nothing while nothing may move.
std::optional<qreal> sweep();
// False when the user asked the system for less motion.
bool isOn();
// For tests, in place of what the system says.
void setOn(bool on);

} // namespace busymotion

// Moves the dots and bars of one widget. It asks for the next picture only once the last one was
// painted, so a widget that nobody sees does nothing.
class BusyDots
{
public:
    // `widget` is what is painted, and `owner` gets the timer's events.
    BusyDots(QWidget *widget, QObject *owner) : m_widget(widget), m_owner(owner) {}

    // After painting a drawing at this place.
    void painted(const RowDrawing &drawing, const QPoint &at);
    // Before what is painted moves without being painted again.
    void moved();
    // True when it was the event of these dots.
    bool tick(const QTimerEvent *event);

    bool isFading() const { return m_timer.isActive(); }

private:
    QWidget *m_widget;
    QObject *m_owner;
    QBasicTimer m_timer;
    bool m_isFast = false; // the timer runs at the pace of a bar
    QRegion m_dots;        // painted since the last tick
};

} // namespace highraven
