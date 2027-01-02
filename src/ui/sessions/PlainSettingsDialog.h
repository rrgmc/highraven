#pragma once

#include "mirante/dashboard/panels/PanelLook.h"
#include "protocol/SessionFilter.h"
#include "ui/sessions/FilterAround.h"

#include <QDialog>

#include <optional>
#include <vector>

class QCheckBox;
class QPushButton;
class QVBoxLayout;

namespace mirante
{
class CardForm;
class PanelLookForm;
} // namespace mirante

namespace highraven
{

class CollectorData;
class FilterForm;

// All that can be set of a panel that is not over sessions, on one page: its title and its color,
// what the panel adds, and a filter by some fields alone.
class PlainSettingsDialog : public QDialog
{
    Q_OBJECT

public:
    // `hint` says how the filter is used. Without a look there is no title or color to set, as for
    // a panel that is on no dashboard. `aboutDashboard` says what the dashboard's filter does here.
    PlainSettingsDialog(const CollectorData &collector, const SessionFilter &filter,
                        bool usesDashboardFilter, QWidget *parent,
                        const std::optional<mirante::PanelLook> &look, const FilterAround &around,
                        const QString &hint, const QString &aboutDashboard);

    std::optional<mirante::PanelLook> look() const;

protected:
    // What the subclass has goes in in this order, once each: the rows of the form, the hint with
    // the dashboard's filter, the fields of the filter, and then finish().
    mirante::CardForm *form() const { return m_form; }
    QCheckBox *addSwitch(const QString &text, const QString &name, bool isOn);
    void addHint();
    void addFilter(const QString &heading, SessionFilter::Field SessionFilter::*field);
    void finish();

    void writeTo(SessionFilter &filter) const;
    bool usesDashboardFilter() const { return m_around->usesDashboard(); }
    QString filterFrom() const { return m_around->chosen(); }

private:
    const CollectorData &m_collector;
    const SessionFilter m_filter;
    QWidget *m_content = nullptr;
    QVBoxLayout *m_column = nullptr;
    mirante::PanelLookForm *m_look = nullptr;
    mirante::CardForm *m_form = nullptr;
    FilterAroundParts *const m_around;
    std::vector<FilterForm *> m_filters;
};

} // namespace highraven
