#pragma once

#include "protocol/Time.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace highraven
{

// The longest list of tasks, and the longest text of one, in characters.
inline constexpr qsizetype kMaxTasks = 30;
inline constexpr qsizetype kMaxTask = 160;

// One step of the list that an agent keeps of its work.
struct Task {
    enum class Status { Pending, InProgress, Completed, Failed };

    QString text;
    Status status = Status::Pending;
    Time startedAt{}; // of one in progress

    QJsonObject toJson() const;
    static Task fromJson(const QJsonObject &json);
    bool operator==(const Task &) const = default;
};

// "in_progress", as the protocol writes it. One that only a newer version knows reads as pending.
QString toText(Task::Status status);
Task::Status taskStatusFromText(QStringView text);

// Reads a list and cleans it: within the limits, and without those that have no text.
QList<Task> tasksFromJson(const QJsonArray &json);

// How many are done, and whether nothing is left to do: one that failed is not done, and is over.
int completedTasks(const QList<Task> &tasks);
bool isOver(const QList<Task> &tasks);
int stepsLeft(const QList<Task> &tasks); // that are in progress, or wait for their turn
// Whether a list that an agent sends begins anew, rather than going on with the one before: that
// one was empty or over, or the new one has fewer steps done.
bool beginsAnew(const QList<Task> &before, const QList<Task> &after);
// The one that is being worked on, or null.
const Task *currentTask(const QList<Task> &tasks);

} // namespace highraven
