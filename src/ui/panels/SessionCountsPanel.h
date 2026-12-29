#pragma once

#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class CountsBoard;
class SessionCounts;
struct SessionRow;

// How many sessions each group has, as colored boxes (docs/design.md, "Session counts").
class SessionCountsPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit SessionCountsPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings.toJson(); }
    QString counts() const override;
    void edit() override;
    void fillCellMenu(QMenu *menu) override; // the views

    // The context menu of a group.
    void fillMenu(QMenu *menu, const SessionRow &group);

protected:
    PanelFilter ownFilter() const override;
    QString filterFrom() const override { return m_settings.filterFrom; }
    bool knowsHidden() const override { return true; }
    void applyFilter() override;
    void setActive(bool active) override;
    Message emptyMessage() const override { return noSessions(); }
    bool isEmpty() const override;
    bool isLoaded() const override { return true; }

private:
    SessionCountsSettings m_settings;
    SessionCounts *m_counts = nullptr;
    CountsBoard *m_board = nullptr;
};

} // namespace highraven
