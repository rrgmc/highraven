#include "platform/notify/Notifier.h"

#include "platform/core/SystemChanges.h"

namespace highraven
{

std::unique_ptr<Notifier> systemNotifier(const AppPaths &paths, [[maybe_unused]] bool hasTray,
                                         QString *whyNot)
{
    if (!maySetUpSystem(paths)) {
        *whyNot = QStringLiteral("a test copy shows none");
        return nullptr;
    }
#ifdef Q_OS_MACOS
    // It could, but each click would bring up an error of macOS (docs/design.md, "Reporter").
    if (!hasTray) {
        *whyNot = QStringLiteral("on macOS only the version with an icon shows them");
        return nullptr;
    }
#endif
    return makeNotifier();
}

} // namespace highraven
