#include "platform/notify/Notifier.h"

#include "platform/core/SystemChanges.h"

namespace highraven
{

std::unique_ptr<Notifier> systemNotifier(const AppPaths &paths, QString *whyNot)
{
    if (!maySetUpSystem(paths)) {
        *whyNot = QStringLiteral("a test copy shows none");
        return nullptr;
    }
    return makeNotifier();
}

} // namespace highraven
