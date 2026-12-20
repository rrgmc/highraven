#pragma once

#include "HookEvents.h"
#include "platform/core/AppPaths.h"
#include "protocol/Event.h"
#include "reporter/AccountIds.h"
#include "reporter/EventSink.h"
#include "reporter/ReporterConfig.h"
#include "reporter/SessionCache.h"

#include <QDir>
#include <QFile>
#include <QList>
#include <QTemporaryDir>

namespace highraven::testing
{

// Keeps what would be sent.
class RecordingEventSink : public EventSink
{
public:
    bool send(const Event &event) override
    {
        if (isFull) {
            ++refused;
            return false;
        }
        events.append(event);
        return true;
    }

    // "turn.start tool.end", of one session.
    QString types(const QString &session = QStringLiteral("s1")) const
    {
        QStringList types;
        for (const Event &event : events) {
            if (event.sessionId == session)
                types.append(toText(event.type));
        }
        return types.join(QLatin1Char(' '));
    }

    QList<Event> events;
    bool isFull = false;
    int refused = 0; // while it was full
};

// What the work on events needs, in a folder of its own.
struct QueueFixture {
    QueueFixture()
        : paths(folder.filePath(QStringLiteral("data"))),
          cache(paths),
          accounts(paths, config, {.mayLookForClaude = false})
    {
        config.machine = QStringLiteral("laptop");
        cache.load(QDateTime::currentDateTimeUtc(), nullptr);
    }

    QString at(const QString &path) const { return folder.filePath(path); }
    void write(const QString &path, const QByteArray &text,
               QIODevice::OpenMode mode = QIODevice::WriteOnly) const
    {
        QFile file(at(path));
        QDir().mkpath(QFileInfo(file).path());
        if (!file.open(mode) || file.write(text) != text.size())
            qFatal("cannot write %s", qPrintable(path));
    }

    QTemporaryDir folder;
    AppPaths paths;
    ReporterConfig config;
    SessionCache cache;
    RecordingEventSink sink;
    AccountIds accounts; // without a Claude Code to ask, so that a folder stands for its account
};

} // namespace highraven::testing
