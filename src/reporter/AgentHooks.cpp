#include "reporter/AgentHooks.h"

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

#include <algorithm>

namespace highraven
{

namespace
{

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
std::optional<QStringList> ourArguments(const HooksFormat &format, const QJsonValue &entry,
                                        const QString &dataFolder)
{
    QStringList words = format.words(entry.toObject());
    if (words.isEmpty() || !isOurProgram(words.takeFirst()) ||
        dataFolderOf(words).compare(dataFolder, Qt::CaseInsensitive) != 0)
        return std::nullopt;
    return words;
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

// Where one of our entries is, below the container.
struct Place {
    qsizetype event = 0;
    qsizetype group = 0; // or, when it is flat, the entry itself
    qsizetype entry = 0;
    bool flat = false;
    QString matcher; // of its group; empty when that leaves nothing out
};

struct Found {
    qsizetype hooks = -1; // the place of the container in the root, or -1
    QList<Place> places;
};

// An empty matcher and this one leave nothing out.
QString plainMatcher(const QString &matcher)
{
    return matcher == u"*" ? QString() : matcher;
}

// Looks at the whole file, and refuses one with another shape.
bool look(const HooksFormat &format, const JsonText &json, const QString &dataFolder, Found *found,
          QString *error)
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
    if (!find(json.root(), format.container, &found->hooks, error))
        return false;
    if (found->hooks < 0)
        return true;
    const JsonNode &hooks = json.root().members[found->hooks].value;
    if (!isKind(hooks, Kind::Object, format.container, error))
        return false;
    for (qsizetype event = 0; event < hooks.members.size(); ++event) {
        const JsonNode::Member &member = hooks.members[event];
        qsizetype place = 0;
        if (!find(hooks, member.name, &place, error))
            return false;
        if (format.isNamedGroup && member.value.kind != Kind::Array &&
            member.value.kind != Kind::Object)
            continue; // a setting
        if (!isKind(member.value, Kind::Array, member.name, error))
            return false;
        for (qsizetype group = 0; group < member.value.members.size(); ++group) {
            const JsonNode &groupNode = member.value.members[group].value;
            qsizetype list = 0;
            qsizetype matcher = 0;
            if (!isKind(groupNode, Kind::Object, member.name, error) ||
                !find(groupNode, hooksName, &list, error) ||
                !find(groupNode, QStringLiteral("matcher"), &matcher, error))
                return false;
            if (list < 0) {
                if (ourArguments(format, json.valueOf(groupNode), dataFolder))
                    found->places.append({event, group, 0, true, {}});
                continue;
            }
            const JsonNode &entries = groupNode.members[list].value;
            if (!isKind(entries, Kind::Array, hooksName, error))
                return false;
            const QString matches =
                matcher < 0 ? QString() : json.valueOf(groupNode.members[matcher].value).toString();
            for (qsizetype entry = 0; entry < entries.members.size(); ++entry) {
                if (ourArguments(format, json.valueOf(entries.members[entry].value), dataFolder))
                    found->places.append({event, group, entry, false, plainMatcher(matches)});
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

const JsonNode &entryNode(const JsonText &json, const Found &found, const Place &place)
{
    return place.flat ? eventNode(json, found, place).members[place.group].value
                      : entriesNode(json, found, place).members[place.entry].value;
}

// Takes out one of our entries, then each thing around it that held nothing else.
void removeEntry(JsonText &json, const Found &found, const Place &place)
{
    const JsonNode &hooks = json.root().members[found.hooks].value;
    const JsonNode &event = eventNode(json, found, place);
    // The settings of a group are nothing without its events.
    const auto events =
        std::count_if(hooks.members.begin(), hooks.members.end(), [](const JsonNode::Member &one) {
            return one.value.kind == JsonNode::Kind::Array;
        });
    if (!place.flat && entriesNode(json, found, place).members.size() > 1)
        json.remove(entriesNode(json, found, place), place.entry);
    else if (event.members.size() > 1)
        json.remove(event, place.group);
    else if (events > 1)
        json.remove(hooks, place.event);
    else
        json.remove(json.root(), found.hooks);
}

} // namespace

AgentHooks::AgentHooks(const HooksFormat &format, const QString &configFolder, const Setup &setup)
    : m_format(format),
      m_folder(QDir::cleanPath(configFolder)),
      m_file(m_folder + u'/' + format.file),
      m_setup(setup)
{
    // A link to a file kept elsewhere stays a link.
    if (const QString target = QFileInfo(m_file).canonicalFilePath(); !target.isEmpty())
        m_file = target;
}

std::optional<QByteArray> AgentHooks::entryFor(const HookedEvent &event, QString *error) const
{
    QStringList words{QDir::toNativeSeparators(m_setup.hook), QStringLiteral("--agent"),
                      m_format.agent};
    if (!m_setup.account.isEmpty())
        words << QStringLiteral("--account") << m_setup.account;
    words += m_setup.dataOption;
    if (event.spoolFirst)
        words.append(QStringLiteral("--spool-first"));
    return m_format.entry(words, event, error);
}

std::optional<QByteArray> AgentHooks::installed(const QByteArray &text, QString *error) const
{
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    JsonText json(text);
    Found found;
    const auto again = [&] { return look(m_format, json, dataFolder, &found, error); };
    if (!again())
        return std::nullopt;

    // First what is ours and should not be there: for an event that is no longer used, for
    // other tools, or a second time.
    for (bool clean = false; !clean;) {
        clean = true;
        QList<qsizetype> seen;
        for (const Place &place : std::as_const(found.places)) {
            const QString event = json.root().members[found.hooks].value.members[place.event].name;
            const bool used = std::any_of(
                m_format.events.begin(), m_format.events.end(), [&](const HookedEvent &known) {
                    return event == known.name && place.flat == known.flat &&
                           place.matcher == plainMatcher(known.matcher);
                });
            if (used && !seen.contains(place.event)) {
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

    for (const HookedEvent &event : m_format.events) {
        const QString name = event.name;
        const std::optional<QByteArray> written = entryFor(event, error);
        if (!written)
            return std::nullopt;
        const QByteArray &entry = *written;
        const QByteArray matcher = event.matcher.isEmpty()
                                       ? QByteArray()
                                       : R"("matcher":)" + jsonText(event.matcher) + ',';
        const QByteArray group = event.flat ? entry : '{' + matcher + R"("hooks":[)" + entry + "]}";
        if (found.hooks < 0) {
            json.append(json.root(), "{}", m_format.container);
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
            const JsonNode &node = entryNode(json, found, *place);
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

std::optional<QByteArray> AgentHooks::uninstalled(const QByteArray &text, QString *error) const
{
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    JsonText json(text);
    Found found;
    while (look(m_format, json, dataFolder, &found, error)) {
        if (found.places.isEmpty())
            return json.text();
        removeEntry(json, found, found.places.last());
    }
    return std::nullopt;
}

AgentHooks::Result AgentHooks::change(Edit edit)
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
        if (*after == before || (empty && !after->contains(jsonText(m_format.container))))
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
        // The agent writes this file too. The last look is right before the change, so what it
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

AgentHooks::Result AgentHooks::install()
{
    return change(&AgentHooks::installed);
}

AgentHooks::Result AgentHooks::uninstall()
{
    return change(&AgentHooks::uninstalled);
}

AgentHooks::State AgentHooks::state(QString *error) const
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
    if (!look(m_format, JsonText(text), dataFolderOf(m_setup.dataOption), &found, &why))
        return State::Unreadable;
    if (found.places.isEmpty())
        return State::Absent;
    return installed(text, &why) == text ? State::Installed : State::Outdated;
}

bool AgentHooks::isOurs(const QJsonObject &entry) const
{
    return ourArguments(m_format, entry, dataFolderOf(m_setup.dataOption)).has_value();
}

QString AgentHooks::account() const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const QString dataFolder = dataFolderOf(m_setup.dataOption);
    const JsonText json(file.readAll());
    Found found;
    QString error;
    if (!look(m_format, json, dataFolder, &found, &error) || found.places.isEmpty())
        return {};
    const JsonNode &node = entryNode(json, found, found.places.first());
    const QStringList arguments =
        ourArguments(m_format, json.valueOf(node), dataFolder).value_or(QStringList());
    const qsizetype option = arguments.indexOf(QStringLiteral("--account"));
    return option < 0 ? QString() : arguments.value(option + 1);
}

QByteArray jsonText(const QString &text)
{
    return jsonTexts({text}).chopped(1).sliced(1);
}

QByteArray jsonTexts(const QStringList &texts)
{
    return QJsonDocument(QJsonArray::fromStringList(texts)).toJson(QJsonDocument::Compact);
}

} // namespace highraven
