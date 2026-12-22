#include "watcher/SessionProcess.h"

#include "watcher/HandOver.h"

#include <QStringList>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

bool isShell(const QString &program)
{
    static const QStringList shells{u"cmd"_s, u"powershell"_s, u"pwsh"_s, u"sh"_s,  u"bash"_s,
                                    u"zsh"_s, u"dash"_s,       u"ksh"_s,  u"fish"_s};
    return shells.contains(programName(program));
}

// What gets the processes whose parent has ended, on macOS and Linux.
bool isSystem(const HandOver::Process &process)
{
    const QString name = programName(process.program);
    return process.id == 1 || name == "systemd"_L1 || name == "init"_L1 || name == "launchd"_L1;
}

// Whether these programs, the nearest first, are those above one in a terminal: the terminal's own
// program, or only shells up to the desktop. Windows gives a program that was started from there to
// the user's terminal, which is then not above it.
bool areOfTerminal(const QList<HandOver::Process> &above)
{
    static const QStringList terminals{u"windowsterminal"_s, u"openconsole"_s, u"conhost"_s};
    bool onlyShells = true;
    for (const HandOver::Process &process : above) {
        const QString name = programName(process.program);
        if (terminals.contains(name) || (onlyShells && name == "explorer"_L1))
            return true;
        onlyShells = onlyShells && isShell(process.program);
    }
    return false;
}

} // namespace

QString programName(const QString &path)
{
    const qsizetype separator = std::max(path.lastIndexOf(u'/'), path.lastIndexOf(u'\\'));
    QString name = path.mid(separator + 1).toLower();
    if (name.endsWith(".exe"_L1))
        name.chop(4);
    return name;
}

SessionProcess agentProcess(const HandOver &handOver,
                            const std::function<bool(const QString &)> &isAgent,
                            const std::function<bool(const QString &, const QString &)> &isOwn)
{
    using Kind = SessionProcess::Kind;
    const QList<HandOver::Process> &above = handOver.processes;
    for (qsizetype i = 0; i < above.size(); ++i) {
        const HandOver::Process &process = above[i];
        if (isAgent(process.program)) {
            const QString parent =
                i + 1 < above.size() && !isSystem(above[i + 1]) ? above[i + 1].program : QString();
            // In another container nobody here can see it.
            if (handOver.processPlace != processPlace() ||
                (isOwn && !isOwn(process.program, parent)))
                return {.kind = Kind::None};
            return {.kind = Kind::Known,
                    .process = {process.id, process.started, handOver.processPlace},
                    .inTerminal = areOfTerminal(above.sliced(i + 1))};
        }
        if (isSystem(process))
            break; // the rest is gone
        if (!isShell(process.program))
            return {.kind = Kind::None};
    }
    return {};
}

} // namespace highraven
