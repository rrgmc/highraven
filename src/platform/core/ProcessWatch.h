#pragma once

#include "platform/core/ProcessIdentity.h"

#include <QDateTime>
#include <QObject>

#include <memory>

namespace highraven
{

// Says when processes end that this one did not start. Its functions, and the signal, belong to the
// thread that made it.
class ProcessWatch : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Until it has ended, or forget(). Once for each process.
    virtual void watch(const ProcessIdentity &process) = 0;
    virtual void forget(const ProcessIdentity &process) = 0;

signals:
    // Never from inside watch(). `at` is when it ended, and not valid when it was gone before the
    // first look: then nobody knows. One that cannot be seen is not gone, and says nothing.
    void ended(const ProcessIdentity &process, const QDateTime &at);
};

// The system tells of the end where it can (a process handle on Windows, a pidfd on Linux), which
// costs nothing meanwhile. Elsewhere, and for what cannot be waited for, it looks every 5 s.
std::unique_ptr<ProcessWatch> systemProcessWatch();

} // namespace highraven
