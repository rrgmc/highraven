#include "watcher/AntigravityAdapter.h"

#include "watcher/AntigravityHooks.h"
#include "watcher/AntigravityStatusLine.h"
#include "watcher/AntigravityTools.h"
#include "watcher/AntigravityTranscript.h"
#include "watcher/AntigravityUsage.h"
#include "watcher/HandOver.h"
#include "watcher/OutsideFiles.h"
#include "watcher/Text.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QRegularExpression>
#include <QTimeZone>

#include <algorithm>
#include <limits>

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
    {"PreInvocation"_L1, EventType::TurnStart},
    {"PreToolUse"_L1, EventType::ToolStart},
    {"PostToolUse"_L1, EventType::ToolEnd},
    {"Stop"_L1, EventType::TurnEnd},
};

// Which of its own limits cut a turn off, so that its work is not done. Empty for any other end.
QString limitReached(const QString &reason)
{
    if (reason == "MAX_INVOCATIONS"_L1 || reason == "MAX_FORCED_INVOCATIONS"_L1)
        return u"max_steps"_s;
    if (reason == "MAX_TOKEN_BUDGET_EXCEEDED"_L1)
        return u"max_tokens"_s;
    return {};
}

QString cleanPath(const QJsonValue &path)
{
    const QString text = path.toString();
    return text.isEmpty() ? text : QDir::cleanPath(QDir::fromNativeSeparators(text));
}

// The command line can leave its conversations to a server that all terminals share, which it
// starts itself and which outlives them. What started the others, such as the app or a shell, is
// there as long as they are.
bool endsWithItsSessions(const QString &, const QString &parent)
{
    return !parent.isEmpty() && programName(parent) != "agy"_L1;
}

// Each program has a folder of its own in .gemini.
QStringList programFolders()
{
    return {u"/antigravity"_s, u"/antigravity-cli"_s, u"/antigravity-ide"_s};
}

constexpr qint64 kMostAnnotations = 64 * 1024; // they have some 200 bytes

// What the programs have noted of a session. Each has files of its own.
QList<QByteArray> annotationsOf(const QString &sessionId)
{
    // A hook names the session, and could name any file.
    static const QRegularExpression plain(u"^[A-Za-z0-9_-]+$"_s);
    if (!plain.match(sessionId).hasMatch())
        return {};
    QList<QByteArray> found;
    const QStringList names = programFolders();
    for (const QString &name : names) {
        QFile file(QDir::homePath() + u"/.gemini"_s + name + u"/annotations/"_s + sessionId +
                   u".pbtxt"_s);
        if (file.exists() && openFile(file))
            found.append(file.read(kMostAnnotations));
    }
    return found;
}

// A text of protobuf's text format, without its quotes. It writes some characters as the numbers of
// their bytes.
QString unescaped(const QString &text)
{
    static const QRegularExpression escape(
        uR"re(\\(?:([0-7]{1,3})|x([0-9A-Fa-f]{1,2})|u([0-9A-Fa-f]{4})|(.)))re"_s,
        QRegularExpression::DotMatchesEverythingOption);
    QByteArray bytes;
    qsizetype done = 0;
    for (const QRegularExpressionMatch &match : escape.globalMatch(text)) {
        bytes += QStringView(text).sliced(done, match.capturedStart() - done).toUtf8();
        done = match.capturedEnd();
        if (match.hasCaptured(1)) {
            bytes += char(match.captured(1).toInt(nullptr, 8));
        } else if (match.hasCaptured(2)) {
            bytes += char(match.captured(2).toInt(nullptr, 16));
        } else if (match.hasCaptured(3)) {
            bytes += QString(QChar(match.captured(3).toUShort(nullptr, 16))).toUtf8();
        } else {
            const QString one = match.captured(4);
            bytes +=
                one == "n"_L1 || one == "r"_L1 || one == "t"_L1 ? QByteArray(" ") : one.toUtf8();
        }
    }
    bytes += QStringView(text).sliced(done).toUtf8();
    return QString::fromUtf8(bytes);
}

