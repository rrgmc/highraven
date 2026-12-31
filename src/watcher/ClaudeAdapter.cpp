#include "watcher/ClaudeAdapter.h"

#include "watcher/ApprovalText.h"
#include "watcher/ClaudeDesktop.h"
#include "watcher/ClaudeHooks.h"
#include "watcher/ClaudeMod.h"
#include "watcher/ClaudeProgram.h"
#include "watcher/ClaudeTools.h"
#include "watcher/ClaudeTranscript.h"
#include "watcher/ClaudeUsage.h"
#include "watcher/HandOver.h"
#include "watcher/OutsideFiles.h"
#include "watcher/ProgressText.h"
#include "watcher/Skill.h"
#include "watcher/Text.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Of the file with a session's title, which takes a few hundred.
constexpr qint64 kMaxTitleFile = 64 * 1024;

// What it does to its schedule, when it says something of one.
std::optional<AgentEvent::Schedule> scheduleOf(const OurSkill &skill)
{
    if (skill.about == Report::None || (!skill.ends && skill.everySeconds == 0))
        return std::nullopt;
    return AgentEvent::Schedule{
        .of = skill.about, .everySeconds = skill.everySeconds, .lastsSeconds = skill.lastsSeconds};
}

struct HookName {
    QLatin1StringView name;
    EventType type;
};

constexpr HookName kHooks[] = {
    {"SessionStart"_L1, EventType::SessionStart},
    {"UserPromptSubmit"_L1, EventType::TurnStart},
    {"PermissionRequest"_L1, EventType::InputRequired},
    {"PostToolUse"_L1, EventType::ToolEnd},
    {"PostToolUseFailure"_L1, EventType::ToolEnd},
    {"Stop"_L1, EventType::TurnEnd},
    {"StopFailure"_L1, EventType::TurnError},
    {"Interrupt"_L1, EventType::TurnEnd},
    {"SubagentStart"_L1, EventType::SubagentStart},
    {"SubagentStop"_L1, EventType::SubagentEnd},
    {"PreCompact"_L1, EventType::ContextCompact},
    {"SessionEnd"_L1, EventType::SessionEnd},
};

// The notifications that say something of the session's state; the others do not.
std::optional<EventType> notificationType(const QString &type, Needs &needs)
{
    if (type == "idle_prompt"_L1)
        return EventType::TurnIdle;
    if (type == "permission_prompt"_L1)
        needs.reason = u"approval"_s;
    else if (type == "elicitation_dialog"_L1 || type == "elicitation_url_dialog"_L1)
        needs.reason = u"claude:elicitation"_s;
    else if (type == "agent_needs_input"_L1)
        needs.reason = u"other"_s;
    else
        return std::nullopt;
    return EventType::InputRequired;
}

QString cleanPath(const QJsonValue &path)
{
    const QString text = path.toString();
    return text.isEmpty() ? text : QDir::cleanPath(QDir::fromNativeSeparators(text));
}

// How a prompt that I did not write begins: the work that the last turn left in the background
// ended, or the desktop app tells of CI. docs/claude-code.md, "Prompts that nobody typed", says
// where each was seen, and which others no text tells from mine.
constexpr QLatin1StringView kOwnPromptTags[] = {"<task-notification>"_L1, "<ci-monitor-event>"_L1};

// What another session or agent wrote has one of these tags, with attributes, right behind this
// line. Only both together count: a prompt of mine can quote such a tag.
constexpr QLatin1StringView kPeerPreamble = "Another Claude session sent a message:"_L1;
constexpr QLatin1StringView kPeerTags[] = {"<agent-message"_L1, "<cross-session-message"_L1};

bool isPeerMessage(QStringView text)
{
    if (!text.startsWith(kPeerPreamble))
        return false;
    const QStringView message = text.sliced(kPeerPreamble.size()).trimmed();
    return std::ranges::any_of(kPeerTags, [message](QLatin1StringView tag) {
        if (!message.startsWith(tag) || message.size() == tag.size())
            return false;
        const QChar next = message.at(tag.size()); // or it is the beginning of a longer name
        return next == u'>' || next.isSpace();
    });
}

