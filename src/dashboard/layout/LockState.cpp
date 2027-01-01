// Copied from src/layout/LockState.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/layout/LockState.h"

#include <utility>

namespace highraven
{

struct LockState::Private {
    QString unlocked; // or empty
};

LockState::LockState(QObject *parent) : QObject(parent), d(std::make_unique<Private>()) {}

LockState::~LockState() = default;

bool LockState::isUnlocked(const QString &dashboardId) const
{
    return !dashboardId.isEmpty() && dashboardId == d->unlocked;
}

void LockState::setUnlocked(const QString &dashboardId, bool unlocked)
{
    if (dashboardId.isEmpty() || isUnlocked(dashboardId) == unlocked)
        return;
    const QString before = std::exchange(d->unlocked, unlocked ? dashboardId : QString());
    if (unlocked && !before.isEmpty())
        emit changed(before, false);
    emit changed(dashboardId, unlocked);
}

void LockState::lock()
{
    const QString unlocked = d->unlocked;
    setUnlocked(unlocked, false);
}

} // namespace highraven
