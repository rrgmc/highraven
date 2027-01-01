#include "watcher/SessionCache.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "watcher/AgentEvent.h"
#include "watcher/Log.h"
#include "watcher/Text.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxPrompt = 2000;
constexpr qsizetype kMaxReply = 4000;
QByteArray hashOf(const QString &text)
{
    return QCryptographicHash::hash(text.trimmed().toUtf8(), QCryptographicHash::Sha256)
        .toHex()
        .first(32);
}

constexpr qsizetype kMaxRepositories = 10; // of one session, as the protocol takes them
constexpr auto kKeep = 24h;
constexpr auto kKeepWithProcess = 24h * 30;
// A repository that is worked in all the time is not written again with every event.
constexpr auto kTouchAgain = 10min;

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

QString toText(const QDateTime &time)
{
    return time.isValid() ? time.toUTC().toString(Qt::ISODateWithMs) : QString();
}

QDateTime timeAt(const QJsonObject &json, QLatin1StringView key)
{
    return QDateTime::fromString(json.value(key).toString(), Qt::ISODateWithMs);
}

QString toText(Report report)
{
    return report == Report::Summary    ? u"summary"_s
           : report == Report::Progress ? u"progress"_s
                                        : QString();
}

Report reportFromText(QStringView text)
{
    return text == "summary"_L1    ? Report::Summary
           : text == "progress"_L1 ? Report::Progress
                                   : Report::None;
}

void put(QJsonObject &json, QLatin1StringView key, const QString &text)
{
    if (!text.isEmpty())
        json.insert(key, text);
}

void put(QJsonObject &json, QLatin1StringView key, Time time)
{
    if (isSet(time))
        json.insert(key, qint64(time.time_since_epoch().count()));
}

Time momentAt(const QJsonObject &json, QLatin1StringView key)
{
    return Time(std::chrono::milliseconds(json.value(key).toInteger()));
}

void put(QJsonObject &json, QLatin1StringView key, bool yes)
{
    if (yes)
        json.insert(key, true);
}

} // namespace