// Whether `Stop` lists the subagents that run in `background_tasks`, as its documentation says, so
// that their count can correct the collector's (docs/protocol.md, "Background"). Not seen on a real
// session yet (M20 step 1): if it does not, a count of 0 would end those that run, so this is
// turned off then.
constexpr bool kStopCountsSubagents = true;

// Whether `task` is the watch that Claude Code starts by itself on an artifact that the session
// published. It lasts as long as the session and only brings my comments, so it is no work. Its
// description alone tells it from a monitor that the agent started (docs/claude-code.md, "Work in
// the background").
bool isArtifactWatch(const QJsonValue &task)
{
    return task["type"_L1].toString() == "monitor"_L1 &&
           task["description"_L1].toString().startsWith("live updates for artifact "_L1);
}

// What still runs of the turn's work and has no events of its own, as a subagent has: a command, a
// monitor, a workflow. What of it watches CI goes to `watches`, whether anything else is left to
// `leaves`, and how many subagents run to the result. Nothing more of the list leaves the machine.
int readTasks(const QJsonArray &tasks, QList<CiWait> &watches, bool &leaves)
{
    int subagents = 0;
    leaves = false;
    for (const QJsonValue &task : tasks) {
        const QString status = task["status"_L1].toString();
        if (task["type"_L1].toString() == "subagent"_L1) {
            // The list holds what is in flight. A subagent's status was not seen yet, so only one
            // that says it is over does not count: a count too low would end those that run.
            static const QStringList over{u"completed"_s, u"failed"_s, u"killed"_s, u"cancelled"_s,
                                          u"stopped"_s};
            if (!over.contains(status))
                ++subagents;
            continue;
        }
        if (status != "running"_L1 || isArtifactWatch(task))
            continue;
        if (const auto watch = ciWatchOf(task["command"_L1].toString()))
            watches.append(*watch);
        else
            leaves = true;
    }
    return subagents;
}

// The desktop app's own link to a session that runs in it.
QString localLink(const QString &appSession, FormatCheck &check)
{
    const QString link = claudeAppLink(appSession);
    if (!appSession.isEmpty())
        check.expect(Reading::AppLink, !link.isEmpty(),
                     u"the app's ID of the session is not local_..."_s);
    return link;
}

// The program, also while an update has given it another name on Windows, and by its versions'
// folder, where the program's file is only a number.
bool isClaude(const QString &path)
{
    const QString name = programName(path);
    return name == "claude"_L1 || name.startsWith("claude.exe.old"_L1) ||
           path.contains("/claude/versions/"_L1);
}

// The desktop app's own program, or a helper inside it. Its name is the same as Claude Code's, in
// any letters, so only its folder tells: the Store's or the installer's on Windows, and the app
// itself on macOS, where Claude Code has a "claude.app" of its own.
bool isDesktopApp(const QString &path)
{
    return path.contains("\\WindowsApps\\Claude_"_L1, Qt::CaseInsensitive) ||
           path.contains("\\AnthropicClaude\\"_L1, Qt::CaseInsensitive) ||
           path.contains("/Claude.app/"_L1);
}

// The app's sessions run under the app's sign-in, not the config folder's. Its variables do not say
// which those are, since what such a session starts inherits them and signs in by its folder. But
// only the app's own session runs directly below the app.
void readAppAccount(const HandOver &handOver, AgentEvent &read)
{
    if (handOver.appEmail.isEmpty())
        return;
    const QList<HandOver::Process> &above = handOver.processes;
    const auto session =
        std::find_if(above.begin(), above.end(),
                     [](const HandOver::Process &process) { return isClaude(process.program); });
    if (session == above.end()) {
        read.isAccountUnsure = true;
        return;
    }
    if (session + 1 != above.end() && isDesktopApp((session + 1)->program)) {
        read.appAccount = AgentEvent::AppAccount{handOver.appEmail, handOver.appOrganization,
                                                 u"Claude Desktop"_s};
    }
}

