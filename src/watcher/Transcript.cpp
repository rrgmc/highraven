#include "watcher/Transcript.h"

#include "watcher/OutsideFiles.h"

#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr qint64 kPiece = 64 * 1024;
// A reply longer than this is left out.
constexpr qsizetype kMaxLine = 16 * 1024 * 1024;
// What is read for its last line, which is short when the turn was broken off.
constexpr qint64 kEnd = 256 * 1024;
// No transcript is this long. What follows is left for the next time.
constexpr qint64 kMostAtOnce = 1024LL * 1024 * 1024;

bool holdsAnyOf(const QByteArray &text, const QList<QByteArray> &marks)
{
    return std::any_of(marks.begin(), marks.end(),
                       [&text](const QByteArray &mark) { return text.contains(mark); });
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

std::optional<TranscriptRead> readTranscript(const QString &path,
                                             const TranscriptPosition &position,
                                             TranscriptKind kind, const TranscriptFormat &format)
{
    QFile file(path);
    if (!openFile(file, QIODevice::ReadOnly | QIODevice::Unbuffered))
        return std::nullopt;
    TranscriptRead read;
    read.position = position;
    if (file.size() < position.offset) {
        read.restarted = true;
        read.position = {};
        read.position.forkedAt = position.forkedAt;
    }
    if (!file.seek(read.position.offset))
        return std::nullopt;

    QByteArray line;       // what is kept of the line being read
    qint64 size = 0;       // how long that line is so far
    bool skipping = false; // it is long, and says nothing that counts
    for (qint64 left = kMostAtOnce; left > 0; left -= kPiece) {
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
                format.addLine(line, kind, read);
            read.position.offset += size;
            line.clear();
            size = 0;
            skipping = false;
        }
        if (line.size() > kMaxLine ||
            (line.size() >= kPiece && !holdsAnyOf(line.first(kPiece), format.marks))) {
            skipping = true;
            line.clear();
        }
    }
    read.pending = size > 0;
    return read;
}

std::optional<TranscriptEnd> readTranscriptEnd(const QString &path, const TranscriptFormat &format,
                                               const std::optional<TranscriptEnd> &before)
{
    const QFileInfo info(path);
    if (!info.isFile())
        return std::nullopt;
    TranscriptEnd end{.written = info.lastModified(), .size = info.size(), .step = {}};
    if (!format.stepOf || (before && before->size == end.size && before->written == end.written))
        return end;
    QFile file(path);
    if (!openFile(file, QIODevice::ReadOnly | QIODevice::Unbuffered) ||
        !file.seek(std::max<qint64>(end.size - kEnd, 0)))
        return std::nullopt;
    const QByteArray text = file.read(kEnd);
    if (!text.endsWith('\n'))
        return end;
    for (qsizetype behind = text.size(); behind > 0;) {
        const qsizetype start = behind < 2 ? -1 : text.lastIndexOf('\n', behind - 2);
        if (start < 0 && end.size > kEnd)
            break; // the line began before what was read
        end.step = format.stepOf(text.sliced(start + 1, behind - start - 1));
        if (end.step || !format.stepsAreBetweenOthers)
            break;
        behind = start + 1;
    }
    return end;
}

std::optional<TranscriptRead> SessionTokens::read(File &file, const QString &path,
                                                  TranscriptKind kind,
                                                  const TranscriptFormat &format)
{
    const auto found = readTranscript(path, file.position, kind, format);
    if (found) {
        if (found->restarted)
            file.use = {};
        file.use += found->use;
        file.position = found->position;
    }
    return found;
}

std::optional<TranscriptRead> SessionTokens::readSession(const QString &path,
                                                         const TranscriptFormat &format)
{
    const auto found = read(m_session, path, TranscriptKind::Session, format);
    if (found && found->anyReply) {
        m_context = found->context;
        m_model = found->model;
        m_window = found->window;
    }
    if (found && found->reviewed)
        m_reviewed = *found->reviewed;
    if (found && !found->failedTurn.isEmpty())
        m_failedTurn = found->failedTurn;
    if (found && (found->remoteSession || found->restarted))
        m_remoteSession = found->remoteSession.value_or(QString());
    return found;
}

std::optional<TranscriptRead> SessionTokens::readSubagent(const QString &id, const QString &path,
                                                          const TranscriptFormat &format)
{
    File file = m_subagents.value(id);
    const auto found = read(file, path, TranscriptKind::Subagent, format);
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
        QJsonObject json{{QStringLiteral("offset"), file.position.offset},
                         {QStringLiteral("last_reply"), file.position.lastReply},
                         {QStringLiteral("use"), useToJson(file.use)}};
        if (file.position.total)
            json.insert(QStringLiteral("total"), useToJson(*file.position.total));
        if (file.position.forkedAt > 0)
            json.insert(QStringLiteral("forked_at"), file.position.forkedAt);
        return json;
    };
    QJsonObject subagents;
    for (auto file = m_subagents.cbegin(); file != m_subagents.cend(); ++file)
        subagents[file.key()] = fileToJson(*file);
    return {{QStringLiteral("session"), fileToJson(m_session)},
            {QStringLiteral("subagents"), subagents},
            {QStringLiteral("context"), m_context},
            {QStringLiteral("model"), m_model},
            {QStringLiteral("remote_session"), m_remoteSession},
            {QStringLiteral("window"), m_window},
            {QStringLiteral("reviewed"), m_reviewed},
            {QStringLiteral("failed_turn"), m_failedTurn}};
}

SessionTokens SessionTokens::fromJson(const QJsonObject &object)
{
    const auto fileFromJson = [](const QJsonObject &file) {
        File read{.position = {.offset = file[u"offset"].toInteger(),
                               .lastReply = file[u"last_reply"].toString(),
                               .total = {},
                               .forkedAt = file[u"forked_at"].toInteger()},
                  .use = useFromJson(file[u"use"].toObject())};
        if (file[u"total"].isObject())
            read.position.total = useFromJson(file[u"total"].toObject());
        return read;
    };
    SessionTokens tokens;
    tokens.m_session = fileFromJson(object[u"session"].toObject());
    const QJsonObject subagents = object[u"subagents"].toObject();
    for (auto file = subagents.begin(); file != subagents.end(); ++file)
        tokens.m_subagents.insert(file.key(), fileFromJson(file->toObject()));
    tokens.m_context = object[u"context"].toInteger();
    tokens.m_model = object[u"model"].toString();
    tokens.m_remoteSession = object[u"remote_session"].toString();
    tokens.m_window = object[u"window"].toInteger();
    tokens.m_reviewed = object[u"reviewed"].toBool();
    tokens.m_failedTurn = object[u"failed_turn"].toString();
    return tokens;
}

} // namespace highraven
