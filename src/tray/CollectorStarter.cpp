#include "tray/CollectorStarter.h"

#include "platform/channel/Channel.h"
#include "platform/channel/ProgramChannel.h"
#include "platform/channel/StopProgram.h"
#include "platform/core/ProcessWatch.h"
#include "platform/core/Programs.h"
#include "platform/core/SessionVariables.h"
#include "tray/CollectorProcess.h"

#include <QDeadlineTimer>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QPointer>
#include <QProcess>
#include <QThread>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

constexpr auto kAnswerTime = 3s;
// Only while many others ask it too: this one waits for it in the thread of the windows.
constexpr auto kConnectTime = 200ms;
// One that was found and has not answered yet is looked at less often: trying its lock waits.
constexpr auto kFoundLookEvery = 1s;
// Between two requests to stop, to one that does not listen yet.
constexpr auto kAskAgainAfter = 50ms;
constexpr qsizetype kKeptOutput = 4096;
constexpr qsizetype kLongestReason = 300;

const QString kProgram = u"highraven-collector"_s;

qint64 secondsOf(std::chrono::milliseconds time)
{
    return std::chrono::duration_cast<std::chrono::seconds>(time).count();
}

std::chrono::milliseconds left(const QDeadlineTimer &deadline)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        deadline.remainingTimeAsDuration());
}

// Blocks until the collector has said yes to {"do": "stop"}, or the deadline, or `hasEnded`. One
// that starts has its lock, and its database open, before it listens, so it is asked again until it
// does: ended the hard way, it would leave its database to be tidied at the next start.
bool askToStop(const AppPaths &paths, const QDeadlineTimer &deadline,
               const std::function<bool()> &hasEnded)
{
    while (!deadline.hasExpired() && !hasEnded()) {
        const auto answer =
            askProgram(paths, App::Collector, {{"do"_L1, "stop"_L1}},
                       std::min<std::chrono::milliseconds>(kAnswerTime, left(deadline)));
        if (answer && answer->value("ok"_L1).toBool())
            return true;
        QThread::sleep(std::min<std::chrono::milliseconds>(kAskAgainAfter, left(deadline)));
    }
    return false;
}

// The last line that the collector wrote to stderr, without its name in front.
QString lastLine(const QByteArray &output, const QString &program)
{
    const QString name = QFileInfo(program).completeBaseName() + u": "_s;
    const QList<QByteArray> lines = output.split('\n');
    for (auto line = lines.crbegin(); line != lines.crend(); ++line) {
        QString text = QString::fromUtf8(*line).trimmed();
        if (text.isEmpty())
            continue;
        if (text.startsWith(name))
            text.remove(0, name.size());
        return text.left(kLongestReason);
    }
    return {};
}

// One request on the collector's channel, as askProgram() makes it, but without blocking. The
// answer comes later, once, and is nothing when there is none in time. It deletes itself.
class Request : public QObject
{
public:
    using Answer = std::function<void(const std::optional<QJsonObject> &)>;

    Request(const AppPaths &paths, const QJsonObject &request, Answer answer, QObject *parent)
        : QObject(parent),
          m_answer(std::move(answer)),
          m_line(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n')
    {
        m_limit.setSingleShot(true);
        m_limit.callOnTimeout(this, [this] { end(std::nullopt); });
        m_limit.start(kAnswerTime);
        // Later, so that no answer comes from inside the constructor.
        QTimer::singleShot(0, this, [this, paths] { connectTo(paths); });
    }
    // Deleted with its parent before the answer: the socket, closed as it goes, says so after the
    // timer has gone, and the parent is going too. Nothing is told then.
    ~Request() override
    {
        m_socket.disconnect(this);
        m_answer = nullptr;
    }

private:
    void connectTo(const AppPaths &paths)
    {
        if (!connectToProgram(m_socket, paths, App::Collector, kConnectTime)) {
            end(std::nullopt);
            return;
        }
        connect(&m_socket, &QLocalSocket::readyRead, this, &Request::read);
        // The answer may be waiting to be read.
        connect(&m_socket, &QLocalSocket::disconnected, this, [this] {
            read();
            end(std::nullopt);
        });
        connect(&m_socket, &QLocalSocket::errorOccurred, this, [this] {
            read();
            end(std::nullopt);
        });
        m_socket.write(m_line);
    }

    void read()
    {
        if (!m_answer)
            return;
        if (!m_socket.canReadLine()) {
            if (m_socket.bytesAvailable() > kLongestAnswer)
                end(std::nullopt);
            return;
        }
        const QJsonDocument answer = QJsonDocument::fromJson(m_socket.readLine());
        end(answer.isObject() ? std::optional(answer.object()) : std::nullopt);
    }

    void end(const std::optional<QJsonObject> &answer)
    {
        if (!m_answer)
            return;
        const Answer call = std::exchange(m_answer, nullptr);
        m_limit.stop();
        deleteLater();
        call(answer);
    }

    Answer m_answer;
    const QByteArray m_line;
    QLocalSocket m_socket;
    QTimer m_limit;
};

} // namespace

