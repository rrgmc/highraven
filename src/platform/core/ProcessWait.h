#pragma once

#include "platform/core/ProcessIdentity.h"

#include <QDateTime>
#include <QObject>

#include <memory>

namespace highraven
{

// The system's own word that one process has ended: a part of ProcessWatch, one for each system.
class ProcessWait : public QObject
{
    Q_OBJECT

public:
    // Null where the system has none, or does not give it for this process.
    static std::unique_ptr<ProcessWait> of(const ProcessIdentity &process);

signals:
    void over(const QDateTime &at); // once
};

} // namespace highraven
