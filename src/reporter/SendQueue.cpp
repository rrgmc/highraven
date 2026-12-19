#include "reporter/SendQueue.h"

#include "platform/core/PrivateFiles.h"
#include "protocol/Time.h"
#include "reporter/Log.h"

#include <QDir>
#include <QJsonDocument>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Longer than any event can be (protocol/Event.cpp limits each of its parts).
constexpr qint64 kLongestLine = 1024 * 1024;

bool isTooOld(const QJsonObject &event, const QDateTime &now, std::chrono::milliseconds age)
{
    const Time time = timeFromText(event.value("time"_L1).toString());
    return time.time_since_epoch().count() < now.toMSecsSinceEpoch() - age.count();
}

} // namespace

SendQueue::SendQueue(const QString &folder, const Limits &limits)
    : m_folder(folder), m_limits(limits), m_placeFile(folder + u"/sent"_s)
{
}

bool SendQueue::open(QString *error)
{
    if (!ensurePrivateFolder(m_folder, error))
        return false;
    const QStringList names =
        QDir(m_folder).entryList({u"*.jsonl"_s}, QDir::Files, QDir::Name); // the numbers are padded
    for (const QString &name : names) {
        bool isNumber = false;
        Part part{.number = name.chopped(6).toLongLong(&isNumber), .size = 0, .lines = 0};
        QFile file(m_folder + u'/' + name);
        if (!isNumber || fileOf(part.number) != file.fileName())
            continue;
        if (!file.open(QIODevice::ReadOnly)) {
            if (error)
                *error = u"%1: %2"_s.arg(file.fileName(), file.errorString());
            return false;
        }
        part.size = file.size();
        while (true) {
            const QByteArray piece = file.read(256 * 1024);
            if (piece.isEmpty())
                break;
            part.lines += piece.count('\n');
        }
        m_parts.append(part);
    }
    if (!m_placeFile.open(QIODevice::ReadWrite | QIODevice::Unbuffered)) {
        if (error)
            *error = u"%1: %2"_s.arg(m_placeFile.fileName(), m_placeFile.errorString());
        return false;
    }
    if (!makePrivate(m_placeFile.fileName(), error))
        return false;
    readPlace();
    // The last file can end in half a line, so new events go into one of their own.
    return startPart(error);
}

bool SendQueue::append(const QJsonObject &event, QString *error)
{
    if (m_parts.isEmpty() || !m_last.isOpen() || m_parts.last().size >= m_limits.fileBytes) {
        if (!startPart(error))
            return false;
    }
    const QByteArray line = QJsonDocument(event).toJson(QJsonDocument::Compact) + '\n';
    if (const qint64 written = m_last.write(line); written != line.size()) {
        if (error)
            *error = u"%1: %2"_s.arg(m_last.fileName(), m_last.errorString());
        // Half a line may be there. Not to be joined with the next one.
        m_parts.last().size += std::max<qint64>(written, 0);
        m_last.close();
        return false;
    }
    Part &part = m_parts.last();
    part.size += line.size();
    ++part.lines;
    dropTooMany();
    return true;
}

SendQueue::Batch SendQueue::next(qsizetype maxEvents, qint64 maxBytes)
{
    Batch batch;
    batch.end = m_place;
    qint64 size = 0;
    for (const Part &part : std::as_const(m_parts)) {
        if (part.number < m_place.file)
            continue;
        QFile file(fileOf(part.number));
        const qint64 start = part.number == m_place.file ? m_place.offset : 0;
        if (!file.open(QIODevice::ReadOnly) || !file.seek(start)) {
            qCWarning(reporterLog) << "cannot read" << file.fileName() << file.errorString();
            break;
        }
        qint64 lines = part.number == m_place.file ? m_place.lines : 0;
        while (true) {
            const QByteArray line = file.readLine(kLongestLine);
            if (!line.endsWith('\n')) // the end, or what a crash left of a line
                break;
            if (batch.lines > 0 && size + line.size() > maxBytes)
                return batch;
            size += line.size();
            ++batch.lines;
            batch.end = {part.number, file.pos(), ++lines};
            if (const QJsonObject event = QJsonDocument::fromJson(line).object(); !event.isEmpty())
                batch.events.append(event);
            if (batch.events.size() >= maxEvents)
                return batch;
        }
    }
    return batch;
}

