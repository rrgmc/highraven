#include "protocol/SessionMark.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject SessionMark::toJson() const
{
    QJsonObject json{{"session"_L1, session}, {"at"_L1, timeToText(at)}};
    if (kind == Kind::Archived)
        json.insert("archived"_L1, archived);
    else
        json.insert("category"_L1, category ? QJsonValue(*category) : QJsonValue());
    return json;
}

QList<SessionMark> SessionMark::fromJson(const QJsonObject &json, QString *error)
{
    const auto fail = [error](const QString &why) {
        if (error)
            *error = why;
        return QList<SessionMark>();
    };
    const QJsonValue session = json.value("session"_L1);
    if (!session.isString() || session.toString().isEmpty())
        return fail(u"\"session\" is not a session's ID"_s);
    const Time at = timeAt(json, "at"_L1);
    if (!isSet(at))
        return fail(u"\"at\" is not a time"_s);

    QList<SessionMark> marks;
    if (json.contains("archived"_L1)) {
        const QJsonValue archived = json.value("archived"_L1);
        if (!archived.isBool())
            return fail(u"\"archived\" is not true or false"_s);
        marks.append({session.toString(), Kind::Archived, archived.toBool(), std::nullopt, at});
    }
    if (json.contains("category"_L1)) {
        const QJsonValue value = json.value("category"_L1);
        std::optional<qint64> category;
        if (!value.isNull()) {
            category = value.toInteger(-1);
            if (*category < 0)
                return fail(u"\"category\" is not a category's ID or null"_s);
        }
        marks.append({session.toString(), Kind::Category, false, category, at});
    }
    if (marks.isEmpty())
        return fail(u"the mark has neither \"archived\" nor \"category\""_s);
    return marks;
}

} // namespace highraven
