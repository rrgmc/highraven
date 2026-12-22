#pragma once

#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/DataPanel.h"

class QLabel;
class QToolButton;

namespace highraven
{

class HoursDelegate;

// A day's hours, with the day to choose above them. The day is not a setting: every start shows
// today.
class HoursPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit HoursPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings.toJson(); }

protected:
    void editSettings() override { editFilter(m_settings, {GroupLevel::Machine}); }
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
    void makeDayRow();
    void showDay();
    void goTo(QDate day);
    void chooseDay();

    FilterSettings m_settings;
    HoursModel *m_model = nullptr;
    HoursDelegate *m_delegate = nullptr;
    RowListView *m_view = nullptr;
    QToolButton *m_previous = nullptr;
    QToolButton *m_day = nullptr;
    QToolButton *m_next = nullptr;
    QToolButton *m_today = nullptr;
    QLabel *m_worked = nullptr;
};

} // namespace highraven