void CachedSession::record(const AgentEvent &read, int maxPrompts)
{
    const Event &event = read.event;
    if (!read.model.isEmpty() && event.subagentId.isEmpty()) {
        model = read.model;
        effort = read.effort; // not every model has one
    }
    if (read.window > 0 && event.subagentId.isEmpty())
        window = read.window;
    // Not from a failed request, which can come late, nor from a compaction, which has a turn of
    // its own.
    if (!event.turnId.isEmpty() && event.subagentId.isEmpty() &&
        event.type != EventType::TurnError && event.type != EventType::ContextCompact)
        turn = event.turnId;
    noteTurn(read);
    noteRest(event);
    if (event.subagentId.isEmpty())
        noteSchedule(read);
    switch (event.type) {
    case EventType::ContextCompact:
    case EventType::SessionStart:
        if (event.subagentId.isEmpty() && (event.type == EventType::ContextCompact ||
                                           event.source == QLatin1StringView(kSourceCompact)))
            compactedAt = event.time;
        if (event.type == EventType::SessionStart && event.subagentId.isEmpty() &&
            event.source == "resume"_L1 && tasks.isEmpty())
            tasksLost = true;
        return;
    case EventType::TurnStart:
        if (read.isForReport) { // not a turn of the session's work, so its waits go on
            if (event.turnId.isEmpty() || !isOfReport(event)) // else the same prompt again
                reportAsked = read.report;
            reportTurn = true;
            reportTurnId = event.turnId;
            return;
        }
        if (read.isOwnPrompt) {
            // The agent goes on by itself: I asked nothing new, so its waits on CI and its list
            // go on. Its next turn's end says what it asks then.
            question.clear();
            options.clear();
            questions = 0;
            questionOpen = false;
            approvals.clear();
            return;
        }
        question.clear();
        options.clear();
        questions = 0;
        questionOpen = false;
        approvals.clear();
        waits.clear();
        reportAsked = Report::None;
        reportTurn = false;
        if (tasks.beginTurn() || std::exchange(tasksLost, false))
            tasksChanged = true;
        if (const QString prompt = shortened(read.prompt, kMaxPrompt); !prompt.isEmpty()) {
            prompts.append(prompt);
            ++changes;
            changed = true;
        }
        progressChanged = false;
        while (prompts.size() > std::max(maxPrompts, 0))
            prompts.removeFirst();
        return;
    case EventType::ToolEnd:
        if (read.question) {
            question = *read.question;
            options = read.options;
            questions = read.questions;
            questionOpen = false;
            questionCanWait = read.questionCanWait;
            offersArchive = read.offersArchive;
        }
        if (!read.callId.isEmpty())
            approvals.removeOne({event.subagentId, read.callId});
        if (read.call)
            waits = withChanges(waits, ciWaitChanges(*read.call));
        if (read.report != Report::None && event.subagentId.isEmpty())
            reportAsked = read.report;
        if (read.call && read.call->tasks && event.subagentId.isEmpty()) {
            // Also when it only goes on with the list: then the collector is told that there is
            // none, as one that stands still is wrong from here on.
            if (std::exchange(tasksLost, false))
                tasksChanged = true;
            const QList<Task> before = tasks.tasks();
            const Time doneBefore = onlyTasks().stepsDoneAt();
            if (tasks.apply(*read.call->tasks, event.time)) {
                const QList<Task> now = tasks.tasks();
                const bool isNew = now.isEmpty() || beginsAnew(before, now);
                if (isNew)
                    tasksSince = now.isEmpty() ? kNoTime : event.time;
                tasksAt = event.time;
                tasksConfirmedAt = kNoTime;
                if (isNew)
                    tasksRest = {};
                else if (onlyTasks().stepsDoneAt() != doneBefore)
                    tasksRest = {.done = tasksRest.done + tasksRest.step};
                tasksChanged = true;
                progressChanged = true;
            } else if (tasks.isConfirmedBy(*read.call->tasks)) {
                tasksConfirmedAt = event.time;
                tasksChanged = true; // the same list tells the collector so
            }
        }
        return;
    case EventType::InputRequired:
        if (read.question) {
            question = *read.question;
            options = read.options;
            questions = read.questions;
            questionOpen = true;
            questionCanWait = false;
            offersArchive = false;
        } else if (!read.callId.isEmpty()) {
            approvals.append({event.subagentId, read.callId});
        }
        return;
    case EventType::SubagentEnd:
        approvals.removeIf(
            [&event](const Approval &one) { return one.subagentId == event.subagentId; });
        return;
    case EventType::TurnError:
        approvals.clear();
        return;
    case EventType::TurnEnd:
        approvals.clear();
        if (event.stopReason == kStopCanceled) { // by me, so I have seen what it asked
            question.clear();
            options.clear();
            questions = 0;
            questionOpen = false;
        }
        noteReply(event, read.reply);
        return;
    default:
        return;
    }
}

void CachedSession::note(const FormatCheck &check)
{
    const auto &results = check.results();
    for (auto result = results.cbegin(); result != results.cend(); ++result) {
        const QString what = toText(result.key());
        if (result->isEmpty() == !unreadable.contains(what))
            continue;
        if (result->isEmpty())
            unreadable.removeOne(what);
        else
            unreadable.append(what);
        unreadableChanged = true;
    }
}

void CachedSession::noteReply(const Event &event, const QString &text)
{
    const QString last = shortened(text, kMaxReply);
    if (last.isEmpty() || isOfReport(event))
        return;
    reply = last;
    ++changes;
    changed = true;
    progressChanged = true;
}

bool CachedSession::goesOn(const AgentEvent &read) const
{
    return read.mayGoOnByItself && turnLeftWork && hashOf(read.prompt) == lastPrompt;
}

void CachedSession::takePrompts(AgentEvent &read, const TranscriptRead &found)
{
    const bool isFirst = promptsReadTo < 0 || found.restarted;
    promptsReadTo = found.position.offset;
    QStringList typed = found.prompts;
    const bool begins = read.event.type == EventType::TurnStart && !goesOn(read);
    if (isFirst) { // what is there can be old, so what the hook says counts
        promptAhead = begins && typed.isEmpty();
        return;
    }
    if (promptAhead && !typed.isEmpty()) {
        if (hashOf(typed.first()) == lastPrompt)
            typed.removeFirst();
        promptAhead = false;
    }
    if (typed.isEmpty()) {
        promptAhead = promptAhead || begins;
        return;
    }
    const QString &prompt = typed.last();
    const bool runs = read.event.type != EventType::TurnStart;
    AgentEvent begun = read;
    begun.event.type = EventType::TurnStart;
    begun.mayGoOnByItself = true;
    setPrompt(begun, prompt);
    // Known from now on either way: work that ends later wakes the agent with the same words.
    lastPrompt = hashOf(prompt);
    if (runs && begun.isForReport)
        return;
    turnLeftWork = false; // so it is no wake
    read = begun;
}

