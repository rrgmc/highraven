#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class ComputersDelegate;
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
    void edit() override;

protected:
    PanelFilter ownFilter() const override
    {
        return {m_settings.filter, m_settings.usesDashboardFilter};
    }
    QString filterFrom() const override { return m_settings.filterFrom; }
    // Only the machine counts.
    SessionFilter partOf(const SessionFilter &filter) const override
    {
        return ComputersSettings::ofComputers(filter);
    }
    void applyFilter() override;
    void setActive(bool active) override;
    Message emptyMessage() const override;
    bool isEmpty() const override;
    bool isLoaded() const override;

private:
    ComputersSettings m_settings;
    ComputersModel *m_model = nullptr;
    ComputersDelegate *m_delegate = nullptr;
    RowListView *m_view = nullptr;
};

} // namespace highraven
