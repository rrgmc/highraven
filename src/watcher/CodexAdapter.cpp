#include "watcher/CodexAdapter.h"

#include "watcher/ApprovalText.h"
#include "watcher/CodexHooks.h"
#include "watcher/CodexServer.h"
#include "watcher/CodexTools.h"
#include "watcher/CodexTranscript.h"
#include "watcher/CodexUsage.h"
#include "watcher/HandOver.h"
#include "watcher/Skill.h"
#include "watcher/Text.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct HookName {
    QLatin1StringView name;
    EventType type;
};

constexpr HookName kHooks[] = {
    {"SessionStart"_L1, EventType::SessionStart},
    {"UserPromptSubmit"_L1, EventType::TurnStart},
    {"PermissionRequest"_L1, EventType::InputRequired},
    {"PreToolUse"_L1, EventType::ToolStart},
    {"PostToolUse"_L1, EventType::ToolEnd},
    {"Stop"_L1, EventType::TurnEnd},
    {"Interrupt"_L1, EventType::TurnEnd},
    {"PostModelRequest"_L1, EventType::TurnError},
    {"SubagentStart"_L1, EventType::SubagentStart},
    {"SubagentStop"_L1, EventType::SubagentEnd},
    {"PreCompact"_L1, EventType::ContextCompact},
    {"SessionEnd"_L1, EventType::SessionEnd},
};

// How the answer to a question of kCodexAsks begins, which comes as a prompt.
constexpr QLatin1StringView kAnswer = "<send_user_message_question_reply>"_L1;

// One of our skills at the start of a prompt: "$highraven-summary", or as a link to its file, a
// form that the desktop app knows. "/highraven-summary" too: `codex exec` sends that as any other
// text, and the model then looks for the skill itself.
OurSkill codexSkillIn(const QString &prompt)
{
    static const QRegularExpression typed(
        uR"(\A\s*(?:\[\$([^\s\]]+)\]\([^\n]*?SKILL\.md>?\)|[$/](\S+))(?=\s|\z))"_s);
    const auto match = typed.match(prompt);
    if (!match.hasMatch())
        return {};
    return ourSkill(match.hasCaptured(1) ? match.capturedView(1) : match.capturedView(2),
                    QStringView(prompt).sliced(match.capturedEnd()));
}

QString cleanPath(const QJsonValue &path)
{
    const QString text = path.toString();
    return text.isEmpty() ? text : QDir::cleanPath(QDir::fromNativeSeparators(text));
}

// An approval has no ID of its call, but the same tool and command.
QString callId(const ToolCall &call)
{
    const QString text = call.tool + u'\n' + call.input.value("command"_L1).toString();
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().first(16));
}

Needs question(const ToolCall &call)
{
    const QJsonArray questions = call.input.value("questions"_L1).toArray();
    return {.reason = u"question"_s,
            .message = codexQuestion(call),
            .tool = call.tool,
            .subagentId = {},
            .options = optionNames(questions.at(0)["options"_L1]),
            .questions = static_cast<int>(questions.size())};
}

// The sessions of the terminal are in a background process that all terminals share. It outlives
// them, and is replaced at an update while they go on. What started it was Codex itself, or is
// gone. Otherwise the process ends with its sessions, such as the one below Codex's app.
bool endsWithItsSessions(const QString &path, const QString &parent)
{
    return !parent.isEmpty() && programName(parent) != "codex"_L1 &&
           !path.contains("app-server-daemon"_L1);
}

class CodexAgent : public Agent
{
public:
    QString name() const override { return u"codex"_s; }
    QString title() const override { return u"Codex"_s; }
    std::optional<AgentEvent> read(const HandOver &handOver) const override
    {
        return readCodexEvent(handOver);
    }
    SessionProcess process(const HandOver &handOver) const override
    {
        return agentProcess(
            handOver, [](const QString &path) { return programName(path) == "codex"_L1; },
            endsWithItsSessions);
    }
    // Not that work in a terminal of its own goes on after a turn.
    std::optional<Capabilities> capabilities() const override
    {
        Capabilities can;
        can.background = false;
        can.title = u"first_prompt"_s;
        return can;
    }
    const TranscriptFormat &transcript() const override { return codexTranscript(); }
    // ~/.codex/worktrees/<id>/<project>
    QString projectOfWorktree(const QString &folder) const override
    {
        const QStringList parts = folder.split(u'/');
        for (qsizetype i = parts.size() - 3; i >= 1; --i) {
            if (parts[i] == "worktrees"_L1 && parts[i - 1].startsWith(".codex"_L1))
                return parts[i + 2];
        }
        return {};
    }
    const HooksFormat &hooks() const override { return codexHooks(); }
    QStringList foldersIn(const QString &home) const override
    {
        QStringList folders{home + u"/.codex"_s};
        const QStringList names = QDir(home).entryList(
            {u".codex*"_s}, QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &name : names) {
            if (hasUsed(home + u'/' + name))
                folders.append(home + u'/' + name);
        }
        if (const QString other = fromVariable(); !other.isEmpty() && home == QDir::homePath())
            folders.append(other);
        return folders;
    }
    bool hasUsed(const QString &folder) const override
    {
        for (const QString &name : {u"/sessions"_s, u"/config.toml"_s, u"/auth.json"_s}) {
            if (QFileInfo::exists(folder + name))
                return true;
        }
        return false;
    }
    QString usualFolder() const override
    {
        const QString other = fromVariable();
        return other.isEmpty() ? QDir::homePath() + u"/.codex"_s : other;
    }
    QString afterInstall() const override
    {
        return u"Codex runs the hooks only once you trust them: type /hooks in Codex, or open "
               "Settings > Hooks in its app."_s;
    }
    QString trust(const AgentHooks &hooks) const override
    {
        return codexTrust(hooks, QProcessEnvironment::systemEnvironment());
    }
    bool takesSkill() const override { return true; }
    QChar skillSign() const override { return u'$'; }
    bool saysUsage() const override { return true; }
    std::optional<ChildCommand> usageCommand(const UsageCall &call, QString *error) const override
    {
        const QString folder =
            call.configFolder.isEmpty() ? QDir::homePath() + u"/.codex"_s : call.configFolder;
        return codexQuestion(folder, u"account/rateLimits/read"_s, {}, call.environment, error);
    }
    UsageAnswer usageIn(const QByteArray &output, Time) const override
    {
        QString error;
        const auto result = codexAnswer(output, &error);
        // Its own words stay here: nobody knows what they can name.
        return result ? codexUsageIn(*result)
                      : UsageAnswer::none(UsageReading::Trouble::NoAnswer,
                                          u"codex does not say"_s);
    }
    bool hasTaskSetting() const override { return true; }
    std::optional<bool> keepsTasks(const QString &folder, QString *error) const override
    {
        return codexKeepsTasks(folder, QProcessEnvironment::systemEnvironment(), error);
    }
    bool setKeepsTasks(const QString &folder, bool on, QString *error) const override
    {
        return setCodexKeepsTasks(folder, on, QProcessEnvironment::systemEnvironment(), error);
    }
    QString sessionOfShell() const override
    {
        return qEnvironmentVariable("CODEX_SESSION_ID").trimmed();
    }

private:
    static QString fromVariable()
    {
        return cleanPath(qEnvironmentVariable("CODEX_HOME").trimmed());
    }
};

} // namespace

