#include "ui/rows/BusyMotion.h"

#include "platform/core/SteadyClock.h"
#include "platform/gui/Desktop.h"
#include "ui/rows/RowDrawing.h"

#include <QTimerEvent>
#include <QWidget>

#include <chrono>
#include <optional>
#include <utility>

namespace highraven
{

namespace
{

using namespace std::chrono_literals;

constexpr std::chrono::milliseconds kTurn = 1600ms; // slow enough not to draw the eye
constexpr std::chrono::milliseconds kStep = 80ms;

std::optional<bool> &chosen()
{
    static std::optional<bool> on;
    return on;
}

} // namespace

qreal busymotion::turn()
{
    if (!isOn())
        return 0;
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        SteadyClock::now().time_since_epoch());
    return qreal((now % kTurn).count()) / qreal(kTurn.count());
}

bool busymotion::isOn()
{
    return chosen() ? *chosen() : !desktop::wantsLessMotion();
}

void busymotion::setOn(bool on)
{
    chosen() = on;
}

void BusyRings::painted(const RowDrawing &drawing, const QPoint &at)
{
    bool hasAny = false;
    for (const RowPart &part : drawing.parts) {
        if (part.kind != RowPart::Kind::Busy && !part.isBusy)
            continue;
        m_rings += part.rect.translated(at).adjusted(-1, -1, 1, 1);
        hasAny = true;
    }
    if (hasAny && !m_timer.isActive() && busymotion::isOn())
        m_timer.start(kStep, m_owner);
}

void BusyRings::moved()
{
    if (m_rings.isEmpty())
        return;
    m_rings = {};
    m_widget->update();
}

bool BusyRings::tick(const QTimerEvent *event)
{
    if (event->timerId() != m_timer.timerId())
        return false;
    m_timer.stop(); // the next painting starts it again
    m_widget->update(std::exchange(m_rings, {}));
    return true;
}

} // namespace highraven
