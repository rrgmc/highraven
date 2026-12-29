#include "ui/data/Subagents.h"

#include "ui/data/Texts.h"

#include <QCoreApplication>
#include <QStringList>

#include <algorithm>
#include <chrono>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

SubagentList subagentsOf(const Session &session, Time now)
{
    QList<SubagentRun> runs = session.subagentRuns;
    runs.removeIf([now](const SubagentRun &run) {
        return isSet(run.endedAt) && now - run.endedAt > kEndedSubagentStays;
    });
    SubagentList list;
    const auto place = [&](const auto &self, const SubagentRun &run, int depth) -> void {
        SubagentLine line{.run = run, .depth = depth};
        line.asks = !isSet(run.endedAt) && session.needs && session.needs->subagentId == run.id;
        line.name = !run.task.isEmpty()   ? run.task
                    : !run.type.isEmpty() ? run.type
                                          : QCoreApplication::translate("Subagents", "Subagent");
        QStringList about;
        if (!run.task.isEmpty() && !run.type.isEmpty())
            about << run.type;
        if (!run.effort.isEmpty())
            about << run.effort;
        if (isSet(run.startedAt)) {
            const Time until = isSet(run.endedAt) ? run.endedAt : std::max(now, run.startedAt);
            about << texts::duration(
                std::chrono::duration_cast<std::chrono::seconds>(until - run.startedAt).count());
        }
        line.about = about.join(u" \u00b7 "_s);
        list.lines.push_back(line);
        for (const SubagentRun &other : std::as_const(runs)) {
            if (other.parentId == run.id && other.id != run.id)
                self(self, other, depth + 1);
        }
    };
    const auto isListed = [&runs](const QString &id) {
        return std::ranges::find(runs, id, &SubagentRun::id) != runs.end();
    };
    for (const SubagentRun &run : std::as_const(runs)) {
        if (run.parentId.isEmpty() || !isListed(run.parentId))
            place(place, run, 0);
    }
    const auto running =
        std::ranges::count_if(list.lines, [](const SubagentLine &line) { return !line.isOver(); });
    list.others = std::max<qint64>(session.subagents - running, 0);
    return list;
}

} // namespace highraven
