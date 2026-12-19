#include "platform/core/EcAppLog.h"

#include <ecapplogcpp/Client.h>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>

#include <cmath>
#include <cstring>
#include <memory>
#include <string>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QMutex s_mutex;
std::unique_ptr<ecapplogcpp::Client> s_client;
std::string s_defaultCategory = "general";
bool s_installed = false;
QtMessageHandler s_next = nullptr;

bool hasWhitespaceOrControl(QStringView text)
{
    for (const QChar ch : text) {
        if (ch.isSpace() || ch.unicode() < 0x20 || ch.unicode() == 0x7f)
            return true;
    }
    return false;
}

bool parsePortString(QStringView text, quint16 &port)
{
    if (text.isEmpty())
        return false;
    for (const QChar ch : text) {
        if (ch < u'0' || ch > u'9')
            return false;
    }
    bool ok = false;
    const uint value = text.toUInt(&ok);
    if (!ok || value < 1 || value > 65535)
        return false;
    port = static_cast<quint16>(value);
    return true;
}

bool parseAddressString(const QString &raw, QString &host, quint16 &port)
{
    const QString text = raw.trimmed();
    if (text.isEmpty() || hasWhitespaceOrControl(text))
        return false;

    if (text.startsWith(u'[')) {
        const qsizetype close = text.indexOf(u']');
        if (close <= 1)
            return false;
        host = text.mid(1, close - 1);
        const QStringView rest = QStringView(text).mid(close + 1);
        if (rest.isEmpty()) {
            port = EcAppLogSettings::kDefaultPort;
            return true;
        }
        if (!rest.startsWith(u':'))
            return false;
        return parsePortString(rest.mid(1), port);
    }

    const qsizetype firstColon = text.indexOf(u':');
    if (firstColon < 0) {
        host = text;
        port = EcAppLogSettings::kDefaultPort;
        return true;
    }
    const qsizetype lastColon = text.lastIndexOf(u':');
    if (firstColon != lastColon) {
        // Bare IPv6 address without port (e.g. "::1").
        host = text;
        port = EcAppLogSettings::kDefaultPort;
        return true;
    }
    if (firstColon == 0)
        return false;
    host = text.left(firstColon);
    return parsePortString(QStringView(text).mid(firstColon + 1), port);
}

const std::string &priorityOf(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:
        return ecapplogcpp::Priority::Priority_DEBUG;
    case QtInfoMsg:
        return ecapplogcpp::Priority::Priority_INFORMATION;
    case QtWarningMsg:
        return ecapplogcpp::Priority::Priority_WARNING;
    case QtCriticalMsg:
        return ecapplogcpp::Priority::Priority_CRITICAL;
    case QtFatalMsg:
        return ecapplogcpp::Priority::Priority_FATAL;
    }
    return ecapplogcpp::Priority::Priority_INFORMATION;
}

void handle(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    QtMessageHandler next = nullptr;
    {
        const QMutexLocker locker(&s_mutex);
        if (s_client) {
            std::string category = s_defaultCategory;
            if (context.category && context.category[0] != '\0' &&
                std::strcmp(context.category, "default") != 0)
                category = context.category;

            std::string source;
            if (context.file && context.file[0] != '\0') {
                source = context.file;
                if (context.line > 0) {
                    source.push_back(':');
                    source.append(std::to_string(context.line));
                }
            }

            s_client->logNow(priorityOf(type), category, message.toUtf8().toStdString(), source);
        }
        next = s_next;
    }
    if (next)
        next(type, context, message);
}

} // namespace

