#include "protocol/Json.h"

namespace highraven
{

void put(QJsonObject &json, QLatin1StringView key, const QString &value)
{
    if (!value.isEmpty())
        json.insert(key, value);
}

void put(QJsonObject &json, QLatin1StringView key, Time value)
{
    if (isSet(value))
        json.insert(key, timeToText(value));
}

void put(QJsonObject &json, QLatin1StringView key, const QStringList &values)
{
    if (!values.isEmpty())
        json.insert(key, QJsonArray::fromStringList(values));
}

void put(QJsonObject &json, QLatin1StringView key, qint64 value)
{
    if (value != 0)
        json.insert(key, value);
}

void put(QJsonObject &json, QLatin1StringView key, bool value)
{
    if (value)
        json.insert(key, true);
}

Time timeAt(const QJsonObject &json, QLatin1StringView key)
{
    return timeFromText(json.value(key).toString());
}

QStringList textsAt(const QJsonObject &json, QLatin1StringView key)
{
    QStringList texts;
    const QJsonArray array = json.value(key).toArray();
    for (const auto &value : array) {
        if (value.isString())
            texts.append(value.toString());
    }
    return texts;
}

} // namespace highraven
