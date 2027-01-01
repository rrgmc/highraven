#pragma once

#include "dashboard/panels/PanelType.h"

#include <map>
#include <memory>
#include <vector>

namespace highraven
{

// The kinds of panel that this version has. Filled once at the start, and it outlives every window.
class PanelRegistry
{
public:
    PanelRegistry();
    ~PanelRegistry();
    Q_DISABLE_COPY_MOVE(PanelRegistry)

    // The list of panel types shows them in the order they were added. A second type with the same
    // ID takes the place of the first.
    void add(std::unique_ptr<PanelType> type);

    std::vector<const PanelType *> types() const;
    bool contains(const QString &id) const;

    // Never fails: for an ID that is not here, a type that says so and keeps the settings as they
    // are.
    const PanelType &type(const QString &id) const;

private:
    std::vector<std::unique_ptr<PanelType>> m_types;
    mutable std::map<QString, std::unique_ptr<PanelType>> m_unknown;
};

} // namespace highraven
