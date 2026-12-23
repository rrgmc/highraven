// Copied from src/layout/LockState.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QObject>

#include <memory>

namespace highraven
{

// Which dashboard is unlocked for editing: one at most, in all windows together. Every dashboard
// starts locked. Kept in memory only.
class LockState : public QObject
{
    Q_OBJECT

public:
    explicit LockState(QObject *parent = nullptr);
    ~LockState() override;

    bool isUnlocked(const QString &dashboardId) const;
    // Unlocking one locks the one that was unlocked.
    void setUnlocked(const QString &dashboardId, bool unlocked);
    // Locks the one that is unlocked.
    void lock();

signals:
    void changed(const QString &dashboardId, bool unlocked);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
