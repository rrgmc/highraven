#include "platform/core/Console.h"

#include <QFile>

#include <cstdio>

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

} // namespace highraven
