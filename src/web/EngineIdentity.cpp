// After src/web/EngineIdentity.cpp of Mirante Pages (https://github.com/rrgmc/mirantepages).
#include "web/EngineIdentity.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QWebEngineProfile>
#include <QWebEngineScript>
#include <QWebEngineScriptCollection>
#include <QWebEngineUrlRequestInfo>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Shows the user agent to JavaScript on the origins, before a page's own scripts run.
QString identityScript(const QString &userAgent, const QStringList &origins)
{
    // The values as JSON, which is also JavaScript.
    const QString values =
        QString::fromUtf8(QJsonDocument(QJsonArray{userAgent, QJsonArray::fromStringList(origins)})
                              .toJson(QJsonDocument::Compact));
    // self.origin and not the location: a blank frame has the origin of the page around it.
    return uR"JS((function () {
    'use strict';
    const [userAgent, origins] = %1;
    if (!origins.includes(self.origin))
        return;
    const define = (name, value) => {
        try {
            Object.defineProperty(Navigator.prototype, name,
                                  { get: () => value, configurable: true, enumerable: true });
        } catch (e) {
        }
    };
    define('userAgent', userAgent);
    define('appVersion', userAgent.replace(/^Mozilla\//, ''));
})();
)JS"_s.arg(values);
}

} // namespace

QStringList engineIdentityOrigins()
{
    return {u"https://accounts.google.com"_s, u"https://accounts.youtube.com"_s};
}

QString originOf(const QUrl &url)
{
    const QString scheme = url.scheme();
    const int ownPort = scheme == "https"_L1 ? 443 : scheme == "http"_L1 ? 80 : -1;
    QString origin = scheme + u"://"_s + url.host(QUrl::FullyEncoded);
    if (url.port() != -1 && url.port() != ownPort)
        origin += u':' + QString::number(url.port());
    return origin;
}

void setEngineIdentity(QWebEngineProfile *profile, const QString &engineAgent,
                       const QString &plainAgent, const QStringList &origins)
{
    profile->setHttpUserAgent(plainAgent);
    profile->setUrlRequestInterceptor(new EngineIdentityInterceptor(engineAgent, origins, profile));
    QWebEngineScript script;
    script.setName(u"highraven-engine-identity"_s);
    script.setSourceCode(identityScript(engineAgent, origins));
    script.setInjectionPoint(QWebEngineScript::DocumentCreation);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(true);
    profile->scripts()->insert(script);
}

EngineIdentityInterceptor::EngineIdentityInterceptor(const QString &engineAgent,
                                                     const QStringList &origins, QObject *parent)
    : QWebEngineUrlRequestInterceptor(parent), m_engineAgent(engineAgent.toUtf8()),
      m_origins(origins)
{
}

void EngineIdentityInterceptor::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    if (m_origins.contains(originOf(info.requestUrl())))
        info.setHttpHeader("User-Agent"_ba, m_engineAgent);
}

} // namespace highraven
