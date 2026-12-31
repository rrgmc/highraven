#pragma once

#include <QJsonObject>
#include <QObject>

namespace highraven
{

// What holds for every dashboard of the program at once, and is part of none: the filter around
// all panels, and what shows of their title bars. Kept in memory only.
class DashboardDisplay : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // What narrows every panel of every dashboard, on top of the panels' own filters, in the format
    // of a panel's filter. Only the panels know what is in it.
    void setQuickFilter(const QJsonObject &filter);
    const QJsonObject &quickFilter() const { return m_quickFilter; }
    // Whether every panel hides its title bar, whatever its own settings say. Not one that is
    // maximized or whose layout is being edited.
    void setHidesTitleBars(bool hides);
    bool hidesTitleBars() const { return m_hidesTitleBars; }
    // Whether the hidden title bars come back while the layout is being edited. On at first.
    void setShowsHiddenTitleBars(bool shows);
    bool showsHiddenTitleBars() const { return m_showsHiddenTitleBars; }

signals:
    void quickFilterChanged();
    void hidesTitleBarsChanged();
    void showsHiddenTitleBarsChanged();

private:
    QJsonObject m_quickFilter;
    bool m_hidesTitleBars = false;
    bool m_showsHiddenTitleBars = true;
};

} // namespace highraven
