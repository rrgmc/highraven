#pragma once

#include "ui/panels/DataPanel.h"
#include "ui/sessions/SelectionSeen.h"

#include <QList>
#include <QPointer>

class QToolButton;
class QVBoxLayout;

namespace highraven
{

class PinnedBar;
class SessionListPanel;
class SessionView;

// The details of the session that is selected in a session list of the same dashboard. It goes by
// all lists there, and shows the session that was selected last. The settings can name one list in
// their place: {"list": "<the panel's ID>"}. With nothing selected, it is empty. They also say
// whether and where the timeline shows (kTimelineKey). Pinned, it keeps the session that it shows
// (kPinnedKey), until it is unpinned or the collector does not have the session any more, and says
// so in a bar at its top. A session that is dropped on it is pinned.
class SessionDetailsPanel : public mirante::PanelWidget
{
    Q_OBJECT

public:
    explicit SessionDetailsPanel(const PanelServices &services, QWidget *parent = nullptr);
    ~SessionDetailsPanel() override;

    void setSettings(const QJsonObject &settings) override;
    QJsonObject settings() const override { return m_settings; }
    void setDashboardPanels(const QList<mirante::DashboardPanel> &panels) override;
    QWidget *headerWidget() override; // pins the session, and opens the details in a window
    void fillCellMenu(QMenu *menu) override;
    void edit() override;

    QString session() const; // empty while none shows
    bool isPinned() const { return !pinned().isEmpty(); }
    void setPinned(bool isPinned); // to the session that shows. Nothing without one.

    // The panel can be narrower than the details would like.
    QSize minimumSizeHint() const override { return {60, 40}; }

protected:
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct List {
        QString id;
        QString name;
        QPointer<SessionListPanel> panel;
    };

    // The list that was chosen. Null when it goes by all of them: none was, or it is gone, which
    // Undo can bring back.
    const List *chosen() const;
    void follow(); // that list, or all
    void unfollow(SessionListPanel *list);
    // Its session goes before those of the other lists.
    void putFirst(SessionListPanel *list);
    QString pinned() const;
    void pinTo(const QString &session);
    void showSelected(); // or the one that is pinned
    void updateButtons();
    void showMessage();
    void setContent(QWidget *content);

    PanelServices m_services;
    QJsonObject m_settings;
    QList<List> m_lists; // those on the dashboard
    // Those that it goes by. The one where a session was selected last is the first.
    QList<QPointer<SessionListPanel>> m_followed;
    QVBoxLayout *m_column = nullptr;
    PinnedBar *m_pinnedBar = nullptr;
    QWidget *m_dropMark = nullptr; // over all of it, while a session is dragged there
    QWidget *m_content = nullptr;  // m_view, or a text in its place
    SessionView *m_view = nullptr; // null while no session shows
    QString m_shownMessage;
    QPointer<QWidget> m_buttons; // in the header, with the two below
    QToolButton *m_pinButton = nullptr;
    QToolButton *m_windowButton = nullptr;
    SelectionSeen m_seen;
};

} // namespace highraven
