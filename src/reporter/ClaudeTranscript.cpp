#include "reporter/ClaudeTranscript.h"

#include <QJsonDocument>

namespace highraven
{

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
            read.remoteSession = object[u"bridgeSessionId"].toString();
            return;
        }
    }
    if (!line.contains(kReply))
        return;
    const QJsonObject object = QJsonDocument::fromJson(line).object();
    const QJsonObject message = object[u"message"].toObject();
    if (object[u"type"].toString() != u"assistant" || !message[u"usage"].isObject() ||
        (kind == TranscriptKind::Session && object[u"isSidechain"].toBool()))
        return;
    const QJsonObject usage = message[u"usage"].toObject();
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
