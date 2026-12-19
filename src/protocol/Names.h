#pragma once

// For the .cpp files of this library: the texts of an enum's values, in a table of pairs.

#include <QLatin1StringView>
#include <QString>
#include <QStringView>

#include <optional>
#include <utility>

namespace highraven
{

template <typename Enum>
using NameOf = std::pair<Enum, QLatin1StringView>;

template <typename Enum, std::size_t count>
QString nameOf(const NameOf<Enum> (&names)[count], Enum value)
{
    for (const auto &[candidate, name] : names) {
        if (candidate == value)
            return QString(name);
    }
    return {};
}

template <typename Enum, std::size_t count>
std::optional<Enum> valueOf(const NameOf<Enum> (&names)[count], QStringView text)
{
    for (const auto &[value, name] : names) {
        if (text == name)
            return value;
    }
    return std::nullopt;
}

} // namespace highraven
