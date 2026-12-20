#include "reporter/ClaudeTranscript.h"

#include "reporter/ClaudeAdapter.h"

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
    const QJsonObject usage = message[u"usage"].toObject();
    if (!read.check.expect(Reading::Tokens,
                           usage[u"input_tokens"].isDouble() && usage[u"output_tokens"].isDouble(),
                           u"a reply in the transcript has no usage with its tokens"_s))
        return;
    const TokenUse use{
        usage[u"input_tokens"].toInteger(), usage[u"cache_creation_input_tokens"].toInteger(),
        usage[u"cache_read_input_tokens"].toInteger(), usage[u"output_tokens"].toInteger()};
    const QString id = message[u"id"].toString();
    if (id.isEmpty() || id != read.position.lastReply)
        read.use += use;
    read.position.lastReply = id;
    read.context = use.context();
    read.model = message[u"model"].toString();
    read.anyReply = true;
}

} // namespace

const TranscriptFormat &claudeTranscript()
{
    static const TranscriptFormat format{.marks = {kReply}, .addLine = addLine};
    return format;
}

} // namespace highraven
