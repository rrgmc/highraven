#include "secure/TestTls.h"

#include "secure/Tls.h"

#include <QSslSocket>

#include <cstdio>

namespace highraven
{

bool chooseTestTls()
{
    const QString wanted = qEnvironmentVariable("HIGHRAVEN_TEST_TLS");
    const bool chosen = wanted.isEmpty()
                            ? useSystemTls()
                            : QSslSocket::availableBackends().contains(wanted) &&
                                  QSslSocket::setActiveBackend(wanted) && QSslSocket::supportsSsl();
    // Beside the test's own output, which says which one it was.
    std::fprintf(stderr, "TLS: %s %s\n",
                 qPrintable(chosen ? QSslSocket::activeBackend() : wanted + " is not here"),
                 chosen ? qPrintable(QSslSocket::sslLibraryVersionString()) : "");
    return chosen;
}

} // namespace highraven
