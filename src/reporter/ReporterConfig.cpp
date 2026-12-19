#include "reporter/ReporterConfig.h"

#include "paired/PairedList.h"
#include "secure/ShownName.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString cleanPath(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

// A number that is not below `least`, in place of `value` when the file has one.
template <typename Number>
bool readNumber(const QJsonObject &json, QLatin1StringView key, int least, Number &value)
{
    const QJsonValue given = json.value(key);
    if (given.isUndefined())
        return true;
    const int number = given.toInt(least - 1);
    if (number < least)
        return false;
    value = Number(number);
    return true;
}

} // namespace

std::optional<ReporterConfig> ReporterConfig::load(const AppPaths &paths, QString &error)
{
    ReporterConfig config;
    config.machine = machineName(paths);
    QFile file(paths.configFile(App::Reporter));
    if (!file.exists())
        return config;
    const auto fail = [&error, &file](const QString &why) {
        error = u"%1: %2"_s.arg(QDir::toNativeSeparators(file.fileName()), why);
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
    if (!readNumber(json, "heartbeat_seconds"_L1, 0, config.heartbeat))
        return fail(u"\"heartbeat_seconds\" is not a number of seconds"_s);

    const QJsonObject summaries = json.value("summaries"_L1).toObject();
    const QJsonValue automatic = summaries.value("automatic"_L1);
    if (!automatic.isUndefined() && !automatic.isBool())
        return fail(u"\"automatic\" of \"summaries\" is neither true nor false"_s);
    config.summaries.automatic = automatic.toBool();
    if (!readNumber(summaries, "interval_minutes"_L1, 0, config.summaries.interval))
        return fail(u"\"interval_minutes\" of \"summaries\" is not a number of minutes"_s);
    if (!readNumber(summaries, "prompts"_L1, 0, config.summaries.prompts))
        return fail(u"\"prompts\" of \"summaries\" is not a number"_s);
    if (const QString model = summaries.value("model"_L1).toString(); !model.isEmpty())
        config.summaries.model = model;
    config.summaries.claude = cleanPath(summaries.value("claude"_L1).toString());

    const QJsonValue machines = json.value("notifications"_L1).toObject().value("machines"_L1);
    if (!machines.isUndefined() && !machines.isArray())
        return fail(u"\"machines\" of \"notifications\" is not a list of names"_s);
    const QJsonArray names = machines.toArray();
    for (const QJsonValue &name : names) {
        const QString clean = toShownName(name.toString());
        if (clean.isEmpty())
            return fail(u"\"machines\" of \"notifications\" is not a list of names"_s);
        config.notifications.machines.append(clean);
    }
    return config;
}

} // namespace highraven