std::optional<EcAppLogSettings> EcAppLogSettings::fromJson(const QJsonValue &value, QString &error)
{
    EcAppLogSettings settings;
    if (value.isUndefined() || value.isNull())
        return settings;

    const auto fail = [&error](const QString &why) {
        error = u"\"ecapplog\" "_s + why;
        return std::nullopt;
    };

    if (value.isBool()) {
        settings.enabled = value.toBool();
        return settings;
    }

    if (value.isString()) {
        if (!parseAddressString(value.toString(), settings.address, settings.port))
            return fail(u"is not an address such as \"127.0.0.1:13991\""_s);
        settings.enabled = true;
        return settings;
    }

    if (!value.isObject())
        return fail(u"is not true, false, an address, or an object"_s);

    const QJsonObject object = value.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const QString &key = it.key();
        if (key != "enabled"_L1 && key != "address"_L1 && key != "port"_L1 && key != "app"_L1)
            return fail(u"has an unknown \"%1\""_s.arg(key));
    }

    if (const QJsonValue enabled = object.value("enabled"_L1); !enabled.isUndefined()) {
        if (!enabled.isBool())
            return fail(u"has an \"enabled\" that is neither true nor false"_s);
        settings.enabled = enabled.toBool();
    }

    if (const QJsonValue address = object.value("address"_L1); !address.isUndefined()) {
        if (!address.isString())
            return fail(u"has an \"address\" that is not a text"_s);
        const QString text = address.toString().trimmed();
        if (text.isEmpty() || hasWhitespaceOrControl(text))
            return fail(u"has an \"address\" that is not a host or IP address"_s);
        const qsizetype firstColon = text.indexOf(u':');
        if (firstColon >= 0 && firstColon == text.lastIndexOf(u':'))
            return fail(u"has a port inside \"address\"; use \"port\" for the port"_s);
        settings.address = text;
    }

    if (const QJsonValue port = object.value("port"_L1); !port.isUndefined()) {
        const double raw = port.toDouble(-1.0);
        if (!port.isDouble() || raw < 1.0 || raw > 65535.0 || std::floor(raw) != raw)
            return fail(u"has a \"port\" that is not a port (1-65535)"_s);
        settings.port = static_cast<quint16>(raw);
    }

    if (const QJsonValue app = object.value("app"_L1); !app.isUndefined()) {
        if (!app.isString())
            return fail(u"has an \"app\" that is not a text"_s);
        const QString text = app.toString().trimmed();
        if (text.contains(u'\r') || text.contains(u'\n'))
            return fail(u"has an \"app\" of more than one line"_s);
        settings.appName = text;
    }

    return settings;
}

std::optional<EcAppLogSettings> EcAppLogSettings::loadFile(const QString &file, QString &error)
{
    QFile input(file);
    if (!input.exists())
        return EcAppLogSettings();
    const auto fail = [&error, &file](const QString &why) {
        error = u"%1: %2"_s.arg(QDir::toNativeSeparators(file), why);
        return std::nullopt;
    };
    if (!input.open(QIODevice::ReadOnly))
        return fail(input.errorString());
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(input.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return fail(u"%1 at character %2"_s.arg(parseError.errorString()).arg(parseError.offset));
    if (!document.isObject())
        return fail(u"it is not a JSON object"_s);
    QString why;
    const auto settings = fromJson(document.object().value("ecapplog"_L1), why);
    if (!settings)
        return fail(why);
    return settings;
}

void logToEcAppLog(const EcAppLogSettings &settings, const QString &defaultAppName,
                   const QString &defaultCategory)
{
    if (!settings.enabled)
        return;

    const QString appName = settings.appName.isEmpty() ? defaultAppName : settings.appName;
    auto client = std::make_unique<ecapplogcpp::Client>(
        appName.toUtf8().toStdString(), settings.address.toUtf8().toStdString(), settings.port);
    client->open();

    std::unique_ptr<ecapplogcpp::Client> previous;
    {
        const QMutexLocker locker(&s_mutex);
        previous = std::move(s_client);
        s_client = std::move(client);
        s_defaultCategory = defaultCategory.isEmpty() ? std::string("general")
                                                      : defaultCategory.toUtf8().toStdString();
        if (!s_installed) {
            s_next = qInstallMessageHandler(handle);
            s_installed = true;
        }
    }
    // Destroy any replaced client outside the lock so close() cannot deadlock with handle().
}

void stopEcAppLog()
{
    std::unique_ptr<ecapplogcpp::Client> previous;
    {
        const QMutexLocker locker(&s_mutex);
        previous = std::move(s_client);
    }
}

} // namespace highraven
