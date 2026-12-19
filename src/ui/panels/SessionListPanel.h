#pragma once

#include "ui/data/SessionListModel.h"
#include "ui/panels/DataPanel.h"

namespace highraven
{

// The sessions in groups, with what can be done to them.
class SessionListPanel : public DataPanel
{
    Q_OBJECT

public:
    explicit SessionListPanel(const PanelServices &services, QWidget *parent = nullptr);

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_model->settings().toJson(); }
    QString counts() const override;
    void addMenuActions(QMenu *menu) override;

    // The context menu of a row, or of the empty area.
    void fillMenu(QMenu *menu, const QModelIndex &index);

protected:
    void editSettings() override;
    SessionFilter filter() const override { return m_model->settings().filter; }
    void setActive(bool active) override { m_model->setActive(active); }
    Message emptyMessage() const override;
    bool isEmpty() const override { return m_model->rowCount() == 0; }
    bool isLoaded() const override { return true; }

private:
    void change(const SessionListSettings &settings);
    void collapse(const QString &path, bool isCollapsed);
    void toggle(const QModelIndex &index);
    void open(const QModelIndex &index);
    QList<SessionPointer> selected() const;

    SessionListModel *m_model = nullptr;
    RowListView *m_view = nullptr;
};

} // namespace highraven
