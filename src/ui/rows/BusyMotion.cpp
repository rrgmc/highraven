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
constexpr std::chrono::milliseconds kSweep = 1800ms;   // once along a bar
constexpr std::chrono::milliseconds kSweepStep = 50ms; // a band that moves shows its steps more

std::optional<bool> &chosen()
{
    static std::optional<bool> on;
    return on;
}

// How much of a motion that takes `whole` is over.
qreal phase(std::chrono::milliseconds whole)
{
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        SteadyClock::now().time_since_epoch());
    return qreal((now % whole).count()) / qreal(whole.count());
}

} // namespace

qreal busymotion::strength()
{
    if (!isOn())
        return 1;
    // A wave, so that it rests for a moment at both ends.
    const qreal wave = (1 + std::cos(2 * std::numbers::pi * phase(kFade))) / 2;
    return kPalest + (1 - kPalest) * wave;
}

std::optional<qreal> busymotion::sweep()
{
    return isOn() ? std::optional(phase(kSweep)) : std::nullopt;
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
    bool hasBar = false;
    for (const RowPart &part : drawing.parts) {
        if (part.kind != RowPart::Kind::Busy && !part.isBusy)
            continue;
        m_dots += part.rect.translated(at).adjusted(-1, -1, 1, 1);
        hasAny = true;
        hasBar = hasBar || part.kind == RowPart::Kind::Meter || part.kind == RowPart::Kind::Steps;
    }
    if (!hasAny || !busymotion::isOn())
        return;
    // The bar of a later row makes it faster.
    const bool isFaster = hasBar && !m_isFast;
    if (m_timer.isActive() && !isFaster)
        return;
    m_isFast = hasBar;
    m_timer.start(hasBar ? kSweepStep : kStep, m_owner);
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
