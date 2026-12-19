#include "collector/CollectorConfig.h"

#include <QFile>
#include <QJsonDocument>

namespace highraven
{

using namespace Qt::StringLiterals;

std::optional<CollectorConfig> CollectorConfig::load(const AppPaths &paths, QString &error)
{
    CollectorConfig config;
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
    config.token = json.value("token"_L1).toString().trimmed();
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
    const auto notices = NoticeRules::fromJson(json.value("notify"_L1), error);
    if (!notices)
        return fail(QString(error));
    config.notices = *notices;
    const auto ntfy = NtfyAddress::fromJson(json.value("ntfy"_L1), error);
    if (!ntfy)
        return fail(QString(error));
    config.ntfy = *ntfy;
    return config;
}

} // namespace highraven
