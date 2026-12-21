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
QFile *s_file = nullptr; // until stopLoggingToFile(): anything can log until then
QtMessageHandler s_next = nullptr;
bool s_installed = false; // can stay, past stopLoggingToFile(), under a handler put in after it

bool openFile()
{
    const bool isNew = !s_file->exists();
    return s_file->open(QIODevice::Append | QIODevice::Unbuffered) &&
           (!isNew || makePrivate(s_file->fileName()));
}

void handle(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    QtMessageHandler next = nullptr;
    {
        const QMutexLocker locker(&s_mutex);
        next = s_next;
        if (s_file) { // none once stopped, when a handler put in after this one still calls it
            if (s_file->size() > kMaxSize) {
                const QString old = s_file->fileName() + QStringLiteral(".1");
                s_file->close();
                QFile::remove(old);
                QFile::rename(s_file->fileName(), old);
                openFile();
            }
            static const char *const kNames[] = {"debug", "warning", "critical", "fatal", "info"};
            s_file->write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) +
                           QLatin1Char(' ') +
                           QLatin1StringView(type <= QtInfoMsg ? kNames[type] : "") +
                           QStringLiteral(": ") + message + QLatin1Char('\n'))
                              .toUtf8());
        }
    }
    if (next)
        next(type, context, message);
}

} // namespace

bool logToFile(const QString &file)
{
    const QMutexLocker locker(&s_mutex);
    if (s_file)
        return false;
    s_file = new QFile(file);
    if (openFile()) {
        if (!s_installed)
            s_next = qInstallMessageHandler(handle);
        s_installed = true;
        return true;
    }
    delete s_file;
    s_file = nullptr;
    return false;
}

void stopLoggingToFile()
{
    const QMutexLocker locker(&s_mutex);
    if (!s_file)
        return;
    delete s_file; // closes it, so that its folder can go
    s_file = nullptr;
    // Out only when nobody put in a handler after this one: that one calls it, and it passes on.
    const QtMessageHandler current = qInstallMessageHandler(s_next);
    if (current == handle) {
        s_next = nullptr;
        s_installed = false;
    } else {
        qInstallMessageHandler(current);
    }
}

} // namespace highraven