bool CachedSession::isInOtherTurn(const AgentEvent &read) const
{
    return read.isForReport && !read.event.turnId.isEmpty() && read.event.turnId == turn &&
           !isOfReport(read.event);
}

// What says whether the turn is still open, and where its transcript was when it last went on.
void CachedSession::noteTurn(const AgentEvent &read)
{
    const Event &event = read.event;
    if (!event.subagentId.isEmpty())
        return;
    switch (event.type) {
    case EventType::SessionStart:
        if (event.source == QLatin1StringView(kSourceCompact))
            return;
        if (event.source == QLatin1StringView(kSourceFork))
            tokens.beginFork(event.time.time_since_epoch().count());
        openTurn.reset();
        turnLeftWork = false;
        turnOver = false;
        return;
    case EventType::TurnStart:
        if (read.mayGoOnByItself)
            lastPrompt = hashOf(read.prompt);
        break;
    case EventType::TurnEnd:
    case EventType::TurnError:
        openTurn.reset();
        turnLeftWork = event.background;
        turnOver = read.mayGoOnByItself;
        return;
    case EventType::ToolEnd:
        // Such as a server, for which the turn did not say that anything goes on.
        if (turnOver && read.knownSteps < 0)
            turnLeftWork = true;
        break;
    case EventType::ToolStart:
    case EventType::InputRequired:
        break;
    default:
        return;
    }
    if (read.knownSteps >= 0) {
        openTurn = {read.transcript, read.knownSteps, -1};
        turnLeftWork = false;
        turnOver = false;
    } else if (openTurn) {
        openTurn->callStep = read.callStep;
    }
}

// Roughly as the collector counts working time: it knows more of what goes on.
void CachedSession::noteRest(const Event &event)
{
    switch (event.type) {
    case EventType::TurnEnd:
        if (event.background || event.runningSubagents.value_or(0) > 0)
            return;
        break;
    case EventType::InputRequired:
    case EventType::TurnError:
    case EventType::SessionEnd:
        break;
    case EventType::TurnStart:
    case EventType::ToolStart:
    case EventType::ToolEnd:
    case EventType::SubagentStart:
    case EventType::SubagentEnd:
        if (isSet(tasksRest.since) && tasksRest.since < event.time)
            tasksRest.step +=
                std::chrono::duration_cast<std::chrono::seconds>(event.time - tasksRest.since)
                    .count();
        tasksRest.since = kNoTime;
        return;
    default:
        return;
    }
    if (!isSet(tasksRest.since))
        tasksRest.since = event.time;
}

void CachedSession::touch(const QStringList &touched, const QDateTime &at,
                          const QStringList &edited)
{
    repositories.removeIf([&at](const Repository &known) { return known.touched + kKeep < at; });
    // Backwards, so that the first one ends up in front.
    for (auto root = touched.crbegin(); root != touched.crend(); ++root) {
        const auto known = std::find_if(repositories.begin(), repositories.end(),
                                        [&root](const Repository &repository) {
                                            return repository.folder.compare(*root, kPathCase) == 0;
                                        });
        Repository its{*root, at};
        if (known != repositories.end())
            its.changed = known->changed;
        if (edited.contains(*root, kPathCase) &&
            (!its.changed.isValid() || its.changed + kTouchAgain <= at))
            its.changed = at;
        if (known != repositories.end()) {
            if (known->touched + kTouchAgain > at) {
                known->changed = its.changed;
                continue;
            }
            repositories.erase(known);
        }
        repositories.prepend(its);
    }
    if (repositories.size() > kMaxRepositories)
        repositories.resize(kMaxRepositories);
}

void CachedSession::forget(const QStringList &gone)
{
    repositories.removeIf([&gone](const Repository &known) { return gone.contains(known.folder); });
}

bool CachedSession::isSummaryDue(std::chrono::minutes interval, const QDateTime &now) const
{
    if (!changed || !hasSomethingToSummarize())
        return false;
    const auto isOld = [&](const QDateTime &time) {
        // A time in the future is from before the clock was set back.
        return !time.isValid() || time > now || time + interval <= now;
    };
    return isOld(summaryTried) && isOld(summarySent) && isOld(summaryByHand);
}

