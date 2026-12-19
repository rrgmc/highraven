#include "collector/Access.h"

namespace highraven
{

Access AccessList::accessOf(const QByteArray &authorization, bool isFromHere) const
{
    constexpr QByteArrayView kScheme = "Bearer ";
    if (!authorization.startsWith(kScheme))
        return {};
    const QByteArray token = authorization.sliced(kScheme.size());
    if (isFromHere && m_owner.matches(token))
        return {true, true, true, true, 0, false};
    for (const Entry &entry : m_machines) {
        const bool isReporter = entry.reporterToken.matches(token);
        const bool isUi = entry.uiToken.matches(token);
        if (!isReporter && !isUi)
            continue;
        if (entry.wasRemoved)
            return {false, false, false, false, entry.machine, true};
        return {true, true, isUi, false, entry.machine, false};
    }
    return {};
}

} // namespace highraven