CollectorStarter::CollectorStarter(const AppPaths &paths, Options options, QObject *parent)
    : QObject(parent), m_paths(paths), m_options(std::move(options))
{
    m_look.callOnTimeout(this, &CollectorStarter::look);
    for (QTimer *timer : {&m_retry, &m_startLimit, &m_stopLimit})
        timer->setSingleShot(true);
    m_retry.callOnTimeout(this, &CollectorStarter::begin);
    m_startLimit.callOnTimeout(this, [this] {
        if (m_state != State::Starting || !m_process)
            return;
        m_endedBecause = u"it did not answer within %1 s"_s.arg(secondsOf(m_options.startLimit));
        m_process->kill(); // its end follows
    });
    m_stopLimit.callOnTimeout(this, [this] {
        if (!m_stopping)
            return;
        const QString late = u"it did not stop within %1 s"_s.arg(secondsOf(m_options.stopLimit));
        if (!m_process) {
            finishStop(late);
            return;
        }
        m_endedBecause = late + u", and was ended"_s;
        m_process->kill(); // its end follows
    });
}

CollectorStarter::~CollectorStarter()
{
    endLaunched(m_options.stopLimit);
}

bool CollectorStarter::stopNow(std::chrono::milliseconds limit)
{
    const QDeadlineTimer deadline(limit);
    const bool wasFound = m_state == State::Found;
    next();
    for (QTimer *timer : {&m_look, &m_retry, &m_startLimit, &m_stopLimit})
        timer->stop();
    if (m_watched && m_watch)
        m_watch->forget(*m_watched);
    m_watched.reset();
    bool stopped = endLaunched(limit);
    dropProcess();
    if (wasFound) {
        askToStop(m_paths, deadline, [this] { return !isProgramRunning(m_paths, App::Collector); });
        // It ends without a word to this process, and its lock says so first.
        while (!(stopped = !isProgramRunning(m_paths, App::Collector)) && !deadline.hasExpired())
            QThread::msleep(20);
    }
    m_stopping = false;
    m_stopTaken = false;
    m_processId = 0;
    m_status = {};
    m_reason.clear();
    m_pause = 0ms;
    set(State::Off);
    return stopped;
}

// Ended the hard way at once, as QProcess would, it could leave its database unfinished.
bool CollectorStarter::endLaunched(std::chrono::milliseconds limit)
{
    if (!m_process)
        return true;
    m_process->disconnect(this);
    if (m_process->state() == QProcess::NotRunning)
        return true;
    const QDeadlineTimer deadline(limit);
    // waitForFinished() is false once it has seen the end.
    const auto hasEnded = [this] {
        return m_process->state() == QProcess::NotRunning || m_process->waitForFinished(0);
    };
    askToStop(m_paths, deadline, hasEnded);
    if (hasEnded() || m_process->waitForFinished(int(left(deadline).count())))
        return true;
    m_process->kill();
    return m_process->waitForFinished(int(std::chrono::milliseconds(kAnswerTime).count()));
}

void CollectorStarter::start()
{
    if (m_state != State::Off || m_stopping)
        return;
    m_failures = 0;
    m_lastFailure.invalidate();
    begin();
}

void CollectorStarter::stop()
{
    if (m_stopping)
        return;
    next();
    m_retry.stop();
    m_startLimit.stop();
    if (!m_process && m_state != State::Found) {
        m_look.stop();
        m_reason.clear();
        m_pause = 0ms;
        set(State::Off);
        QTimer::singleShot(0, this, [this] { emit stopped(QString()); });
        return;
    }
    m_stopping = true;
    m_stopTaken = false;
    m_stopLimit.start(m_options.stopLimit);
    m_look.setInterval(m_options.lookEvery);
    m_look.start();
    QTimer::singleShot(0, this, &CollectorStarter::look);
    emit changed();
}

