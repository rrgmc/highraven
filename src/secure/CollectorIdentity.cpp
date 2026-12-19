#include "secure/CollectorIdentity.h"

#include "secure/Der.h"
#include "secure/PrivateStore.h"
#include "secure/RsaKey.h"
#include "secure/SecureRandom.h"

#include <QFileInfo>

namespace highraven
{

namespace
{

// The ID cannot change without pairing every machine again, so the key is one size above what is
// enough today.
constexpr int kKeyBits = 3072;
constexpr char kKey[] = "RSA PRIVATE KEY";
constexpr char kCertificate[] = "CERTIFICATE";

QByteArray pemBlock(const QByteArray &label, const QByteArray &der)
{
    QByteArray text = "-----BEGIN " + label + "-----\n";
    const QByteArray encoded = der.toBase64();
    for (qsizetype at = 0; at < encoded.size(); at += 64)
        text += encoded.mid(at, 64) + '\n';
    return text + "-----END " + label + "-----\n";
}

// Nothing when the block is missing, there twice, or not base64.
std::optional<QByteArray> derInPem(const QByteArray &pem, const QByteArray &label)
{
    const QByteArray begin = "-----BEGIN " + label + "-----";
    const QByteArray end = "-----END " + label + "-----";
    const qsizetype from = pem.indexOf(begin);
    const qsizetype to = pem.indexOf(end);
    if (from < 0 || to < from || pem.indexOf(begin, from + 1) >= 0)
        return std::nullopt;
    QByteArray encoded = pem.mid(from + begin.size(), to - from - begin.size());
    encoded.replace('\n', QByteArray()).replace('\r', QByteArray());
    const auto decoded =
        QByteArray::fromBase64Encoding(encoded, QByteArray::AbortOnBase64DecodingErrors);
    if (!decoded || (*decoded).isEmpty())
        return std::nullopt;
    return *decoded;
}

// What the certificate calls the collector. Whoever connects can read it, so it names neither a
// person nor a machine. It is different for each key, because on Windows the copy in the user's key
// store goes by this name (secure/StoredKey.h), and two collectors must not share one.
QByteArray commonName(const Fingerprint &fingerprint)
{
    return "High Raven collector " + fingerprint.toString().first(16).toLatin1();
}

QByteArray newIdentity(QString *error)
{
    const QByteArray key = makeRsaKey(kKeyBits, error);
    if (key.isEmpty())
        return {};
    const std::optional<RsaNumbers> numbers = readRsaPrivateKey(key);
    if (!numbers) {
        *error = QStringLiteral("the system made a key of an unknown kind");
        return {};
    }
    QByteArray serial = secureRandom(16);
    serial.front() = static_cast<char>((serial.front() & 0x3f) | 0x40); // never short or negative
    const QByteArray publicKey = subjectPublicKeyInfo(*numbers);
    const QByteArray body =
        certificateBody(serial, commonName(Fingerprint::ofPublicKey(publicKey)), publicKey);
    const QByteArray signature = signWithRsaKey(key, body, error);
    if (signature.isEmpty())
        return {};
    return pemBlock(kCertificate, signedCertificate(body, signature)) + pemBlock(kKey, key);
}

} // namespace

QString CollectorIdentity::fileIn(const QString &folder)
{
    return folder + QStringLiteral("/identity.pem");
}

std::optional<CollectorIdentity> CollectorIdentity::open(const QString &folder,
                                                         WhenMissing whenMissing, QString *error)
{
    const QString file = fileIn(folder);
    if (!QFileInfo::exists(file)) {
        if (whenMissing == WhenMissing::Refuse) {
            *error = QStringLiteral("%1 is missing. It is what the paired machines know this "
                                    "collector by: put it back from a backup, or pair them again")
                         .arg(file);
            return std::nullopt;
        }
        const QByteArray pem = newIdentity(error);
        if (pem.isEmpty() || !writePrivate(file, pem, error))
            return std::nullopt;
    }
    const std::optional<QByteArray> pem = readPrivate(file, error);
    if (!pem)
        return std::nullopt;
    QString reason;
    std::optional<CollectorIdentity> identity = fromPem(*pem, &reason);
    if (!identity)
        *error = QStringLiteral("%1: %2").arg(file, reason);
    return identity;
}

std::optional<CollectorIdentity> CollectorIdentity::fromPem(const QByteArray &pem, QString *error)
{
    const std::optional<QByteArray> key = derInPem(pem, kKey);
    const std::optional<RsaNumbers> numbers = key ? readRsaPrivateKey(*key) : std::nullopt;
    if (!numbers) {
        *error = QStringLiteral("its key is missing or damaged");
        return std::nullopt;
    }
    const std::optional<QByteArray> certificate = derInPem(pem, kCertificate);
    const std::optional<CertificateParts> parts =
        certificate ? readCertificate(*certificate) : std::nullopt;
    if (!parts) {
        *error = QStringLiteral("its certificate is missing or damaged");
        return std::nullopt;
    }

    CollectorIdentity identity;
    identity.m_fingerprint = Fingerprint::ofPublicKey(subjectPublicKeyInfo(*numbers));
    identity.m_certificate = QSslCertificate(*certificate, QSsl::Der);
    identity.m_key = QSslKey(*key, QSsl::Rsa, QSsl::Der, QSsl::PrivateKey);
    // Signing the certificate again gives the same signature only when neither half has changed
    // and the two belong together.
    QString reason;
    if (Fingerprint::of(identity.m_certificate) != identity.m_fingerprint ||
        signWithRsaKey(*key, parts->body, &reason) != parts->signature) {
        *error = QStringLiteral("its key and its certificate do not belong together, or one of "
                                "them is damaged");
        return std::nullopt;
    }
    if (identity.m_key.isNull()) {
        *error = QStringLiteral("Qt cannot use its key");
        return std::nullopt;
    }
    return identity;
}

} // namespace highraven
