#include "handover/HookCopy.h"

#include "support/Program.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

#include <algorithm>

namespace highraven
{

namespace
{

#ifdef _WIN32
const QString kSuffix = QStringLiteral(".exe");
#else
const QString kSuffix;
#endif

} // namespace

HookCopy::HookCopy(bool withRecorder) : m_paths(m_folder.filePath(QStringLiteral("data")))
{
    if (!QFile::copy(Program(QStringLiteral("highraven-hook")).process().program(), hook()))
        qFatal("cannot copy the hook");
    if (withRecorder &&
        !QFile::copy(QCoreApplication::applicationDirPath() + QStringLiteral("/handover_recorder") +
                         kSuffix,
                     m_folder.filePath(QStringLiteral("highraven-collector") + kSuffix)))
        qFatal("cannot copy the recorder");
}

QString HookCopy::hook() const
{
    return m_folder.filePath(QStringLiteral("highraven-hook") + kSuffix);
}

QStringList HookCopy::arguments(const QStringList &more) const
{
    return QStringList{QStringLiteral("--agent"), QStringLiteral("claude"),
                       QStringLiteral("--data"), m_folder.filePath(QStringLiteral("data"))} +
           more;
}

QStringList HookCopy::spoolFiles() const
{
    return QDir(m_paths.spoolFolder()).entryList({QStringLiteral("*.json*")}, QDir::Files);
}

QByteArray hookInput(int number, qsizetype padding)
{
    return "{\"session_id\":\"s\",\"number\":" + QByteArray::number(number) + ",\"padding\":\"" +
           QByteArray(padding, 'x') + "\"}";
}

HookCrowd::HookCrowd(const HookCopy &copy, int first, int count, qsizetype padding)
    : m_first(first), m_padding(padding)
{
    for (int i = 0; i < count; ++i) {
        auto hook = std::make_unique<QProcess>();
        hook->setProgram(copy.hook());
        hook->setArguments(copy.arguments());
        m_hooks.push_back(std::move(hook));
    }
}

HookCrowd::~HookCrowd()
{
    for (const auto &hook : m_hooks) {
        if (hook->state() != QProcess::NotRunning)
            hook->kill();
    }
    for (const auto &hook : m_hooks)
        hook->waitForFinished();
}

bool HookCrowd::start(QString *why)
{
    m_started.start();
    for (const auto &hook : m_hooks)
        hook->start();
    for (std::size_t i = 0; i < m_hooks.size(); ++i) {
        if (!m_hooks[i]->waitForStarted()) {
            *why = QStringLiteral("hook %1 of %2 did not start: %3")
                       .arg(static_cast<int>(i) + 1)
                       .arg(static_cast<int>(m_hooks.size()))
                       .arg(m_hooks[i]->errorString());
            return false;
        }
    }
    return true;
}

bool HookCrowd::release(QString *why)
{
    for (std::size_t i = 0; i < m_hooks.size(); ++i) {
        if (m_hooks[i]->state() != QProcess::Running) {
            *why =
                QStringLiteral("hook %1 of %2 ended before its input, which came %3 ms after the "
                               "start of the first")
                    .arg(static_cast<int>(i) + 1)
                    .arg(static_cast<int>(m_hooks.size()))
                    .arg(m_started.elapsed());
            return false;
        }
    }
    int number = m_first;
    for (const auto &hook : m_hooks) {
        hook->write(hookInput(number++, m_padding));
        hook->closeWriteChannel();
    }
    return true;
}

bool HookCrowd::wait(QDeadlineTimer deadline, QString *why)
{
    for (std::size_t i = 0; i < m_hooks.size(); ++i) {
        QProcess &hook = *m_hooks[i];
        while (hook.state() != QProcess::NotRunning) {
            if (deadline.hasExpired()) {
                const auto running =
                    std::count_if(m_hooks.cbegin(), m_hooks.cend(), [](const auto &other) {
                        return other->state() != QProcess::NotRunning;
                    });
                *why = QStringLiteral("%1 of %2 hooks still run at the deadline")
                           .arg(static_cast<int>(running))
                           .arg(static_cast<int>(m_hooks.size()));
                return false;
            }
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
        }
        const QByteArray output = hook.readAllStandardOutput();
        if (hook.exitStatus() != QProcess::NormalExit || hook.exitCode() != 0 ||
            !output.isEmpty()) {
            *why =
                QStringLiteral("hook %1 (event %2) ended with status %3, code %4, output \"%5\", "
                               "errors \"%6\"")
                    .arg(static_cast<int>(i) + 1)
                    .arg(m_first + static_cast<int>(i))
                    .arg(static_cast<int>(hook.exitStatus()))
                    .arg(hook.exitCode())
                    .arg(QString::fromUtf8(output), QString::fromUtf8(hook.readAllStandardError()));
            return false;
        }
    }
    return true;
}

QList<int> RecordingSink::numbers() const
{
    QList<int> numbers;
    for (const HandOver &event : events)
        numbers.append(event.input[QStringLiteral("number")].toInt());
    return numbers;
}

void RecordingSink::take(const HandOver &event)
{
    events.append(event);
    if (intake)
        intake->handled(event.id);
}

} // namespace highraven
