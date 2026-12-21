#include "collector/Access.h"

namespace highraven
{

Access AccessList::accessOf(const QByteArray &authorization, bool isFromHere) const
{
    constexpr QByteArrayView kScheme = "Bearer ";
    if (!authorization.startsWith(kScheme))
        return {};
    const QByteArray token = authorization.sliced(kScheme.size());
    if (isFromHere && m_owner.matches(token)) {
        return {.sendEvents = true, .readNotices = true, .everything = true, .openPairing = true};
    }
    for (const Entry &entry : m_machines) {
        const bool isReporter = entry.reporterToken.matches(token);
        const bool isUi = entry.uiToken.matches(token);
        const bool isCollector = entry.collectorToken.matches(token);
        const bool isRevoked = entry.revokedCollectorToken.matches(token);
        if (!isReporter && !isUi && !isCollector && !isRevoked)
            continue;
        if (entry.wasRemoved)
            return {.machine = entry.machine, .wasRemoved = true};
        if (isRevoked)
            return {.machine = entry.machine, .wasRevoked = true};
        if (isCollector) {
            return {
                .copySettings = true, .machine = entry.machine, .isOtherComputer = !entry.isLocal};
        }
        return {.sendEvents = true,
                .readNotices = true,
                .everything = isUi,
                .machine = entry.machine,
                .isOtherComputer = !entry.isLocal};
    }
    return {};
}

} // namespace highraven
