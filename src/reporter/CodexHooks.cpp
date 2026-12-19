#include "reporter/CodexHooks.h"

#include "platform/core/ChildProcess.h"
#include "platform/core/SystemFolders.h"
#include "reporter/AgentProgram.h"
#include "reporter/ShellCommand.h"

#include <highraven/Version.h>

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// It answers in a tenth of a second; its first start after an update takes longer.
constexpr auto kAskTime = 10s;

std::optional<QByteArray> entry(const QStringList &words, const HookedEvent &event, QString *error)
{
    const auto command = codexCommand(words, error);
    if (!command)
        return std::nullopt;
    return R"({"type":"command","command":)" + jsonText(*command) +
           (event.async ? R"(,"async":true})" : "}");
}

QStringList words(const QJsonObject &entry)
{
    const QString command = entry.value("command"_L1).toString();
    const QStringList words = codexWords(command);
    return words.isEmpty() ? splitCommand(command).value(0) : words; // written by hand
}

QByteArray message(const QJsonObject &json)
{
    return QJsonDocument(json).toJson(QJsonDocument::Compact) + '\n';
}

// What `codex app-server` says of the hooks of this folder. Nothing, with a reason, when it cannot
// be asked.
std::optional<QJsonArray> askForHooks(const QString &folder, const QProcessEnvironment &environment,
                                      QString *error)
{
    const QString program = findProgram(codexNames(), codexPlaces(environment), environment);
    if (program.isEmpty()) {
        *error = u"codex was not found"_s;
        return std::nullopt;
    }
    auto command = programCommand(program, {u"app-server"_s}, environment, error);
    if (!command)
        return std::nullopt;
    command->environment = environment;
    const QString native = QDir::toNativeSeparators(folder);
    // Trust belongs to the file's path as Codex writes it, so its usual folder is not named.
    if (QFileInfo(folder) == QFileInfo(homeFolder() + u"/.codex"_s))
        command->environment->remove(u"CODEX_HOME"_s);
    else
        command->environment->insert(u"CODEX_HOME"_s, native);
    const QJsonObject client{{"name"_L1, "highraven"_L1},
                             {"title"_L1, "High Raven"_L1},
                             {"version"_L1, QLatin1StringView(kVersion)}};
    command->input = message({{"id"_L1, 1},
                              {"method"_L1, "initialize"_L1},
                              {"params"_L1, QJsonObject{{"clientInfo"_L1, client}}}}) +
                     message({{"method"_L1, "initialized"_L1}}) +
                     message({{"id"_L1, 2},
                              {"method"_L1, "hooks/list"_L1},
                              {"params"_L1, QJsonObject{{"cwds"_L1, QJsonArray{native}}}}});
    command->inputUntil = R"({"id":2,)"; // it leaves at the end of its input, answered or not
    command->folder = folder;
    command->limit = kAskTime;
    const ChildResult result = runChild(*command);
    const QList<QByteArray> lines = result.output.split('\n');
    for (const QByteArray &line : lines) {
        const QJsonObject answer = QJsonDocument::fromJson(line).object();
        if (answer.value("id"_L1).toInteger() != 2 || !answer.value("result"_L1).isObject())
            continue;
        QJsonArray hooks;
        const QJsonArray folders = answer["result"_L1]["data"_L1].toArray();
        for (const QJsonValue &one : folders) {
            const QJsonArray more = one["hooks"_L1].toArray();
            for (const QJsonValue &hook : more)
                hooks.append(hook);
        }
        return hooks;
    }
    *error = result.end == ChildResult::End::TimedOut ? u"codex took too long to answer"_s
                                                      : u"codex did not answer"_s;
    return std::nullopt;
}

} // namespace

const HooksFormat &codexHooks()
{
    static const HooksFormat format{
        .agent = u"codex"_s,
        .file = u"hooks.json"_s,
        .events = {{u"SessionStart"_s},
                   {u"UserPromptSubmit"_s},
                   {u"PermissionRequest"_s},
                   // A hook holds the session up, so before a tool only where one asks me.
                   {.name = u"PreToolUse"_s, .matcher = u"^request_user_input"_s},
                   {u"PostToolUse"_s},
                   // With every request to the model, and only the ones that failed count.
                   {.name = u"PostModelRequest"_s, .matcher = {}, .async = true},
                   {u"Stop"_s},
                   {u"Interrupt"_s},
                   {u"SubagentStart"_s},
                   {u"SubagentStop"_s},
                   {u"PreCompact"_s},
                   // One second for all of its hooks.
                   {.name = u"SessionEnd"_s, .matcher = {}, .spoolFirst = true}},
        .entry = entry,
        .words = words};
    return format;
}

QString codexTrust(const AgentHooks &hooks, const QProcessEnvironment &environment)
{
    QString error;
    const auto all = askForHooks(hooks.folder(), environment, &error);
    if (!all)
        return u"whether Codex runs them is not known: %1"_s.arg(error);
    int known = 0;
    int skipped = 0;
    int off = 0;
    for (const QJsonValue &hook : *all) {
        if (QFileInfo(hook["sourcePath"_L1].toString()) != QFileInfo(hooks.file()) ||
            !hooks.isOurs(hook.toObject()))
            continue;
        ++known;
        const QString trust = hook["trustStatus"_L1].toString();
        if (trust != "trusted"_L1 && trust != "managed"_L1)
            ++skipped;
        else if (!hook["enabled"_L1].toBool(true))
            ++off;
    }
    if (known == 0)
        return u"Codex does not see them"_s;
    if (skipped > 0)
        return u"Codex skips %1 of %2 until you trust them: type /hooks in Codex, or open Settings > Hooks in its app"_s
            .arg(skipped)
            .arg(known);
    if (off > 0)
        return u"%1 of %2 are turned off in Codex, under /hooks"_s.arg(off).arg(known);
    return {};
}

} // namespace highraven
