#include "platform/core/StartOptions.h"

#include "platform/core/Console.h"

#include <highraven/Version.h>

namespace highraven
{

StartOptions StartOptions::parse(const QStringList &arguments)
{
    StartOptions options;
    qsizetype i = 1;
    for (; i < arguments.size(); ++i) {
        if (arguments[i] == QLatin1String("--version")) {
            options.version = true;
        } else if (arguments[i] == QLatin1String("--data")) {
            const QString folder = arguments.value(++i);
            if (folder.isEmpty()) {
                // Never go on with the installed copy's data.
                options.error = QStringLiteral("--data needs a folder");
                return options;
            }
            options.dataFolder = folder;
        } else {
            break;
        }
    }
    options.rest = arguments.mid(i);
    return options;
}

std::optional<int> StartOptions::answer(const QString &program, const QString &usage) const
{
    if (!error.isEmpty())
        return wrongUsage(program, error, usage);
    if (version) {
        printLine(QStringLiteral("%1 %2").arg(program, QLatin1String(kVersion)));
        return 0;
    }
    if (usage.isEmpty() && !rest.isEmpty())
        return wrongUsage(program, QStringLiteral("unknown argument: ") + rest.first(), usage);
    return std::nullopt;
}

int wrongUsage(const QString &program, const QString &error, const QString &usage)
{
    printErrorLine(QStringLiteral("%1: %2").arg(program, error));
    printErrorLine(
        QStringLiteral("usage: %1 [--version] [--data <folder>] %2").arg(program, usage).trimmed());
    return 2;
}

} // namespace highraven
