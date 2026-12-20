#include "reporter/TaskList.h"

#include "protocol/Json.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;
using Status = Task::Status;

namespace
{

void start(Task &task, Time at)
{
    if (task.status == Status::InProgress)
        return;
    task.status = Status::InProgress;
    task.startedAt = at;
}

void complete(Task &task)
{
    task.status = Status::Completed;
    task.startedAt = {};
}

} // namespace

bool TaskList::apply(const TaskChange &change, Time at)
{
    const QList<Task> before = tasks();
    if (change.closes) {
        m_isClosed = true;
        return tasks() != before;
    }
    m_isClosed = false;
    if (change.all) {
        QList<Task> all = change.all->first(std::min(change.all->size(), kMaxTasks));
        for (Task &task : all) {
            if (task.status != Status::InProgress)
                continue;
            // The same list is sent again when the plan changes, and then the step goes on.
            const auto known = std::ranges::find_if(m_tasks, [&task](const Task &old) {
                return old.status == Status::InProgress && old.text == task.text;
            });
            task.startedAt = known == m_tasks.end() ? at : known->startedAt;
        }
        m_tasks = all;
    }
    if (change.advances) {
        for (Task &task : m_tasks) {
            if (task.status == Status::InProgress)
                complete(task);
        }
        const auto next = std::ranges::find(m_tasks, Status::Pending, &Task::status);
        if (next != m_tasks.end())
            start(*next, at);
    }
    // A number that is not in the list is of one that began before Reporter saw the session.
    for (const int number : change.completed) {
        if (number >= 1 && number <= m_tasks.size())
            complete(m_tasks[number - 1]);
    }
    if (change.started >= 1 && change.started <= m_tasks.size())
        start(m_tasks[change.started - 1], at);
    return tasks() != before;
}

bool TaskList::beginTurn()
{
    const bool isOver = m_isClosed || completedTasks(m_tasks) == m_tasks.size();
    if (m_tasks.isEmpty() || !isOver)
        return false;
    *this = {};
    return true;
}

QList<Task> TaskList::tasks() const
{
    QList<Task> shown = m_tasks;
    if (m_isClosed)
        std::ranges::for_each(shown, complete);
    return shown;
}

QJsonObject TaskList::toJson() const
{
    QJsonObject json{{"tasks"_L1, toJsonArray(m_tasks)}};
    put(json, "closed"_L1, m_isClosed);
    return json;
}

TaskList TaskList::fromJson(const QJsonObject &json)
{
    TaskList list;
    list.m_tasks = tasksFromJson(json.value("tasks"_L1).toArray());
    list.m_isClosed = json.value("closed"_L1).toBool();
    return list;
}

} // namespace highraven
