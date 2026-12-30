// After src/web/EngineIdentity.h of Mirante Pages (https://github.com/rrgmc/mirantepages).
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QWebEngineUrlRequestInterceptor>

class QWebEngineProfile;

namespace highraven
{

// The web folders leave "QtWebEngine/<version>" out of their user agent, as some sites refuse it.
// Google's sign-in pages refuse the opposite: a browser that looks like Chrome and is not. So on
// their origins every page reports the engine's own user agent (docs/design.md, "The page in a
// tab").

// The origins that see the engine's own user agent, such as "https://accounts.google.com".
QStringList engineIdentityOrigins();

// The origin of an address, as self.origin of JavaScript has it: the scheme, the host, and the port
// unless it is the scheme's own.
QString originOf(const QUrl &url);

// The profile reports `plainAgent` to every site, except to `origins`, which see `engineAgent`, in
// requests and in JavaScript. To be called once, when the profile is made.
void setEngineIdentity(QWebEngineProfile *profile, const QString &engineAgent,
                       const QString &plainAgent,
                       const QStringList &origins = engineIdentityOrigins());

// Sends the engine's user agent with the requests to the origins. Qt ignores a header that is set
// on the request after a redirect, so that one keeps the user agent of the request before it, on
// the way to the origins and back (docs/platforms.md, "Qt WebEngine").
class EngineIdentityInterceptor : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT

public:
    EngineIdentityInterceptor(const QString &engineAgent, const QStringList &origins,
                              QObject *parent = nullptr);

    void interceptRequest(QWebEngineUrlRequestInfo &info) override;

private:
    const QByteArray m_engineAgent;
    const QStringList m_origins;
};

} // namespace highraven
