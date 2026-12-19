#include "platform/core/DetachedStart.h"

#include "platform/core/SessionVariables.h"

#include <QProcess>

namespace highraven
{

// QProcess starts it in a session of its own, where no signal to this one's group reaches it.
bool startDetached(const QString &program, const QStringList &arguments, const QString &folder,
                   QString *error)
{
    QProcess process;
    process.setProgram(program);
    process.setArguments(arguments);
    process.setWorkingDirectory(folder);
    process.setProcessEnvironment(environmentWithoutSession());
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    const bool started = process.startDetached();
    if (!started && error)
        *error = process.errorString();
    return started;
}

} // namespace highraven
