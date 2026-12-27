#include "protocol/Json.h"

#include <cmath>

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

std::optional<int> wholeNumberAt(const QJsonObject &json, QLatin1StringView key, int least,
                                 int most)
{
    const QJsonValue value = json.value(key);
    const double number = value.toDouble();
    if (!value.isDouble() || number < least || number > most || std::floor(number) != number)
        return std::nullopt;
    return static_cast<int>(number);
}

} // namespace highraven
