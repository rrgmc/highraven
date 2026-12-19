#pragma once

#include "ui/panels/PanelRegistry.h"

namespace highraven
{

// Stands in for a panel that is not written yet, under the ID that it will have, so that the
// dashboards made today show the real one later. M6 replaces all three.
class PlaceholderPanelType : public PanelType
{
public:
    PlaceholderPanelType(const QString &id, const QString &name, const QString &description,
                         const QIcon &icon);

    QString id() const override { return m_id; }
    QString name() const override { return m_name; }
    QString description() const override { return m_description; }
    QIcon icon() const override { return m_icon; }
    PanelWidget *createWidget(QWidget *parent) const override;

private:
    QString m_id;
    QString m_name;
    QString m_description;
    QIcon m_icon;
};

// Adds "sessions", "activity" and "hours".
void addPlaceholderPanels(PanelRegistry &registry);

} // namespace highraven
