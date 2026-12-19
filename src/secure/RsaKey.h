#pragma once

#include <QByteArray>
#include <QString>

namespace highraven
{

// The two things that each system's own cryptography does for CollectorIdentity. A private key is
// its PKCS#1 encoding (DER) and nothing else: it is never put into a key store or a keychain. On
// failure both give nothing and say why in `error`.

QByteArray makeRsaKey(int bits, QString *error);

// The PKCS#1 v1.5 signature of the data's SHA-256: the same key and data always give the same one.
QByteArray signWithRsaKey(const QByteArray &key, const QByteArray &data, QString *error);

} // namespace highraven
