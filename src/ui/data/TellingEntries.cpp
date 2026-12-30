#include "ui/data/TellingEntries.h"

#include <QHash>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The entries of the session say it themselves.
bool isRepeated(const Activity &notice)
{
    const QString &kind = notice.detail;
    return kind == "needs_input"_L1 || kind == "may_need_input"_L1 || kind == "error"_L1 ||
           kind == "stuck"_L1 || kind == "turn_finished"_L1;
}

bool isWaiting(SessionState state)
{
    return state == SessionState::NeedsInput || state == SessionState::Error;
}

// A session that waits for me, and the entry that says so.
struct Wait {
    size_t entry = 0;
    SessionState state = SessionState::NeedsInput;
    bool isExplained = false; // by a question or a failure
};

} // namespace

std::vector<Telling> tellingOf(const QList<Activity> &entries)
{
    std::vector<Telling> told(size_t(entries.size()));
    QHash<QString, Wait> waits;
    for (size_t i = told.size(); i-- > 0;) {
        const Activity &entry = entries.at(qsizetype(i));
        const auto wait = waits.find(entry.sessionId);
        const bool isKnown = wait != waits.end();
        const auto end = [&] {
            if (wait->state == SessionState::NeedsInput) {
                told[wait->entry].waitedSeconds =
                    std::chrono::duration_cast<std::chrono::seconds>(
                        entry.time - entries.at(qsizetype(wait->entry)).time)
                        .count();
            }
        };
        switch (entry.kind) {
        case ActivityKind::Start:
        case ActivityKind::End:
            told[i].isTold = true;
            if (isKnown) {
                end();
                waits.erase(wait);
            }
            break;
        case ActivityKind::State: {
            // A filter can leave out what came in between, and then the end of the wait too.
            const bool goesOnFromIt = isKnown && (!entry.from || *entry.from == wait->state);
            if (goesOnFromIt && entry.state == wait->state)
                break;
            if (goesOnFromIt)
                end();
            if (isKnown)
                waits.erase(wait);
            if (isWaiting(entry.state)) {
                told[i].isTold = true;
                waits.insert(entry.sessionId, {i, entry.state, false});
            }
            break;
        }
        case ActivityKind::Need:
            told[i].isTold = true;
            if (!isKnown)
                break;
            if (wait->isExplained)
                end();
            else
                told[wait->entry].isTold = false;
            wait->entry = i;
            wait->isExplained = true;
            break;
        case ActivityKind::Notice:
            told[i].isTold = !isRepeated(entry);
            break;
        case ActivityKind::Stuck:
        case ActivityKind::Summary:
        case ActivityKind::Steps:
        case ActivityKind::Pull:
        case ActivityKind::Tag:
        case ActivityKind::Compact:
            told[i].isTold = true;
            break;
        }
    }
    return told;
}

} // namespace highraven
