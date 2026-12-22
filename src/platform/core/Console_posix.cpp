#include "platform/core/Console.h"

#include <QFile>

#include <cstdio>

#include <sys/ioctl.h>
#include <unistd.h>

namespace highraven
{

namespace
{

void print(std::FILE *stream, const QString &line)
{
    const QByteArray bytes = line.toLocal8Bit() + '\n';
    std::fwrite(bytes.constData(), 1, static_cast<std::size_t>(bytes.size()), stream);
    std::fflush(stream);
}

} // namespace

QStringList programArguments(int argc, char *argv[])
{
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments.append(QFile::decodeName(argv[i]));
    return arguments;
}

void printLine(const QString &line)
{
    print(stdout, line);
}

void printErrorLine(const QString &line)
{
    print(stderr, line);
}

std::optional<int> terminalColumns()
{
    const QByteArray kind = qgetenv("TERM");
    if (!::isatty(STDOUT_FILENO) || kind.isEmpty() || kind == "dumb")
        return std::nullopt;
    winsize size{};
    // Some terminals do not say, such as one of `docker exec` at its start.
    if (::ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) != 0 || size.ws_col == 0)
        return 80;
    return size.ws_col;
}

void printTerminalLines(const QStringList &lines)
{
    printLine(lines.join(u'\n'));
}

} // namespace highraven
