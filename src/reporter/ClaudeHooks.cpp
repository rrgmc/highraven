#include "reporter/ClaudeHooks.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "reporter/JsonText.h"
#include "reporter/ShellCommand.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <array>

namespace highraven
{

namespace
{

struct Event {
    const char *name;
    // Claude Code gives the hooks of this event a second and a half for all of them, so this one's
    // is safe before anything else.
    bool spoolFirst = false;
};
constexpr std::array kEvents{
    Event{"SessionStart"},     Event{"UserPromptSubmit"}, Event{"PermissionRequest"},
    Event{"Notification"},     Event{"PostToolUse"},      Event{"Stop"},
    Event{"StopFailure"},      Event{"SubagentStart"},    Event{"SubagentStop"},
    Event{"SessionEnd", true},
};

// How often the file is read again because something else wrote it meanwhile.
constexpr int kTries = 5;

bool isOurProgram(const QString &program)
{
    QString name = program;
    name.replace(u'\\', u'/');
    name = commandName(name.sliced(name.lastIndexOf(u'/') + 1));
    return name == u"highraven-hook";
}

// The --data folder in a hook's arguments, clean, or empty.
QString dataFolderOf(const QStringList &arguments)
{
    const qsizetype option = arguments.indexOf(QStringLiteral("--data"));
    const QString folder = option < 0 ? QString() : arguments.value(option + 1);
    return folder.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(folder));
}

// The arguments of a hook that is ours. Nothing for another.
std::optional<QStringList> ourArguments(const QJsonValue &entry, const QString &dataFolder)
{
    const QString command = entry[u"command"].toString();
    if (command.isEmpty())
        return std::nullopt;
    QString program = command;
    QStringList arguments;
    if (const QJsonValue list = entry[u"args"]; list.isArray()) {
        for (const QJsonValue argument : list.toArray())
            arguments.append(argument.toString());
    } else { // a command line for a shell
        const QList<QStringList> commands = splitCommand(command);
        if (commands.isEmpty())
            return std::nullopt;
        program = commands.first().first();
        arguments = commands.first().sliced(1);
    }
    if (!isOurProgram(program) ||
        dataFolderOf(arguments).compare(dataFolder, Qt::CaseInsensitive) != 0)
        return std::nullopt;
    return arguments;
}

// A member of an object that this program is to read or change. Twice the same name is valid JSON,
// but nobody can tell which one counts. `index` is -1 when there is none.
bool find(const JsonNode &object, const QString &name, qsizetype *index, QString *error)
{
    *index = -1;
    for (qsizetype i = 0; i < object.members.size(); ++i) {
        if (object.members[i].name != name)
            continue;
        if (*index >= 0) {
            *error = QStringLiteral("it has \"%1\" twice").arg(name);
            return false;
        }
        *index = i;
    }
    return true;
}

bool isKind(const JsonNode &node, JsonNode::Kind kind, const QString &name, QString *error)
{
    if (node.kind == kind)
        return true;
    *error = QStringLiteral("its \"%1\" is not %2")
                 .arg(name, kind == JsonNode::Kind::Object ? QStringLiteral("an object")
                                                           : QStringLiteral("a list"));
    return false;
}

// Where one of our entries is, below "hooks".
struct Place {
    qsizetype event = 0;
    qsizetype group = 0;
    qsizetype entry = 0;
    bool everyTool = true; // its group has no matcher that leaves anything out
};

struct Found {
    qsizetype hooks = -1; // the place of "hooks" in the root, or -1
    QList<Place> places;
};

// Looks at the whole file, and refuses one with another shape than Claude Code's.
bool look(const JsonText &json, const QString &dataFolder, Found *found, QString *error)
{
    using Kind = JsonNode::Kind;
    *found = {};
    if (!json.isValid()) {
        *error = QStringLiteral("it is not valid JSON: ") + json.errorString();
        return false;
    }
    if (json.root().kind != Kind::Object) {
        *error = QStringLiteral("it does not hold an object");
        return false;
    }
    const QString hooksName = QStringLiteral("hooks");
    if (!find(json.root(), hooksName, &found->hooks, error))
        return false;
    if (found->hooks < 0)
        return true;
    const JsonNode &hooks = json.root().members[found->hooks].value;
    if (!isKind(hooks, Kind::Object, hooksName, error))
        return false;
    for (qsizetype event = 0; event < hooks.members.size(); ++event) {
        const JsonNode::Member &member = hooks.members[event];
        qsizetype place = 0;
        if (!find(hooks, member.name, &place, error) ||
            !isKind(member.value, Kind::Array, member.name, error))
            return false;
        for (qsizetype group = 0; group < member.value.members.size(); ++group) {
            const JsonNode &groupNode = member.value.members[group].value;
            qsizetype list = 0;
            qsizetype matcher = 0;
            if (!isKind(groupNode, Kind::Object, member.name, error) ||
                !find(groupNode, hooksName, &list, error) ||
                !find(groupNode, QStringLiteral("matcher"), &matcher, error))
                return false;
            if (list < 0)
                continue;
            const JsonNode &entries = groupNode.members[list].value;
            if (!isKind(entries, Kind::Array, hooksName, error))
                return false;
            const QString matches =
                matcher < 0 ? QString() : json.valueOf(groupNode.members[matcher].value).toString();
            for (qsizetype entry = 0; entry < entries.members.size(); ++entry) {
                if (ourArguments(json.valueOf(entries.members[entry].value), dataFolder))
                    found->places.append(
                        {event, group, entry, matches.isEmpty() || matches == u"*"});
            }
        }
    }
    return true;
}

const JsonNode &eventNode(const JsonText &json, const Found &found, const Place &place)
{
    return json.root().members[found.hooks].value.members[place.event].value;
}

// The "hooks" of the group that holds an entry.
const JsonNode &entriesNode(const JsonText &json, const Found &found, const Place &place)
{
    const JsonNode &group = eventNode(json, found, place).members[place.group].value;
    for (const JsonNode::Member &member : group.members) {
        if (member.name == u"hooks")
            return member.value;
    }
    Q_UNREACHABLE();
}

// Takes out one of our entries, then each thing around it that held nothing else.
void removeEntry(JsonText &json, const Found &found, const Place &place)
{
    const JsonNode &hooks = json.root().members[found.hooks].value;
    const JsonNode &event = eventNode(json, found, place);
    const JsonNode &entries = entriesNode(json, found, place);
    if (entries.members.size() > 1)
        json.remove(entries, place.entry);
    else if (event.members.size() > 1)
        json.remove(event, place.group);
    else if (hooks.members.size() > 1)
        json.remove(hooks, place.event);
    else
        json.remove(json.root(), found.hooks);
}

} // namespace