void CachedSession::summarized(qint64 ofChanges, const QDateTime &at)
{
    summarySent = at;
    if (changes == ofChanges)
        changed = false;
}

void CachedSession::summarizedByHand(const QDateTime &at)
{
    summarizedByMod(at);
    reportAsked = Report::None;
}

void CachedSession::summarizedByMod(const QDateTime &at)
{
    summaryByHand = at;
    changed = false;
}

QList<ResumedReports> CachedSession::resumedBy(const AgentEvent &read) const
{
    if (read.event.type == EventType::TurnStart && !read.isForReport) {
        QList<ResumedReports> resumed;
        for (const Schedule *schedule : {&progressSchedule, &summarySchedule}) {
            const bool isOver = isSet(schedule->until) && schedule->until <= read.event.time;
            if (schedule->isOfMod && schedule->pausedSeconds > 0 && !isOver)
                resumed.append({.areSummaries = schedule == &summarySchedule,
                                .everySeconds = schedule->pausedSeconds,
                                .until = schedule->until});
        }
        return resumed;
    }
    if (read.schedules == Report::None || !read.event.subagentId.isEmpty())
        return {};
    const bool areSummaries = read.schedules == Report::Summary;
    const Schedule &schedule = areSummaries ? summarySchedule : progressSchedule;
    if (schedule.everySeconds > 0 || schedule.pausedSeconds == 0)
        return {};
    return {{.areSummaries = areSummaries,
             .everySeconds = schedule.pausedSeconds,
             .until = schedule.until}};
}

void CachedSession::noteOwnReports(const AgentEvent::OwnReports &reports)
{
    const bool areSummaries = reports.of == Report::Summary;
    Schedule &schedule = areSummaries ? summarySchedule : progressSchedule;
    schedule = {};
    if (!areSummaries)
        milestonesReadTo = -1; // it needs none: its reports come during a turn too
    if (reports.ends || reports.everySeconds == 0)
        return;
    schedule.everySeconds = reports.everySeconds;
    schedule.until = reports.until;
    schedule.isOfMod = true;
    if (reports.isPaused)
        schedule.pause();
}

void CachedSession::noteSchedule(const AgentEvent &read)
{
    const bool begins = read.event.type == EventType::TurnStart;
    if (begins)
        setsSchedule = false;
    if (begins) {
        const QList<ResumedReports> resumed = resumedBy(read);
        for (const ResumedReports &one : resumed) {
            Schedule &schedule = one.areSummaries ? summarySchedule : progressSchedule;
            schedule.everySeconds = std::exchange(schedule.pausedSeconds, 0);
        }
    }
    if (read.schedule) {
        const std::chrono::seconds lasts(read.schedule->lastsSeconds);
        Schedule &schedule =
            read.schedule->of == Report::Summary ? summarySchedule : progressSchedule;
        schedule = {.everySeconds = read.schedule->everySeconds,
                    .until = lasts.count() > 0 ? read.event.time + lasts : kNoTime};
        setsSchedule = schedule.everySeconds > 0;
        if (progressSchedule.everySeconds == 0)
            milestonesReadTo = -1;
    } else if (read.endsSchedule && reportAsked == Report::Summary && !setsSchedule) {
        // A scheduled run found that the work is done, or a question that waits for me. One of the
        // progress says so in its reply.
        summarySchedule.pause();
    } else if (read.schedules != Report::None) {
        if (resumedBy(read).isEmpty())
            return; // it is the one that the prompt has just set up
        Schedule &schedule = read.schedules == Report::Summary ? summarySchedule : progressSchedule;
        schedule.everySeconds = std::exchange(schedule.pausedSeconds, 0);
        if (read.schedules == Report::Progress)
            milestonesReadTo = std::max(milestonesReadTo, tokens.readTo()); // none twice
    }
}

void CachedSession::Schedule::pause()
{
    if (everySeconds > 0)
        pausedSeconds = std::exchange(everySeconds, 0);
}

std::optional<std::chrono::milliseconds> CachedSession::untilProgress(std::chrono::minutes interval,
                                                                      const QDateTime &now) const
{
    using std::chrono::milliseconds;
    if (!progressChanged || (!hasSomethingToSummarize() && tasks.isEmpty()))
        return std::nullopt;
    milliseconds left{0};
    const auto wait = [&](const QDateTime &since, milliseconds time) {
        if (since.isValid() && since <= now) // else from before the clock was set back
            left = std::max(left, time - milliseconds(since.msecsTo(now)));
    };
    wait(progressTried, interval);
    wait(progressSent, interval);
    // One that comes by itself can be late (docs/protocol.md, "Progress").
    const auto own = 2 * std::chrono::seconds(progress ? progress->everySeconds : 0);
    wait(progressByHand, std::max<milliseconds>(interval, own));
    return left;
}

