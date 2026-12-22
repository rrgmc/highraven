#include "protocol/OpenLinks.h"

#include "protocol/Json.h"

#include <QRegularExpression>
#include <QUrl>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxLink = 500;

QString pageOf(const QString &text)
{
    const QUrl url(text, QUrl::StrictMode);
    const bool isPage = text.size() <= kMaxLink && url.isValid() && url.scheme() == "https"_L1 &&
                        !url.host().isEmpty() && url.userInfo().isEmpty();
    return isPage ? text : QString();
}

// The app's other links can do more than show a session, such as take it over or begin a new one
// with a prompt. A new agent's app adds its form here.
QString appLinkOf(const QString &text)
{
    static const QRegularExpression known(QRegularExpression::anchoredPattern(
        u"claude://claude\\.ai/(code/session_|epitaxy/local_)[A-Za-z0-9-]{1,100}"_s));
    return known.match(text).hasMatch() ? text : QString();
}

} // namespace

QJsonObject OpenLinks::toJson() const
{
    QJsonObject json;
    put(json, "web"_L1, web);
    put(json, "app"_L1, app);
    put(json, "local"_L1, local);
    put(json, "terminal"_L1, terminal);
    return json;
}

OpenLinks OpenLinks::fromJson(const QJsonObject &json)
{
    return {pageOf(json.value("web"_L1).toString()), appLinkOf(json.value("app"_L1).toString()),
            appLinkOf(json.value("local"_L1).toString()), json.value("terminal"_L1).toBool()};
}

} // namespace highraven
