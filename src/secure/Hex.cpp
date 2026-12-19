#include "secure/Hex.h"

#include <algorithm>

namespace highraven
{

QString toHex(const QByteArray &bytes)
{
    return QString::fromLatin1(bytes.toHex());
}

std::optional<QByteArray> fromHex(QStringView text, qsizetype count)
{
    const auto isDigit = [](QChar c) {
        return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) ||
               (c >= QLatin1Char('a') && c <= QLatin1Char('f'));
    };
    if (text.size() != count * 2 || !std::all_of(text.begin(), text.end(), isDigit))
        return std::nullopt;
    return QByteArray::fromHex(text.toLatin1());
}

} // namespace highraven