class ClaudeAgent : public Agent
{
public:
    QString name() const override { return u"claude"_s; }
    QString title() const override { return u"Claude Code"_s; }
    std::optional<AgentEvent> read(const HandOver &handOver) const override
    {
        return readClaudeEvent(handOver);
    }
    // One for each session, in a terminal, in the desktop app and with `claude -p` alike.
    SessionProcess process(const HandOver &handOver) const override
    {
        return agentProcess(handOver, isClaude);
    }
    void addRemoteLinks(Event &event, const QString &remoteSession) const override
    {
        addClaudeRemoteLinks(event, remoteSession);
    }
    const TranscriptFormat &transcript() const override { return claudeTranscript(); }
    QString titleOf(const QString & /*sessionId*/, const QString &transcript) const override
    {
        return claudeTitle(transcript);
    }
    // <project>/.claude/worktrees/<name>
    QString projectOfWorktree(const QString &folder) const override
    {
        const QStringList parts = folder.split(u'/');
        for (qsizetype i = parts.size() - 3; i >= 1; --i) {
            if (parts[i] == ".claude"_L1 && parts[i + 1] == "worktrees"_L1)
                return parts[i - 1];
        }
        return {};
    }
    const HooksFormat &hooks() const override { return claudeHooks(); }
    bool takesMod() const override { return true; }
    AgentHooks::State modState(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return claudeModState(folder, setup);
    }
    FileChange installMod(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return installClaudeMod(folder, setup);
    }
    FileChange uninstallMod(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return uninstallClaudeMod(folder, setup);
    }
    QStringList foldersIn(const QString &home) const override
    {
        QStringList folders{home + u"/.claude"_s};
        const QDir::Filters filters = QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot;
        for (const QString &place : {home, home + u"/.config"_s}) {
            const QStringList names =
                QDir(place).entryList({u".claude*"_s, u"claude*"_s}, filters, QDir::Name);
            for (const QString &name : names) {
                if (hasUsed(place + u'/' + name))
                    folders.append(place + u'/' + name);
            }
        }
        return folders;
    }
    bool hasUsed(const QString &folder) const override
    {
        for (const QString &name : {u"/projects"_s, u"/settings.json"_s, u"/.claude.json"_s}) {
            if (QFileInfo::exists(folder + name))
                return true;
        }
        return false;
    }
    QString sessionOfShell() const override
    {
        return qEnvironmentVariable("CLAUDE_CODE_SESSION_ID").trimmed();
    }
    bool takesSkill() const override { return true; }
    bool takesIntervals() const override { return true; }
    bool saysUsage() const override { return true; }
    std::optional<ChildCommand> usageCommand(const UsageCall &call, QString *error) const override
    {
        return claudeUsageCommand(call, error);
    }
    UsageAnswer usageIn(const QByteArray &output, Time now) const override
    {
        return claudeUsageIn(output, now);
    }
    bool notesSelections() const override { return true; }
    QStringList appPlaces() const override { return claudeAppPlaces(); }
    QStringList selectionFiles(const QStringList &places, const QString &localLink) const override
    {
        return claudeAppFiles(places, localLink);
    }
    std::optional<Selection> selectionIn(const QByteArray &text) const override
    {
        return claudeSelectionIn(text);
    }
    bool listsSessions() const override { return true; }
    std::optional<ChildCommand> sessionsCommand(const UsageCall &call,
                                                QString *error) const override
    {
        return claudeSessionsCommand(call, error);
    }
    std::optional<QHash<QString, ListedSession>> sessionsIn(const QByteArray &output) const override
    {
        return claudeSessionsIn(output);
    }
};

// What our mod says beside the session's state (docs/watcher.md, "The mod").
std::optional<AgentEvent> readModDetails(const HandOver &handOver)
{
    const QJsonObject &input = handOver.input;
    AgentEvent read;
    Event &event = read.event;
    event.type = EventType::Details;
    event.id = eventId(handOver, "event");
    event.nativeEvent = kModDetails;
    event.origin = EventOrigin::Protocol;
    event.confidence = Confidence::Announced;
    event.agent = handOver.agent;
    event.sessionId = input.value("session_id"_L1).toString();
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.subagentId = input.value("agent_id"_L1).toString();
    if (event.sessionId.isEmpty())
        return std::nullopt;
    if (!event.subagentId.isEmpty()) {
        event.subagentTask = lineToSend(input.value("task"_L1).toString(), kMaxSubagentTask);
        event.subagentParent = input.value("parent_id"_L1).toString();
        return event.subagentTask.isEmpty() && event.subagentParent.isEmpty() ? std::nullopt
                                                                              : std::optional(read);
    }
    const QJsonObject cache = input.value("cache"_L1).toObject();
    const Time until(std::chrono::milliseconds(cache.value("until"_L1).toInteger()));
    if (!isSet(until))
        return std::nullopt;
    event.cache = ContextCache{.until = until,
                               .tokens = qMax<qint64>(0, cache.value("tokens"_L1).toInteger())};
    return read;
}