void CachedSession::progressed(const Progress &report, const QDateTime &at)
{
    progress = report;
    progressSent = at;
}

void CachedSession::progressedByHand(const Progress &report, const QDateTime &at)
{
    progress = report;
    progressByHand = at;
    progressChanged = false;
}

// For the rules of the board's own sessions.
Session CachedSession::onlyTasks() const
{
    Session session;
    session.state = SessionState::Working;
    session.tasks = tasks.tasks();
    session.tasksSince = tasksSince;
    session.tasksAt = tasksAt;
    session.tasksConfirmedAt = tasksConfirmedAt;
    session.tasksRest = tasksRest;
    session.compactedAt = compactedAt;
    return session;
}

std::optional<std::chrono::milliseconds> CachedSession::tasksLeft(Time now) const
{
    return onlyTasks().leftAtPace(now);
}

bool CachedSession::mayTasksBeOutOfDate() const
{
    return onlyTasks().tasksMayBeOutOfDate();
}

bool CachedSession::isWorthAFile() const
{
    return hasSomethingToSummarize() || reportAsked != Report::None || reportTurn ||
           !question.isEmpty() || process || openTurn || turnLeftWork || !news.isEmpty() ||
           !waits.isEmpty() || !repositories.isEmpty() || !tasks.isEmpty() || tasksChanged ||
           tasksLost || unreadableChanged || !unreadable.isEmpty() || tokens.total() != TokenUse();
}

