#include "collector/CollectorConfig.h"

#include "platform/core/PrivateFiles.h"

#include <QFile>
#include <QJsonDocument>
#include <QLoggingCategory>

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
    const auto forges = ForgeConfig::fromJson(json.value("forges"_L1), error);
    if (!forges)
        return fail(QString(error));
    config.forges = *forges;

    if (!isPrivate(file.fileName())) {
        const bool hasTokens = !config.token.isEmpty() || !config.forges.entries().isEmpty();
        if (QString why; !makePrivate(file.fileName(), &why) && hasTokens)
            return fail(u"it holds tokens, and cannot be kept from others: "_s + why);
        if (hasTokens)
            qWarning("config.json was open to others than you. It is not any more, but if somebody "
                     "else uses this computer, replace the tokens in it");
    }
    return config;
}

} // namespace highraven