// How far the session is, or where it stands, which our mod asked its model beside the
// conversation.
std::optional<AgentEvent> readModReport(const HandOver &handOver, Report of)
{
    const QJsonObject &input = handOver.input;
    AgentEvent read;
    Event &event = read.event;
    const bool isSummary = of == Report::Summary;
    event.type = isSummary ? EventType::Summary : EventType::ProgressReport;
    event.id = eventId(handOver, isSummary ? "summary" : "progress");
    event.nativeEvent = isSummary ? kModSummary : kModProgress;
    event.agent = handOver.agent;
    event.sessionId = input.value("session_id"_L1).toString();
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    if (event.sessionId.isEmpty())
        return std::nullopt;
    const AgentEvent::OwnReports reports{
        .of = of,
        .everySeconds = reportSeconds(input, "every_seconds"_L1),
        .until = Time(std::chrono::milliseconds(input.value("until"_L1).toInteger())),
        .isPaused = input.value("paused"_L1).toBool(),
        .ends = input.value("ended"_L1).toBool()};
    const bool goesOn = !reports.isPaused && !reports.ends && reports.everySeconds > 0;
    const int every = goesOn ? reports.everySeconds : 0;
    const Time until = goesOn ? reports.until : kNoTime;
    const QString text = input.value("text"_L1).toString();
    if (isSummary) {
        event.summary = summaryToSend(text);
        event.summarySource = SummarySource::Manual;
        event.everySeconds = every;
        event.until = until;
    } else if ((event.progress = progressIn(text))) {
        event.progress->everySeconds = every;
        event.progress->until = until;
    }
    read.ownReports = reports;
    return read;
}

} // namespace

const Agent &claudeAgent()
{
    static const ClaudeAgent agent;
    return agent;
}

bool isClaudesOwnPrompt(const QString &prompt)
{
    const QStringView text = QStringView(prompt).trimmed();
    return isPeerMessage(text) ||
           std::ranges::any_of(kOwnPromptTags,
                               [text](QLatin1StringView tag) { return text.startsWith(tag); });
}

QString claudeRemoteId(const QString &remoteSession)
{
    static const QRegularExpression known(
        QRegularExpression::anchoredPattern(u"(?:session|cse)_([A-Za-z0-9]+)"_s));
    return known.match(remoteSession).captured(1);
}

void addClaudeRemoteLinks(Event &event, const QString &remoteSession)
{
    if (!event.open)
        event.open.emplace();
    const QString id = claudeRemoteId(remoteSession);
    const QString place = u"//claude.ai/code/session_"_s + id;
    event.open->web = id.isEmpty() ? QString() : u"https:"_s + place;
    event.open->app = id.isEmpty() ? QString() : u"claude:"_s + place;
}

