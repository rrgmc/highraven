#pragma once

#include <QPointer>
#include <QToolButton>

namespace highraven
{

class NotificationsPopup;
class PanelRegistry;

// A bell that opens the last notifications in a list under it (docs/design.md, "Dashboards"). One
// in every window that shows a dashboard.
class NotificationsButton : public QToolButton
{
    Q_OBJECT

public:
    // Whether the registry has the panel that the list is.
    static bool isPossible(const PanelRegistry &registry);

    explicit NotificationsButton(const PanelRegistry &registry, QWidget *parent = nullptr);

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void open();

    const PanelRegistry &m_registry;
    QPointer<NotificationsPopup> m_popup; // made at the first click, and kept with what it loaded
};

} // namespace highraven