void CollectorStarter::refresh()
{
    if (!m_stopping && (m_state == State::Running || m_state == State::Found))
        askStatus();
}

std::optional<int> CollectorStarter::otherMachines() const
{
    const QJsonValue count = m_status.value("other_machines"_L1);
    if (!count.isDouble())
        return std::nullopt;
    return count.toInt();
}

void CollectorStarter::begin()
{
    next();
    m_reason.clear();
    m_pause = 0ms;
    m_status = {};
    m_processId = 0;
    if (hasService()) {
        m_look.stop();
        set(State::Service);
        return;
    }
    if (isProgramRunning(m_paths, App::Collector)) {
        find();
        return;
    }
    launch();
}

void CollectorStarter::launch()
{
    m_errorOutput.clear();
    m_answered = false;
    m_endedBecause.clear();
    m_process = new QProcess(this);
    m_process->setProgram(m_options.program.isEmpty() ? programFile(kProgram) : m_options.program);
    m_process->setArguments(m_paths.arguments() << u"run"_s << u"storing"_s);
    m_process->setProcessEnvironment(environmentWithoutSession());
    m_process->setStandardInputFile(QProcess::nullDevice());
    m_process->setStandardOutputFile(QProcess::nullDevice());
    prepareCollectorProcess(*m_process);

    const QPointer<QProcess> process = m_process;
    connect(m_process, &QProcess::readyReadStandardError, this, [this, process] {
        m_errorOutput += process->readAllStandardError();
        if (m_errorOutput.size() > kKeptOutput)
            m_errorOutput = m_errorOutput.last(kKeptOutput);
    });
    connect(m_process, &QProcess::finished, this,
            [this, process](int code, QProcess::ExitStatus status) {
                if (process != m_process)
                    return;
                m_errorOutput += process->readAllStandardError();
                launchedEnded(status == QProcess::CrashExit ? u"it crashed"_s
                              : code == 0                   ? u"it ended"_s
                                                            : u"it ended with code %1"_s.arg(code));
            });
    // Queued: it can come from inside start().
    connect(
        m_process, &QProcess::errorOccurred, this,
        [this, process](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart || !process || process != m_process)
                return;
            launchedEnded(u"cannot start %1: %2"_s.arg(QDir::toNativeSeparators(process->program()),
                                                       process->errorString()));
        },
        Qt::QueuedConnection);

    m_process->start();
    set(State::Starting);
    m_startLimit.start(m_options.startLimit);
    m_look.setInterval(m_options.lookEvery);
    m_look.start();
}

void CollectorStarter::find()
{
    next();
    m_processId = 0;
    m_watched.reset();
    m_status = {};
    set(State::Found);
    m_look.setInterval(std::max<std::chrono::milliseconds>(m_options.lookEvery, kFoundLookEvery));
    m_look.start();
    askStatus();
}

void CollectorStarter::look()
{
    if (m_stopping) {
        if (!m_stopTaken && !m_asking) {
            ask({{"do"_L1, "stop"_L1}}, [this](const std::optional<QJsonObject> &answer) {
                m_stopTaken = answer && answer->value("ok"_L1).toBool();
            });
        }
        // One that was found ends without a word to this process, and its lock says so first.
        if (!m_process && (m_stopTaken || !m_watched) && !isProgramRunning(m_paths, App::Collector))
            finishStop(QString());
        return;
    }
    if (m_state == State::Starting || (m_state == State::Found && !m_watched))
        askStatus();
}

void CollectorStarter::askStatus()
{
    if (m_asking)
        return;
    ask({{"do"_L1, "status"_L1}}, [this](const std::optional<QJsonObject> &answer) {
        if (answer && answer->value("ok"_L1).toBool()) {
            answered(*answer);
            return;
        }
        if (m_state == State::Found && !m_watched && !isProgramRunning(m_paths, App::Collector))
            foundEnded();
    });
}