void SendQueue::remove(const Batch &batch)
{
    if (batch.end.isAfter(m_place)) // else the limits have dropped it meanwhile
        advance(batch.end);
}

void SendQueue::dropOld(const QDateTime &now)
{
    while (count() > 0) {
        const Batch oldest = next(1, kLongestLine);
        if (oldest.lines == 0 ||
            (!oldest.events.isEmpty() && !isTooOld(oldest.events.first(), now, m_limits.age)))
            return;
        m_dropped += oldest.lines;
        advance(oldest.end);
    }
}

qint64 SendQueue::count() const
{
    qint64 count = -m_place.lines;
    for (const Part &part : m_parts)
        count += part.lines;
    return count;
}

qint64 SendQueue::bytes() const
{
    qint64 bytes = m_parts.isEmpty() ? 0 : -m_place.offset;
    for (const Part &part : m_parts)
        bytes += part.size;
    return std::max<qint64>(bytes, 0);
}

QString SendQueue::fileOf(qint64 number) const
{
    return m_folder + u'/' + QString::number(number).rightJustified(12, u'0') + u".jsonl"_s;
}

bool SendQueue::startPart(QString *error)
{
    const qint64 number = std::max(m_parts.isEmpty() ? 0 : m_parts.last().number, m_place.file) + 1;
    m_last.close();
    m_last.setFileName(fileOf(number));
    // Unbuffered: what was written is the system's, and stays when this process is killed.
    if (!m_last.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered) ||
        !makePrivate(m_last.fileName(), error)) {
        if (error && error->isEmpty())
            *error = u"%1: %2"_s.arg(m_last.fileName(), m_last.errorString());
        m_last.close();
        return false;
    }
    m_parts.append({.number = number, .size = 0, .lines = 0});
    advance(m_place); // past the files that are read to their end
    return true;
}

// Whole files at once, so that a full queue does not write its place with every event.
void SendQueue::dropTooMany()
{
    while (bytes() > m_limits.bytes && m_parts.size() > 1) {
        const qint64 lines = m_parts.first().lines - m_place.lines;
        qCWarning(reporterLog) << "the queue of a collector is full: dropping its" << lines
                               << "oldest events";
        m_dropped += lines;
        removeFirstPart();
        writePlace();
    }
}

void SendQueue::removeFirstPart()
{
    QFile::remove(fileOf(m_parts.first().number));
    m_parts.removeFirst();
    m_place = {.file = m_parts.isEmpty() ? 0 : m_parts.first().number, .offset = 0, .lines = 0};
}

void SendQueue::advance(const Place &place)
{
    while (!m_parts.isEmpty() && m_parts.first().number < place.file)
        removeFirstPart();
    if (!m_parts.isEmpty() && m_parts.first().number == place.file)
        m_place = place;
    // Files that are read to their end, but not the one being written.
    while (m_parts.size() > 1 && m_place.lines >= m_parts.first().lines)
        removeFirstPart();
    writePlace();
}

// "<file> <offset>". Anything else, such as from a crash while it was written, means the start:
// a collector knows the events that it gets again.
void SendQueue::readPlace()
{
    const QList<QByteArray> parts = m_placeFile.read(100).simplified().split(' ');
    const Place place{
        .file = parts.value(0).toLongLong(), .offset = parts.value(1).toLongLong(), .lines = 0};
    while (!m_parts.isEmpty() && m_parts.first().number < place.file)
        removeFirstPart();
    if (m_parts.isEmpty()) {
        m_place = {.file = place.file, .offset = 0, .lines = 0};
        return;
    }
    const Part &first = m_parts.first();
    m_place = {.file = first.number, .offset = 0, .lines = 0};
    if (first.number != place.file || place.offset <= 0 || place.offset > first.size)
        return;
    QFile file(fileOf(first.number));
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QByteArray taken = file.read(place.offset);
    if (!taken.endsWith('\n'))
        return;
    m_place.offset = place.offset;
    m_place.lines = taken.count('\n');
}

void SendQueue::writePlace()
{
    // Always of one size and in one place, so that it needs no other file.
    const QByteArray text = QByteArray::number(m_place.file).rightJustified(20) + ' ' +
                            QByteArray::number(m_place.offset).rightJustified(20) + '\n';
    if (!m_placeFile.seek(0) || m_placeFile.write(text) != text.size())
        qCWarning(reporterLog) << "cannot write" << m_placeFile.fileName()
                               << m_placeFile.errorString();
}

} // namespace highraven
