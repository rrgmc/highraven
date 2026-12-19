#include "reporter/AntigravityHooks.h"

#include "reporter/ShellCommand.h"

#include <QFile>
#include <QJsonDocument>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// The agent waits for a hook, and goes on without it after this, in seconds. Its own limit is 30.
const QByteArray kTimeout = QByteArrayLiteral("5");

std::optional<QByteArray> entry(const QStringList &words, const HookedEvent &, QString *error)
{
    const auto command = antigravityCommand(words, error);
    if (!command)
        return std::nullopt;
    return R"({"type":"command","command":)" + jsonText(*command) + R"(,"timeout":)" + kTimeout +
           '}';
}

QStringList words(const QJsonObject &entry)
{
    const QString command = entry.value("command"_L1).toString();
    const QStringList words = antigravityWords(command);
    return words.isEmpty() ? splitCommand(command).value(0) : words; // written by hand
}

} // namespace

const HooksFormat &antigravityHooks()
{
    static const HooksFormat format{
        .agent = u"antigravity"_s,
        .file = u"hooks.json"_s,
        .events = {{.name = u"SessionStart"_s, .flat = true},
                   // Before each call of the model: the first one of a turn begins it, and the
                   // others say that a command goes on in the background.
                   {.name = u"PreInvocation"_s, .flat = true},
                   // Nothing else says that a tool may wait for my approval.
                   {.name = u"PreToolUse"_s, .matcher = u"*"_s},
                   {.name = u"PostToolUse"_s, .matcher = u"*"_s},
                   {.name = u"Stop"_s, .flat = true}},
        .entry = entry,
        .words = words,
        .container = u"highraven"_s,
        .isNamedGroup = true};
    return format;
}

QString antigravityTrust(const AgentHooks &hooks)
{
    QFile file(hooks.file());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QJsonValue group =
        QJsonDocument::fromJson(file.readAll()).object().value(antigravityHooks().container);
    return group["enabled"_L1].toBool(true)
               ? QString()
               : u"they are turned off in Antigravity: type /hooks in agy, or take \"enabled\" out "
                 "of the group \"highraven\" in that file"_s;
}

} // namespace highraven
