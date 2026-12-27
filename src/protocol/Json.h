#pragma once

#include "protocol/Time.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// What the types of this library share when they write themselves as JSON. A field that says
// nothing is left out, so that absent means "not said".

void put(QJsonObject &json, QLatin1StringView key, const QString &value);
void put(QJsonObject &json, QLatin1StringView key, Time value);
void put(QJsonObject &json, QLatin1StringView key, const QStringList &values);
void put(QJsonObject &json, QLatin1StringView key, qint64 value);
void put(QJsonObject &json, QLatin1StringView key, bool value);

Time timeAt(const QJsonObject &json, QLatin1StringView key);
QStringList textsAt(const QJsonObject &json, QLatin1StringView key);
// Nothing when it is missing, no whole number, or not between the two.
std::optional<int> wholeNumberAt(const QJsonObject &json, QLatin1StringView key, int least,
                                 int most);

// A list of values that each have toJson(), and back.
template <typename Value>
QJsonArray toJsonArray(const QList<Value> &values)
{
    QJsonArray array;
    for (const Value &value : values)
        array.append(value.toJson());
    return array;
}

template <typename Value>
QList<Value> fromJsonArray(const QJsonArray &array)
{
    QList<Value> values;
    values.reserve(array.size());
    for (const auto &value : array)
        values.append(Value::fromJson(value.toObject()));
    return values;
}

} // namespace highraven
