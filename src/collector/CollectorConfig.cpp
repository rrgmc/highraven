#include "collector/CollectorConfig.h"

#include "secure/ShownName.h"

#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QSysInfo>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kOnlyHere = u"127.0.0.1"_s;

} // namespace

std::optional<CollectorConfig> CollectorConfig::load(const AppPaths &paths, QString &error)
{
    CollectorConfig config;
    config.name = toShownName(QSysInfo::machineHostName().section(u'.', 0, 0));
    if (paths.isTest())
        config.listen = kOnlyHere;
    QFile file(paths.configFile(App::Collector));
    if (!file.exists())
        return config;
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

    const QJsonObject json = document.object();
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
    const auto rules = Rules::fromJson(json.value("rules"_L1).toObject(), error);
    if (!rules)
        return fail(QString(error));
    config.rules = *rules;
    return config;
}

} // namespace highraven
