#pragma once

#include "dashboard/panels/PanelLook.h"

#include <QIcon>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>

class QMenu;

namespace highraven
{

// What every panel is made of: a PanelType, one for each kind, and a PanelWidget, one for each cell
// that shows one. To add a kind, write the two classes and add the type to the PanelRegistry that
// the app fills at its start. No layout code changes. A small app with two kinds is in
// examples/dashboard.
//
//   class NoteType : public PanelType {
//       QString id() const override { return QStringLiteral("note"); }
//       ...
//       PanelWidget *createWidget(QWidget *parent) const override { return new NotePanel(parent); }
//   };
//
// A type that needs something shared, such as the data of the app, takes it in its constructor and
// hands it to its widgets. Every panel of every window is made by the same type object.
//
// The settings of a panel are one JSON object, kept in the dashboard's file. Only the type and its
// widget know what is in it. Keep the keys that you do not know: a later version put them there.
// What the user changes is saved at once.

class PanelWidget;

// One of the panels of a dashboard, for another one that goes by it.
struct DashboardPanel {
    QString id;
    QString name; // its title, or the name of its type
    PanelWidget *widget = nullptr;
};

// The names of panels, so that those with the same one are told apart by their place in the layout:
// "Note (1)" and "Note (2)".
QStringList toldApart(const QStringList &names);

// The content of a cell. The header above it, with the type, the title, the counts and the menu, is
// the cell's.
//
// The same widget lives for as long as its panel is shown: an edit of the layout moves it to its
// new place, also into another window or over the whole dashboard, and a change of its settings
// never makes it again. Do not keep window() or a parent. It goes when the panel is removed, or
// when its dashboard is closed; everything worth keeping is in settings(). It may be
// hidden for long, in a tab that is not shown: do costly work in showEvent().
class PanelWidget : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    // Shows these settings. Called once before the first show, and again when they changed
    // elsewhere. Not called for a change that this widget reported itself.
    virtual void setSettings(const QJsonObject &settings) = 0;
    // What it shows, with the keys of setSettings() that this version does not know.
    virtual QJsonObject settings() const = 0;

    // The filters around the panel, in the format of a filter in the settings: the dashboard's, and
    // the quick filter of the DashboardDisplay. They narrow what it shows and are no part of
    // settings(). Called before the first show, and when one of them changes. Not for a panel that
    // is on no dashboard.
    virtual void setOuterFilters(const QJsonObject & /*dashboard*/, const QJsonObject & /*quick*/)
    {
    }

    // All panels of its dashboard, itself too, in the order of the layout. Called once they are all
    // made, and when one came, went or has another name. Keep a widget only in a QPointer.
    virtual void setDashboardPanels(const QList<DashboardPanel> & /*panels*/) {}

    // A few words for the header, such as "3 entries". Empty for none.
    virtual QString counts() const { return {}; }

    // How many items its list has, for the tab that the panel is in. None for a panel whose items
    // no tab counts. countsChanged() tells of a change of it too.
    virtual std::optional<int> itemCount() const { return std::nullopt; }
    // Whether a tab shows it. Then it is kept up to date while the panel is hidden too.
    virtual void setItemCountWanted(bool /*isWanted*/) {}

    // A small widget for the header, such as a filter button. The panel keeps it.
    virtual QWidget *headerWidget() { return nullptr; }

    // The title, the colors and the title bar of its cell. Called before the first show, and when
    // they changed. Not for a panel that is on no dashboard, which so has none.
    void setLook(const PanelLook &look) { m_look = look; }
    const std::optional<PanelLook> &look() const { return m_look; }

    // Whether the panel has a row for the item with this ID, also one in a closed group or while
    // the panel is hidden. The app decides what an item is. For a command that goes to an item,
    // wherever it is shown.
    virtual bool hasItem(const QString & /*item*/) const { return false; }
    // Goes to that row, once the panel is in sight.
    virtual void showItem(const QString & /*item*/) {}

    // Opens the dialog with all that can be set: "Edit Panel..." in the cell's menu. Offered while
    // the dashboard is locked too: the lock protects only the layout. A panel with settings puts
    // them in it, beside the title, the colors and the title bar. By itself it has only those.
    virtual void edit();
    // Adds what can be changed without that dialog to the cell's menu, under "Edit Panel...". The
    // menu is gone soon after: what opens a dialog is connected with Qt::QueuedConnection.
    virtual void fillCellMenu(QMenu * /*menu*/) {}

signals:
    // The user changed something that settings() holds. It is written within a second.
    void settingsChanged();
    void countsChanged();
    // The user gave it another title or color, or hid or showed its title bar.
    void lookChanged(const PanelLook &look);

protected:
    // What the user chose. Does nothing for a panel that has none, or when it is the same.
    void changeLook(const PanelLook &look);

private:
    std::optional<PanelLook> m_look;
};

class PanelType
{
public:
    virtual ~PanelType() = default;

    // In the saved files, so it never changes.
    virtual QString id() const = 0;
    // Translated, short: "Note". Also the title of a tab made for such a panel.
    virtual QString name() const = 0;
    // One line for the list of panel types.
    virtual QString description() const = 0;
    virtual QIcon icon() const = 0;
    // Of the color in the header of its cells, from 0 to 359. By itself one of twelve, by the ID.
    // A type names its own to be told apart from the others.
    virtual int hue() const;

    // The settings of a new panel.
    virtual QJsonObject defaultSettings() const { return {}; }

    // setSettings() is called next.
    virtual PanelWidget *createWidget(QWidget *parent) const = 0;
};

} // namespace highraven