void CollectorStarter::answered(const QJsonObject &status)
{
    if (m_stopping)
        return;
    const qint64 id = status.value("pid"_L1).toInteger();
    switch (m_state) {
    case State::Starting:
        // Another one's, which has the lock: ours says so, and ends.
        if (!m_process || id != m_process->processId())
            return;
        m_answered = true;
        m_startLimit.stop();
        m_look.stop();
        m_processId = id;
        m_status = status;
        set(State::Running);
        return;
    case State::Running:
        m_status = status;
        emit changed();
        return;
    case State::Found:
        m_status = status;
        if (!m_watched)
            watch(id);
        emit changed();
        return;
    case State::Off:
    case State::Waiting:
    case State::Service:
        return;
    }
}

void CollectorStarter::watch(qint64 processId)
{
    const ProcessLook seen = lookAtProcess(processId);
    m_processId = processId;
    if (seen.state != ProcessState::Running)
        return; // its lock tells of its end
    m_look.stop();
    m_watched = ProcessIdentity{processId, seen.started, processPlace()};
    if (!m_watch) {
        m_watch = systemProcessWatch();
        connect(m_watch.get(), &ProcessWatch::ended, this,
                [this](const ProcessIdentity &process, const QDateTime &) {
                    if (!m_watched || process != *m_watched)
                        return;
                    m_watched.reset();
                    if (m_stopping)
                        finishStop(QString());
                    else
                        foundEnded();
                });
    }
    m_watch->watch(*m_watched);
}

void CollectorStarter::launchedEnded(const QString &how)
{
    if (!m_process)
        return;
    const QString endedBecause = m_endedBecause;
    const QString said = lastLine(m_errorOutput, m_process->program());
    const bool answered = m_answered;
    dropProcess();
    if (m_stopping) {
        finishStop(endedBecause);
        return;
    }
    next();
    // Another one has the lock: ours said that it runs already, or one started itself again.
    if (isProgramRunning(m_paths, App::Collector)) {
        find();
        return;
    }
    if (!endedBecause.isEmpty())
        failed(endedBecause);
    else
        failed(!answered && !said.isEmpty() ? said : how); // why it could not start
}

void CollectorStarter::foundEnded()
{
    if (m_watched && m_watch)
        m_watch->forget(*m_watched);
    m_watched.reset();
    next();
    if (isProgramRunning(m_paths, App::Collector)) {
        find();
        return;
    }
    failed(u"it ended"_s);
}

void CollectorStarter::failed(const QString &reason)
{
    next();
    m_look.stop();
    m_startLimit.stop();
    // As the Windows service: the pauses begin anew after a calm day.
    if (m_lastFailure.isValid() && m_lastFailure.durationElapsed() >= m_options.calm)
        m_failures = 0;
    const std::vector<std::chrono::milliseconds> &pauses = m_options.pauses;
    m_pause = pauses.empty()
                  ? 0ms
                  : pauses.at(std::min(static_cast<std::size_t>(m_failures), pauses.size() - 1));
    ++m_failures;
    m_lastFailure.start();
    m_reason = reason;
    m_status = {};
    m_processId = 0;
    set(State::Waiting);
    m_retry.start(m_pause);
}

void CollectorStarter::finishStop(const QString &error)
{
    next();
    m_stopping = false;
    m_stopTaken = false;
    m_look.stop();
    m_stopLimit.stop();
    m_startLimit.stop();
    m_retry.stop();
    if (m_watched && m_watch)
        m_watch->forget(*m_watched);
    m_watched.reset();
    dropProcess();
    m_processId = 0;
    m_status = {};
    m_reason.clear();
    m_pause = 0ms;
    set(State::Off);
    emit stopped(error);
}

void CollectorStarter::dropProcess()
{
    if (!m_process)
        return;
    m_process->disconnect(this);
    m_process->deleteLater();
    m_process = nullptr;
}

void CollectorStarter::next()
{
    ++m_generation;
    m_asking = false;
}

void CollectorStarter::set(State state)
{
    m_state = state;
    emit changed();
}

void CollectorStarter::ask(const QJsonObject &request,
                           std::function<void(const std::optional<QJsonObject> &)> answer)
{
    m_asking = true;
    new Request(
        m_paths, request,
        [this, generation = m_generation,
         answer = std::move(answer)](const std::optional<QJsonObject> &said) {
            if (generation != m_generation)
                return; // about what was before
            m_asking = false;
            answer(said);
        },
        this);
}

bool CollectorStarter::hasService() const
{
    return m_options.hasService ? m_options.hasService() : hasCollectorService(m_paths);
}

} // namespace highraven
