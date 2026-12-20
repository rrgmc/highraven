#pragma once

#include <QJsonValue>
#include <QString>

#include <optional>

namespace highraven
{

// The "ecapplog" setting in a program's config.json. Off by default.
// Accepted shapes:
//   - absent, null or false: off
//   - true: on, at 127.0.0.1:13991
//   - "host", "host:port", "[ipv6]" or "[ipv6]:port": on, at that address (port defaults to 13991)
//   - {"enabled": true, "address": "127.0.0.1", "port": 13991, "app": "..."}:
//     every key is optional; "enabled" defaults to false
struct EcAppLogSettings {
    static constexpr quint16 kDefaultPort = 13991;
    static constexpr QLatin1StringView kDefaultAddress{"127.0.0.1"};

    bool enabled = false;
    QString address = QStringLiteral("127.0.0.1");
    quint16 port = kDefaultPort;
    QString appName; // empty uses the program's own name

    // Parses the "ecapplog" JSON value. Undefined, null or false means off.
    // Gives nothing and sets `error` when malformed.
    static std::optional<EcAppLogSettings> fromJson(const QJsonValue &value, QString &error);

    // Reads the "ecapplog" value from a config.json file (absent file means off).
    // Gives nothing and sets `error` when the file cannot be read or holds something wrong.
    static std::optional<EcAppLogSettings> loadFile(const QString &file, QString &error);

    bool operator==(const EcAppLogSettings &) const = default;
};

// Sends what this program logs to an ECAppLog viewer, as well as to any handler before it.
// Does nothing when `settings.enabled` is false. Calling again replaces the previous sink.
// `defaultAppName` is used when `settings.appName` is empty; `defaultCategory` is used for
// Qt messages in the "default" category.
void logToEcAppLog(const EcAppLogSettings &settings, const QString &defaultAppName,
                   const QString &defaultCategory = QStringLiteral("general"));

// Stops sending logs to ECAppLog and closes the client, if active.
void stopEcAppLog();

// Keeps ECAppLog active for the lifetime of the scope, when enabled.
class EcAppLogScope
{
public:
    EcAppLogScope() = default;
    EcAppLogScope(const EcAppLogSettings &settings, const QString &defaultAppName,
                  const QString &defaultCategory = QStringLiteral("general"))
        : m_active(settings.enabled)
    {
        if (m_active)
            logToEcAppLog(settings, defaultAppName, defaultCategory);
    }
    ~EcAppLogScope() { reset(); }

    EcAppLogScope(const EcAppLogScope &) = delete;
    EcAppLogScope &operator=(const EcAppLogScope &) = delete;

    void start(const EcAppLogSettings &settings, const QString &defaultAppName,
               const QString &defaultCategory = QStringLiteral("general"))
    {
        reset();
        if (settings.enabled) {
            logToEcAppLog(settings, defaultAppName, defaultCategory);
            m_active = true;
        }
    }

    void reset()
    {
        if (m_active) {
            stopEcAppLog();
            m_active = false;
        }
    }

    bool isActive() const { return m_active; }

private:
    bool m_active = false;
};

} // namespace highraven
