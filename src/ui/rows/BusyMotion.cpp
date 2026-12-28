#include "ui/rows/BusyMotion.h"

#include "platform/core/SteadyClock.h"
#include "platform/gui/Desktop.h"

#include <QApplication>
#include <QPainter>
#include <QTimerEvent>
#include <QWidget>

#include <algorithm>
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

constexpr std::chrono::milliseconds kFade = 2400ms;    // down and up, too slow to draw the eye
constexpr std::chrono::milliseconds kSweep = 1800ms;   // once along a bar
constexpr std::chrono::milliseconds kRest = 5000ms;    // before both do it again
constexpr std::chrono::milliseconds kStep = 100ms;     // from one picture of a dot to the next
constexpr std::chrono::milliseconds kSweepStep = 60ms; // a band that moves shows its steps more
constexpr qreal kPalest = 0.3;

bool isWanted = true;

std::optional<bool> &chosen()
{
    static std::optional<bool> on;
    return on;
}

// Since the last motion began. The clock says it, so all lists agree.
std::chrono::milliseconds sinceStart()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               SteadyClock::now().time_since_epoch()) %
           (kFade + kRest);
}

// Until the next picture. A step after the end shows the rest, and the next one waits it out.
std::chrono::milliseconds untilNext(bool hasBar)
{
    const std::chrono::milliseconds now = sinceStart();
    if (hasBar && now < kSweep)
        return kSweepStep;
    return now < kFade ? kStep : kFade + kRest - now;
}

// A painting starts the motion. Without it, one shows the dots in their full color. The update of a
// window does not reach what is in its scroll areas.
void paintAll()
{
    const auto widgets = QApplication::allWidgets();
    for (QWidget *widget : widgets)
        widget->update();
}

} // namespace

qreal busymotion::strength()
{
    const std::chrono::milliseconds now = sinceStart();
    if (now >= kFade || !isOn())
        return 1;
    // A wave, so that it rests for a moment at both ends.
    const qreal wave =
        (1 + std::cos(2 * std::numbers::pi * qreal(now.count()) / qreal(kFade.count()))) / 2;
    return kPalest + (1 - kPalest) * wave;
}

std::optional<qreal> busymotion::sweep()
{
    const std::chrono::milliseconds now = sinceStart();
    if (now >= kSweep || !isOn())
        return std::nullopt;
    return qreal(now.count()) / qreal(kSweep.count());
}

bool busymotion::isOn()
{
    return chosen() ? *chosen() : isWanted && !desktop::wantsLessMotion();
}

void busymotion::setWanted(bool wanted)
{
    if (std::exchange(isWanted, wanted) != wanted)
        paintAll();
}

void busymotion::setOn(bool on)
{
    chosen() = on;
    paintAll();
}

bool BusyDots::paintStep(const QRegion &region, const RowStyle &style)
{
    const QRegion step = std::exchange(m_step, {});
    const int width = m_widget->width();
    QRegion known;
    for (const Moving &moving : m_moving)
        known += moving.rect(width);
    // Anything else, such as a row that changed or is no longer selected, is more than the step.
    if (step.isEmpty() || !(region - step).isEmpty() || !(region - known).isEmpty()) {
        std::erase_if(m_moving,
                      [&](const Moving &moving) { return region.intersects(moving.rect(width)); });
        return false;
    }
    QPainter painter(m_widget);
    painter.setClipRegion(region);
    for (const Moving &moving : m_moving) {
        const QRect rect = moving.rect(width);
        if (!region.intersects(rect))
            continue;
        paintUnderRow(painter, moving.drawing, rect, style);
        paintRow(painter, moving.drawing, moving.at, style);
        follow(moving);
    }
    return true;
}

void BusyDots::painted(const RowDrawing &drawing, const QPoint &at)
{
    Moving moving;
    for (const RowPart &part : drawing.parts) {
        if (part.kind != RowPart::Kind::Busy && !part.isBusy)
            continue;
        moving.places += part.rect.translated(at).adjusted(-1, -1, 1, 1);
        moving.hasBar = moving.hasBar || part.kind == RowPart::Kind::Meter ||
                        part.kind == RowPart::Kind::Steps || part.kind == RowPart::Kind::Segments;
    }
    if (moving.places.isEmpty() || !busymotion::isOn())
        return;
    moving.at = at;
    moving.drawing = drawing;
    std::erase_if(moving.drawing.parts, [&](const RowPart &part) {
        return !moving.places.intersects(part.rect.translated(at));
    });
    follow(moving);
    std::erase_if(m_moving, [&at](const Moving &known) { return known.at == at; });
    m_moving.push_back(std::move(moving));
}

void BusyDots::follow(const Moving &moving)
{
    if (!busymotion::isOn())
        return;
    m_dots += moving.places;
    // The bar of a later row makes it faster.
    const std::chrono::milliseconds wait = untilNext(moving.hasBar);
    if (m_timer.isActive() && wait >= m_wait)
        return;
    m_wait = wait;
    // Another timer could end a rest a quarter of a second late, with the band on its way already.
    m_timer.start(wait, Qt::PreciseTimer, m_owner);
}

void BusyDots::forget()
{
    m_step = {};
    m_moving.clear();
}

void BusyDots::moved()
{
    forget();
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
    m_step = std::exchange(m_dots, {});
    m_widget->update(m_step);
    return true;
}

} // namespace highraven
