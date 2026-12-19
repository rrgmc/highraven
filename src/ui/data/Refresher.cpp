#include "ui/data/Refresher.h"

#include <utility>

namespace highraven
{

Refresher::Refresher(std::function<void()> load, QObject *parent)
    : QObject(parent), m_load(std::move(load))
{
    m_later.setSingleShot(true);
    connect(&m_later, &QTimer::timeout, this, &Refresher::start);
}

void Refresher::ask()
{
    m_wanted = true;
    start();
}

void Refresher::askNow()
{
    m_busy = false;
    m_last.invalidate();
    m_later.stop();
    ask();
}

void Refresher::done()
{
    m_busy = false;
    start();
}

void Refresher::setActive(bool active)
{
    m_active = active;
    start();
}

void Refresher::start()
{
    if (!m_wanted || m_busy || !m_active || m_later.isActive())
        return;
    if (m_last.isValid() && m_last.elapsed() < kSpacing.count()) {
        m_later.start(int(kSpacing.count() - m_last.elapsed()));
        return;
    }
    m_wanted = false;
    m_busy = true;
    m_last.start();
    m_load();
}

} // namespace highraven
