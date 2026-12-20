#include "reporter/CodexHooks.h"

#include "reporter/CodexServer.h"
#include "reporter/ShellCommand.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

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
    const QJsonArray folders{QDir::toNativeSeparators(hooks.folder())};
    const auto answer =
        askCodex(hooks.folder(), u"hooks/list"_s, {{"cwds"_L1, folders}}, environment, &error);
    if (!answer)
        return u"whether Codex runs them is not known: %1"_s.arg(error);
    QJsonArray all;
    const QJsonArray asked = answer->value("data"_L1).toArray();
    for (const QJsonValue &one : asked) {
        const QJsonArray more = one["hooks"_L1].toArray();
        for (const QJsonValue &hook : more)
            all.append(hook);
    }
    int known = 0;
    int skipped = 0;
    int off = 0;
    for (const QJsonValue &hook : std::as_const(all)) {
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
