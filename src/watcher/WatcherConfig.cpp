#include "watcher/WatcherConfig.h"

#include "paired/PairedList.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"

#include <QDir>
#include <QFile>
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

// The file's object, empty when there is no file. Gives nothing for one that is not JSON.
std::optional<QJsonObject> readFile(const AppPaths &paths, QString &error)
{
    QFile file(paths.configFile(App::Watcher));
    if (!file.exists())
        return QJsonObject();
    if (!file.open(QIODevice::ReadOnly)) {
        error = file.errorString();
        return std::nullopt;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        error = u"%1 at character %2"_s.arg(parseError.errorString()).arg(parseError.offset);
        return std::nullopt;
    }
    if (!document.isObject()) {
        error = u"it is not a JSON object"_s;
        return std::nullopt;
    }
    return document.object();
}

// What `json` says, over the defaults in `config`.
std::optional<WatcherConfig> parsed(const QJsonObject &json, WatcherConfig config, QString &error)
{
    using ProgressReports = WatcherConfig::ProgressReports;
    using Usage = WatcherConfig::Usage;
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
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

    const QJsonObject progress = json.value("progress"_L1).toObject();
    if (const QJsonValue isOn = progress.value("automatic"_L1); isOn.isBool())
        config.progress.automatic = isOn.toBool();
    else if (!isOn.isUndefined())
        return fail(u"\"automatic\" of \"progress\" is neither true nor false"_s);
    if (!readNumber(progress, "interval_minutes"_L1, ProgressReports::kLeastMinutes,
                    config.progress.interval))
        return fail(u"\"interval_minutes\" of \"progress\" is not a number of minutes"_s);

    const QJsonObject usage = json.value("usage"_L1).toObject();
    if (const QJsonValue read = usage.value("read"_L1); read.isBool())
        config.usage.read = read.toBool();
    else if (!read.isUndefined())
        return fail(u"\"read\" of \"usage\" is neither true nor false"_s);
    if (!readNumber(usage, "interval_minutes"_L1, Usage::kLeastMinutes, config.usage.interval) ||
        config.usage.interval.count() > Usage::kMostMinutes) {
        return fail(
            u"\"interval_minutes\" of \"usage\" is not from %1 to %2"_s.arg(Usage::kLeastMinutes)
                .arg(Usage::kMostMinutes));
    }

    if (const QJsonValue sends = json.value("send_load"_L1); sends.isBool())
        config.sendLoad = sends.toBool();
    else if (!sends.isUndefined())
        return fail(u"\"send_load\" is neither true nor false"_s);

    QString ecAppLogError;
    const auto ecapplog = EcAppLogSettings::fromJson(json.value("ecapplog"_L1), ecAppLogError);
    if (!ecapplog)
        return fail(ecAppLogError);
    config.ecapplog = *ecapplog;
    return config;
}

QString inTheFile(const AppPaths &paths, const QString &why)
{
    return u"%1: %2"_s.arg(QDir::toNativeSeparators(paths.configFile(App::Watcher)), why);
}

} // namespace

std::optional<WatcherConfig> WatcherConfig::load(const AppPaths &paths, QString &error)
{
    WatcherConfig defaults;
    defaults.machine = machineName(paths);
    const auto json = readFile(paths, error);
    const auto config = json ? parsed(*json, defaults, error) : std::nullopt;
    if (!config)
        error = inTheFile(paths, error);
    return config;
}

bool WatcherConfig::change(const AppPaths &paths, const WatcherConfig &before,
                           const WatcherConfig &after, QString &error)
{
    auto json = readFile(paths, error);
    if (!json) {
        error = inTheFile(paths, error);
        return false;
    }
    if (after.heartbeat != before.heartbeat)
        json->insert("heartbeat_seconds"_L1, qint64(after.heartbeat.count()));
    if (const Summaries &now = after.summaries, &old = before.summaries; now != old) {
        QJsonObject summaries = json->value("summaries"_L1).toObject();
        if (now.automatic != old.automatic)
            summaries.insert("automatic"_L1, now.automatic);
        if (now.interval != old.interval)
            summaries.insert("interval_minutes"_L1, qint64(now.interval.count()));
        if (now.model != old.model)
            summaries.insert("model"_L1, now.model);
        if (now.claude != old.claude)
            summaries.insert("claude"_L1, now.claude);
        if (now.prompts != old.prompts)
            summaries.insert("prompts"_L1, now.prompts);
        json->insert("summaries"_L1, summaries);
    }
    if (const ProgressReports &now = after.progress, &old = before.progress; now != old) {
        QJsonObject progress = json->value("progress"_L1).toObject();
        if (now.automatic != old.automatic)
            progress.insert("automatic"_L1, now.automatic);
        if (now.interval != old.interval)
            progress.insert("interval_minutes"_L1, qint64(now.interval.count()));
        json->insert("progress"_L1, progress);
    }
    if (const Usage &now = after.usage, &old = before.usage; now != old) {
        QJsonObject usage = json->value("usage"_L1).toObject();
        if (now.read != old.read)
            usage.insert("read"_L1, now.read);
        if (now.interval != old.interval)
            usage.insert("interval_minutes"_L1, qint64(now.interval.count()));
        json->insert("usage"_L1, usage);
    }
    if (after.sendLoad != before.sendLoad)
        json->insert("send_load"_L1, after.sendLoad);
    // Watcher does not start with a wrong one, so none is written.
    if (!parsed(*json, {}, error)) {
        error = inTheFile(paths, error);
        return false;
    }
    return after == before || (ensurePrivateFolder(paths.dataFolder(App::Watcher), &error) &&
                               writePrivateFile(paths.configFile(App::Watcher),
                                                QJsonDocument(*json).toJson(), &error));
}

} // namespace highraven