const Agent &codexAgent()
{
    static const CodexAgent agent;
    return agent;
}

std::optional<AgentEvent> readCodexEvent(const HandOver &handOver)
{
    const QJsonObject &input = handOver.input;
    const QString hook = input.value("hook_event_name"_L1).toString();
    const auto found = std::find_if(std::begin(kHooks), std::end(kHooks),
                                    [&hook](const HookName &known) { return known.name == hook; });
    if (found == std::end(kHooks))
        return std::nullopt;

    AgentEvent read;
    Event &event = read.event;
    event.type = found->type;
    event.id = eventId(handOver, "event");
    event.agent = handOver.agent;
    event.nativeEvent = hook;
    event.sessionId = input.value("session_id"_L1).toString();
    event.subagentId = input.value("agent_id"_L1).toString();
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.cwd = cleanPath(input.value("cwd"_L1));
    if (event.sessionId.isEmpty())
        return std::nullopt;
    read.configFolder = handOver.configDir;
    read.transcript = input.value("transcript_path"_L1).toString();
    read.model = input.value("model"_L1).toString();
    event.turnId = input.value("turn_id"_L1).toString();
    event.origin = EventOrigin::Hook;
    event.confidence = Confidence::Announced;

    const ToolCall call =
        codexCall(input.value("tool_name"_L1).toString(), input.value("tool_input"_L1).toObject(),
                  input.value("tool_response"_L1));
    read.check.add(call.check);
    const bool ofSession = event.subagentId.isEmpty();
    switch (event.type) {
    case EventType::SessionStart:
        event.source = input.value("source"_L1).toString();
        break;
    case EventType::TurnStart:
        if (!ofSession)
            return std::nullopt; // what the session has told its subagent
        read.prompt = input.value("prompt"_L1).toString();
        if (read.prompt.trimmed().startsWith(kAnswer)) {
            // Neither a turn nor a title: the question's tool is over only now.
            read.prompt.clear();
            event.type = EventType::ToolEnd;
            event.tool = kCodexAsks;
            read.question = QString();
            break;
        }
        if (const OurSkill skill = codexSkillIn(read.prompt); skill.isOurs) {
            read.report = skill.report;
            read.isForReport = true;
            event.forReport = true;
            break;
        }
        event.title = promptTitle(read.prompt);
        event.titleSource = TitleSource::Prompt;
        break;
    case EventType::InputRequired:
        event.needs = Needs{.reason = u"approval"_s,
                            .message = approvalText(call),
                            .tool = call.tool,
                            .subagentId = event.subagentId};
        read.reviewInTranscript = true;
        read.callId = callId(call);
        break;
    case EventType::ToolStart:
        event.tool = call.tool;
        if (call.tool != kCodexAsks && call.tool != kCodexAsksAndWaits)
            break;
        event.type = EventType::InputRequired;
        event.needs = question(call);
        read.check.expect(Reading::Question, !event.needs->message.isEmpty(),
                          u"%1 has no questions[0].question"_s.arg(call.tool));
        event.needs->subagentId = event.subagentId;
        // The tool returns at once, so the agent can work on without the answer.
        event.needs->canWait = call.tool == kCodexAsks;
        if (call.tool == kCodexAsks && ofSession) {
            read.question = event.needs->message;
            read.options = event.needs->options;
            read.questions = event.needs->questions;
        }
        break;
    case EventType::ToolEnd:
        if (call.tool == kCodexAsks)
            return std::nullopt; // at once, and no answer
        event.tool = call.tool;
        read.call = call;
        read.callId = callId(call);
        break;
    case EventType::TurnEnd:
        if (!ofSession)
            return std::nullopt; // a subagent has an end of its own
        event.stopReason = hook == "Interrupt"_L1 ? kStopCanceled : u"end_turn"_s;
        read.reply = input.value("last_assistant_message"_L1).toString();
        break;
    case EventType::TurnError:
        // One request of several in a turn. Codex can try a failed one again.
        if (!ofSession || input.value("status"_L1) != "failed"_L1)
            return std::nullopt;
        read.failureInTranscript = true;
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

} // namespace highraven
