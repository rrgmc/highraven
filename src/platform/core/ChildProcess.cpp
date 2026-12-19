#include "platform/core/ChildProcess.h"

#include <QDeadlineTimer>

namespace highraven
{

namespace
{

void prepare(QProcess &process, const ChildCommand &command)
{
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    if (!command.rawArguments.isEmpty())
        ProcessTree::setRawArguments(process, command.rawArguments);
    process.setWorkingDirectory(command.folder);
    if (command.environment)
        process.setProcessEnvironment(*command.environment);
}

void collect(QProcess &process, ChildResult &result, qsizetype limit)
{
    const auto add = [limit](QByteArray &kept, const QByteArray &more) {
        kept += more.left(limit - kept.size());
    };
    add(result.output, process.readAllStandardOutput());
    add(result.errorOutput, process.readAllStandardError());
}

void readEnd(const QProcess &process, ChildResult &result)
{
    if (process.error() == QProcess::FailedToStart) {
        result.end = ChildResult::End::NotStarted;
    } else if (process.exitStatus() == QProcess::CrashExit) {
        result.end = ChildResult::End::Crashed;
    } else {
        result.end = ChildResult::End::Exited;
        result.exitCode = process.exitCode();
    }
}

// Closes its stdin, unless it is to stay open for now.
void closeInput(QProcess &process, const QByteArray &until, const ChildResult &result)
{
    if (until.isEmpty() || result.output.contains(until))
        process.closeWriteChannel();
}

// How long a program that was ended by force may take to be gone.
constexpr int kEndTime = 5000;

} // namespace

ChildResult runChild(const ChildCommand &command)
{
    ChildResult result;
    QProcess process;
    ProcessTree tree(process);
    prepare(process, command);
    const QDeadlineTimer deadline(command.limit);
    process.start();
    if (!process.waitForStarted(static_cast<int>(deadline.remainingTime())))
        return result;
    process.write(command.input);
    closeInput(process, command.inputUntil, result);
    while (!command.inputUntil.isEmpty() && !result.output.contains(command.inputUntil) &&
           process.state() != QProcess::NotRunning && !deadline.hasExpired()) {
        process.waitForReadyRead(static_cast<int>(deadline.remainingTime()));
        collect(process, result, command.outputLimit);
        closeInput(process, command.inputUntil, result);
    }
    while (process.state() != QProcess::NotRunning && !deadline.hasExpired())
        process.waitForFinished(static_cast<int>(deadline.remainingTime()));
    if (process.state() == QProcess::NotRunning) {
        readEnd(process, result);
    } else {
        tree.end();
        process.waitForFinished(kEndTime);
        result.end = ChildResult::End::TimedOut;
    }
    collect(process, result, command.outputLimit);
    return result;
}

ChildProcess::ChildProcess(QObject *parent) : QObject(parent)
{
    m_limit.setSingleShot(true);
    m_limit.setTimerType(Qt::PreciseTimer); // others may end a child 5% too early
    connect(&m_limit, &QTimer::timeout, this, [this] { end(ChildResult::End::TimedOut); });
}

ChildProcess::~ChildProcess()
{
    if (m_process) {
        m_process->disconnect(this);
        m_tree->end();
        m_process->waitForFinished(kEndTime);
        m_tree.reset();
    }
}

void ChildProcess::start(const ChildCommand &command)
{
    Q_ASSERT(!m_process);
    m_result = {};
    m_reason.reset();
    m_outputLimit = command.outputLimit;
    m_process = std::make_unique<QProcess>();
    m_tree = std::make_unique<ProcessTree>(*m_process);
    prepare(*m_process, command);

    const auto read = [this, until = command.inputUntil] {
        const bool isOpen = !until.isEmpty() && !m_result.output.contains(until);
        collect(*m_process, m_result, m_outputLimit);
        if (isOpen)
            closeInput(*m_process, until, m_result);
    };
    connect(m_process.get(), &QProcess::readyReadStandardOutput, this, read);
    connect(m_process.get(), &QProcess::readyReadStandardError, this, read);
    // Queued, so that the process object is not deleted by its own signal.
    connect(m_process.get(), &QProcess::finished, this, &ChildProcess::finish,
            Qt::QueuedConnection);
    connect(
        m_process.get(), &QProcess::errorOccurred, this,
        [this](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart)
                finish();
        },
        Qt::QueuedConnection);

    m_limit.start(command.limit);
    m_process->start();
    m_process->write(command.input);
    closeInput(*m_process, command.inputUntil, m_result);
}

void ChildProcess::cancel()
{
    end(ChildResult::End::Cancelled);
}

void ChildProcess::end(ChildResult::End reason)
{
    if (!m_process || m_reason)
        return;
    m_reason = reason;
    m_tree->end();
}

void ChildProcess::finish()
{
    if (!m_process)
        return;
    m_limit.stop();
    collect(*m_process, m_result, m_outputLimit);
    readEnd(*m_process, m_result);
    if (m_reason && m_result.end != ChildResult::End::NotStarted)
        m_result.end = *m_reason;
    m_tree.reset();
    m_process.reset();
    emit finished(m_result);
}

} // namespace highraven
