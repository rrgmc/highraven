#include "watcher/Spool.h"

#include "platform/core/AppPaths.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QTimeZone>

#include <algorithm>

namespace highraven
{

namespace
{

constexpr int kTimeDigits = 20;
constexpr int kIdDigits = 32;
constexpr int kAbandonedAfterSeconds = 60;
// An event has an input of 16 MB at most, which can be longer once its text is escaped.
constexpr qint64 kMaxFile = 128 * 1024 * 1024;
constexpr QLatin1StringView kSuffix(".json");
constexpr QLatin1StringView kUnfinished(".tmp");

} // namespace

Spool::Spool(const AppPaths &paths) : m_folder(paths.spoolFolder()) {}

QList<Spool::File> Spool::files() const
{
    QList<File> files;
    for (const auto &entry : QDirListing(m_folder, QDirListing::IteratorFlag::FilesOnly)) {
        QString name = entry.fileName();
        if (name.endsWith(kUnfinished)) {
            const QDateTime written = entry.lastModified(QTimeZone::UTC);
            if (written.secsTo(QDateTime::currentDateTimeUtc()) < kAbandonedAfterSeconds)
                continue;
            name.chop(kUnfinished.size());
        }
        if (name.size() != kTimeDigits + 1 + kIdDigits + kSuffix.size() ||
            name[kTimeDigits] != u'-' || !name.endsWith(kSuffix))
            continue;
        bool ok = false;
        const qint64 time = name.left(kTimeDigits).toLongLong(&ok);
        const QString id = name.mid(kTimeDigits + 1, kIdDigits);
        if (ok && isEventId(id))
            files.append({entry.filePath(), id, time});
    }
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) {
        return a.time != b.time ? a.time < b.time : a.id < b.id;
    });
    return files;
}

std::optional<QByteArray> Spool::read(const File &file)
{
    QFile opened(file.path);
    if (!opened.open(QIODevice::ReadOnly))
        return std::nullopt;
    return opened.read(kMaxFile); // one that is cut is no event, and goes
}

bool Spool::remove(const File &file)
{
    return QFile::remove(file.path) || !QFileInfo::exists(file.path);
}

bool Spool::write(const HandOver &event, QString *error, File *file) const
{
    if (!ensurePrivateFolder(m_folder, error))
        return false;
    const qint64 time = event.at.toMSecsSinceEpoch() * 1000;
    const QString path =
        m_folder +
        QStringLiteral("/%1-%2.json").arg(time, kTimeDigits, 10, QChar(u'0')).arg(event.id);
    if (!writePrivateFile(path, event.toJson(), error))
        return false;
    if (file)
        *file = {path, event.id, time};
    return true;
}

} // namespace highraven
