#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/panels/DataPanel.h"

#include <QTimer>

class QShortcut;
class QSplitter;

namespace highraven
{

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
    void edit() override;
    void fillCellMenu(QMenu *menu) override; // the layouts
    bool hasSession(const QString &session) const override { return m_model->letsIn(session); }
    void showSession(const QString &session) override;

    // The context menu of a row, or of the empty area.
    void fillMenu(QMenu *menu, const QModelIndex &index);

protected:
    SessionFilter filter() const override { return m_model->settings().filter; }
    QString filterText() const override;
    bool usesDashboardFilter() const override { return m_model->settings().usesDashboardFilter; }
    void applyFilter() override { m_model->setOuterFilter(outerFilter()); }
    void setActive(bool active) override { m_model->setActive(active); }
    Message emptyMessage() const override;
    bool isEmpty() const override { return m_model->rowCount() == 0; }
    bool isLoaded() const override { return true; }
    void resizeEvent(QResizeEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void chooseLayout(const QString &id); // empty for the default
    void collapse(const QString &path, bool isCollapsed);
    void pin(const QString &path, bool isPinned);
    void toggle(const QModelIndex &index);
    void open(const QModelIndex &index);
    void click(const QModelIndex &index);
    // The details beside the list, or over it where there is no room for both.
    void showBeside(const QString &session);
    void placeSide();
    bool isNarrow() const;
    QList<SessionPointer> selected() const;

    SessionListModel *m_model = nullptr;
    RowListView *m_view = nullptr;
    QSplitter *m_splitter = nullptr;
    SessionSide *m_side = nullptr;
    QShortcut *m_closeSide = nullptr;
    QTimer m_besideSoon; // a click that can still become a double click
    QString m_clicked;
    bool m_hasClickOpenedSide = false; // the last one
};

} // namespace highraven
