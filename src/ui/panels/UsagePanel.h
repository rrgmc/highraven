#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class UsageDelegate;
class UsageModel;

// How much of each account's plan is used, and when each limit starts again (docs/design.md,
// "Account usage").
class UsagePanel : public DataPanel
{
    Q_OBJECT

public:
    explicit UsagePanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings.toJson(); }
    // Only the account and the agent of these count, and so only those show as a filter.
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
    UsageSettings m_settings;
    UsageModel *m_model = nullptr;
};

} // namespace highraven
