#pragma once

#include "protocol/Task.h"

#include <QJsonObject>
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
};

// The list itself. An agent may send it whole only once, and then what changes in it.
class TaskList
{
public:
    // Both say whether the list is another one now.
    bool apply(const TaskChange &change, Time at);
    // I asked for something new, so a list that is done is over.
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
};

} // namespace highraven
