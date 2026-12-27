#include "watcher/ClaudeTranscript.h"

#include "watcher/ClaudeAdapter.h"
#include "watcher/ProgressText.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Near the start of every reply's line. Lines without it, some of them 200 KB, are not parsed.
const QByteArray kReply = QByteArrayLiteral("\"role\":\"assistant\"");
// Written again and again while Remote Control is on, and once without an ID when it is turned off.
const QByteArray kRemote = QByteArrayLiteral("\"type\":\"bridge-session\"");

// Why a turn failed, from the line that Claude Code writes in place of the reply.
std::optional<Failure> failureOf(const QJsonObject &object)
{
    const QJsonObject limits = object["quotaLimits"_L1].toObject();
    if (object["error"_L1] != "rate_limit"_L1 || limits.isEmpty())
        return claudeFailure(object["error"_L1].toString());
    Failure failure{.reason = QString::fromLatin1(kFailureLimit), .limit = {}, .until = {}};
    const QString type = limits["rateLimitType"_L1].toString();
    if (type == "five_hour"_L1)
        failure.limit = u"five_hours"_s;
    else if (type == "seven_day"_L1)
        failure.limit = u"week"_s;
    else if (type.startsWith("seven_day_"_L1))
        failure.limit = u"model_week"_s;
    if (const qint64 seconds = limits["resetsAt"_L1].toInteger(); seconds > 0)
        failure.until = Time(std::chrono::seconds(seconds));
    return failure;
}

// A fork's transcript begins with the other session's replies, which keep their IDs and times.
bool isCopied(const QJsonObject &reply, const TranscriptPosition &position)
{
    if (position.forkedAt == 0)
        return false;
    const auto written = QDateTime::fromString(reply["timestamp"_L1].toString(), Qt::ISODateWithMs);
    return written.isValid() && written.toMSecsSinceEpoch() < position.forkedAt;
}

void addLine(const QByteArray &line, TranscriptKind kind, TranscriptRead &read)
{
    if (kind == TranscriptKind::Session && line.contains(kRemote)) {
        const QJsonObject object = QJsonDocument::fromJson(line).object();
        if (object[u"type"].toString() == u"bridge-session") {
            const QJsonValue id = object[u"bridgeSessionId"];
            read.remoteSession = id.toString();
            const bool isOff = id.isUndefined() || id.isNull() || (id.isString() && id == ""_L1);
            read.check.expect(Reading::RemoteLink,
                              isOff || !claudeRemoteId(*read.remoteSession).isEmpty(),
                              u"bridgeSessionId in the transcript is not cse_..."_s);
            return;
        }
    }
    if (!line.contains(kReply))
        return;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const QJsonObject message = object[u"message"].toObject();
    if (object[u"type"].toString() != u"assistant" ||
        (kind == TranscriptKind::Session && object[u"isSidechain"].toBool()))
        return;
    if (object[u"isApiErrorMessage"].toBool()) { // no model wrote it
        read.failure = failureOf(object);
        return;
    }
    const QJsonObject usage = message[u"usage"].toObject();
    if (!read.check.expect(Reading::Tokens,
                           usage[u"input_tokens"].isDouble() && usage[u"output_tokens"].isDouble(),
                           u"a reply in the transcript has no usage with its tokens"_s))
        return;
    const TokenUse use{
        usage[u"input_tokens"].toInteger(), usage[u"cache_creation_input_tokens"].toInteger(),
        usage[u"cache_read_input_tokens"].toInteger(), usage[u"output_tokens"].toInteger()};
    const QString id = message[u"id"].toString();
    if ((id.isEmpty() || id != read.position.lastReply) && !isCopied(object, read.position))
        read.use += use;
    read.position.lastReply = id;
    read.context = use.context();
    read.model = message[u"model"].toString();
    read.anyReply = true;
}

// What a line of mine says: its text, or none for the result of a tool.
QString textOf(const QJsonValue &content)
{
    if (content.isString())
        return content.toString();
    const QJsonArray blocks = content.toArray();
    for (const QJsonValue &block : blocks) {
        if (block["type"_L1].toString() == "text"_L1)
            return block["text"_L1].toString();
    }
    return {};
}

// Claude Code writes this as if I had said it, when I press Esc, stop the session in the app or
// decline an approval without a word (docs/claude-code.md, "A turn that is broken off").
bool saysBrokenOff(const QString &text)
{
    return text.startsWith("[Request interrupted by user"_L1) && text.endsWith(u']') &&
           text.size() < 80;
}

std::optional<TranscriptStep> stepOf(const QByteArray &line)
{
    if (!line.contains("\"role\":\""))
        return std::nullopt;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const QString type = object["type"_L1].toString();
    if ((type != "user"_L1 && type != "assistant"_L1) || object["isSidechain"_L1].toBool() ||
        object["isMeta"_L1].toBool())
        return std::nullopt;
    using End = TranscriptStep::End;
    TranscriptStep step;
    step.written = QDateTime::fromString(object["timestamp"_L1].toString(), Qt::ISODateWithMs);
    if (type == "assistant"_L1 || !step.written.isValid())
        return step;
    step.number = step.written.toMSecsSinceEpoch();
    const QString text = textOf(object["message"_L1]["content"_L1]);
    if (saysBrokenOff(text))
        step.end = End::BrokenOff;
    else if (text.startsWith(u'<') && !isClaudesOwnPrompt(text))
        return std::nullopt; // a command of the terminal, such as /model, which begins no turn
    return step;
}

void addMilestone(const QByteArray &line, TranscriptKind /*kind*/, TranscriptRead &read)
{
    if (!line.contains(kReply) || !line.contains(kMilestone.toUtf8()))
        return;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    if (object["type"_L1].toString() != "assistant"_L1 || object["isSidechain"_L1].toBool())
        return;
    const QJsonArray blocks = object["message"_L1]["content"_L1].toArray();
    for (const QJsonValue &block : blocks) {
        if (block["type"_L1].toString() != "text"_L1)
            continue;
        if (const auto milestone = milestoneIn(block["text"_L1].toString()))
            read.milestone = milestone;
    }
}

} // namespace

const TranscriptFormat &claudeTranscript()
{
    static const TranscriptFormat milestones{.marks = {kReply}, .addLine = addMilestone};
    static const TranscriptFormat format{.marks = {kReply},
                                         .addLine = addLine,
                                         .stepOf = stepOf,
                                         .stepsAreBetweenOthers = true,
                                         .milestones = &milestones};
    return format;
}

} // namespace highraven
