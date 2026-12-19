#include "support/Program.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QProcessEnvironment>

namespace highraven
{

namespace
{

constexpr int kLimitMs = 30000;

QString programFile(const QString &name)
{
    static const QHash<QString, QString> files{
#include "ProgramFiles.inc"
    };
    return files.value(name);
}

} // namespace

Program::Program(const QString &name, const QStringList &arguments, const QString &home)
{
    m_process.setProgram(programFile(name));
    m_process.setArguments(arguments);
    if (!home.isEmpty()) {
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(QStringLiteral("HOME"), home);
        environment.insert(QStringLiteral("USERPROFILE"), home);
        m_process.setProcessEnvironment(environment);
    }
    prepare();
}

Program::~Program()
{
    if (m_process.state() != QProcess::NotRunning)
        kill();
}

void Program::start()
{
    m_process.start();
}

bool Program::run(const QByteArray &input)
{
    start();
    m_process.write(input);
    m_process.closeWriteChannel();
    return m_process.waitForFinished(kLimitMs) && m_process.exitStatus() == QProcess::NormalExit;
}

bool Program::waitForOutput(const QByteArray &text)
{
    const QDeadlineTimer deadline(kLimitMs);
    while (!output().contains(text)) {
        if (!m_process.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            return output().contains(text);
    }
    return true;
}

bool Program::stop()
{
    return askToStop() && m_process.waitForFinished(kLimitMs);
}

bool Program::kill()
{
    m_process.kill();
    return m_process.waitForFinished(kLimitMs);
}

QByteArray Program::output()
{
    m_output += m_process.readAllStandardOutput();
    return m_output;
}

QByteArray Program::errorOutput()
{
    m_errorOutput += m_process.readAllStandardError();
    return m_errorOutput;
}

} // namespace highraven
