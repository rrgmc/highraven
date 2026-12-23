#include "support/TestGuard.h"

#include <QCoreApplication>

void highraven::testing::guardPrograms()
{
    [[maybe_unused]] static const bool started = [] {
        if (!guard::start()) {
            qWarning("No guard: what this test starts can run on if the test is killed");
            return false;
        }
        // As the application object goes, which is after the test's own and only at a proper end.
        qAddPostRoutine(guard::release);
        return true;
    }();
}
