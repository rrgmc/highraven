#include "secure/Tls.h"

#include "secure/CollectorIdentity.h"

#include <QSslSocket>

namespace highraven
{

bool useSystemTls()
{
    for (const char *name : {"schannel", "securetransport"}) {
        const QString backend = QString::fromLatin1(name);
        if (QSslSocket::availableBackends().contains(backend)) {
            if (QSslSocket::activeBackend() != backend && !QSslSocket::setActiveBackend(backend))
                qWarning("TLS was used before the system's own could be chosen");
            break;
        }
    }
    return QSslSocket::supportsSsl();
}

QSslConfiguration serverTls(const CollectorIdentity &identity)
{
    QSslConfiguration configuration = QSslConfiguration::defaultConfiguration();
    configuration.setLocalCertificate(identity.certificate());
    configuration.setPrivateKey(identity.key());
    configuration.setPeerVerifyMode(QSslSocket::VerifyNone);
    configuration.setProtocol(QSsl::TlsV1_2OrLater);
    return configuration;
}

} // namespace highraven
