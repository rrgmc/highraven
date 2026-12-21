#include "collector/CollectorConfig.h"

#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "secure/ShownName.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QLoggingCategory>
#include <QSysInfo>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kOnlyHere = u"127.0.0.1"_s;

std::optional<CollectorConfig::Role> roleOf(const QJsonValue &value)
{
    using Role = CollectorConfig::Role;
    if (value.isUndefined() || value == QJsonValue("primary"_L1))
        return Role::Primary;
    if (value == QJsonValue("secondary"_L1))
        return Role::Secondary;
    if (value == QJsonValue("off"_L1))
        return Role::Off;
    return std::nullopt;
}

// "primary": {"name", "fingerprint", "copied_at"}.
bool readPrimary(const QJsonObject &json, CollectorConfig &config, QString &error)
{
    const QJsonValue value = json.value("primary"_L1);
    if (value.isUndefined() || value.isNull()) {
        config.primary.reset();
        return true;
    }
    const QJsonObject object = value.toObject();
    CollectorConfig::Primary primary;
    primary.name = object.value("name"_L1).toString().trimmed();
    const auto fingerprint = Fingerprint::fromString(object.value("fingerprint"_L1).toString());
    const QJsonValue copied = object.value("copied_at"_L1);
    if (!copied.isUndefined() && !copied.isNull())
        primary.copiedAt = timeFromText(copied.toString());
    if (!value.isObject() || !isShownName(primary.name) || !fingerprint ||
        (!copied.isUndefined() && !copied.isNull() && !isSet(primary.copiedAt))) {
        error = u"\"primary\" is not the collector that this one copies from, with its \"name\", "
                "its \"fingerprint\" and maybe \"copied_at\""_s;
        return false;
    }
    primary.fingerprint = *fingerprint;
    config.primary = primary;
    return true;
}

// "replaces" or "replaced_by": {"name", "fingerprint", "since"}, and "at" for the second.
bool readReplacement(const QJsonObject &json, QLatin1StringView key,
                     std::optional<CollectorConfig::Replacement> &into, QString &error)
{
    const QJsonValue value = json.value(key);
    if (value.isUndefined() || value.isNull()) {
        into.reset();
        return true;
    }
    const QJsonObject object = value.toObject();
    CollectorConfig::Replacement replacement;
    replacement.name = object.value("name"_L1).toString().trimmed();
    const auto fingerprint = Fingerprint::fromString(object.value("fingerprint"_L1).toString());
    replacement.since = timeFromText(object.value("since"_L1).toString());
    const QJsonValue at = object.value("at"_L1);
    if (!at.isUndefined())
        replacement.at = timeFromText(at.toString());
    if (!value.isObject() || !isShownName(replacement.name) || !fingerprint ||
        !isSet(replacement.since) || (!at.isUndefined() && !isSet(replacement.at))) {
        error = u"\"%1\" is not a collector with its \"name\", its \"fingerprint\" and "
                "\"since\""_s.arg(key);
        return false;
    }
    replacement.fingerprint = *fingerprint;
    into = replacement;
    return true;
}

QJsonObject toJson(const CollectorConfig::Replacement &replacement)
{
    QJsonObject json{{"name"_L1, replacement.name},
                     {"fingerprint"_L1, replacement.fingerprint.toString()},
                     {"since"_L1, timeToText(replacement.since)}};
    if (isSet(replacement.at))
        json.insert("at"_L1, timeToText(replacement.at));
    return json;
}

} // namespace

QString CollectorConfig::listensOn() const
{
    return takesOthers() ? listen : kOnlyHere;
}

