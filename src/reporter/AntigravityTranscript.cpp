#include "reporter/AntigravityTranscript.h"

#include <QJsonArray>
#include <QJsonDocument>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// A reply of the model, whole or broken off. Its number is that of the step.
const QByteArray kReply = QByteArrayLiteral("\"PLANNER_RESPONSE\"");

void addLine(const QByteArray &line, TranscriptKind, TranscriptRead &read)
{
    if (!line.contains(kReply))
        return;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const QString status = object.value("status"_L1).toString();
    if (object.value("type"_L1) != "PLANNER_RESPONSE"_L1 || status == "RUNNING"_L1)
        return;
    if (!read.check.expect(Reading::Steps,
                           object.value("step_index"_L1).isDouble() &&
                               object.value("status"_L1).isString(),
                           u"a reply in the transcript has no step_index or status"_s))
        return;
    const QString number = QString::number(object.value("step_index"_L1).toInteger(-1));
    if (number == read.position.lastReply)
        return;
    read.position.lastReply = number;
    // Its input does not hold the part that came from the cache.
    TokenUse use;
    use.input = object.value("input_tokens"_L1).toInteger();
    use.cacheRead = object.value("cache_read_tokens"_L1).toInteger();
    use.output = object.value("output_tokens"_L1).toInteger();
    read.use += use;
    if (status == "DONE"_L1)
        read.check.expect(Reading::Tokens,
                          object.value("input_tokens"_L1).isDouble() &&
                              object.value("output_tokens"_L1).isDouble(),
                          u"a reply in the transcript does not say its tokens"_s);
    if (use.context() > 0)
        read.context = use.context();
    read.model = object.value("model"_L1).toString();
    read.anyReply = true;
    // With a tool to call, the turn goes on.
    const bool isLast = object.value("tool_calls"_L1).toArray().isEmpty() && status == "DONE"_L1;
    read.reply = isLast ? object.value("content"_L1).toString() : QString();
}

std::optional<TranscriptStep> stepOf(const QByteArray &line)
{
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const qint64 number = object.value("step_index"_L1).toInteger(-1);
    if (number < 0)
        return std::nullopt;
    using End = TranscriptStep::End;
    const QString status = object.value("status"_L1).toString();
    return TranscriptStep{number, status == "CANCELED"_L1 ? End::BrokenOff
                                  : status == "ERROR"_L1  ? End::Failed
                                                          : End::Other};
}

} // namespace

const TranscriptFormat &antigravityTranscript()
{
    static const TranscriptFormat format{.marks = {kReply}, .addLine = addLine, .stepOf = stepOf};
    return format;
}

} // namespace highraven
