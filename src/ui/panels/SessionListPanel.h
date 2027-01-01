#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/panels/DataPanel.h"

#include <QList>

class QStackedWidget;

namespace highraven
{

class SessionColumns;

// The sessions in groups, with what can be done to them.
class SessionListPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit SessionListPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    void setDashboardPanels(const QList<mirante::DashboardPanel> &panels) override;
    QJsonObject settings() const override { return m_model->settings().toJson(); }
    QString counts() const override;
    std::optional<int> itemCount() const override { return m_model->sessionCount(); }
    void setItemCountWanted(bool isWanted) override { m_model->setCounting(isWanted); }
    void edit() override;
    void fillCellMenu(QMenu *menu) override; // the layouts
    bool hasItem(const QString &session) const override { return m_model->letsIn(session); }
    void showItem(const QString &session) override;

    // The session that is selected, or empty for none. While several are, the one from before.
    const QString &selectedSession() const { return m_selectedSession; }

    // The context menu of a row, or of the empty area.
    void fillMenu(QMenu *menu, const QModelIndex &index);

signals:
    void selectedSessionChanged();
    // The user clicked a row, or a notification led to one, also when it was selected already.
    void selectedSessionPicked();
    // The user has selected this session, by the mouse, the keys or a command, and no other with
    // it. Also when it was selected already. Not when the rows changed under a selection. After the
    // two above.
    void selectedByUser(const QString &session);

protected:
    PanelFilter ownFilter() const override;
    QString filterFrom() const override { return m_model->settings().filterFrom; }
    bool knowsHidden() const override { return true; }
    void applyFilter() override;
    void setActive(bool active) override { m_model->setActive(active); }
    Message emptyMessage() const override { return noSessions(); }
    bool isEmpty() const override { return m_model->rowCount() == 0; }
    bool isLoaded() const override { return true; }

private:
    void chooseLayout(const QString &id); // empty for the default
    void collapse(const QString &path, bool isCollapsed);
    void pin(const QString &path, bool isPinned);
    // What is done in a view of the sessions: the list, or one of the columns.
    void listenTo(RowListView *view);
    void repaintRows();
    // A session can be dragged only while something takes it: the group of another category, or a
    // panel with the details in the same dashboard. Else a drag would do nothing.
    void updateDragging();
    // Those of these sessions that are in sight, or the collapsed groups that they are in.
    void flash(const QStringList &sessions, const QColor &color);
    // The groups one under the other, side by side or in tabs, as the settings have it.
    void placeGroups();
    void focusList();
    // These and fillMenu() take rows of the whole list.
    void toggle(const QModelIndex &index);
    void open(const QModelIndex &index);
    void takeSelection();
    void tellSelectedByUser();
    QList<SessionPointer> selected() const;

    SessionListModel *m_model = nullptr;
    // All rows in one list. While the groups are columns or tabs it is hidden, and still has the
    // selection.
    RowListView *m_view = nullptr;
    SessionColumns *m_columns = nullptr;
    QStackedWidget *m_lists = nullptr; // these two
    QString m_selectedSession;
    bool m_areRowsChanging = false;
    bool m_hasDetailsPanel = false; // beside it
};

} // namespace highraven
