#include "dashboard/panels/PanelRegistry.h"

#include "dashboard/panels/UnknownPanel.h"

#include <algorithm>

namespace highraven
{

PanelRegistry::PanelRegistry() = default;
PanelRegistry::~PanelRegistry() = default;

void PanelRegistry::add(std::unique_ptr<PanelType> type)
{
    const auto same = std::ranges::find(m_types, type->id(), [](const auto &t) { return t->id(); });
    if (same != m_types.end())
        *same = std::move(type);
    else
        m_types.push_back(std::move(type));
}

std::vector<const PanelType *> PanelRegistry::types() const
{
    std::vector<const PanelType *> result;
    for (const auto &type : m_types)
        result.push_back(type.get());
    return result;
}

bool PanelRegistry::contains(const QString &id) const
{
    return std::ranges::any_of(m_types, [&id](const auto &type) { return type->id() == id; });
}

const PanelType &PanelRegistry::type(const QString &id) const
{
    for (const auto &type : m_types) {
        if (type->id() == id)
            return *type;
    }
    std::unique_ptr<PanelType> &unknown = m_unknown[id];
    if (!unknown)
        unknown = std::make_unique<UnknownPanelType>(id);
    return *unknown;
}

} // namespace highraven
