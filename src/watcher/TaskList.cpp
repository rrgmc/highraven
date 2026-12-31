#include "watcher/TaskList.h"

#include "protocol/Json.h"
#include "watcher/Text.h"

#include <algorithm>
#include <utility>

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

// Nothing when one of them is not as it is known to be.
std::optional<QList<Task>> readSteps(const QJsonValue &steps, const TaskFormat &format)
{
    if (!steps.isArray())
        return std::nullopt;
    QList<Task> tasks;
    const QJsonArray all = steps.toArray();
    for (const QJsonValue &step : all) {
        const QString word = step["status"_L1].toString();
        const bool isDone = word == format.completed;
        const Task task{.text = lineToSend(step[format.text].toString(), kMaxTask),
                        .status = isDone ? Status::Completed : taskStatusFromText(word),
                        .startedAt = {}};
        const bool isKnown =
            isDone || (task.status != Status::Completed && toText(task.status) == word);
        if (task.text.isEmpty() || !isKnown)
            return std::nullopt;
        tasks.append(task);
    }
    return tasks;
}

} // namespace

TaskChange wholeList(const QJsonValue &steps, const TaskFormat &format, FormatCheck &check,
                     const QString &why)
{
    const auto tasks = readSteps(steps, format);
    check.expect(Reading::TaskList, tasks.has_value(), why);
    return {.all = tasks.value_or(QList<Task>())};
}

bool TaskList::apply(const TaskChange &change, Time at)
{
    const QList<Task> before = tasks();
    m_outlivesTurn = change.closes && change.outlivesTurn;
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
    // A number that is not in the list is of one that began before Watcher saw the session.
    for (const int number : change.completed) {
        if (number >= 1 && number <= m_tasks.size())
            complete(m_tasks[number - 1]);
    }
    if (change.started >= 1 && change.started <= m_tasks.size())
        start(m_tasks[change.started - 1], at);
    return tasks() != before;
}

bool TaskList::isConfirmedBy(const TaskChange &change) const
{
    if (change.closes || m_isClosed || isOver(m_tasks))
        return false;
    QList<int> named = change.completed;
    if (change.started != 0)
        named.append(change.started);
    return (change.all || !named.isEmpty()) && std::ranges::all_of(named, [this](int number) {
               return number >= 1 && number <= m_tasks.size();
           });
}

bool TaskList::beginTurn()
{
    if (std::exchange(m_outlivesTurn, false))
        return false;
    if (m_tasks.isEmpty() || !(m_isClosed || isOver(m_tasks)))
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
    put(json, "outlives_turn"_L1, m_outlivesTurn);
    return json;
}

TaskList TaskList::fromJson(const QJsonObject &json)
{
    TaskList list;
    list.m_tasks = tasksFromJson(json.value("tasks"_L1).toArray());
    list.m_isClosed = json.value("closed"_L1).toBool();
    list.m_outlivesTurn = json.value("outlives_turn"_L1).toBool();
    return list;
}

} // namespace highraven
