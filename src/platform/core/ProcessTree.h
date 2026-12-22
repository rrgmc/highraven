#pragma once

#include <QProcess>

#include <memory>

namespace highraven
{

// Ties everything that a child process starts to it, so that all of it ends together: a job that
// ends its members on Windows, a process group elsewhere, which a program that starts a session of
// its own (setsid) leaves; the rest of a group ends as soon as the child has. On Windows the child
// also gets no console window. Make it before the process starts; the process must outlive it.
class ProcessTree
{
public:
    explicit ProcessTree(QProcess &process);
    // Ends what is left.
    ~ProcessTree();
    Q_DISABLE_COPY_MOVE(ProcessTree)

    // Ends the child, and whatever it started, at once.
    void end();

    // ChildCommand::rawArguments, which only Windows has.
    static void setRawArguments(QProcess &process, const QString &arguments);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
