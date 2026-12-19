#include "handover/HookCopy.h"

#include "support/Program.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>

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
                     m_folder.filePath(QStringLiteral("highraven-reporter") + kSuffix)))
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

bool HookCrowd::start()
{
    for (const auto &hook : m_hooks)
        hook->start();
    for (const auto &hook : m_hooks) {
        if (!hook->waitForStarted())
            return false;
    }
    return true;
}

void HookCrowd::release()
{
    int number = m_first;
    for (const auto &hook : m_hooks) {
        hook->write(hookInput(number++, m_padding));
        hook->closeWriteChannel();
    }
}

bool HookCrowd::wait()
{
    QElapsedTimer time;
    time.start();
    for (const auto &hook : m_hooks) {
        while (hook->state() != QProcess::NotRunning) {
            if (time.hasExpired(60000))
                return false;
            QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
        }
        if (hook->exitStatus() != QProcess::NormalExit || hook->exitCode() != 0 ||
            !hook->readAllStandardOutput().isEmpty())
            return false;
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
