#pragma once

#include "platform/core/InstanceLock.h"

#include <QObject>

namespace highraven
{

// Stores what the machines report and serves it, with or without an icon.
class Collector : public QObject
{
    Q_OBJECT

public:
    explicit Collector(const AppPaths &paths, QObject *parent = nullptr);

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    InstanceLock::Result start();
    QString errorString() const { return m_lock.errorString(); }

private:
    InstanceLock m_lock;
};

} // namespace highraven
