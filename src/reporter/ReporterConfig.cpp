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

#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

QString cleanPath(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

bool isInside(const QString &path, const QString &folder)
{
    return path.startsWith(folder, kPathCase) &&
           (path.size() == folder.size() || path[folder.size()] == u'/');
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
    const QJsonObject accounts = json.value("accounts"_L1).toObject();
    for (auto account = accounts.begin(); account != accounts.end(); ++account) {
        const QString folder = cleanPath(account.key());
        if (!QDir::isAbsolutePath(folder) || account->toString().isEmpty())
            return fail(u"\"accounts\" maps whole paths of folders to labels"_s);
        config.accounts.append({folder, account->toString()});
    }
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

    QString ecAppLogError;
    const auto ecapplog = EcAppLogSettings::fromJson(json.value("ecapplog"_L1), ecAppLogError);
    if (!ecapplog)
        return fail(ecAppLogError);
    config.ecapplog = *ecapplog;
    return config;
}

QString ReporterConfig::accountOf(const QString &configFolder, const QString &transcript) const
{
    // The transcript first: it says where the session's files are, whatever the hook's variables.
    for (const QString &path : {cleanPath(transcript), cleanPath(configFolder)}) {
        for (const Account &account : accounts) {
            if (!path.isEmpty() && isInside(path, account.folder))
                return account.label;
        }
    }
    return {};
}

} // namespace highraven