QJsonObject CachedSession::toJson() const
{
    QJsonObject json{{"agent"_L1, agent}, {"id"_L1, id}, {"changes"_L1, changes}};
    put(json, "account_id"_L1, accountId);
    put(json, "account_place"_L1, accountPlace);
    put(json, "config_folder"_L1, configFolder);
    put(json, "folder"_L1, folder);
    put(json, "last_event_id"_L1, lastEventId);
    if (lastEvent.isValid()) {
        // To the hour, so that an event that changes nothing else does not write the file.
        const qint64 hour = std::chrono::milliseconds(1h).count();
        const qint64 at = lastEvent.toMSecsSinceEpoch() / hour * hour;
        json.insert("last_event"_L1, toText(QDateTime::fromMSecsSinceEpoch(at + hour)));
    }
    if (newest != Time())
        json.insert("newest"_L1, qint64(newest.time_since_epoch().count()));
    if (process) {
        json.insert("process"_L1, QJsonObject{{"id"_L1, process->id},
                                              {"started"_L1, process->started},
                                              {"place"_L1, process->place}});
    }
    put(json, "in_terminal"_L1, inTerminal);
    if (localLink)
        json.insert("local_link"_L1, *localLink);
    if (!prompts.isEmpty())
        json.insert("prompts"_L1, QJsonArray::fromStringList(prompts));
    put(json, "reply"_L1, reply);
    put(json, "changed"_L1, changed);
    put(json, "summary_tried"_L1, toText(summaryTried));
    put(json, "summary_sent"_L1, toText(summarySent));
    put(json, "summary_by_hand"_L1, toText(summaryByHand));
    put(json, "progress_changed"_L1, progressChanged);
    put(json, "progress_tried"_L1, toText(progressTried));
    put(json, "progress_sent"_L1, toText(progressSent));
    put(json, "progress_by_hand"_L1, toText(progressByHand));
    if (progress)
        json.insert("progress"_L1, progress->toJson());
    put(json, "report_asked"_L1, toText(reportAsked));
    const auto putSchedule = [&json](QLatin1StringView key, const Schedule &schedule) {
        if (schedule.everySeconds == 0 && schedule.pausedSeconds == 0)
            return;
        QJsonObject its{{"every_seconds"_L1, schedule.everySeconds}};
        if (schedule.pausedSeconds > 0)
            its.insert("paused_seconds"_L1, schedule.pausedSeconds);
        if (schedule.isOfMod)
            its.insert("of_mod"_L1, true);
        put(its, "until"_L1, schedule.until);
        json.insert(key, its);
    };
    putSchedule("summary_schedule"_L1, summarySchedule);
    putSchedule("progress_schedule"_L1, progressSchedule);
    put(json, "sets_schedule"_L1, setsSchedule);
    if (milestonesReadTo >= 0)
        json.insert("milestones_read_to"_L1, milestonesReadTo);
    put(json, "report_turn"_L1, reportTurn);
    put(json, "report_turn_id"_L1, reportTurnId);
    put(json, "turn"_L1, turn);
    put(json, "question"_L1, question);
    if (!options.isEmpty())
        json.insert("question_options"_L1, QJsonArray::fromStringList(options));
    if (questions > 0)
        json.insert("questions"_L1, questions);
    put(json, "question_open"_L1, questionOpen);
    put(json, "question_can_wait"_L1, questionCanWait);
    put(json, "offers_archive"_L1, offersArchive);
    QJsonArray asked;
    for (const Approval &one : approvals)
        asked.append(QJsonObject{{"subagent"_L1, one.subagentId}, {"call"_L1, one.callId}});
    if (!asked.isEmpty())
        json.insert("approvals"_L1, asked);
    if (capabilities)
        json.insert("capabilities"_L1, capabilities->toJson());
    put(json, "failed_turn"_L1, failedTurn);
    put(json, "last_prompt"_L1, QString::fromLatin1(lastPrompt));
    if (promptsReadTo >= 0)
        json.insert("prompts_read_to"_L1, promptsReadTo);
    put(json, "prompt_ahead"_L1, promptAhead);
    put(json, "turn_left_work"_L1, turnLeftWork);
    put(json, "turn_over"_L1, turnOver);
    if (openTurn) {
        json.insert("open_turn"_L1, QJsonObject{{"transcript"_L1, openTurn->transcript},
                                                {"known_steps"_L1, openTurn->knownSteps},
                                                {"call_step"_L1, openTurn->callStep}});
    }
    QJsonArray unseen;
    for (const Time at : news)
        unseen.append(qint64(at.time_since_epoch().count()));
    if (!unseen.isEmpty())
        json.insert("news"_L1, unseen);
    QJsonArray waiting;
    for (const CiWait &wait : waits)
        waiting.append(QJsonObject{{"kind"_L1, int(wait.kind)}, {"pr"_L1, wait.pullRequest}});
    if (!waiting.isEmpty())
        json.insert("waits"_L1, waiting);
    if (!tasks.isEmpty())
        json.insert("tasks"_L1, tasks.toJson());
    put(json, "tasks_changed"_L1, tasksChanged);
    put(json, "tasks_lost"_L1, tasksLost);
    put(json, "tasks_since"_L1, tasksSince);
    put(json, "tasks_at"_L1, tasksAt);
    put(json, "tasks_confirmed_at"_L1, tasksConfirmedAt);
    if (tasksRest.done > 0)
        json.insert("tasks_rest_seconds"_L1, tasksRest.done);
    if (tasksRest.step > 0)
        json.insert("step_rest_seconds"_L1, tasksRest.step);
    put(json, "rest_since"_L1, tasksRest.since);
    put(json, "compacted_at"_L1, compactedAt);
    if (!unreadable.isEmpty())
        json.insert("unreadable"_L1, QJsonArray::fromStringList(unreadable));
    put(json, "unreadable_changed"_L1, unreadableChanged);
    QJsonArray touched;
    for (const Repository &repository : repositories) {
        QJsonObject its{{"folder"_L1, repository.folder},
                        {"touched"_L1, toText(repository.touched)}};
        if (repository.changed.isValid())
            its.insert("changed"_L1, toText(repository.changed));
        touched.append(its);
    }
    if (!touched.isEmpty())
        json.insert("repositories"_L1, touched);
    json.insert("tokens"_L1, tokens.toJson());
    put(json, "model"_L1, model);
    put(json, "effort"_L1, effort);
    put(json, "title"_L1, title);
    put(json, "title_changed"_L1, titleChanged);
    json.insert("window"_L1, window);
    return json;
}