// What our status line hands over, whenever the command line's state changes. The hook itself takes
// these two fields out of the many that the agent gives it (hook/HandOver.cpp).
std::optional<AgentEvent> readStatusLine(const HandOver &handOver)
{
    AgentEvent read;
    Event &event = read.event;
    event.sessionId = handOver.input.value("conversationId"_L1).toString();
    if (event.sessionId.isEmpty())
        return std::nullopt;
    const bool waits = handOver.input.value("toolConfirmationPending"_L1).toBool();
    event.type = waits ? EventType::InputRequired : EventType::ToolEnd;
    event.id = eventId(handOver, "event");
    event.agent = handOver.agent;
    event.nativeEvent = u"StatusLine"_s;
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.origin = EventOrigin::Protocol;
    event.confidence = Confidence::Announced;
    if (waits)
        event.needs = Needs{.reason = u"approval"_s, .message = {}, .tool = {}, .subagentId = {}};
    read.isApprovalState = true;
    return read;
}

class AntigravityAgent : public Agent
{
public:
    QString name() const override { return u"antigravity"_s; }
    QString title() const override { return u"Antigravity"_s; }
    std::optional<AgentEvent> read(const HandOver &handOver) const override
    {
        return readAntigravityEvent(handOver);
    }
    // The app runs all of its conversations in one language_server.
    SessionProcess process(const HandOver &handOver) const override
    {
        return agentProcess(
            handOver,
            [](const QString &path) {
                const QString name = programName(path);
                return name == "agy"_L1 || name.startsWith("language_server"_L1);
            },
            endsWithItsSessions);
    }
    std::optional<Capabilities> capabilities() const override
    {
        Capabilities can;
        can.approval = Capabilities::Wait::Inferred;
        can.contextWindow = false;
        can.title = u"first_prompt"_s;
        return can;
    }
    const TranscriptFormat &transcript() const override { return antigravityTranscript(); }
    QString projectOfWorktree(const QString &) const override { return {}; } // none was seen
    const HooksFormat &hooks() const override { return antigravityHooks(); }
    bool isBesideOutdated(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return AntigravityStatusLine(folder, setup).isOutdated();
    }
    FileChange installBeside(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return AntigravityStatusLine(folder, setup).install();
    }
    FileChange uninstallBeside(const QString &folder, const AgentHooks::Setup &setup) const override
    {
        return AntigravityStatusLine(folder, setup).uninstall();
    }
    HookFields hookFields() const override { return {"hookEventName"_L1, "conversationId"_L1}; }
    // One for the app and the command line, which cannot be moved.
    QStringList foldersIn(const QString &home) const override
    {
        return {home + u"/.gemini/config"_s};
    }
    // Gemini CLI has its files in .gemini too, and no such folders.
    bool hasUsed(const QString &folder) const override
    {
        const QFileInfo config(folder);
        if (config.fileName() != "config"_L1)
            return false;
        const QStringList names = programFolders();
        for (const QString &name : names) {
            if (QFileInfo(config.path() + name).isDir())
                return true;
        }
        return false;
    }
    QString usualFolder() const override { return foldersIn(QDir::homePath()).first(); }
    QString afterInstall() const override
    {
        return u"Restart Antigravity if it is open: it may read its hooks only when it starts."_s;
    }
    QString trust(const AgentHooks &hooks) const override { return antigravityTrust(hooks); }
    bool takesSkill() const override { return true; }
    bool saysUsage() const override { return true; }
    std::optional<ChildCommand> usageCommand(const UsageCall &call, QString *error) const override
    {
        return antigravityUsageCommand(call, error);
    }
    UsageAnswer usageIn(const QByteArray &output, Time) const override
    {
        return antigravityUsageIn(output);
    }
    bool notesArchives() const override { return true; }
    QDateTime archivedAt(const QString &sessionId) const override
    {
        const QList<QByteArray> notes = annotationsOf(sessionId);
        for (const QByteArray &note : notes) {
            if (const QDateTime at = antigravityArchivedAt(note); at.isValid())
                return at;
        }
        return {};
    }
    QString titleOf(const QString &sessionId, const QString & /*transcript*/) const override
    {
        const QList<QByteArray> notes = annotationsOf(sessionId);
        for (const QByteArray &note : notes) {
            if (const QString title = antigravityTitle(note); !title.isEmpty())
                return title;
        }
        return {};
    }
    QString sessionOfShell() const override
    {
        const QString root = qEnvironmentVariable("ANTIGRAVITY_ROOT_CONVERSATION_ID").trimmed();
        return root.isEmpty() ? qEnvironmentVariable("ANTIGRAVITY_CONVERSATION_ID").trimmed()
                              : root;
    }
};

} // namespace

