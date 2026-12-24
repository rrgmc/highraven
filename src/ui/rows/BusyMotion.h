#pragma once

#include <QBasicTimer>
#include <QRegion>

class QObject;
class QTimerEvent;
class QWidget;

namespace highraven
{

struct RowDrawing;

// The rings of what is at work. All of them turn together, so that several are as calm as one.
namespace busymotion
{

// How far round they are, from 0 to 1. Always 0 while nothing may move.
qreal turn();
// False when the user asked the system for less motion.
bool isOn();
// For tests, in place of what the system says.
void setOn(bool on);

} // namespace busymotion

// Turns the rings of one widget. It asks for the next picture only once the last one was painted,
// so a widget that nobody sees does nothing.
class BusyRings
{
public:
    // `widget` is what is painted, and `owner` gets the timer's events.
    BusyRings(QWidget *widget, QObject *owner) : m_widget(widget), m_owner(owner) {}

    // After painting a drawing at this place.
    void painted(const RowDrawing &drawing, const QPoint &at);
    // Before what is painted moves without being painted again.
    void moved();
    // True when it was the event of these rings.
    bool tick(const QTimerEvent *event);

    bool isTurning() const { return m_timer.isActive(); }

private:
    QWidget *m_widget;
    QObject *m_owner;
    QBasicTimer m_timer;
    QRegion m_rings; // painted since the last tick
};

} // namespace highraven
