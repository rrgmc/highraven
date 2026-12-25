// Copied from src/ui/WindowPlacement.cpp of favdir (https://github.com/rrgmc/favdir), and extended.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/favdir.txt
#include "platform/gui/WindowPlacement.h"

#include <QGuiApplication>
#include <QScreen>

#include <QStringList>
#include <QWidget>

#include <algorithm>
#include <cstdlib>

namespace highraven
{

namespace placement
{

QString setupKey(const QList<QRect> &screens)
{
    QList<QRect> sorted = screens;
    std::sort(sorted.begin(), sorted.end(), [](const QRect &a, const QRect &b) {
        return std::pair(a.x(), a.y()) < std::pair(b.x(), b.y());
    });
    QStringList parts;
    for (const QRect &r : sorted)
        parts.append(QStringLiteral("%1x%2%3%4%5%6")
                         .arg(r.width())
                         .arg(r.height())
                         .arg(r.x() < 0 ? QLatin1Char('-') : QLatin1Char('+'))
                         .arg(std::abs(r.x()))
                         .arg(r.y() < 0 ? QLatin1Char('-') : QLatin1Char('+'))
                         .arg(std::abs(r.y())));
    return parts.join(QLatin1Char(','));
}

QRect placed(const QRect &saved, const QList<QRect> &available, const QMargins &frame)
{
    if (available.isEmpty() || !saved.isValid())
        return saved;

    // The screen that holds the center, else the one the window overlaps most.
    const QRect *screen = nullptr;
    for (const QRect &a : available) {
        if (a.contains(saved.center())) {
            screen = &a;
            break;
        }
    }
    if (!screen) {
        qint64 best = 0;
        for (const QRect &a : available) {
            const QRect overlap = a.intersected(saved);
            const qint64 area = qint64(overlap.width()) * overlap.height();
            if (!overlap.isEmpty() && area > best) {
                best = area;
                screen = &a;
            }
        }
    }
    const bool lost = !screen;
    if (lost)
        screen = &available.first();

    QRect result = saved;
    // Fit the frame inside the screen.
    result.setWidth(std::min(result.width(), screen->width() - frame.left() - frame.right()));
    result.setHeight(std::min(result.height(), screen->height() - frame.top() - frame.bottom()));
    if (lost)
        result.moveCenter(screen->center());

    const QRect inside = screen->marginsRemoved(frame);
    if (result.left() < inside.left())
        result.moveLeft(inside.left());
    else if (result.right() > inside.right())
        result.moveRight(inside.right());
    if (result.top() < inside.top())
        result.moveTop(inside.top());
    else if (result.bottom() > inside.bottom())
        result.moveBottom(inside.bottom());
    return result;
}

QString currentSetup()
{
    QList<QRect> screens;
    for (const QScreen *screen : QGuiApplication::screens())
        screens.append(screen->geometry());
    return setupKey(screens);
}

} // namespace placement

WindowKeeper::WindowKeeper(QWidget *window, Load load, Save save)
    : QObject(window), m_window(window), m_load(std::move(load)), m_save(std::move(save))
{
}

void WindowKeeper::restore()
{
    const QString setup = placement::currentSetup();
    if (m_setup && (m_window->isVisible() || setup == *m_setup))
        return;
    m_setup = setup;
    const std::optional<WindowPlace> place = m_load(setup);
    if (!place)
        return;

    QList<QRect> available;
    const QScreen *primary = QGuiApplication::primaryScreen();
    if (primary)
        available.append(primary->availableGeometry());
    for (const QScreen *screen : QGuiApplication::screens()) {
        if (screen != primary)
            available.append(screen->availableGeometry());
    }
    // Before its first show a window has no frame to measure. These are about the widest.
    QMargins frame(8, 32, 8, 8);
    if (m_window->testAttribute(Qt::WA_WState_Created) &&
        m_window->frameGeometry() != m_window->geometry()) {
        const QRect outer = m_window->frameGeometry();
        const QRect inner = m_window->geometry();
        frame = QMargins(inner.left() - outer.left(), inner.top() - outer.top(),
                         outer.right() - inner.right(), outer.bottom() - inner.bottom());
    }
    if (m_window->isMaximized())
        m_window->setWindowState(m_window->windowState() & ~Qt::WindowMaximized);
    m_window->setGeometry(placement::placed(place->geometry, available, frame));
    if (place->maximised)
        m_window->setWindowState(m_window->windowState() | Qt::WindowMaximized);
}

void WindowKeeper::save()
{
    if (!m_window->isVisible())
        return;
    const bool special =
        m_window->isMaximized() || m_window->isFullScreen() || m_window->isMinimized();
    const QRect geometry = special ? m_window->normalGeometry() : m_window->geometry();
    if (geometry.isValid())
        m_save(placement::currentSetup(), {geometry, m_window->isMaximized()});
}

} // namespace highraven
