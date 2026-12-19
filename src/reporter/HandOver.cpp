#include "reporter/HandOver.h"

#include <QJsonDocument>

#include <algorithm>

namespace highraven
{

bool isEventId(const QString &id)
{
    return id.size() == 32 && std::all_of(id.cbegin(), id.cend(), [](QChar c) {
               return (c >= u'0' && c <= u'9') || (c >= u'a' && c <= u'f');
           });
}

std::optional<HandOver> HandOver::fromJson(const QByteArray &json)
{
    QJsonDocument document = QJsonDocument::fromJson(json);
    if (document.isNull()) {
        // Half a character, such as from a text that a tool cut, would cost the whole event.
        document = QJsonDocument::fromJson(QString::fromUtf8(json).toUtf8());
    }
    const QJsonObject object = document.object();
    HandOver event;
    event.id = object[u"id"].toString();
    event.at = QDateTime::fromString(object[u"at"].toString(), Qt::ISODateWithMs);
    event.agent = object[u"agent"].toString();
    event.account = object[u"account"].toString();
    event.configDir = object[u"config_dir"].toString();
    event.remoteControl = object[u"remote_control"].toBool();
    event.remoteSession = object[u"remote_session"].toString();
    event.appSession = object[u"app_session"].toString();
    event.version = object[u"version"].toString();
    event.input = object[u"input"].toObject();
    if (!isEventId(event.id) || !event.at.isValid() || !object[u"input"].isObject())
        return std::nullopt;
    return event;
}

QByteArray HandOver::toJson() const
{
    QJsonObject object{
        {QStringLiteral("id"), id},
        {QStringLiteral("at"), at.toUTC().toString(Qt::ISODateWithMs)},
        {QStringLiteral("agent"), agent},
        {QStringLiteral("remote_control"), remoteControl},
        {QStringLiteral("version"), version},
        {QStringLiteral("input"), input},
    };
    if (!account.isEmpty())
        object[QStringLiteral("account")] = account;
    if (!configDir.isEmpty())
        object[QStringLiteral("config_dir")] = configDir;
    if (!remoteSession.isEmpty())
        object[QStringLiteral("remote_session")] = remoteSession;
    if (!appSession.isEmpty())
        object[QStringLiteral("app_session")] = appSession;
    return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

} // namespace highraven
