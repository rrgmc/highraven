#include "platform/channel/AutostartCommand.h"

#include "platform/channel/ProgramChannel.h"
#include "platform/core/Console.h"
#include "platform/core/StartOptions.h"

#include <QtEnvironmentVariables>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// launchd can take some seconds to let go of a program.
constexpr auto kAnswerTime = 15s;

QString sentence(const QString &state)
{
    if (state == "on"_L1)
        return u"on: it starts when you sign in"_s;
    if (state == "other"_L1)
        return u"another copy of it starts when you sign in; \"on\" puts this one in its place"_s;
    if (state == "refused"_L1)
        return u"turned off in the system's settings; \"on\" turns it on again"_s;
    return u"off"_s;
}

} // namespace

QJsonObject answerAutostart(const QJsonObject &request, Autostart *autostart)
{
    if (!autostart)
        return {{"ok"_L1, false}, {"error"_L1, u"a test copy does not start at logon"_s}};
    if (const QString set = request.value("set"_L1).toString(); !set.isEmpty()) {
        QString error;
        if (!autostart->setOn(set == "on"_L1, &error))
            return {{"ok"_L1, false}, {"error"_L1, error}};
    }
    return {{"ok"_L1, true}, {"state"_L1, toText(autostart->state())}};
}

int runAutostartCommand(const QString &program, const AppPaths &paths, App app,
                        const QStringList &arguments, Autostart *autostart)
{
    const QString wish = arguments.value(1);
    if (arguments.size() != 2 || (wish != "on"_L1 && wish != "off"_L1 && wish != "status"_L1))
        return wrongUsage(program, u"say on, off or status"_s, u"autostart on|off|status"_s);
    QJsonObject request{{"do"_L1, "autostart"_L1}};
    if (wish != "status"_L1)
        request.insert("set"_L1, wish);
    std::optional<QJsonObject> answer;
    if (app != App::Ui)
        answer = askProgram(paths, app, request, kAnswerTime);
    if (!answer) {
#ifdef Q_OS_WIN
        if (autostart && qEnvironmentVariableIsSet("CLAUDECODE")) {
            printErrorLine(program +
                           u": start it first. It does not run, and from inside a session "
                           "the change may not reach Windows"_s);
            return 1;
        }
#endif
        answer = answerAutostart(request, autostart);
    }
    if (!answer->value("ok"_L1).toBool()) {
        printErrorLine(program + u": "_s + answer->value("error"_L1).toString());
        return 1;
    }
    printLine(sentence(answer->value("state"_L1).toString()));
    return 0;
}

} // namespace highraven
