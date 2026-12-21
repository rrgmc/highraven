#pragma once

#include "platform/core/AppPaths.h"
#include "reporter/HandOver.h"
#include "reporter/Intake.h"

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QList>
#include <QProcess>
#include <QTemporaryDir>

#include <memory>
#include <vector>

namespace highraven
{

// A copy of the hook in a folder of its own, and a data folder for it. The hook starts the Reporter
// that is beside it, so the tests decide what that is: nothing, or handover_recorder.
class HookCopy
{
public:
    explicit HookCopy(bool withRecorder = false);

    const AppPaths &paths() const { return m_paths; }
    QString hook() const;
    QStringList arguments(const QStringList &more = {}) const;
    QStringList spoolFiles() const;

private:
    QTemporaryDir m_folder;
    AppPaths m_paths;
};

// The input of event `number`.
QByteArray hookInput(int number, qsizetype padding = 0);

// Hooks that have started and wait for their input, so that all of them can be let go at once.
class HookCrowd
{
public:
    HookCrowd(const HookCopy &copy, int first, int count, qsizetype padding = 0);
    ~HookCrowd();
    // False, with the reason in `why`, when one cannot start.
    bool start(QString *why);
    // Gives each its input. False, with the reason in `why`, when one has ended before: a hook ends
    // by itself 30 s after its start, and under load the start of hundreds can take that long.
    bool release(QString *why);
    // Keeps the event loop going until all have ended, or until `deadline`. False, with the reason
    // in `why`, when one did not end as it must.
    bool wait(QDeadlineTimer deadline, QString *why);

private:
    int m_first;
    qsizetype m_padding;
    QElapsedTimer m_started; // since the start of the first
    std::vector<std::unique_ptr<QProcess>> m_hooks;
};

// Handles every event at once, and keeps it.
struct RecordingSink : HandOverSink {
    Intake *intake = nullptr;
    QList<HandOver> events;

    QList<int> numbers() const;
    void take(const HandOver &event) override;
};

} // namespace highraven
