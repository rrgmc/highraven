#include "reporter/ReporterConfig.h"

#include "protocol/Text.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSysInfo>

#include <algorithm>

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

// Names are cut to this by the collector (protocol/Event.cpp).
constexpr qsizetype kMaxMachine = 100;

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

// Until M4 checks a collector by its fingerprint, the token goes over plain HTTP only within this
// machine.
QString wrongAddress(const QUrl &address)
{
    if (!address.isValid() || address.host().isEmpty() ||
        (address.scheme() != "http"_L1 && address.scheme() != "https"_L1))
        return u"is not an address such as http://127.0.0.1:47611"_s;
    if (address.scheme() == "http"_L1 && address.host() != "localhost"_L1 &&
        !QHostAddress(address.host()).isLoopback())
        return u"is on another machine, and plain http would show it the token"_s;
    if (!address.userInfo().isEmpty() || address.hasQuery() || address.hasFragment())
        return u"holds more than a place"_s;
    return {};
}

QString readCollectors(const QJsonValue &value, QList<ReporterConfig::Collector> &collectors)
{
    static const QRegularExpression goodName(u"\\A[a-z0-9][a-z0-9-]{0,39}\\z"_s);
    if (!value.isUndefined() && !value.isArray())
        return u"\"collectors\" is not a list"_s;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &item : array) {
        const QJsonObject json = item.toObject();
        ReporterConfig::Collector collector;
        collector.name = json.value("name"_L1).toString();
        if (!goodName.match(collector.name).hasMatch())
            return u"a collector needs a \"name\" of small letters, digits and \"-\""_s;
        if (std::any_of(collectors.cbegin(), collectors.cend(),
                        [&](const auto &other) { return other.name == collector.name; }))
            return u"two collectors are called \"%1\""_s.arg(collector.name);
        collector.address = QUrl(json.value("address"_L1).toString().trimmed(), QUrl::StrictMode);
        if (const QString wrong = wrongAddress(collector.address); !wrong.isEmpty())
            return u"the \"address\" of collector \"%1\" %2"_s.arg(collector.name, wrong);
        collector.token = json.value("token"_L1).toString().trimmed();
        if (collector.token.isEmpty())
            return u"collector \"%1\" has no \"token\""_s.arg(collector.name);
        collectors.append(collector);
    }
    return {};
}

} // namespace

std::optional<ReporterConfig> ReporterConfig::load(const AppPaths &paths, QString &error)
{
    ReporterConfig config;
    config.machine = QSysInfo::machineHostName().section(u'.', 0, 0);
    if (config.machine.isEmpty())
        config.machine = u"unknown"_s;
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
    if (const QString machine = cleanName(json.value("machine"_L1).toString(), kMaxMachine);
        !machine.isEmpty())
        config.machine = machine;
    if (const QString wrong = readCollectors(json.value("collectors"_L1), config.collectors);
        !wrong.isEmpty())
        return fail(wrong);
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
        const QString clean = cleanName(name.toString(), kMaxMachine);
        if (clean.isEmpty())
            return fail(u"\"machines\" of \"notifications\" is not a list of names"_s);
        config.notifications.machines.append(clean);
    }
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
