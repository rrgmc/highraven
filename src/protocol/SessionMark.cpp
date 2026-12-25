#include "protocol/SessionMark.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// Longer than the ID of any level or switch.
constexpr qsizetype kMaxId = 64;

struct NamedKind {
    SessionMark::Kind kind;
    QLatin1StringView name; // also its key in an entry
};
constexpr NamedKind kKinds[] = {
    {SessionMark::Kind::Archived, "archived"_L1},
    {SessionMark::Kind::Category, "category"_L1},
    {SessionMark::Kind::Attention, "attention"_L1},
    {SessionMark::Kind::Switch, "switch"_L1},
};

bool isId(const QString &id)
{
    return !id.isEmpty() && id.size() <= kMaxId;
}

} // namespace

SessionMark::Kinds SessionMark::allKinds()
{
    Kinds all;
    for (const NamedKind &one : kKinds)
        all |= one.kind;
    return all;
}

QStringList SessionMark::namesOf(Kinds kinds)
{
    QStringList names;
    for (const NamedKind &one : kKinds) {
        if (kinds.testFlag(one.kind))
            names.append(one.name);
    }
    return names;
}

SessionMark::Kinds SessionMark::kindsOf(const QStringList &names)
{
    Kinds kinds;
    for (const NamedKind &one : kKinds) {
        if (names.contains(one.name))
            kinds |= one.kind;
    }
    return kinds;
}

QJsonObject SessionMark::toJson() const
{
    QJsonObject json{{"session"_L1, session}, {"at"_L1, timeToText(at)}};
    switch (kind) {
    case Kind::Archived:
        json.insert("archived"_L1, archived);
        break;
    case Kind::Category:
        json.insert("category"_L1, category ? QJsonValue(*category) : QJsonValue());
        break;
    case Kind::Attention: {
        QJsonObject said{{"level"_L1, id}};
        put(said, "note"_L1, note);
        put(said, "since"_L1, since);
        put(said, "wait"_L1, wait);
        put(said, "known_until"_L1, knownUntil);
        json.insert("attention"_L1, said);
        break;
    }
    case Kind::Switch:
        json.insert("switch"_L1, QJsonObject{{"id"_L1, id}, {"on"_L1, isOn}});
        break;
    }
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
    if (json.contains("attention"_L1)) {
        const QJsonObject said = json.value("attention"_L1).toObject();
        SessionMark mark{session.toString(), Kind::Attention, false, std::nullopt, at};
        mark.id = said.value("level"_L1).toString();
        if (!isId(mark.id))
            return fail(u"\"attention\" has no level's ID"_s);
        mark.note = said.value("note"_L1).toString();
        mark.since = timeAt(said, "since"_L1);
        mark.wait = said.value("wait"_L1).toString();
        mark.knownUntil = timeAt(said, "known_until"_L1);
        if (!isSet(mark.since))
            return fail(u"\"attention\" has no \"since\""_s);
        marks.append(mark);
    }
    if (json.contains("switch"_L1)) {
        const QJsonObject said = json.value("switch"_L1).toObject();
        SessionMark mark{session.toString(), Kind::Switch, false, std::nullopt, at};
        mark.id = said.value("id"_L1).toString();
        const QJsonValue on = said.value("on"_L1);
        if (!isId(mark.id) || !on.isBool())
            return fail(u"\"switch\" has no ID, or no \"on\" that is true or false"_s);
        mark.isOn = on.toBool();
        marks.append(mark);
    }
    if (marks.isEmpty())
        return fail(u"the mark has none of the kinds that this collector takes"_s);
    return marks;
}

} // namespace highraven
