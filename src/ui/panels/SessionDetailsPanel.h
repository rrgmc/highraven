#pragma once

#include "ui/panels/DataPanel.h"

#include <QList>
#include <QPointer>

class QToolButton;
class QVBoxLayout;

namespace highraven
{

class SessionListPanel;
class SessionView;

// The details of the session that is selected in one session list of the same dashboard. The list
// is in the settings: {"list": "<the panel's ID>"}. With nothing selected there, it is empty.
class SessionDetailsPanel : public PanelWidget
{
    Q_OBJECT

public:
    explicit SessionDetailsPanel(const PanelServices &services, QWidget *parent = nullptr);
    ~SessionDetailsPanel() override;

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings; }
    void setDashboardPanels(const QList<DashboardPanel> &panels) override;
    QWidget *headerWidget() override; // opens the details in a window
    void edit() override;

    SessionListPanel *list() const { return m_list; } // null without one
    QString session() const;                          // empty while none shows

    // The panel can be narrower than the details would like.
    QSize minimumSizeHint() const override { return {60, 40}; }

protected:
    void showEvent(QShowEvent *event) override;

private:
    struct List {
        QString id;
        QString name;
        QPointer<SessionListPanel> panel;
    };

    // The list that it goes by: the chosen one, or the only one there is. Null for none.
    const List *wanted() const;
    void follow(); // that list
    void showSelected();
    void showMessage();
    void setContent(QWidget *content);

    PanelServices m_services;
    QJsonObject m_settings;
    QList<List> m_lists; // those on the dashboard
    QPointer<SessionListPanel> m_list;
    QVBoxLayout *m_column = nullptr;
    QWidget *m_content = nullptr;  // m_view, or a text in its place
    SessionView *m_view = nullptr; // null while no session shows
    QString m_shownMessage;
    QPointer<QToolButton> m_windowButton;
};

} // namespace highraven
