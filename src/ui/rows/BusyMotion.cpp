#include "ui/rows/BusyMotion.h"

#include "platform/core/SteadyClock.h"
#include "platform/gui/Desktop.h"
#include "ui/rows/RowDrawing.h"

#include <QTimerEvent>
#include <QWidget>

#include <chrono>
#include <cmath>
#include <numbers>
#include <optional>
#include <utility>

namespace highraven
{

namespace
{

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds kFade = 2400ms; // down and up, too slow to draw the eye
constexpr qreal kPalest = 0.3;
constexpr std::chrono::milliseconds kStep = 80ms;

std::optional<bool> &chosen()
{
    static std::optional<bool> on;
    return on;
}

} // namespace

qreal busymotion::strength()
{
    if (!isOn())
        return 1;
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        SteadyClock::now().time_since_epoch());
    const qreal done = qreal((now % kFade).count()) / qreal(kFade.count());
    // A wave, so that it rests for a moment at both ends.
    const qreal wave = (1 + std::cos(2 * std::numbers::pi * done)) / 2;
    return kPalest + (1 - kPalest) * wave;
}

bool busymotion::isOn()
{
    return chosen() ? *chosen() : !desktop::wantsLessMotion();
}

void busymotion::setOn(bool on)
{
    chosen() = on;
}

void BusyDots::painted(const RowDrawing &drawing, const QPoint &at)
{
    bool hasAny = false;
    for (const RowPart &part : drawing.parts) {
        if (part.kind != RowPart::Kind::Busy && !part.isBusy)
            continue;
        m_dots += part.rect.translated(at).adjusted(-1, -1, 1, 1);
        hasAny = true;
    }
    if (hasAny && !m_timer.isActive() && busymotion::isOn())
        m_timer.start(kStep, m_owner);
}

void BusyDots::moved()
{
    if (m_dots.isEmpty())
        return;
    m_dots = {};
    m_widget->update();
}

bool BusyDots::tick(const QTimerEvent *event)
{
    if (event->timerId() != m_timer.timerId())
        return false;
    m_timer.stop(); // the next painting starts it again
    m_widget->update(std::exchange(m_dots, {}));
    return true;
}

} // namespace highraven
