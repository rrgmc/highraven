#include "watcher/CodexTranscript.h"

#include <QJsonDocument>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// What its input tokens hold are also the ones from the cache, and the ones written to it.
TokenUse useOf(const QJsonObject &counts)
{
    TokenUse use;
    use.cacheRead = counts.value("cached_input_tokens"_L1).toInteger();
    use.cacheWrite = counts.value("cache_write_input_tokens"_L1).toInteger();
    use.input = std::max<qint64>(
        counts.value("input_tokens"_L1).toInteger() - use.cacheRead - use.cacheWrite, 0);
    use.output = counts.value("output_tokens"_L1).toInteger();
    return use;
}

// Its counts are of the whole session so far, and the same ones can come twice. Those of a session
// that was forked begin with what the other one had used.
void addCount(const QJsonObject &info, TranscriptRead &read)
{
    const QJsonValue input = info["total_token_usage"_L1]["input_tokens"_L1];
    if (!read.check.expect(Reading::Tokens,
                           input.isDouble() && info.value("last_token_usage"_L1).isObject(),
                           u"a token_count in the transcript has no total and last use"_s))
        return;
    const QJsonObject lastCounts = info.value("last_token_usage"_L1).toObject();
    const TokenUse total = useOf(info.value("total_token_usage"_L1).toObject());
    const TokenUse last = useOf(lastCounts);
    const std::optional<TokenUse> before = read.position.total;
    TokenUse added = last;
    if (before && total.input >= before->input && total.cacheWrite >= before->cacheWrite &&
        total.cacheRead >= before->cacheRead && total.output >= before->output) {
        added = {.input = total.input - before->input,
                 .cacheWrite = total.cacheWrite - before->cacheWrite,
                 .cacheRead = total.cacheRead - before->cacheRead,
                 .output = total.output - before->output};
    }
    read.use += added;
    read.position.total = total;
    // After a compaction there is no reply, only a guess at what is left.
    read.context =
        last.context() > 0 ? last.context() : lastCounts.value("total_tokens"_L1).toInteger();
    read.window = info.value("model_context_window"_L1).toInteger();
    read.anyReply = true;
}

void addLine(const QByteArray &line, TranscriptKind, TranscriptRead &read)
{
    const QList<QByteArray> &marks = codexTranscript().marks;
    if (std::none_of(marks.begin(), marks.end(),
                     [&line](const QByteArray &mark) { return line.contains(mark); }))
        return;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const QString type = object.value("type"_L1).toString();
    const QJsonObject payload = object.value("payload"_L1).toObject();
    if (type == "turn_context"_L1) {
        read.reviewed = payload.value("approvals_reviewer"_L1) == "auto_review"_L1;
        return;
    }
    if (type != "event_msg"_L1)
        return;
    const QString event = payload.value("type"_L1).toString();
    const QJsonValue info = payload.value("info"_L1);
    if (event == "token_count"_L1 && info.isObject())
        addCount(info.toObject(), read);
    else if (event == "token_count"_L1) // null when it has no counts
        read.check.expect(Reading::Tokens, info.isNull(),
                          u"a token_count in the transcript has no info"_s);
    else if (event == "task_complete"_L1 && payload.value("error"_L1).isObject()) {
        read.failedTurn = payload.value("turn_id"_L1).toString();
        if (payload["error"_L1]["codex_error_info"_L1] == "usage_limit_exceeded"_L1)
            read.failure =
                Failure{.reason = QString::fromLatin1(kFailureLimit), .limit = {}, .until = {}};
    }
}

} // namespace

const TranscriptFormat &codexTranscript()
{
    static const TranscriptFormat format{
        .marks = {"\"token_count\"", "\"turn_context\"", "\"task_complete\""}, .addLine = addLine};
    return format;
}

} // namespace highraven
