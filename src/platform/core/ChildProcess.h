#pragma once

#include "platform/core/ProcessTree.h"

#include <QObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTimer>

#include <chrono>
#include <optional>

namespace highraven
{

// A program to run to its end, within a limit.
struct ChildCommand {
    QString program;
    QStringList arguments;
    // Windows only: more of the command line, put behind the arguments exactly as it is. For
    // programs that do not read it as the C runtime does, such as cmd.exe.
    QString rawArguments;
    // Where it runs; empty for this program's own folder.
    QString folder;
    // Nothing for this program's own.
    std::optional<QProcessEnvironment> environment;
    // What it reads from stdin, which is then closed.
    QByteArray input;
    // When set, stdin is closed only once the output has this: for a program that leaves at the end
    // of its input, whether it has answered or not.
    QByteArray inputUntil;
    std::chrono::milliseconds limit{10000};
    // What is kept of stdout and of stderr.
    qsizetype outputLimit = 1024 * 1024;
};

struct ChildResult {
    enum class End {
        Exited, // by itself: see exitCode
        Crashed,
        TimedOut,
        Cancelled,
        NotStarted
    };
    End end = End::NotStarted;
    int exitCode = -1;
    QByteArray output;
    QByteArray errorOutput;

    bool succeeded() const { return end == End::Exited && exitCode == 0; }
};

// Runs a command and waits for it, which blocks the thread but runs no other event of it. At the
// limit, and when the program ends, everything it started ends too.
ChildResult runChild(const ChildCommand &command);

// The same without blocking, in a thread with an event loop. One command at a time.
class ChildProcess : public QObject
{
    Q_OBJECT

public:
    explicit ChildProcess(QObject *parent = nullptr);
    // Ends a running command without a word.
    ~ChildProcess() override;

    bool isRunning() const { return m_process != nullptr; }
    qint64 processId() const { return m_process ? m_process->processId() : 0; }
    void start(const ChildCommand &command);
    // Ends a running command; finished() follows.
    void cancel();

signals:
    // Once for each start(), and never from inside it.
    void finished(const highraven::ChildResult &result);

private:
    void end(ChildResult::End reason);
    void finish();

    std::unique_ptr<QProcess> m_process;
    std::unique_ptr<ProcessTree> m_tree;
    QTimer m_limit;
    qsizetype m_outputLimit = 0;
    ChildResult m_result;
    std::optional<ChildResult::End> m_reason; // why it was ended from here
};

} // namespace highraven
