// Copied from src/layout/LockState.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "ui/layout/LockState.h"

#include <QSet>

namespace highraven
{

struct LockState::Private {
    QSet<QString> unlocked;
};

LockState::LockState(QObject *parent) : QObject(parent), d(std::make_unique<Private>()) {}

LockState::~LockState() = default;

bool LockState::isUnlocked(const QString &dashboardId) const
{
    return d->unlocked.contains(dashboardId);
}

void LockState::setUnlocked(const QString &dashboardId, bool unlocked)
{
    if (dashboardId.isEmpty() || isUnlocked(dashboardId) == unlocked)
        return;
    if (unlocked)
        d->unlocked.insert(dashboardId);
    else
        d->unlocked.remove(dashboardId);
    emit changed(dashboardId, unlocked);
}

} // namespace highraven
