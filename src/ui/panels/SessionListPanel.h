#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/panels/DataPanel.h"

#include <QList>
#include <QTimer>

class QShortcut;
class QSplitter;
class QStackedWidget;

namespace highraven
{

class SessionColumns;
class SessionSide;

// The sessions in groups, with what can be done to them.
class SessionListPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit SessionListPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_model->settings().toJson(); }
    QString counts() const override;
    std::optional<int> itemCount() const override { return m_model->sessionCount(); }
    void setItemCountWanted(bool isWanted) override { m_model->setCounting(isWanted); }
    void edit() override;
    void fillCellMenu(QMenu *menu) override; // the layouts
    bool hasSession(const QString &session) const override { return m_model->letsIn(session); }
    void showSession(const QString &session) override;

    // The session that is selected, or empty for none. While several are, the one from before.
    const QString &selectedSession() const { return m_selectedSession; }
    // A panel with the details that goes by this list. While one is in sight, the details do not
    // open beside the list.
    void addDetailsPanel(const QWidget *panel);
    void removeDetailsPanel(const QWidget *panel) { m_detailsPanels.removeOne(panel); }
    // Call it when such a panel comes in sight: the details beside the list close.
    void giveWaySoon();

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
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void chooseLayout(const QString &id); // empty for the default
    void collapse(const QString &path, bool isCollapsed);
    void pin(const QString &path, bool isPinned);
    // What is done in a view of the sessions: the list, or one of the columns.
    void listenTo(RowListView *view);
    void repaintRows();
    // Those of these sessions that are in sight, or the collapsed groups that they are in.
    void flash(const QStringList &sessions, const QColor &color);
    // The groups one under the other, side by side or in tabs, as the settings have it.
    void placeGroups();
    void focusList();
    // These and fillMenu() take rows of the whole list.
    void toggle(const QModelIndex &index);
    void open(const QModelIndex &index);
    void click(const QModelIndex &index, bool isOnLink);
    // The details beside the list, or over it where there is no room for both.
    void showBeside(const QString &session);
    void placeSide();
    void giveWay();
    bool isDetailsPanelInSight() const;
    bool showsBeside() const
    {
        return m_model->settings().detailsBeside && !isDetailsPanelInSight();
    }
    void takeSelection();
    void tellSelectedByUser();
    bool isNarrow() const;
    QList<SessionPointer> selected() const;

    SessionListModel *m_model = nullptr;
    // All rows in one list. While the groups are columns or tabs it is hidden, and still has the
    // selection.
    RowListView *m_view = nullptr;
    SessionColumns *m_columns = nullptr;
    QStackedWidget *m_lists = nullptr; // these two
    QSplitter *m_splitter = nullptr;
    SessionSide *m_side = nullptr;
    QShortcut *m_closeSide = nullptr;
    QTimer m_besideSoon; // a click that can still become a double click
    QString m_clicked;
    QString m_selectedSession;
    QList<const QWidget *> m_detailsPanels;
    bool m_areRowsChanging = false;
    bool m_hasClickOpenedSide = false; // the last one
};

} // namespace highraven