std::optional<QJsonObject> CollectorConfig::read(const AppPaths &paths, QString &error)
{
    QFile file(paths.configFile(App::Collector));
    if (!file.exists())
        return QJsonObject();
    const auto fail = [&error, &file](const QString &why) {
        error = u"%1: %2"_s.arg(file.fileName(), why);
        return std::nullopt;
    };
    if (!file.open(QIODevice::ReadOnly))
        return fail(file.errorString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(u"%1 at character %2"_s.arg(parseError.errorString()).arg(parseError.offset));
    if (!document.isObject())
        return fail(u"it is not a JSON object"_s);
    return document.object();
}

CollectorConfig CollectorConfig::defaults(const AppPaths &paths)
{
    CollectorConfig config;
    config.name = toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
    if (paths.isTest())
        config.listen = kOnlyHere;
    return config;
}

bool CollectorConfig::readOwn(const QJsonObject &json, CollectorConfig &config, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return false;
    };
    if (const QJsonValue name = json.value("name"_L1); !name.isUndefined()) {
        config.name = name.toString().trimmed();
        if (!isShownName(config.name))
            return fail(u"\"name\" is not a name of one line and at most 64 characters"_s);
    }
    if (const QJsonValue listen = json.value("listen"_L1); !listen.isUndefined()) {
        config.listen = listen.toString(u"?"_s).trimmed();
        if (config.listen == "localhost"_L1)
            config.listen = kOnlyHere;
        else if (config.listen == "*"_L1)
            config.listen.clear();
        else if (!config.listen.isEmpty() && QHostAddress(config.listen).isNull())
            return fail(u"\"listen\" is not an address of this computer, \"localhost\", or "
                        "\"*\" for all of them"_s);
    }
    if (const QJsonValue port = json.value("port"_L1); !port.isUndefined()) {
        const int number = port.toInt(-1);
        if (number < 0 || number > 65535)
            return fail(u"\"port\" is not a port"_s);
        config.port = static_cast<quint16>(number);
    }
    return true;
}

std::optional<CollectorConfig> CollectorConfig::parsed(const QJsonObject &json,
                                                       CollectorConfig config, QString &error)
{
    if (!readOwn(json, config, error))
        return std::nullopt;
    const auto role = roleOf(json.value("role"_L1));
    if (!role) {
        error = u"\"role\" is not \"primary\", \"secondary\" or \"off\""_s;
        return std::nullopt;
    }
    config.role = *role;
    if (!readPrimary(json, config, error))
        return std::nullopt;
    if (!readReplacement(json, "replaces"_L1, config.replaces, error) ||
        !readReplacement(json, "replaced_by"_L1, config.replacedBy, error))
        return std::nullopt;
    if (config.isSecondary() && !config.primary) {
        error = u"a \"secondary\" needs the \"primary\" that it copies from"_s;
        return std::nullopt;
    }
    if (const QJsonValue others = json.value("other_computers"_L1); !others.isUndefined()) {
        if (!others.isBool()) {
            error = u"\"other_computers\" is not true or false"_s;
            return std::nullopt;
        }
        config.otherComputers = others.toBool();
    }
    // A secondary's are its primary's, which may know more of them: those are kept and not used
    // (docs/one-app.md, "Copying").
    const auto unknown = config.isSecondary() ? Rules::Unknown::Skip : Rules::Unknown::Refuse;
    const auto rules = Rules::fromJson(json.value("rules"_L1).toObject(), error, unknown);
    if (!rules)
        return std::nullopt;
    config.rules = *rules;
    const auto notices = NoticeRules::fromJson(json.value("notify"_L1), error, unknown);
    if (!notices)
        return std::nullopt;
    config.notices = *notices;
    const auto ntfy = NtfyAddress::fromJson(json.value("ntfy"_L1), error);
    if (!ntfy)
        return std::nullopt;
    config.ntfy = *ntfy;
    const auto forges = ForgeConfig::fromJson(json.value("forges"_L1), error);
    if (!forges)
        return std::nullopt;
    config.forges = *forges;
    const auto ecapplog = EcAppLogSettings::fromJson(json.value("ecapplog"_L1), error);
    if (!ecapplog)
        return std::nullopt;
    config.ecapplog = *ecapplog;
    return config;
}

std::optional<CollectorConfig> CollectorConfig::fromJson(const AppPaths &paths,
                                                         const QJsonObject &json, QString &error)
{
    return parsed(json, defaults(paths), error);
}

