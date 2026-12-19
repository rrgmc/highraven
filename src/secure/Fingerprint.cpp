#include "secure/Fingerprint.h"

#include "secure/Hex.h"

#include <QCryptographicHash>
#include <QSslKey>

namespace highraven
{

Fingerprint Fingerprint::ofPublicKey(const QByteArray &subjectPublicKeyInfo)
{
    return Fingerprint(QCryptographicHash::hash(subjectPublicKeyInfo, QCryptographicHash::Sha256));
}

Fingerprint Fingerprint::of(const QSslCertificate &certificate)
{
    const QByteArray key = certificate.publicKey().toDer();
    return key.isEmpty() ? Fingerprint() : ofPublicKey(key);
}

std::optional<Fingerprint> Fingerprint::fromString(QStringView text)
{
    const std::optional<QByteArray> hash = fromHex(text, 32);
    if (!hash)
        return std::nullopt;
    return Fingerprint(*hash);
}

} // namespace highraven
