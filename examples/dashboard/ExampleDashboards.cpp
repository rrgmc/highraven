#include "ExampleDashboards.h"

#include "ListPanel.h"
#include "NotePanel.h"

#include <QCoreApplication>
#include <QDir>

#include <memory>

namespace example
{

void ExampleRules::convert(highraven::Dashboard & /*dashboard*/) const {}

void ExampleRules::changeIds(highraven::Panel & /*panel*/,
                             const QHash<QString, QString> & /*given*/) const
{
}

void addPanelTypes(highraven::PanelRegistry &registry)
{
    registry.add(std::make_unique<NotePanelType>());
    registry.add(std::make_unique<ListPanelType>());
}

bool makeFolder(const QString &folder, QString *error)
{
    if (QDir().mkpath(folder))
        return true;
    if (error) {
        *error = QCoreApplication::translate("ExampleDashboards", "The folder %1 cannot be made.")
                     .arg(QDir::toNativeSeparators(folder));
    }
    return false;
}

ExampleDashboards::ExampleDashboards(const QString &folder)
    : m_store(folder, m_rules, makeFolder),
      m_editor(m_store, m_registry,
               QCoreApplication::translate("ExampleDashboards", "Show Entry Count"))
{
    addPanelTypes(m_registry);
    m_store.load();
}

highraven::DashboardServices ExampleDashboards::services()
{
    return {m_store, m_registry, m_editor, m_locks, m_display};
}

} // namespace example