std::optional<CollectorConfig> CollectorConfig::load(const AppPaths &paths, QString &error)
{
    const QString file = paths.configFile(App::Collector);
    if (!QFile::exists(file))
        return defaults(paths);
    const auto fail = [&error, &file](const QString &why) {
        error = u"%1: %2"_s.arg(file, why);
        return std::nullopt;
    };
    const auto read = CollectorConfig::read(paths, error);
    if (!read)
        return std::nullopt;
    const auto config = parsed(*read, defaults(paths), error);
    if (!config)
        return fail(QString(error));

    if (!isPrivate(file)) {
        const bool hasTokens = !config->forges.entries().isEmpty();
        if (QString why; !makePrivate(file, &why) && hasTokens)
            return fail(u"it holds tokens, and cannot be kept from others: "_s + why);
        if (hasTokens)
            qWarning("config.json was open to others than you. It is not any more, but if somebody "
                     "else uses this computer, replace the tokens in it");
    }
    return config;
}

bool CollectorConfig::change(const AppPaths &paths, const CollectorConfig &before,
                             const CollectorConfig &after, QString &error)
{
    // With a mistake in it that is not from here, it is for its user to put right.
    if (!load(paths, error))
        return false;
    const auto file = read(paths, error);
    if (!file)
        return false;
    QJsonObject json = *file;
    if (after.name != before.name)
        json.insert("name"_L1, after.name);
    if (after.listen != before.listen) {
        json.insert("listen"_L1, after.listen.isEmpty()      ? u"*"_s
                                 : after.listen == kOnlyHere ? u"localhost"_s
                                                             : after.listen);
    }
    if (after.port != before.port) {
        if (after.port)
            json.insert("port"_L1, *after.port);
        else
            json.remove("port"_L1);
    }
    if (after.otherComputers != before.otherComputers)
        json.insert("other_computers"_L1, after.otherComputers);
    const auto changeObject = [&json](QLatin1StringView key, const auto &write) {
        const QJsonObject old = json.value(key).toObject();
        QJsonObject object = old;
        write(object);
        if (object != old)
            json.insert(key, object);
    };
    changeObject("rules"_L1,
                 [&](QJsonObject &rules) { after.rules.writeChanges(before.rules, rules); });
    changeObject("notify"_L1,
                 [&](QJsonObject &notify) { after.notices.writeChanges(before.notices, notify); });
    changeObject("ntfy"_L1, [&](QJsonObject &ntfy) {
        if (after.ntfy.address() != before.ntfy.address())
            ntfy.insert("address"_L1, after.ntfy.address());
        if (after.ntfy.token != before.ntfy.token)
            ntfy.insert("token"_L1, after.ntfy.token);
    });
    if (json == *file)
        return true;
    return parsed(json, defaults(paths), error) &&
           ensurePrivateFolder(paths.dataFolder(App::Collector), &error) &&
           writePrivateFile(paths.configFile(App::Collector), QJsonDocument(json).toJson(), &error);
}

bool CollectorConfig::stepDown(const AppPaths &paths, const Replacement &by, bool toSecondary,
                               QString &error)
{
    if (!load(paths, error))
        return false;
    const auto file = read(paths, error);
    if (!file)
        return false;
    QJsonObject json = *file;
    json.insert("replaced_by"_L1, toJson(by));
    json.insert("role"_L1, toSecondary ? "secondary"_L1 : "off"_L1);
    if (toSecondary) {
        json.insert("primary"_L1, QJsonObject{{"name"_L1, by.name},
                                              {"fingerprint"_L1, by.fingerprint.toString()}});
    }
    // As a secondary takes only its own computer at first (docs/one-app.md, "A secondary for other
    // computers").
    json.remove("other_computers"_L1);
    return parsed(json, defaults(paths), error) &&
           ensurePrivateFolder(paths.dataFolder(App::Collector), &error) &&
           writePrivateFile(paths.configFile(App::Collector), QJsonDocument(json).toJson(), &error);
}

} // namespace highraven
