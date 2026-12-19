#pragma once

#include <QByteArray>
#include <QSslCertificate>
#include <QString>

#include <optional>

namespace highraven
{

// Which key a collector has, and so which collector it is: the SHA-256 of the public key's
// SubjectPublicKeyInfo. There is one way to write it, for config files, messages and people: 64
// lower-case hexadecimal digits.
class Fingerprint
{
public:
    // Of nobody. No server has it.
    Fingerprint() = default;

    static Fingerprint ofPublicKey(const QByteArray &subjectPublicKeyInfo);
    // Null when the certificate is, or when Qt does not know its kind of key.
    static Fingerprint of(const QSslCertificate &certificate);
    // Nothing for anything but the one way to write it.
    static std::optional<Fingerprint> fromString(QStringView text);

    bool isNull() const { return m_hash.isEmpty(); }
    QString toString() const { return QString::fromLatin1(m_hash.toHex()); }
    QByteArray bytes() const { return m_hash; }

    friend bool operator==(const Fingerprint &, const Fingerprint &) = default;

private:
    explicit Fingerprint(const QByteArray &hash) : m_hash(hash) {}

    QByteArray m_hash; // 32 bytes, or none
};

} // namespace highraven