std::optional<AgentEvent> readClaudeEvent(const HandOver &handOver)
{
    const QJsonObject &input = handOver.input;
    const QString hook = input.value("hook_event_name"_L1).toString();
    AgentEvent read;
    Event &event = read.event;
    event.nativeEvent = hook;
    if (hook == kModState) {
        event.agent = handOver.agent;
        event.sessionId = input.value("session_id"_L1).toString();
        event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
        if (event.sessionId.isEmpty())
            return std::nullopt;
        read.sessionState = claudeSessionState(input.value("status"_L1).toString());
        return read;
    }
    if (hook == kModDetails)
        return readModDetails(handOver);
    if (hook == kModProgress)
        return readModReport(handOver, Report::Progress);
    if (hook == kModSummary)
        return readModReport(handOver, Report::Summary);
    Needs needs;
    if (hook == "Notification"_L1) {
        const QString type = input.value("notification_type"_L1).toString();
        const auto found = notificationType(type, needs);
        if (!found)
            return std::nullopt;
        event.type = *found;
        event.nativeEvent += u':' + type;
    } else {
        const auto found =
            std::find_if(std::begin(kHooks), std::end(kHooks),
                         [&hook](const HookName &known) { return known.name == hook; });
        if (found == std::end(kHooks))
            return std::nullopt;
        event.type = found->type;
    }

    event.id = eventId(handOver, "event");
    event.origin = EventOrigin::Hook;
    event.confidence = Confidence::Announced;
    event.agent = handOver.agent;
    event.sessionId = input.value("session_id"_L1).toString();
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.subagentId = input.value("agent_id"_L1).toString();
    event.cwd = cleanPath(input.value("cwd"_L1));
    if (handOver.remoteControl)
        event.agentData.insert("remote_control"_L1, true);
    if (event.sessionId.isEmpty())
        return std::nullopt;
    event.open =
        OpenLinks{.web = {}, .app = {}, .local = localLink(handOver.appSession, read.check)};
    // The app still has a session that ended, and nothing connects to one.
    if (event.type != EventType::SessionEnd) {
        addClaudeRemoteLinks(event, handOver.remoteSession);
        if (!handOver.remoteSession.isEmpty())
            read.check.expect(Reading::RemoteLink,
                              !claudeRemoteId(handOver.remoteSession).isEmpty(),
                              u"the hook's ID for Remote Control is not session_..."_s);
        read.remoteInTranscript =
            !handOver.appSession.isEmpty() && handOver.remoteSession.isEmpty();
    }
    if (const QString title = input.value("session_title"_L1).toString();
        !title.trimmed().isEmpty()) {
        event.title = withoutSecrets(title); // its paths stay, as I chose it
        event.titleSource = TitleSource::Custom;
    }
    // Only the hooks of a start and of a prompt have it, and the desktop app names a session after
    // its first prompt.
    read.titleInNotes = event.titleSource != TitleSource::Custom && event.subagentId.isEmpty() &&
                        event.type != EventType::SessionEnd;

    read.configFolder = handOver.configDir;
    readAppAccount(handOver, read);
    read.transcript = input.value("transcript_path"_L1).toString();
    read.model = input.value("model"_L1).toString();
    read.effort = input.value("effort"_L1).toObject().value("level"_L1).toString();
    if (!event.subagentId.isEmpty())
        event.subagentEffort = read.effort;
    read.window =
        input.value("context_window"_L1).toObject().value("context_window_size"_L1).toInteger();

    // A call that failed did nothing that counts, and its input can be what was wrong with it. So
    // only its tool is read, and its error stays here.
    const bool failed = hook == "PostToolUseFailure"_L1;
    const QString tool = input.value("tool_name"_L1).toString();
    const ToolCall call = failed ? ToolCall{.tool = tool}
                                 : claudeCall(tool, input.value("tool_input"_L1).toObject(),
                                              input.value("tool_response"_L1));
    read.check.add(call.check);
    switch (event.type) {
    case EventType::SessionStart:
        event.source = input.value("source"_L1).toString();
        break;
    case EventType::TurnStart:
        // `Interrupt` does not come from every version, nor when the process ends at once, so the
        // transcript is looked at too (BrokenTurns).
        read.knownSteps = handOver.at.toMSecsSinceEpoch();
        read.prompt = input.value("prompt"_L1).toString();
        if (const OurSkill skill = ourSkillIn(read.prompt); skill.isOurs) {
            read.report = skill.report;
            read.schedule = scheduleOf(skill);
            read.isForReport = true;
            event.forReport = true;
        }
        read.isOwnPrompt = isClaudesOwnPrompt(read.prompt);
        event.isOwnPrompt = read.isOwnPrompt;
        if (read.isOwnPrompt)
            read.prompt.clear(); // not mine: no title, and nothing for a summary
        if (event.title.isEmpty() && !read.isForReport && !read.isOwnPrompt) {
            event.title = promptTitle(read.prompt);
            event.titleSource = TitleSource::Prompt;
        }
        break;
    case EventType::InputRequired:
        if (hook == "PermissionRequest"_L1) {
            needs.message = askedQuestion(call);
            // The plan itself stays here.
            needs.reason = call.tool == "ExitPlanMode"_L1 ? QString::fromLatin1(kReasonPlan)
                           : needs.message.isEmpty()      ? u"approval"_s
                                                          : u"question"_s;
            needs.options = askedOptions(call);
            needs.questions = askedCount(call);
            needs.tool = call.tool;
            if (needs.reason == "approval"_L1 && call.tool != "AskUserQuestion"_L1)
                needs.message = approvalText(call);
        }
        needs.subagentId = event.subagentId;
        event.needs = needs;
        break;
    case EventType::ToolEnd:
        // The turn ends with it, and this would set the session working again.
        if (failed && input.value("is_interrupt"_L1).toBool())
            return std::nullopt;
        event.tool = call.tool;
        read.call = call;
        if (failed)
            break;
        if (call.tool == "Skill"_L1) {
            const QJsonObject its = input.value("tool_input"_L1).toObject();
            const OurSkill skill =
                ourSkill(its.value("skill"_L1).toString(), its.value("args"_L1).toString());
            read.report = skill.report;
            read.schedule = scheduleOf(skill);
        }
        read.endsSchedule = call.tool == "CronDelete"_L1;
        if (call.tool == "CronCreate"_L1) {
            const QJsonObject its = input.value("tool_input"_L1).toObject();
            read.schedules = ourSkillIn(its.value("prompt"_L1).toString()).report;
        }
        // The other tool with a question, AskUserQuestion, has its answer once it ends.
        if (call.tool == "mcp__ccd_turn__wrap_up"_L1) {
            read.question = askedQuestion(call);
            read.options = askedOptions(call);
            read.questions = askedCount(call);
            read.questionCanWait = questionCanWait(call);
            read.offersArchive = offersArchive(call);
        }
        break;
    case EventType::TurnEnd:
        if (hook == "Interrupt"_L1) {
            if (!event.subagentId.isEmpty())
                return std::nullopt; // a subagent has an end of its own
            event.stopReason = kStopCanceled;
            break;
        }
        event.stopReason = u"end_turn"_s;
        read.reply = input.value("last_assistant_message"_L1).toString();
        // Absent when its list of tasks cannot be reached: then nothing is said of what runs.
        if (const QJsonValue tasks = input.value("background_tasks"_L1); tasks.isArray()) {
            const int subagents = readTasks(tasks.toArray(), read.ciWatches, read.leavesWork);
            if constexpr (kStopCountsSubagents)
                event.runningSubagents = subagents;
        }
        break;
    case EventType::TurnError:
        event.failure = claudeFailure(input.value("error"_L1).toString());
        // Only the transcript says which limit it was, and until when.
        read.failureReasonInTranscript = !event.failure || event.failure->reason == "too_many"_L1;
        break;
    case EventType::SubagentStart:
    case EventType::SubagentEnd:
        event.subagentType = input.value("agent_type"_L1).toString();
        read.subagentTranscript = input.value("agent_transcript_path"_L1).toString();
        break;
    case EventType::SessionEnd:
        event.reason = input.value("reason"_L1).toString();
        break;
    default:
        break;
    }
    return read;
}

