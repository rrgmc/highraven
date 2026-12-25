#pragma once

#include "ui/data/SessionLook.h"

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <utility>
#include <vector>

namespace highraven
{

// A look with a name, which session lists choose.
struct SessionLayout {
    QString id = {};
    QString name;
    SessionLook look = {};
    bool isBuiltIn = false;  // cannot be renamed or deleted
    QJsonObject stored = {}; // as it was read, with what a newer version put there

    // Its choices as they are saved. Two layouts that have the same ones look the same, also in a
    // newer version.
    QJsonObject choices() const;
    // Whether it is a built-in one that no longer looks as it came.
    bool isChanged() const;

    static SessionLayout fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

    bool operator==(const SessionLayout &) const = default;
};

// The layouts there are, and which one is the default. A value: the window for them changes a copy.
class SessionLayoutSet
{
public:
    SessionLayoutSet(); // with the built-in ones alone

    // The built-in ones.
    static constexpr QLatin1StringView kFull{"full"};
    static constexpr QLatin1StringView kCompact{"compact"};
    static constexpr QLatin1StringView kCalm{"calm"};
    static constexpr QLatin1StringView kPullRequests{"pull_requests"};

    // The built-in ones first.
    const std::vector<SessionLayout> &layouts() const { return m_layouts; }
    const SessionLayout *find(const QString &id) const; // null when there is none
    const SessionLayout &standard() const;              // the default
    // The one of a list that names `id`: the default when that is empty, or gone.
    const SessionLayout &used(const QString &id) const;

    // These give the ID of the new one. A name that is taken gets a number.
    QString add(const QString &name, const SessionLook &look);
    QString duplicate(const QString &id);
    void setLook(const QString &id, const SessionLook &look);
    void reset(const QString &id); // a built-in one, to how it came
    // These do nothing to a built-in one.
    void rename(const QString &id, const QString &name); // nor with an empty name
    void remove(const QString &id);                      // when it was the default, Full is that
    void setDefault(const QString &id);

    // The one that has this look, or a new one of that name. Gives its ID.
    QString withLook(const SessionLook &look, const QString &name);
    // Of an exported dashboard: gives the ID that the layout has here. It is added unless it is
    // here already. A built-in one that was changed on neither computer is the same, also when
    // their versions differ in it. Empty for one that cannot be read.
    QString take(const QJsonObject &exported);
    static QJsonObject toExport(const SessionLayout &layout);

    // One with the name of another gets a number, as the built-in ones cannot be renamed.
    static SessionLayoutSet fromJson(const QJsonObject &json);
    QJsonObject toJson() const;

    bool operator==(const SessionLayoutSet &) const = default;

private:
    SessionLayout *findForChange(const QString &id);
    QString insert(SessionLayout layout);
    // With a number when another than `id` has it.
    QString freeName(const QString &name, const QString &id) const;

    std::vector<SessionLayout> m_layouts;
    QString m_default{kFull};
    QJsonObject m_stored;
};

// The layouts of this computer, for every session list of the program, in ui/layouts.json. Without
// a file they are only in memory.
class SessionLayouts : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Reads the file, and writes each change there from then on. One that cannot be read, or that a
    // newer version made, is left alone: gives why, or an empty text.
    QString load(const QString &file);

    const SessionLayoutSet &set() const { return m_set; }
    // Takes the changed ones, and tells every list. False when they could not be written: see
    // failed().
    bool change(const SessionLayoutSet &set);

    // Which layout each session list of this computer has chosen, once for each list, and empty for
    // one that follows the default. The dashboards know it, so there are none without them.
    using Lists = std::function<QStringList()>;
    void setLists(Lists lists) { m_lists = std::move(lists); }
    QStringList chosenByLists() const { return m_lists ? m_lists() : QStringList(); }

    // Whether the lists from before there were layouts have got theirs (listlayouts::convert).
    bool isConverted() const { return m_isConverted; }
    void setConverted();

signals:
    void changed();
    void failed(const QString &message);

private:
    bool save();

    SessionLayoutSet m_set;
    Lists m_lists;
    QString m_file;
    QString m_unusable; // why the file is left alone
    bool m_isConverted = false;
};

} // namespace highraven
