#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven::testing
{

// "+05:30", which is the time here for as long as this lives. Qt looks at TZ each time.
class TimeZoneOf
{
public:
    explicit TimeZoneOf(const QString &offset)
        : m_before(qEnvironmentVariableIsSet("TZ") ? std::optional(qgetenv("TZ")) : std::nullopt)
    {
        // TZ counts the other way: what is added to the time here to get UTC.
        const QByteArray sign = offset.startsWith(u'-') ? "+" : "-";
        qputenv("TZ", "HRT" + sign + offset.sliced(1).toLatin1() + ":00");
    }
    ~TimeZoneOf()
    {
        if (m_before)
            qputenv("TZ", *m_before);
        else
            qunsetenv("TZ");
    }
    Q_DISABLE_COPY_MOVE(TimeZoneOf)

private:
    const std::optional<QByteArray> m_before;
};

} // namespace highraven::testing
