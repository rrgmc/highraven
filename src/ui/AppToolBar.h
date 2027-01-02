#pragma once

#include "ui/QuickFilters.h"
#include "ui/style/Icons.h"

#include <QPointer>
#include <QToolBar>

class QLineEdit;
class QMainWindow;
class QTimer;

namespace mirante
{
class DashboardDisplay;
class PanelRegistry;
} // namespace mirante

namespace highraven
{

class CollectorData;
class UsagePopup;

// The row over a window's tabs: the commands used most, the quick filters, and the search over
// the sessions (docs/design.md, "The toolbar"). Every window has one. Their search is the program's
// one (CollectorData::search()), so what is typed in one shows in all.
//
// Where there is little room, the quick filters go without their names, then the search gets
// shorter, and then the commands go without theirs. In the title bar of macOS the commands never
// have names.
class AppToolBar : public QToolBar
{
    Q_OBJECT

public:
    // Without the usage of the accounts when the registry has no panel for it.
    AppToolBar(CollectorData &data, const mirante::PanelRegistry &registry,
               mirante::DashboardDisplay &display, QMainWindow *window,
               ToolBarLook look = systemToolBarLook());

    // Another command, after those it has and before the switches.
    void addCommand(QAction *action);
    // Another switch, which acts at once and stays down while it is on. They have a section of
    // their own, between the commands and the quick filters, which starts with the usage.
    void addSwitch(QAction *action);
    // For the menu too. Their texts there end with dots where a dialog opens; the row leaves the
    // dots out.
    QAction *accountsAction() const { return m_accounts; }
    QAction *pillsAction() const { return m_pills; } // disabled until the looks are loaded
    QAction *foldBranchesAction() const { return m_foldBranches; }
    QAction *foldSummariesAction() const { return m_foldSummaries; }
    QAction *hideTitleBarsAction() const { return m_hideTitleBars; }
    QLineEdit *searchField() const { return m_field; }
    // Of the search on a window color, or of the system when it is not valid.
    void setFieldColor(const QColor &color);
    QSize sizeHint() const override; // with every name, whatever it shows now
    // "Search Sessions", with the key for finding: shows the row and puts the cursor in the field.
    QAction *searchAction() const { return m_find; }

signals:
    // The search was asked for while the row was hidden.
    void showRequested();

protected:
    bool event(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void insert(QAction *before, QAction *action);
    void fit();
    // Of everything but the search.
    int widthWith(bool hasCommandNames, QuickFilters::Names names) const;
    QAction *command(const QString &text, const QString &name, icons::Icon icon);
    void showUsage();
    void search();
    void showSearch();

    CollectorData &m_data;
    const mirante::PanelRegistry &m_registry;
    mirante::DashboardDisplay &m_display;
    const ToolBarLook m_look;
    QuickFilters *m_filters = nullptr;
    QLineEdit *m_field = nullptr;
    QAction *m_searchIcon = nullptr;
    QAction *m_accounts = nullptr;
    QAction *m_usageAction = nullptr;
    QAction *m_pills = nullptr;
    QAction *m_foldBranches = nullptr;
    QAction *m_foldSummaries = nullptr;
    QAction *m_hideTitleBars = nullptr;
    QAction *m_switches = nullptr; // where the commands end
    QAction *m_end = nullptr;      // where the switches end
    QAction *m_find = nullptr;
    QTimer *m_typing = nullptr;
    QPointer<UsagePopup> m_usage; // made at the first click
};

} // namespace highraven
