#pragma once

#include "secure/Fingerprint.h"

#include <QSslCertificate>
#include <QSslKey>
#include <QString>

#include <optional>

namespace highraven
{

// The collector's key and the certificate it made for itself. The key's fingerprint is the
// collector's ID: machines are paired with it, so it must never change by itself.
//
// Both are in one file, identity.pem, in the collector's folder. Replacing a file is one step, so a
// crash leaves the whole identity or none, and never a key without its certificate.
class CollectorIdentity
{
public:
    enum class WhenMissing {
        Create, // a collector's first start
        Refuse  // it has paired machines, so a missing file is a loss to tell the user about
    };

    // Reads the identity in the folder. A file that is there and not right is an error, and is left
    // as it is: a new identity would look like another collector to every paired machine. On
    // failure gives nothing and says why in `error`.
    static std::optional<CollectorIdentity> open(const QString &folder, WhenMissing whenMissing,
                                                 QString *error);
    static QString fileIn(const QString &folder);

    const Fingerprint &fingerprint() const { return m_fingerprint; }
    const QSslCertificate &certificate() const { return m_certificate; }
    const QSslKey &key() const { return m_key; }

private:
    CollectorIdentity() = default;
    static std::optional<CollectorIdentity> fromPem(const QByteArray &pem, QString *error);

    Fingerprint m_fingerprint;
    QSslCertificate m_certificate;
    QSslKey m_key;
};

} // namespace highraven
