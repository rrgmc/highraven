#include "watcher/AntigravityStatusLine.h"

#include "watcher/AntigravityHooks.h"
#include "watcher/JsonText.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kName = u"statusLine"_s;

// The place of the member `name`, or -1. Nothing when it is there twice.
std::optional<qsizetype> placeOf(const JsonNode &object, const QString &name, QString *error)
{
    qsizetype place = -1;
    for (qsizetype i = 0; i < object.members.size(); ++i) {
        if (object.members[i].name != name)
            continue;
        if (place >= 0) {
            *error = u"it has \"%1\" twice"_s.arg(name);
            return std::nullopt;
        }
        place = i;
    }
    return place;
}

// The place of the status line, in settings that can be changed.
std::optional<qsizetype> placeIn(const JsonText &json, QString *error)
{
    if (!json.isValid()) {
        *error = u"it is not valid JSON: "_s + json.errorString();
        return std::nullopt;
    }
    if (json.root().kind != JsonNode::Kind::Object) {
        *error = u"it does not hold an object"_s;
        return std::nullopt;
    }
    return placeOf(json.root(), kName, error);
}

} // namespace

AntigravityStatusLine::AntigravityStatusLine(const QString &configFolder,
                                             const AgentHooks::Setup &setup)
    : m_setup(setup)
{
    const QFileInfo config(QDir::cleanPath(configFolder));
    const QString folder = config.path() + u"/antigravity-cli"_s;
    if (config.fileName() != "config"_L1 || !QFileInfo(folder).isDir())
        return;
    m_file = folder + u"/settings.json"_s;
    // A link to a file kept elsewhere stays a link.
    if (const QString target = QFileInfo(m_file).canonicalFilePath(); !target.isEmpty())
        m_file = target;
}

std::optional<QByteArray> AntigravityStatusLine::installed(const QByteArray &text,
                                                           QString *error) const
{
    QStringList words{QDir::toNativeSeparators(m_setup.hook), u"--agent"_s,
                      antigravityHooks().agent};
    words += m_setup.dataOption;
    words.append(u"--status-line"_s);
    const auto command = antigravityCommand(words, error);
    if (!command)
        return std::nullopt;
    JsonText json(text);
    const auto place = placeIn(json, error);
    if (!place)
        return std::nullopt;
    if (*place < 0) {
        json.append(json.root(),
                    R"({"type":"command","command":)" + jsonText(*command) +
                        R"(,"stack_with_default":true})",
                    kName);
        return json.text();
    }
    const JsonNode &line = json.root().members[*place].value;
    const QJsonObject now = json.valueOf(line).toObject();
    const AgentHooks hooks(antigravityHooks(), QFileInfo(m_file).path(), m_setup);
    if (!hooks.isOurs(now) || now["command"_L1].toString() == *command)
        return text;
    // Only what is ours: that it is turned off, or what else was chosen for it, stays.
    const auto member = placeOf(line, u"command"_s, error);
    if (!member)
        return std::nullopt;
    json.replace(line.members[*member].value, jsonText(*command));
    return json.text();
}

std::optional<QByteArray> AntigravityStatusLine::uninstalled(const QByteArray &text,
                                                             QString *error) const
{
    JsonText json(text);
    const auto place = placeIn(json, error);
    if (!place)
        return std::nullopt;
    const AgentHooks hooks(antigravityHooks(), QFileInfo(m_file).path(), m_setup);
    if (*place < 0 || !hooks.isOurs(json.valueOf(json.root().members[*place].value).toObject()))
        return text;
    json.remove(json.root(), *place);
    return json.text();
}

FileChange AntigravityStatusLine::install() const
{
    if (m_file.isEmpty())
        return {};
    return changeAgentFile(
        m_file, [this](const QByteArray &text, QString *error) { return installed(text, error); });
}

FileChange AntigravityStatusLine::uninstall() const
{
    if (m_file.isEmpty() || !QFile::exists(m_file))
        return {};
    return changeAgentFile(m_file, [this](const QByteArray &text, QString *error) {
        return uninstalled(text, error);
    });
}

bool AntigravityStatusLine::isOutdated() const
{
    if (m_file.isEmpty())
        return false;
    QFile file(m_file);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray text = file.readAll();
    if (text.trimmed().isEmpty())
        return true;
    QString error;
    const auto after = installed(text, &error);
    return after && *after != text;
}

} // namespace highraven