CachedSession CachedSession::fromJson(const QJsonObject &json)
{
    CachedSession session;
    session.agent = json.value("agent"_L1).toString();
    session.id = json.value("id"_L1).toString();
    session.accountId = json.value("account_id"_L1).toString();
    session.accountPlace = json.value("account_place"_L1).toString();
    session.configFolder = json.value("config_folder"_L1).toString();
    session.folder = json.value("folder"_L1).toString();
    session.lastEvent = timeAt(json, "last_event"_L1);
    session.lastEventId = json.value("last_event_id"_L1).toString();
    session.newest = Time(std::chrono::milliseconds(json.value("newest"_L1).toInteger()));
    if (const QJsonValue process = json.value("process"_L1); process.isObject()) {
        session.process =
            ProcessIdentity{process["id"_L1].toInteger(), process["started"_L1].toString(),
                            process["place"_L1].toString()};
    }
    session.inTerminal = json.value("in_terminal"_L1).toBool();
    if (json.contains("local_link"_L1))
        session.localLink = json.value("local_link"_L1).toString();
    session.prompts = json.value("prompts"_L1).toVariant().toStringList();
    session.reply = json.value("reply"_L1).toString();
    session.changes = json.value("changes"_L1).toInteger();
    session.changed = json.value("changed"_L1).toBool();
    session.summaryTried = timeAt(json, "summary_tried"_L1);
    session.summarySent = timeAt(json, "summary_sent"_L1);
    session.summaryByHand = timeAt(json, "summary_by_hand"_L1);
    session.progressChanged = json.value("progress_changed"_L1).toBool();
    session.progressTried = timeAt(json, "progress_tried"_L1);
    session.progressSent = timeAt(json, "progress_sent"_L1);
    session.progressByHand = timeAt(json, "progress_by_hand"_L1);
    session.progress = Progress::fromJson(json.value("progress"_L1).toObject());
    session.reportAsked = reportFromText(json.value("report_asked"_L1).toString());
    const auto scheduleAt = [&json](QLatin1StringView key) {
        const QJsonObject its = json.value(key).toObject();
        return Schedule{.everySeconds = its.value("every_seconds"_L1).toInt(),
                        .until = momentAt(its, "until"_L1),
                        .pausedSeconds = its.value("paused_seconds"_L1).toInt(),
                        .isOfMod = its.value("of_mod"_L1).toBool()};
    };
    session.summarySchedule = scheduleAt("summary_schedule"_L1);
    session.progressSchedule = scheduleAt("progress_schedule"_L1);
    session.setsSchedule = json.value("sets_schedule"_L1).toBool();
    session.milestonesReadTo = json.value("milestones_read_to"_L1).toInteger(-1);
    session.reportTurn = json.value("report_turn"_L1).toBool();
    session.reportTurnId = json.value("report_turn_id"_L1).toString();
    session.turn = json.value("turn"_L1).toString();
    session.question = json.value("question"_L1).toString();
    session.options = json.value("question_options"_L1).toVariant().toStringList();
    session.questions = json.value("questions"_L1).toInt();
    session.questionOpen = json.value("question_open"_L1).toBool();
    session.questionCanWait = json.value("question_can_wait"_L1).toBool();
    session.offersArchive = json.value("offers_archive"_L1).toBool();
    const QJsonArray asked = json.value("approvals"_L1).toArray();
    for (const QJsonValue &one : asked)
        session.approvals.append({one["subagent"_L1].toString(), one["call"_L1].toString()});
    if (json.value("capabilities"_L1).isObject())
        session.capabilities = Capabilities::fromJson(json.value("capabilities"_L1).toObject());
    session.failedTurn = json.value("failed_turn"_L1).toString();
    session.lastPrompt = json.value("last_prompt"_L1).toString().toLatin1();
    session.promptsReadTo = json.value("prompts_read_to"_L1).toInteger(-1);
    session.promptAhead = json.value("prompt_ahead"_L1).toBool();
    session.turnLeftWork = json.value("turn_left_work"_L1).toBool();
    session.turnOver = json.value("turn_over"_L1).toBool();
    if (const QJsonValue turn = json.value("open_turn"_L1); turn.isObject()) {
        session.openTurn =
            OpenTurn{turn["transcript"_L1].toString(), turn["known_steps"_L1].toInteger(),
                     turn["call_step"_L1].toInteger(-1)};
    }
    const QJsonArray news = json.value("news"_L1).toArray();
    for (const QJsonValue &at : news)
        session.news.append(Time(std::chrono::milliseconds(at.toInteger())));
    const QJsonArray waits = json.value("waits"_L1).toArray();
    for (const QJsonValue &value : waits) {
        const int kind = value["kind"_L1].toInt(-1);
        if (kind >= int(CiWait::Kind::AutoMerge) && kind <= int(CiWait::Kind::MergeQueue))
            session.waits.append({CiWait::Kind(kind), value["pr"_L1].toString()});
    }
    session.tasks = TaskList::fromJson(json.value("tasks"_L1).toObject());
    session.tasksChanged = json.value("tasks_changed"_L1).toBool();
    session.tasksLost = json.value("tasks_lost"_L1).toBool();
    session.tasksSince = momentAt(json, "tasks_since"_L1);
    session.tasksAt = momentAt(json, "tasks_at"_L1);
    session.tasksConfirmedAt = momentAt(json, "tasks_confirmed_at"_L1);
    session.tasksRest = {json.value("tasks_rest_seconds"_L1).toInteger(),
                         json.value("step_rest_seconds"_L1).toInteger(),
                         momentAt(json, "rest_since"_L1)};
    session.compactedAt = momentAt(json, "compacted_at"_L1);
    session.unreadable = json.value("unreadable"_L1).toVariant().toStringList();
    session.unreadableChanged = json.value("unreadable_changed"_L1).toBool();
    const QJsonArray repositories = json.value("repositories"_L1).toArray();
    for (const QJsonValue &value : repositories) {
        session.repositories.append({value["folder"_L1].toString(),
                                     timeAt(value.toObject(), "touched"_L1),
                                     timeAt(value.toObject(), "changed"_L1)});
    }
    session.tokens = SessionTokens::fromJson(json.value("tokens"_L1).toObject());
    session.model = json.value("model"_L1).toString();
    session.effort = json.value("effort"_L1).toString();
    session.title = json.value("title"_L1).toString();
    session.titleChanged = json.value("title_changed"_L1).toBool();
    session.window = json.value("window"_L1).toInteger();
    return session;
}

