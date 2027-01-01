#pragma once

#include "ui/data/CollectorData.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/RowModel.h"
#include "ui/data/SessionLook.h"

#include <array>
#include <optional>
#include <vector>

namespace highraven
{

// What a session belongs to, at one of the kPillLevels.
struct SessionField {
    GroupLevel level = GroupLevel::Project;
    QString text;         // of an agent, its name in the protocol
    QString version = {}; // of an agent
    bool isIcon = false;  // it shows without its name

    bool operator==(const SessionField &) const = default;
};

// The fields that have a pill, in the order of the pills. The last ones are the first to go when
// room is short.
inline constexpr std::array kPillLevels{GroupLevel::Project, GroupLevel::Account, GroupLevel::Agent,
                                        GroupLevel::Machine};

bool isPillLevel(GroupLevel level);

// What `session` has at one of these levels. Its text is empty when it has nothing.
SessionField fieldOf(const Session &session, GroupLevel level);

// A line of the session list: the header of a group, or a session.
struct SessionRow {
    QString key;
    bool isGroup = false;
    int depth = 0; // how many groups it is in

    // Of a header.
    GroupLevel level = GroupLevel::Project;
    QString value; // what the level has for its sessions: "example/shop", "needs_input", …
    QString label;
    QString color; // of a category
    // Of a group of a level: its icon, which this version may not know.
    std::optional<QString> icon;
    QString path; // of the groups down to it; stays the same from one start to the next
    int count = 0;
    int needsInput = 0;
    int surelyNeedsMe = 0; // of those, without the guesses
    int stuck = 0;
    bool isCollapsed = false;
    bool isPinned = false;

    // Of a session.
    SessionPointer session;
    bool isLatest = false;            // the last active one of its group, unless its place says it
    std::vector<SessionField> fields; // those that show, in the order of kPillLevels
    // Its project, when the look has that beside the title too, or only there.
    std::optional<SessionField> projectAtTitle;
    bool showsCategory = true;

    // The category of the group that it is in, or is: what a session dropped here gets.
    std::optional<qint64> category;

    // Of a header, where the label is short: "example/shop" for "shop".
    QString fullLabel() const
    {
        return level == GroupLevel::Project && !value.isEmpty() ? value : label;
    }
    bool showsCategoryBadge() const { return showsCategory && session->session.category.id != 0; }

    bool operator==(const SessionRow &) const = default;
};

// A whole list, and how many sessions are in it, also in its collapsed groups.
struct SessionRows {
    std::vector<SessionRow> rows;
    int sessionCount = 0;
    int needsInputCount = 0;
};

// The rule of the session list, for every app: which of the sessions show at `now`, in which groups
// and in which order. The phone apps have their own version of it, and tests/cases/view.json
// compares them.
SessionRows rowsOf(const QHash<QString, SessionPointer> &sessions, const Categories &categories,
                   const SessionListSettings &settings, const SessionSearch &search, Time now,
                   const SessionFilter &outer = {}, // what is around the panel
                   const AttentionChoices &attention = {}, const PillLooks &looks = {});

// The groups alone, for a panel that only counts: by the same rule, but each keeps its place when
// one of its sessions needs input. `filter` is the panel's.
SessionRows groupsOf(const QHash<QString, SessionPointer> &sessions, const Categories &categories,
                     const PanelFilter &filter, const QList<GroupLevel> &group,
                     const SessionSearch &search, Time now, const SessionFilter &outer = {},
                     const AttentionChoices &attention = {}, const PillLooks &looks = {});

// Leaves the fields that the look shows in a list with these groups, once rowsOf() has made the
// rows. The accounts are all that the collector has.
void takeFields(SessionRows &built, const SessionLook &look, const QList<GroupLevel> &group,
                const QList<Account> &accounts);

// The rows of a session list, and what their drawing goes by, wherever the sessions are from.
class SessionRowModel : public RowModelOf<SessionRow>
{
    Q_OBJECT

public:
    using RowModelOf<SessionRow>::RowModelOf;

    const SessionListSettings &settings() const { return m_settings; }
    // How its sessions look: its layout, with what the whole program folds left out.
    const SessionLook &look() const { return m_look; }
    const RowsLook &rowsLook() const { return m_rowsLook; }
    const AttentionChoices &attention() const { return m_attention; }

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

signals:
    // The rows can have another height now.
    void lookChanged();

protected:
    SessionListSettings m_settings;
    SessionLook m_look;
    RowsLook m_rowsLook;
    AttentionChoices m_attention; // what the collector of these sessions has
};

// The sessions of a panel: filtered, grouped and ordered from the one copy that all panels share.
// The groups are rows too, and what is in a collapsed one is left out.
class SessionListModel : public SessionRowModel
{
    Q_OBJECT

public:
    explicit SessionListModel(CollectorData &data, QObject *parent = nullptr);

    void setSettings(const SessionListSettings &settings);
    // Another panel's, in place of the settings' own.
    void setTakenFilter(const std::optional<PanelFilter> &filter);
    // Narrows the list on top of the settings' own filter, and is no part of them.
    void setOuterFilter(const SessionFilter &filter);
    void setCollapsed(const QString &path, bool isCollapsed);
    void setAllCollapsed(bool areCollapsed);
    void setPinned(const QString &path, bool isPinned);
    // No row changes with these two.
    void setGroupTab(const QString &path) { m_settings.groupTab = path; }

    // Whether the filters and the search let the session in, also while nobody sees the panel.
    bool letsIn(const QString &session) const;
    // The key of the row that shows the session: its own, or the heading of the collapsed group
    // that it is in. Empty when the filters or the search leave it out.
    QString keyShowing(const QString &session) const;
    // Opens the groups that it is in, and makes sure of its row. False when none was closed.
    bool expandTo(const QString &session);

    // While nobody sees the panel, it does no work.
    void setActive(bool active);
    // But then it still counts its sessions, for a tab that shows how many there are.
    void setCounting(bool isCounting);

    int sessionCount() const { return m_sessionCount; } // also in collapsed groups
    int needsInputCount() const { return m_needsInputCount; }

    Qt::ItemFlags flags(const QModelIndex &index) const override;

    // Sessions are dragged to the group of another category, and one of them to a panel with the
    // details, which pins it.
    Qt::DropActions supportedDropActions() const override { return Qt::MoveAction; }
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;
    bool canDropMimeData(const QMimeData *mime, Qt::DropAction action, int row, int column,
                         const QModelIndex &parent) const override;
    bool dropMimeData(const QMimeData *mime, Qt::DropAction action, int row, int column,
                      const QModelIndex &parent) override;

    // The sessions that were dragged, when they are from this program.
    static QStringList draggedSessions(const QMimeData *mime);
    // Whether another group here can take one.
    bool hasCategoryGroups() const;

signals:
    void countsChanged();

private:
    // The settings, with the filter in use.
    SessionListSettings settingsInUse() const;
    void takeArchived(); // or lets go of them
    void refresh();
    void count();
    void refreshLook();
    bool takeLook(); // false when it is as before
    std::vector<SessionRow> build();
    std::optional<qint64> categoryToDrop(int row, const QModelIndex &parent) const;

    CollectorData &m_data;
    std::optional<PanelFilter> m_takenFilter;
    SessionFilter m_outerFilter;
    std::shared_ptr<void> m_archived;
    int m_sessionCount = 0;
    int m_needsInputCount = 0;
    bool m_active = true;
    bool m_isCounting = false;
    bool m_isOld = false;
};

} // namespace highraven