const Agent &antigravityAgent()
{
    static const AntigravityAgent agent;
    return agent;
}

QDateTime antigravityArchivedAt(const QByteArray &annotations)
{
    // Protobuf's text format, whose spaces differ from one writing to the next. The title is the
    // user's own and could look like a field, so texts go first.
    static const QRegularExpression text(uR"re("(?:[^"\\]|\\.)*"|'(?:[^'\\]|\\.)*')re"_s);
    static const QRegularExpression archived(uR"(\barchived\s*:\s*true\b)"_s);
    static const QRegularExpression time(uR"(\barchival_status_timestamp\s*:?\s*\{([^}]*)\})"_s);
    static const QRegularExpression seconds(uR"(\bseconds\s*:\s*(\d+))"_s);
    static const QRegularExpression nanos(uR"(\bnanos\s*:\s*(\d+))"_s);
    const QString fields = QString::fromUtf8(annotations).replace(text, u"\"\""_s);
    if (!archived.match(fields).hasMatch())
        return {};
    const QString at = time.match(fields).captured(1);
    const qint64 second = seconds.match(at).captured(1).toLongLong();
    if (second <= 0)
        return {};
    return QDateTime::fromMSecsSinceEpoch(
        second * 1000 + nanos.match(at).captured(1).toLongLong() / 1000000, QTimeZone::UTC);
}

QString antigravityTitle(const QByteArray &annotations)
{
    // Only a field of the file itself: not one within another, nor what a text looks like.
    static const QRegularExpression token(
        uR"re((?:\b(\w+)\s*:\s*)?(?:"((?:[^"\\]|\\.)*)"|'((?:[^'\\]|\\.)*)')|([{}<>]))re"_s);
    int depth = 0;
    const QString text = QString::fromUtf8(annotations);
    for (const QRegularExpressionMatch &match : token.globalMatch(text)) {
        if (const QString brace = match.captured(4); !brace.isEmpty())
            depth += brace == "{"_L1 || brace == "<"_L1 ? 1 : -1;
        else if (depth == 0 && match.captured(1) == "title"_L1)
            return promptTitle(unescaped(match.captured(match.hasCaptured(2) ? 2 : 3)));
    }
    return {};
}

std::optional<AgentEvent> readAntigravityEvent(const HandOver &handOver)
{
    const QJsonObject &input = handOver.input;
    const QString hook = input.value("hookEventName"_L1).toString();
    if (hook == "StatusLine"_L1)
        return readStatusLine(handOver);
    const auto found = std::find_if(std::begin(kHooks), std::end(kHooks),
                                    [&hook](const HookName &known) { return known.name == hook; });
    const QString conversation = input.value("conversationId"_L1).toString();
    if (found == std::end(kHooks) || conversation.isEmpty())
        return std::nullopt;

    AgentEvent read;
    Event &event = read.event;
    event.type = found->type;
    event.id = eventId(handOver, "event");
    event.agent = handOver.agent;
    event.nativeEvent = hook;
    // A subagent is a conversation of its own. Before 1.5.22 its hooks did not say whose.
    const QString root = input.value("rootConversationId"_L1).toString();
    const bool ofSession = root.isEmpty() || root == conversation;
    event.sessionId = ofSession ? conversation : root;
    if (!ofSession)
        event.subagentId = conversation;
    event.time = Time(std::chrono::milliseconds(handOver.at.toMSecsSinceEpoch()));
    event.cwd = cleanPath(input.value("cwd"_L1));
    event.origin = EventOrigin::Hook;
    event.confidence = Confidence::Announced;
    const QString transcript = input.value("transcriptPath"_L1).toString();
    if (ofSession) {
        read.transcript = transcript;
        read.model = input.value("modelName"_L1).toString();
    }

    const ToolCall call =
        antigravityCall(input.value("toolCall"_L1).toObject(), input.value("result"_L1));
    read.check.add(call.check);
    switch (event.type) {
    case EventType::SessionStart:
        if (!ofSession)
            return std::nullopt;     // its first call of the model says the same
        event.source = u"startup"_s; // a conversation that goes on has none
        break;
    case EventType::TurnStart: {
        const qint64 number = input.value("invocationNum"_L1).toInteger();
        read.promptInTranscript = ofSession;
        read.titleInNotes = ofSession;
        if (ofSession) {
            // Without it no step counts as one of this turn, so none is taken for broken off.
            const QJsonValue steps = input.value("initialNumSteps"_L1);
            read.knownSteps = read.check.expect(Reading::Steps, steps.isDouble(),
                                                u"PreInvocation has no initialNumSteps"_s)
                                  ? steps.toInteger()
                                  : std::numeric_limits<qint64>::max();
        }
        if (number > 0) {
            // The tools before it are over, or go on in the background without saying so.
            event.type = EventType::ToolEnd;
            break;
        }
        if (!ofSession) { // also when it is sent more work after its end
            event.type = EventType::SubagentStart;
            break;
        }
        read.mayGoOnByItself = true;
        setPrompt(read, input.value("lastUserInput"_L1).toString());
        break;
    }
    case EventType::ToolStart:
        event.tool = call.tool;
        if (ofSession)
            read.callStep = input.value("stepIdx"_L1).toInteger(-1);
        if (call.tool == kAntigravityAsks) {
            event.type = EventType::InputRequired;
            event.tool.clear();
            const QJsonArray questions = call.input.value("questions"_L1).toArray();
            event.needs = Needs{.reason = u"question"_s,
                                .message = antigravityQuestion(call),
                                .tool = call.tool,
                                .subagentId = event.subagentId,
                                .options = optionNames(questions.at(0)["options"_L1]),
                                .questions = static_cast<int>(questions.size())};
            read.check.expect(Reading::Question, !event.needs->message.isEmpty(),
                              u"%1 has no questions[0].question"_s.arg(call.tool));
            break;
        }
        event.worryAfter = antigravityPatience(call);
        break;
    case EventType::ToolEnd:
        event.tool = call.tool;
        read.call = call;
        // The turn goes on to its end, and then waits for my review.
        if (const QString review = antigravityReview(call); ofSession && !review.isEmpty())
            read.question = review;
        break;
    case EventType::TurnEnd: {
        const QString reason = input.value("terminationReason"_L1).toString();
        const bool goesOn = !input.value("fullyIdle"_L1).toBool(true);
        if (!ofSession) {
            if (goesOn)
                return std::nullopt; // it has an end of its own later
            event.type = EventType::SubagentEnd;
            read.subagentTranscript = transcript;
            break;
        }
        const QString limit = limitReached(reason);
        if (reason == "ERROR"_L1 || !limit.isEmpty()) {
            event.type = EventType::TurnError;
            if (!limit.isEmpty())
                event.failure = Failure{.reason = limit, .limit = {}, .until = {}};
            break;
        }
        event.stopReason = reason == "USER_CANCELED"_L1 ? kStopCanceled : u"end_turn"_s;
        event.background = goesOn;
        read.titleInNotes = true;
        read.mayGoOnByItself = true;
        read.replyInTranscript = event.stopReason != kStopCanceled;
        break;
    }
    default:
        break;
    }
    return read;
}

} // namespace highraven