ClaudeHooks::ClaudeHooks(const QString &configFolder, const Setup &setup)
    : m_folder(QDir::cleanPath(configFolder)),
      m_file(m_folder + QStringLiteral("/settings.json")),
      m_setup(setup)
{
    // A link to a file kept elsewhere stays a link.
    if (const QString target = QFileInfo(m_file).canonicalFilePath(); !target.isEmpty())
        m_file = target;
}

// Written by hand for the order of its members, which is the order of Claude Code's own examples.
QByteArray ClaudeHooks::entryFor(bool spoolFirst) const
{
    QStringList arguments{QStringLiteral("--agent"), QStringLiteral("claude")};
    if (!m_setup.account.isEmpty())
        arguments << QStringLiteral("--account") << m_setup.account;
    arguments += m_setup.dataOption;
    if (spoolFirst)
        arguments.append(QStringLiteral("--spool-first"));
    const auto list = [](const QStringList &texts) {
        return QJsonDocument(QJsonArray::fromStringList(texts)).toJson(QJsonDocument::Compact);
    };
    const QByteArray command = list({QDir::toNativeSeparators(m_setup.hook)}).chopped(1).sliced(1);
    return R"({"type":"command","command":)" + command + R"(,"args":)" + list(arguments) +
           R"(,"async":true})";
}

std::optional<QByteArray> ClaudeHooks::installed(const QByteArray &text, QString *error) const
{
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    JsonText json(text);
    Found found;
    const auto again = [&] { return look(json, dataFolder, &found, error); };
    if (!again())
        return std::nullopt;

    // First what is ours and should not be there: for an event that is no longer used, for some
    // tools only, or a second time.
    for (bool clean = false; !clean;) {
        clean = true;
        QList<qsizetype> seen;
        for (const Place &place : std::as_const(found.places)) {
            const QString event = json.root().members[found.hooks].value.members[place.event].name;
            const bool used = std::any_of(kEvents.begin(), kEvents.end(), [&](const Event &known) {
                return event == QLatin1StringView(known.name);
            });
            if (used && place.everyTool && !seen.contains(place.event)) {
                seen.append(place.event);
                continue;
            }
            removeEntry(json, found, place);
            if (!again())
                return std::nullopt;
            clean = false;
            break;
        }
    }

    for (const Event &event : kEvents) {
        const QString name = QString::fromLatin1(event.name);
        const QByteArray entry = entryFor(event.spoolFirst);
        const QByteArray group = R"({"hooks":[)" + entry + "]}";
        if (found.hooks < 0) {
            json.append(json.root(), "{}", QStringLiteral("hooks"));
            if (!again())
                return std::nullopt;
        }
        const JsonNode &hooks = json.root().members[found.hooks].value;
        qsizetype index = -1;
        if (!find(hooks, name, &index, error))
            return std::nullopt;
        const auto place =
            std::find_if(found.places.cbegin(), found.places.cend(),
                         [&](const Place &candidate) { return candidate.event == index; });
        if (place != found.places.cend()) {
            const JsonNode &node = entriesNode(json, found, *place).members[place->entry].value;
            if (json.valueOf(node) == QJsonDocument::fromJson(entry).object())
                continue;
            json.replace(node, entry);
        } else if (index >= 0) {
            json.append(hooks.members[index].value, group);
        } else {
            json.append(hooks, '[' + group + ']', name);
        }
        if (!again())
            return std::nullopt;
    }
    return json.text();
}

