#pragma once

#include <QIcon>
#include <QJsonObject>
#include <QString>
#include <QWidget>

class QMenu;

namespace highraven
{

// What every panel is made of: a PanelType, one for each kind, and a PanelWidget, one for each cell
// that shows one. To add a kind, write the two classes and add the type to the PanelRegistry in
// apps/highraven/main.cpp. No layout code changes.
//
//   class NotesType : public PanelType {
//       QString id() const override { return QStringLiteral("notes"); }
//       ...
//       PanelWidget *createWidget(QWidget *parent) const override { return new NotesPanel(parent);
//       }
//   };
//
// A type that needs something shared, such as the copy of the sessions, takes it in its constructor
// and hands it to its widgets. Every panel of every window is made by the same type object.
//
// The settings of a panel are one JSON object, kept in the dashboard's file. Only the type and its
// widget know what is in it. Keep the keys that you do not know: a later version put them there.

// The content of a cell. The header above it, with the type, the title, the counts and the menu, is
// the cell's.
//
// The same widget lives for as long as its panel is shown: an edit of the layout moves it to its
// new place, also into another window or over the whole dashboard, and a change of its settings
// never makes it again. Do not keep window() or a parent. It goes when the panel is removed, or
// when its dashboard is closed; everything worth keeping is in settings(). It may be hidden for
// long, in a tab that is not shown: do costly work in showEvent().
class PanelWidget : public QWidget
{
    Q_OBJECT

public:
    using QWidget::QWidget;

    // Shows these settings. Called once before the first show, and again when they changed
    // elsewhere. Not called for a change that this widget reported itself.
    virtual void setSettings(const QJsonObject &settings) = 0;
    // The settings to save, with the keys of setSettings() that this version does not know.
    virtual QJsonObject settings() const = 0;

    // A few words for the header, such as "3 running". Empty for none.
    virtual QString counts() const { return {}; }

    // A small widget for the header, such as a filter button. The panel keeps it.
    virtual QWidget *headerWidget() { return nullptr; }

    // Adds the panel's own commands, such as "Filter...", to the top of the cell's menu. Offered
    // while the dashboard is locked too: the lock protects only the layout.
    virtual void addMenuActions(QMenu * /*menu*/) {}

signals:
    // The user changed something that settings() holds. Saved within a second, and the header's
    // text is made again with PanelType::describe().
    void settingsChanged();
    void countsChanged();
};

class PanelType
{
public:
    virtual ~PanelType() = default;

    // In the saved files, so it never changes.
    virtual QString id() const = 0;
    // Translated, short: "Sessions". Also the title of a tab made for such a panel.
    virtual QString name() const = 0;
    // One line for the list of panel types.
    virtual QString description() const = 0;
    virtual QIcon icon() const = 0;

    // A short form of the filter in these settings, such as "running, shop", for the header of a
    // panel without a title of its own. Empty when nothing is filtered.
    virtual QString describe(const QJsonObject & /*settings*/) const { return {}; }

    // The settings of a new panel.
    virtual QJsonObject defaultSettings() const { return {}; }

    // setSettings() is called next.
    virtual PanelWidget *createWidget(QWidget *parent) const = 0;
};

} // namespace highraven
