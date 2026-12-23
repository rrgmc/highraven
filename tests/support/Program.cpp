#include "support/Program.h"
#include "support/TestGuard.h"
#include "support/TestLimits.h"

#include <QDeadlineTimer>
#include <QHash>
#include <QProcessEnvironment>

#include <algorithm>

namespace highraven
{

namespace
{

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
    testing::guardPrograms(); // before a copy of the environment
    m_process.setProgram(programFile(name));
    // Ended also when the test runs out of time, which leaves no time for this one's destructor.
    QObject::connect(&m_process, &QProcess::started, &m_process, [this] {
        testing::forgetProgram(m_id);
        m_id = m_process.processId();
        testing::endWithTheTest(m_id);
    });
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
    testing::forgetProgram(m_id);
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
    return m_process.waitForFinished(testing::waitLimitMs()) &&
           m_process.exitStatus() == QProcess::NormalExit;
}

bool Program::waitForOutput(const QByteArray &text)
{
    const QDeadlineTimer deadline(testing::waitLimit());
    while (!output().contains(text)) {
        if (!m_process.waitForReadyRead(static_cast<int>(deadline.remainingTime())))
            return output().contains(text);
    }
    return true;
}

// These have time also past the deadline, when a test that failed ends what it started.
bool Program::stop()
{
    return askToStop() && m_process.waitForFinished(std::max(testing::waitLimitMs(), 10000));
}

bool Program::kill()
{
    m_process.kill();
    return m_process.waitForFinished(std::max(testing::waitLimitMs(), 10000));
}

bool Program::crash()
{
    return endAsACrash() && m_process.waitForFinished(std::max(testing::waitLimitMs(), 10000));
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
