#pragma once

#include "protocol/Task.h"
#include "watcher/FormatCheck.h"

#include <QJsonObject>
#include <QJsonValue>
#include <QList>

#include <optional>

namespace highraven
{

// What one call of a tool does to the list that an agent keeps of its work.
struct TaskChange {
    std::optional<QList<Task>> all; // the whole list anew; an empty one when it cannot be read
    bool advances = false;          // what is in progress is done, and the next one begins
    QList<int> completed{};         // these are done, counted from 1
    int started = 0;                // this one begins, counted from 1; 0 for none
    bool closes = false; // all of it counts as done, until the agent goes on with it after all
    bool outlivesTurn = false; // closed, but kept for the next turn: it stopped for my answer
};

// How an agent writes the steps of a whole list, each an object with a text and a status.
struct TaskFormat {
    QLatin1StringView text;                   // the field that has it
    QLatin1StringView completed{"completed"}; // its word for one that is done
};

// The list of such a call. When it is not as it is known to be, the check says `why`, and the list
// is empty: one that nobody follows any more would be wrong from here on.
TaskChange wholeList(const QJsonValue &steps, const TaskFormat &format, FormatCheck &check,
                     const QString &why);

// The list itself. An agent may send it whole only once, and then what changes in it.
class TaskList
{
public:
    // This and beginTurn() say whether the list is another one now.
    bool apply(const TaskChange &change, Time at);
    // The change left the list as it is, and yet speaks of it: the agent still keeps it. Not when
    // it names a step that the list has not, or when the list is over.
    bool isConfirmedBy(const TaskChange &change) const;
    // I asked for something new, so a list that is done is over. One closed while waiting for my
    // answer is kept for this turn, in which the agent may go on with it.
    bool beginTurn();

    // As it is to be shown.
    QList<Task> tasks() const;
    bool isEmpty() const { return m_tasks.isEmpty(); }

    // To keep across a restart.
    QJsonObject toJson() const;
    static TaskList fromJson(const QJsonObject &json);

private:
    QList<Task> m_tasks;
    bool m_isClosed = false;
    bool m_outlivesTurn = false;
};

} // namespace highraven
