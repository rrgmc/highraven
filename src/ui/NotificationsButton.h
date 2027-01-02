#pragma once

#include <QPointer>
#include <QToolButton>

namespace mirante
{
class PanelRegistry;
} // namespace mirante

namespace highraven
{

class PanelPopup;

// A bell that opens the last notifications in a list under it (docs/design.md, "Dashboards"). One
// in every window that shows a dashboard.
class NotificationsButton : public QToolButton
{
    Q_OBJECT

public:
    // Whether the registry has the panel that the list is.
    static bool isPossible(const mirante::PanelRegistry &registry);

    explicit NotificationsButton(const mirante::PanelRegistry &registry, QWidget *parent = nullptr);

protected:
    void hideEvent(QHideEvent *event) override;

private:
    void open();

    const mirante::PanelRegistry &m_registry;
    QPointer<PanelPopup> m_popup; // made at the first click, and kept with what it loaded
};

} // namespace highraven
