#include "reporter/Transcript.h"

#include <QFile>
#include <QJsonDocument>

namespace highraven
{

namespace
{

constexpr qint64 kPiece = 64 * 1024;
// A reply longer than this is left out.
constexpr qsizetype kMaxLine = 16 * 1024 * 1024;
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

QJsonObject useToJson(const TokenUse &use)
{
    return {{QStringLiteral("input"), use.input},
            {QStringLiteral("cache_write"), use.cacheWrite},
            {QStringLiteral("cache_read"), use.cacheRead},
            {QStringLiteral("output"), use.output}};
}

TokenUse useFromJson(const QJsonObject &object)
{
    return {object[u"input"].toInteger(), object[u"cache_write"].toInteger(),
            object[u"cache_read"].toInteger(), object[u"output"].toInteger()};
}

} // namespace

TokenUse &TokenUse::operator+=(const TokenUse &other)
{
    input += other.input;
    cacheWrite += other.cacheWrite;
    cacheRead += other.cacheRead;
    output += other.output;
    return *this;
}

std::optional<TranscriptRead>
readTranscript(const QString &path, const TranscriptPosition &position, TranscriptKind kind)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return std::nullopt;
    TranscriptRead read;
    read.position = position;
    if (file.size() < position.offset) {
        read.restarted = true;
        read.position = {};
    }
    if (!file.seek(read.position.offset))
        return std::nullopt;

    QByteArray line;       // what is kept of the line being read
    qint64 size = 0;       // how long that line is so far
    bool skipping = false; // it is long, and not a reply
    while (true) {
        const QByteArray piece = file.read(kPiece);
        if (piece.isEmpty())
            break;
        for (qsizetype start = 0; start < piece.size();) {
            const qsizetype end = piece.indexOf('\n', start);
            const qsizetype length = (end < 0 ? piece.size() : end + 1) - start;
            size += length;
            if (!skipping)
                line.append(piece.constData() + start, length);
            start += length;
            if (end < 0)
                break;
            if (!skipping)
                addLine(line, kind, read);
            read.position.offset += size;
            line.clear();
            size = 0;
            skipping = false;
        }
        if (line.size() > kMaxLine ||
            (line.size() >= kPiece && !line.first(kPiece).contains(kReply))) {
            skipping = true;
            line.clear();
        }
    }
    read.pending = size > 0;
    return read;
}

std::optional<TranscriptRead> SessionTokens::read(File &file, const QString &path,
                                                  TranscriptKind kind)
{
    const auto found = readTranscript(path, file.position, kind);
    if (found) {
        if (found->restarted)
            file.use = {};
        file.use += found->use;
        file.position = found->position;
    }
    return found;
}

std::optional<TranscriptRead> SessionTokens::readSession(const QString &path)
{
    const auto found = read(m_session, path, TranscriptKind::Session);
    if (found && found->anyReply) {
        m_context = found->context;
        m_model = found->model;
    }
    if (found && (found->remoteSession || found->restarted))
        m_remoteSession = found->remoteSession.value_or(QString());
    return found;
}

std::optional<TranscriptRead> SessionTokens::readSubagent(const QString &id, const QString &path)
{
    File file = m_subagents.value(id);
    const auto found = read(file, path, TranscriptKind::Subagent);
    if (found)
        m_subagents.insert(id, file);
    return found;
}

TokenUse SessionTokens::total() const
{
    TokenUse total = m_session.use;
    for (const File &file : m_subagents)
        total += file.use;
    return total;
}

QJsonObject SessionTokens::toJson() const
{
    const auto fileToJson = [](const File &file) {
        return QJsonObject{{QStringLiteral("offset"), file.position.offset},
                           {QStringLiteral("last_reply"), file.position.lastReply},
                           {QStringLiteral("use"), useToJson(file.use)}};
    };
    QJsonObject subagents;
    for (auto file = m_subagents.cbegin(); file != m_subagents.cend(); ++file)
        subagents[file.key()] = fileToJson(*file);
    return {{QStringLiteral("session"), fileToJson(m_session)},
            {QStringLiteral("subagents"), subagents},
            {QStringLiteral("context"), m_context},
            {QStringLiteral("model"), m_model},
            {QStringLiteral("remote_session"), m_remoteSession}};
}

SessionTokens SessionTokens::fromJson(const QJsonObject &object)
{
    const auto fileFromJson = [](const QJsonObject &file) {
        return File{{file[u"offset"].toInteger(), file[u"last_reply"].toString()},
                    useFromJson(file[u"use"].toObject())};
    };
    SessionTokens tokens;
    tokens.m_session = fileFromJson(object[u"session"].toObject());
    const QJsonObject subagents = object[u"subagents"].toObject();
    for (auto file = subagents.begin(); file != subagents.end(); ++file)
        tokens.m_subagents.insert(file.key(), fileFromJson(file->toObject()));
    tokens.m_context = object[u"context"].toInteger();
    tokens.m_model = object[u"model"].toString();
    tokens.m_remoteSession = object[u"remote_session"].toString();
    return tokens;
}

} // namespace highraven
