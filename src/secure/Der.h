#pragma once

#include <QByteArray>

#include <optional>

namespace highraven
{

// Just enough of ASN.1's DER to write an RSA key and a self-signed certificate, and to read back
// what was written here. It is not for what a stranger sends: Qt reads a server's certificate.

// The numbers of an RSA key, each with its highest byte first, as PKCS#1 names them.
struct RsaNumbers {
    QByteArray modulus;
    QByteArray publicExponent;
    QByteArray privateExponent;
    QByteArray prime1;
    QByteArray prime2;
    QByteArray exponent1;
    QByteArray exponent2;
    QByteArray coefficient;
};

// PKCS#1's RSAPrivateKey, and back.
QByteArray rsaPrivateKeyDer(const RsaNumbers &numbers);
std::optional<RsaNumbers> readRsaPrivateKey(const QByteArray &der);

// The key's public half as a SubjectPublicKeyInfo, which is what a fingerprint is made of.
QByteArray subjectPublicKeyInfo(const RsaNumbers &numbers);

// What a certificate's signature covers: version 3, no extensions, `commonName` as both the issuer
// and the subject, and valid from 2020 to the end of 2099. Nobody looks at the dates, and fixed
// ones are also right on a machine whose clock is wrong.
QByteArray certificateBody(const QByteArray &serial, const QByteArray &commonName,
                           const QByteArray &subjectPublicKeyInfo);
// The finished certificate. The signature is RSA's PKCS#1 v1.5 with SHA-256.
QByteArray signedCertificate(const QByteArray &body, const QByteArray &signature);

struct CertificateParts {
    QByteArray body;
    QByteArray signature;
};
std::optional<CertificateParts> readCertificate(const QByteArray &der);

} // namespace highraven
