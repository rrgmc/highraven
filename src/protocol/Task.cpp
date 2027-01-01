#include "protocol/Task.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Text.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr NameOf<Task::Status> kStatuses[] = {
    {Task::Status::Pending, "pending"_L1},
    {Task::Status::InProgress, "in_progress"_L1},
    {Task::Status::Completed, "completed"_L1},
    {Task::Status::Failed, "failed"_L1},
};

} // namespace

QString toText(Task::Status status)
{
    return nameOf(kStatuses, status);
}

Task::Status taskStatusFromText(QStringView text)
{
    return valueOf(kStatuses, text).value_or(Task::Status::Pending);
}

QJsonObject Task::toJson() const
{
    QJsonObject json;
    put(json, "text"_L1, text);
    put(json, "status"_L1, toText(status));
    put(json, "started_at"_L1, startedAt);
    return json;
}

Task Task::fromJson(const QJsonObject &json)
{
    Task task;
    task.text = cleanLine(json.value("text"_L1).toString(), kMaxTask);
    task.status = taskStatusFromText(json.value("status"_L1).toString());
    if (task.status == Status::InProgress)
        task.startedAt = timeAt(json, "started_at"_L1);
    return task;
}

QList<Task> tasksFromJson(const QJsonArray &json)
{
    QList<Task> tasks = fromJsonArray<Task>(json);
    tasks.removeIf([](const Task &task) { return task.text.isEmpty(); });
    if (tasks.size() > kMaxTasks)
        tasks.resize(kMaxTasks);
    return tasks;
}

int completedTasks(const QList<Task> &tasks)
{
    return int(std::ranges::count(tasks, Task::Status::Completed, &Task::status));
}

bool isOver(const QList<Task> &tasks)
{
    return std::ranges::all_of(tasks, [](const Task &task) {
        return task.status == Task::Status::Completed || task.status == Task::Status::Failed;
    });
}

int stepsLeft(const QList<Task> &tasks)
{
    return static_cast<int>(std::ranges::count_if(tasks, [](const Task &task) {
        return task.status == Task::Status::Pending || task.status == Task::Status::InProgress;
    }));
}

bool beginsAnew(const QList<Task> &before, const QList<Task> &after)
{
    return isOver(before) || completedTasks(after) < completedTasks(before);
}

const Task *currentTask(const QList<Task> &tasks)
{
    const auto found = std::ranges::find(tasks, Task::Status::InProgress, &Task::status);
    return found == tasks.end() ? nullptr : &*found;
}

} // namespace highraven
