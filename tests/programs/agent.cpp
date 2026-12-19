// Stands in for an agent, under its name: runs the hook of its command line once for each line of
// its input, which the hook gets, and says so. It goes on until it is killed, or its input ends.
#include <QCoreApplication>
#include <QProcess>

#include <cstdio>
#include <iostream>
#include <string>

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);
    const QStringList hook = application.arguments().sliced(1);
    for (std::string line; std::getline(std::cin, line);) {
        QProcess process;
        process.start(hook.first(), hook.sliced(1));
        process.write(line.data(), qint64(line.size()));
        process.closeWriteChannel();
        if (!process.waitForFinished(60000) || process.exitCode() != 0)
            return 1;
        std::puts("told");
        std::fflush(stdout);
    }
    return 0;
}
