#include "platform/core/SessionVariables.h"

#include "platform/core/SignInPath.h"

namespace highraven
{

QProcessEnvironment environmentWithoutSession()
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    const QStringList names = environment.keys();
    for (const QString &name : names) {
        const QString upper = name.toUpper(); // a name has no case on Windows
        if (upper.startsWith(QLatin1StringView("CLAUDE")) ||
            upper.startsWith(QLatin1StringView("ANTHROPIC_")) ||
            upper.startsWith(QLatin1StringView("CODEX_")) ||
            upper.startsWith(QLatin1StringView("ANTIGRAVITY_")) ||
            upper == QLatin1StringView("HIGHRAVEN_SUMMARY"))
            environment.remove(name);
    }
    // With what has been installed since this program started (Windows).
    const QString path = withSignInPath(environment.value(QStringLiteral("PATH")));
    if (!path.isEmpty())
        environment.insert(QStringLiteral("PATH"), path);
    return environment;
}

} // namespace highraven
