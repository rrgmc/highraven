#pragma once

#include <QProcess>
#include <QString>
#include <QStringList>

namespace highraven
{

// One of our programs, such as "highraven-collector", in a process of its own. It is ended when
// this goes out of scope.
class Program
{
public:
    // `home` takes the place of the user's home folder; empty keeps the test's own.
    explicit Program(const QString &name, const QStringList &arguments = {},
                     const QString &home = {});
    ~Program();
    Q_DISABLE_COPY_MOVE(Program)

    QProcess &process() { return m_process; }

    void start();
    // Starts, with `input` on stdin, and waits for the end. False when it did not end by itself.
    bool run(const QByteArray &input = {});
    // Waits until stdout holds `text`. False when the program ended without it, or took too long.
    bool waitForOutput(const QByteArray &text);
    // Asks it to stop as a service manager or Ctrl+Break does, and waits for the end.
    bool stop();
    // Ends it the hard way, with SIGKILL or TerminateProcess().
    bool kill();
    // Ends it as a crash does, with SIGABRT or the code of one, as TerminateProcess() does too.
    bool crash();

    QByteArray output();
    QByteArray errorOutput();

private:
    void prepare();     // one per system
    bool askToStop();   // one per system
    bool endAsACrash(); // one per system

    QProcess m_process;
    qint64 m_id = 0; // of the last start
    QByteArray m_output;
    QByteArray m_errorOutput;
};

// Ends a program the hard way that a test caused to run without starting it itself.
bool killProcess(qint64 id);
// Stops such a program in the middle of whatever it does, as a machine's sleep would, and lets it
// go on. Not for one that a Program started: on macOS, when another child ends while one is frozen,
// QProcess never sees the end of the frozen one (Qt 6.10.3).
bool freezeProcess(qint64 id);
bool resumeProcess(qint64 id);

} // namespace highraven
