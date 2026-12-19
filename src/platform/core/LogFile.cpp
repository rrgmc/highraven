#include "platform/core/LogFile.h"

#include "platform/core/PrivateFiles.h"

#include <QDateTime>
#include <QFile>
#include <QMutex>

namespace highraven
{

namespace
{

constexpr qint64 kMaxSize = 1024 * 1024;

QMutex s_mutex;
QFile *s_file = nullptr; // stays to the end: anything can log until then
QtMessageHandler s_next = nullptr;

bool openFile()
{
    const bool isNew = !s_file->exists();
    return s_file->open(QIODevice::Append | QIODevice::Unbuffered) &&
           (!isNew || makePrivate(s_file->fileName()));
}

void handle(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    {
        const QMutexLocker locker(&s_mutex);
        if (s_file->size() > kMaxSize) {
            const QString old = s_file->fileName() + QStringLiteral(".1");
            s_file->close();
            QFile::remove(old);
            QFile::rename(s_file->fileName(), old);
            openFile();
        }
        static const char *const kNames[] = {"debug", "warning", "critical", "fatal", "info"};
        s_file->write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) +
                       QLatin1Char(' ') + QLatin1StringView(type <= QtInfoMsg ? kNames[type] : "") +
                       QStringLiteral(": ") + message + QLatin1Char('\n'))
                          .toUtf8());
    }
    if (s_next)
        s_next(type, context, message);
}

} // namespace

void logToFile(const QString &file)
{
    const QMutexLocker locker(&s_mutex);
    if (s_file)
        return;
    s_file = new QFile(file);
    if (openFile())
        s_next = qInstallMessageHandler(handle);
}

} // namespace highraven
