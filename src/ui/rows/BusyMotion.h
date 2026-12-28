#pragma once

#include "ui/rows/RowDrawing.h"

#include <QBasicTimer>
#include <QRegion>

#include <chrono>
#include <optional>
#include <vector>

class QObject;
class QTimerEvent;
class QWidget;

namespace highraven
{

// The dots and progress bars of what is at work. All dots fade once, while a light band glides once
// along all bars, and then all rest for some seconds, in which nothing is painted. All do it
// together, so that several are as calm as one.
namespace busymotion
{

// How much of their color shows: 1 is all of it, as at rest and while nothing may move.
qreal strength();
// How far the light band is along a bar, from 0 to 1. Nothing at rest and while nothing may move.
std::optional<qreal> sweep();
// False when the user turned it off, or asked the system for less motion.
bool isOn();
// What the settings of the app say. All windows show it at once.
void setWanted(bool wanted);
// For tests, in place of both.
void setOn(bool on);

} // namespace busymotion

// Moves the dots and bars of one widget. It asks for the next picture only once the last one was
// painted, so a widget that nobody sees does nothing. A step paints from what the last whole
// painting left here: arranging a row costs many times more than its dot.
class BusyDots
{
public:
    // `widget` is what is painted, and `owner` gets the timer's events.
    BusyDots(QWidget *widget, QObject *owner) : m_widget(widget), m_owner(owner) {}

    // First of all in a paint event. True when it was only a step, which is painted then.
    bool paintStep(const QRegion &region, const RowStyle &style);
    // After painting a drawing at this place, with the fill that it got.
    void painted(const RowDrawing &drawing, const QPoint &at);
    // Before what is painted moves without being painted again.
    void moved();
    // When there is something else to show, so that no step paints the old one. A bar can be as
    // large as its widget, and then its step looks like a whole painting.
    void forget();
    // True when it was the event of these dots.
    bool tick(const QTimerEvent *event);

    bool isFading() const { return m_timer.isActive(); }

private:
    // What moves in a drawing, and the parts that it touches.
    struct Moving {
        RowDrawing drawing;
        QPoint at;
        QRegion places;
        bool hasBar = false;

        QRect rect(int width) const { return {at, QSize(width, drawing.height)}; }
    };
    void follow(const Moving &moving);

    QWidget *m_widget;
    QObject *m_owner;
    QBasicTimer m_timer;
    std::chrono::milliseconds m_wait{0}; // what the timer was started with
    QRegion m_dots;                      // painted since the last tick
    QRegion m_step;                      // what the last tick asked for, until it is painted
    std::vector<Moving> m_moving;
};

} // namespace highraven
