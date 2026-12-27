#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class ComputersModel;
class RowListView;

// How busy each computer is (docs/design.md, "Computers").
class ComputersPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit ComputersPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings.toJson(); }
    // Only the machine of these counts, and so only that shows as a filter.
    void setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick) override;
    void edit() override;

protected:
    SessionFilter filter() const override { return m_settings.filter; }
    bool usesDashboardFilter() const override { return m_settings.usesDashboardFilter; }
    void applyFilter() override;
    void setActive(bool active) override;
    Message emptyMessage() const override;
    bool isEmpty() const override;
    bool isLoaded() const override;

private:
    FilterSettings m_settings;
    ComputersModel *m_model = nullptr;
    RowListView *m_view = nullptr;
};

} // namespace highraven
