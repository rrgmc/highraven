#include "ui/sessions/TerminalShower.h"

#include "platform/channel/Foreground.h"
#include "platform/core/Programs.h"
#include "platform/terminal/Terminal.h"
#include "ui/data/CollectorData.h"

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

TerminalShower::TerminalShower(const AppPaths &paths, CollectorData &data, QObject *parent)
    : QObject(parent), m_paths(paths), m_data(data)
{
    connect(&data, &CollectorData::terminalWanted, this, &TerminalShower::show);
    connect(&m_command, &ChildProcess::finished, this, &TerminalShower::finished);
}

void TerminalShower::show(const QString &session)
{
    const SessionPointer known = m_data.find(session);
    // One at a time: a second click while the first is under way means the same.
    if (!known || m_command.isRunning())
        return;
    m_session = session;
    const QString &agent = known->session.agent;
    ChildCommand command;
    command.program = programFile(u"highraven-collector"_s);
    command.arguments = m_paths.arguments()
                        << u"terminal"_s << u"--agent"_s << agent << u"--session"_s
                        << session.mid(agent.size() + 1); // "claude:..."
    command.limit = 10s;
    m_command.start(command);
    // The user has just clicked in this program, so it may pass that on.
    allowForeground(m_command.processId());
}

void TerminalShower::finished(const ChildResult &result)
{
    if (result.succeeded())
        return;
    QString why = QString::fromUtf8(result.errorOutput).trimmed();
    if (const QString name = u"highraven-collector: "_s; why.startsWith(name))
        why.remove(0, name.size());
    if (why.isEmpty())
        why = tr("no answer in time");
    const bool isInFront =
        result.end == ChildResult::End::Exited && result.exitCode == kExitOnlyWindow;
    emit m_data.terminalAnswered(
        m_session,
        isInFront
            ? tr("The terminal is in front, maybe with another tab than the session's: %1").arg(why)
            : tr("The session's terminal cannot be shown: %1").arg(why));
}

} // namespace highraven
