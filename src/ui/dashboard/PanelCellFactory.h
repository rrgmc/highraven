#pragma once

#include "ui/layout/CellFactory.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>

namespace highraven
{

class CellFrame;
class CollectorData;
class DashboardStore;
class PanelRegistry;
class PanelWidget;

// Makes the cells of one dashboard: a CellFrame around the panel that the registry makes for its
// type, or around the list of panel types in an empty cell. What the user changes in a panel goes
// to the store, and what changes there goes to the panel.
class PanelCellFactory : public QObject, public CellFactory
{
    Q_OBJECT

public:
    // `data` has the quick filters. It can be null, for none.
    PanelCellFactory(DashboardStore &store, const PanelRegistry &registry,
                     const CollectorData *data, const QString &dashboard,
                     QObject *parent = nullptr);

    QWidget *createCell(const std::optional<Panel> &panel, QWidget *parent) override;
    void updateCell(QWidget *cell, const Panel &panel) override;
    // Tells every panel which ones there are. For after the view has taken a layout.
    void tellPanels();

signals:
    // From the list in an empty cell.
    void panelPicked(QWidget *cell, const QString &type);
    void panelDragStarted(QWidget *cell, const QString &type);
    void editRequested(); // the button of an empty cell while the dashboard is locked
    void maximizeRequested(QWidget *cell);

private:
    void fillEmptyCell(CellFrame *frame);
    void setFilters(PanelWidget *widget) const; // those around the panel
    // The title, the colors and the title bar.
    void showLook(CellFrame *frame, PanelWidget *widget, const Panel &panel) const;
    void showHeader(CellFrame *frame, bool isHidden) const; // hidden by the panel's own setting

    DashboardStore &m_store;
    const PanelRegistry &m_registry;
    const CollectorData *m_data;
    QString m_dashboard;
    QHash<QString, QPointer<PanelWidget>> m_widgets; // by the ID of the panel
};

} // namespace highraven
