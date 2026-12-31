#pragma once

#include "ui/dashboard/Dashboard.h"

#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include <map>
#include <utility>
#include <vector>

namespace highraven
{

// The dashboards, one JSON file each in a folder, and the undo steps of their layouts, which are
// kept in memory only. Every change is made here: the windows follow the signals.
//
// Changes are written together a moment later, and by flush(). A file that cannot be read, or that
// a newer version made, is left alone.
class DashboardStore : public QObject
{
    Q_OBJECT

public:
    // Makes the folder when it is missing. On failure gives false and says why in `error`.
    using FolderMaker = bool(const QString &folder, QString *error);

    // The rules are for every dashboard that it reads or copies, and outlive it. `makeFolder` runs
    // before each write, and decides who else can read the folder.
    DashboardStore(const QString &folder, const DashboardRules &rules, FolderMaker &makeFolder,
                   QObject *parent = nullptr);
    ~DashboardStore() override; // writes what is left

    // For an import, which so follows the same ones.
    const DashboardRules &rules() const { return m_rules; }

    // Reads the folder. Call it once, before anything else.
    void load();
    // The files that load() could not use, each with the reason.
    QStringList unreadable() const { return m_unreadable; }

    // In order.
    const std::vector<Dashboard> &dashboards() const { return m_dashboards; }
    const Dashboard *find(const QString &id) const;

    // Adds it last, and gives its ID: a new one when it has none or it is taken.
    QString add(Dashboard dashboard);
    // A copy with everything that it has, also what its panels show for now, right after it and
    // with a number after its name. Gives its ID, or nothing for an unknown one.
    QString duplicate(const QString &id);
    // The name, with a number after it when a dashboard has it already.
    QString freeName(const QString &name) const;
    // Deletes it with its file.
    void remove(const QString &id);
    void setDetails(const QString &id, const QString &name, const QString &color);
    // The filter of the dashboard itself, which its panels follow.
    void setFilter(const QString &id, const QJsonObject &filter);
    // Puts these dashboards in this order, in the places that they have together. The others stay
    // where they are.
    void reorder(const QStringList &ids);

    // Null for an unknown ID.
    const LayoutNode *layout(const QString &id) const;
    // Stores a layout, normalized. One undo step, unless only the current tab of a tab group is
    // another, or a panel's title or settings are.
    void setLayout(const QString &id, const LayoutNode &tree);
    // The same for several dashboards, undone together: a panel that moved between two.
    void setLayouts(const std::vector<std::pair<QString, LayoutNode>> &trees);
    // Sets the title, the color and the settings of the panel with that ID.
    void setPanel(const QString &dashboard, const Panel &panel);

    // Undoing brings the layout back, not the panels' settings: those of a panel that is still
    // there stay as they are now.
    bool canUndo(const QString &id) const;
    bool canRedo(const QString &id) const;
    void undo(const QString &id);
    void redo(const QString &id);

    // Writes all that changed, now. False when a file could not be written: see failed().
    bool flush();

signals:
    void added(const QString &id);
    void removed(const QString &id);
    void detailsChanged(const QString &id);
    void filterChanged(const QString &id);
    void orderChanged();
    // The layout, the undo steps, or a panel's title or settings.
    void layoutChanged(const QString &id);
    // A dashboard could not be saved or deleted. Saving is tried again with the next change.
    void failed(const QString &message);

private:
    struct Step {
        LayoutNode layout;
        quint64 number = 0; // the same for what was done together
    };
    struct History {
        std::vector<Step> undo;
        std::vector<Step> redo;
    };

    Dashboard *findForChange(const QString &id);
    QString fileOf(const QString &id) const;
    void renumber();
    void changed(const QString &id);
    void step(const QString &id, bool back);
    void stepOne(Dashboard &dashboard, bool back);

    QString m_folder;
    const DashboardRules &m_rules;
    FolderMaker &m_makeFolder;
    QStringList m_unreadable;
    std::vector<Dashboard> m_dashboards;
    std::map<QString, History> m_history;
    quint64 m_lastStep = 0;
    QSet<QString> m_dirty;
    QTimer m_write;
};

} // namespace highraven
