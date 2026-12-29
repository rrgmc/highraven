#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class RowListView;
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
    void edit() override;

    // How high the panel has to be to show every line, or 0 without any.
    int heightForAll() const;

signals:
    void changed(); // the lines, or only their ages

protected:
    PanelFilter ownFilter() const override
    {
        return {m_settings.filter, m_settings.usesDashboardFilter};
    }
    QString filterFrom() const override { return m_settings.filterFrom; }
    // Only the account and the agent count.
    SessionFilter partOf(const SessionFilter &filter) const override
    {
        return UsageSettings::ofAccounts(filter);
    }
    void applyFilter() override;
    void setActive(bool active) override;
    Message emptyMessage() const override;
    bool isEmpty() const override;
    bool isLoaded() const override;

private:
    UsageSettings m_settings;
    UsageModel *m_model = nullptr;
    RowListView *m_view = nullptr;
};

} // namespace highraven