std::optional<QByteArray> ClaudeHooks::uninstalled(const QByteArray &text, QString *error) const
{
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    JsonText json(text);
    Found found;
    while (look(json, dataFolder, &found, error)) {
        if (found.places.isEmpty())
            return json.text();
        removeEntry(json, found, found.places.last());
    }
    return std::nullopt;
}

ClaudeHooks::Result ClaudeHooks::change(Edit edit)
{
    const auto failed = [this](const QString &reason) {
        return Result{false,
                      QDir::toNativeSeparators(m_file) + QStringLiteral(" was not changed: ") +
                          reason,
                      {}};
    };
    if (!QFileInfo(m_folder).isDir())
        return failed(QStringLiteral("there is no such folder"));
    for (int i = 0; i < kTries; ++i) {
        QFile file(m_file);
        const bool exists = file.exists();
        if (exists && !file.open(QIODevice::ReadOnly))
            return failed(file.errorString());
        const QByteArray before = exists ? file.readAll() : QByteArray();
        file.close();

        QString error;
        const bool empty = before.trimmed().isEmpty();
        const auto after = (this->*edit)(empty ? QByteArrayLiteral("{\n}\n") : before, &error);
        if (!after)
            return failed(error);
        if (*after == before || (empty && !after->contains("hooks")))
            return {};

        if (m_beforeWriting)
            m_beforeWriting(m_file);
        Result result;
        result.changed = true;
        if (exists) {
            result.backup = m_file + QDateTime::currentDateTime().toString(
                                         QStringLiteral("'.'yyyyMMdd-HHmmss'.highraven-backup'"));
            // This folder is not one of ours, so on Windows it does not keep the copy private.
            if (!writePrivateFile(result.backup, before, &error) ||
                !makePrivate(result.backup, &error))
                return failed(QStringLiteral("the copy of it cannot be written: ") + error);
        }
        QSaveFile next(m_file); // keeps the mode that the file has
        if (!next.open(QIODevice::WriteOnly) || next.write(*after) != after->size())
            return failed(next.errorString());
        // Claude Code writes this file too. The last look is right before the change, so what it
        // wrote meanwhile is not lost.
        QFile now(m_file);
        const bool same =
            now.open(QIODevice::ReadOnly) ? now.readAll() == before : !exists && !now.exists();
        now.close();
        if (same)
            return next.commit() ? result : failed(next.errorString());
        next.cancelWriting();
        if (exists)
            QFile::remove(result.backup);
    }
    return failed(QStringLiteral("something else keeps writing to it"));
}

ClaudeHooks::Result ClaudeHooks::install()
{
    return change(&ClaudeHooks::installed);
}

ClaudeHooks::Result ClaudeHooks::uninstall()
{
    return change(&ClaudeHooks::uninstalled);
}

ClaudeHooks::State ClaudeHooks::state(QString *error) const
{
    QString reason;
    QString &why = error ? *error : reason;
    QFile file(m_file);
    if (!file.exists())
        return State::Absent;
    if (!file.open(QIODevice::ReadOnly)) {
        why = file.errorString();
        return State::Unreadable;
    }
    const QByteArray text = file.readAll();
    if (text.trimmed().isEmpty())
        return State::Absent;
    Found found;
    if (!look(JsonText(text), dataFolderOf(m_setup.dataOption), &found, &why))
        return State::Unreadable;
    if (found.places.isEmpty())
        return State::Absent;
    return installed(text, &why) == text ? State::Installed : State::Outdated;
}

QString ClaudeHooks::account() const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    const JsonText json(file.readAll());
    Found found;
    QString error;
    if (!look(json, dataFolder, &found, &error) || found.places.isEmpty())
        return {};
    const Place &place = found.places.first();
    const JsonNode &node = entriesNode(json, found, place).members[place.entry].value;
    const QStringList arguments =
        ourArguments(json.valueOf(node), dataFolder).value_or(QStringList());
    const qsizetype option = arguments.indexOf(QStringLiteral("--account"));
    return option < 0 ? QString() : arguments.value(option + 1);
}

} // namespace highraven
