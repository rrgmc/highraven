#pragma once

#include <QByteArray>
#include <QString>

#include <optional>

namespace highraven
{

// Bytes as they are in files and messages: lower-case hexadecimal digits. Reading is strict, so
// that a value has one way to be written: exactly `count` bytes, or nothing.
QString toHex(const QByteArray &bytes);
std::optional<QByteArray> fromHex(QStringView text, qsizetype count);

} // namespace highraven