SessionCache::SessionCache(const AppPaths &paths)
    : m_folder(paths.dataFolder(App::Watcher) + u"/sessions"_s)
{
}

bool SessionCache::load(const QDateTime &now, QString *error)
{
    if (!ensurePrivateFolder(m_folder, error))
        return false;
    const QStringList names = QDir(m_folder).entryList({u"*.json"_s}, QDir::Files);
    for (const QString &name : names) {
        const QString path = m_folder + u'/' + name;
        QFile file(path);
        const QByteArray text = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
        file.close();
        CachedSession session = CachedSession::fromJson(QJsonDocument::fromJson(text).object());
        const QString key = session.agent + u':' + session.id;
        if (session.agent.isEmpty() || session.id.isEmpty() || fileOf(key) != path) {
            qCWarning(watcherLog) << "dropping a broken session file:" << name;
            QFile::remove(path);
            continue;
        }
        m_sessions.insert(key, {std::move(session), text});
    }
    prune(now);
    return true;
}

CachedSession *SessionCache::find(const QString &key)
{
    const auto entry = m_sessions.find(key);
    return entry == m_sessions.end() ? nullptr : &entry->session;
}

CachedSession &SessionCache::at(const QString &key)
{
    return m_sessions[key].session;
}

void SessionCache::save(const QString &key)
{
    const auto entry = m_sessions.find(key);
    if (entry == m_sessions.end() || (entry->written.isEmpty() && !entry->session.isWorthAFile()))
        return;
    const QByteArray text = QJsonDocument(entry->session.toJson()).toJson(QJsonDocument::Compact);
    if (text == entry->written)
        return;
    QString error;
    if (writePrivateFile(fileOf(key), text, &error))
        entry->written = text;
    else
        qCWarning(watcherLog) << "cannot keep a session:" << error;
}

void SessionCache::remove(const QString &key)
{
    if (m_sessions.remove(key))
        QFile::remove(fileOf(key));
}

void SessionCache::prune(const QDateTime &now)
{
    const QStringList all = keys();
    for (const QString &key : all) {
        const CachedSession &session = m_sessions[key].session;
        // In another container than before nobody can tell whether it still runs.
        const bool isWatched = session.process && session.process->place == processPlace();
        if (!(session.lastEvent + (isWatched ? kKeepWithProcess : kKeep) > now))
            remove(key);
    }
}

// The agent's own ID can hold anything, so it is no file name.
QString SessionCache::fileOf(const QString &key) const
{
    const QByteArray hash = QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha256);
    return m_folder + u'/' + QString::fromLatin1(hash.toHex().first(32)) + u".json"_s;
}

} // namespace highraven