QString claudeTitle(const QString &transcript)
{
    constexpr auto kEnding = ".jsonl"_L1;
    if (!transcript.endsWith(kEnding))
        return {};
    QFile file(transcript.chopped(kEnding.size()) + u"/custom-title.json"_s);
    if (!openShared(file))
        return {};
    const QJsonObject object = QJsonDocument::fromJson(file.read(kMaxTitleFile)).object();
    return withoutSecrets(object.value("customTitle"_L1).toString().trimmed());
}

std::optional<Failure> claudeFailure(const QString &error)
{
    static const QHash<QString, QString> reasons{
        {u"rate_limit"_s, u"too_many"_s}, // also a limit of the plan, which the transcript tells
        {u"authentication_failed"_s, u"sign_in"_s},
        {u"oauth_org_not_allowed"_s, u"sign_in"_s},
        {u"cloud_credential_error"_s, u"sign_in"_s},
        {u"account_on_hold"_s, u"billing"_s},
        {u"billing_error"_s, u"billing"_s},
        {u"server_error"_s, u"server"_s},
        {u"model_not_found"_s, u"model"_s},
        {u"max_output_tokens"_s, u"too_long"_s},
        {u"invalid_request"_s, u"refused"_s}};
    const auto reason = reasons.constFind(error);
    if (reason == reasons.cend())
        return std::nullopt;
    return Failure{.reason = *reason, .limit = {}, .until = {}};
}

} // namespace highraven
