#pragma once

#include "ui/data/ActivityModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

class ActivityDelegate;

// What happened, newest first. A double click opens the session, a middle click opens it in the
// agent's app, and with Shift in the browser.
class ActivityPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit ActivityPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings.toJson(); }

    // For a list that opens for a moment, as in a pop-up: one click opens the session, not two.
    void openAtOneClick();
    // To the newest, with nothing selected.
    void goToStart();

signals:
    void opening(); // the window of a session comes next, or the agent's app or page

protected:
    ActivityPanel(const PanelServices &services, ActivityModel::Shows shows, QWidget *parent);

    void editSettings() override
    {
        editFilter(m_settings, {GroupLevel::Machine, GroupLevel::Account});
    }
    SessionFilter filter() const override { return m_settings.filter; }
    bool usesDashboardFilter() const override { return m_settings.usesDashboardFilter; }
    void applyFilter() override { m_model->setFilter(wholeFilter()); }
    bool isSaved() const override { return isSame(m_settings, FilterSettings::fromJson(saved())); }
    void setActive(bool active) override { m_model->setActive(active); }
    Message emptyMessage() const override;
    bool isEmpty() const override { return m_model->rowCount() == 0; }
    bool isLoaded() const override { return m_model->isLoaded(); }
    QString error() const override { return m_model->error(); }

private:
    void open(const QModelIndex &index);
    void openAtMiddleClick(const QModelIndex &index, Qt::KeyboardModifiers modifiers);

    FilterSettings m_settings;
    ActivityModel *m_model = nullptr;
    ActivityDelegate *m_delegate = nullptr;
    RowListView *m_view = nullptr;
};

} // namespace highraven
