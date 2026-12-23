#include "protocol/PillLook.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Text.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr NameOf<PillLook::Shows> kShows[] = {
    {PillLook::Shows::Name, "name"_L1},
    {PillLook::Shows::Text, "text"_L1},
    {PillLook::Shows::Icon, "icon"_L1},
};

} // namespace

QString PillLook::labelFor(const QString &name) const
{
    switch (shows) {
    case Shows::Icon:
        return {};
    case Shows::Text:
        return text.isEmpty() ? name : text;
    case Shows::Name:
        break;
    }
    return name;
}

QJsonObject ChosenLook::toJson() const
{
    QJsonObject json{
        {"field"_L1, field}, {"value"_L1, value}, {"shows"_L1, nameOf(kShows, look.shows)}};
    put(json, "icon"_L1, look.icon);
    put(json, "text"_L1, look.text);
    return json;
}

std::optional<ChosenLook> ChosenLook::fromJson(const QJsonObject &json, QString &error)
{
    const auto fail = [&error](const QString &why) {
        error = why;
        return std::nullopt;
    };
    for (const QLatin1StringView key : {"field"_L1, "value"_L1, "icon"_L1, "shows"_L1, "text"_L1}) {
        if (const QJsonValue value = json.value(key); !value.isUndefined() && !value.isString())
            return fail(u"\"%1\" is not a text"_s.arg(key));
    }
    ChosenLook chosen;
    chosen.field = json.value("field"_L1).toString();
    if (chosen.field != "agent"_L1 && chosen.field != "project"_L1 &&
        chosen.field != "machine"_L1 && chosen.field != "account"_L1)
        return fail(u"\"field\" is not agent, project, machine or account"_s);
    chosen.value = json.value("value"_L1).toString();
    if (chosen.value.trimmed().isEmpty() || chosen.value.size() > kMostValue)
        return fail(u"\"value\" is empty or has over %1 characters"_s.arg(kMostValue));
    chosen.look.icon = json.value("icon"_L1).toString();
    if (chosen.look.icon.size() > PillLook::kMostIcon)
        return fail(u"\"icon\" has over %1 characters"_s.arg(PillLook::kMostIcon));
    const auto shows = valueOf(kShows, json.value("shows"_L1).toString(u"name"_s));
    if (!shows)
        return fail(u"\"shows\" is not name, text or icon"_s);
    chosen.look.shows = *shows;
    const QString text = json.value("text"_L1).toString().simplified();
    chosen.look.text = cleanName(text, PillLook::kMostText);
    if (chosen.look.text != cleanName(text, PillLook::kMostText + 1))
        return fail(u"\"text\" has over %1 characters"_s.arg(PillLook::kMostText));
    return chosen;
}

PillLook PillLooks::of(const QString &field, const QString &value) const
{
    return m_looks.value({field, value});
}

void PillLooks::set(const QString &field, const QString &value, const PillLook &look)
{
    if (look.isPlain())
        m_looks.remove({field, value});
    else
        m_looks.insert({field, value}, look);
}

QList<ChosenLook> PillLooks::all() const
{
    QList<ChosenLook> all;
    for (auto it = m_looks.cbegin(); it != m_looks.cend(); ++it)
        all.append({it.key().first, it.key().second, *it});
    return all;
}

QJsonArray PillLooks::toJson() const
{
    QJsonArray array;
    for (const ChosenLook &chosen : all())
        array.append(chosen.toJson());
    return array;
}

PillLooks PillLooks::fromJson(const QJsonArray &json)
{
    PillLooks looks;
    for (const auto &value : json) {
        const QJsonObject one = value.toObject();
        const QString field = one.value("field"_L1).toString();
        const QString of = one.value("value"_L1).toString();
        const QString icon = one.value("icon"_L1).toString();
        if (field.isEmpty() || of.isEmpty() || field.size() > ChosenLook::kMostValue ||
            of.size() > ChosenLook::kMostValue || icon.size() > PillLook::kMostIcon)
            continue;
        if (looks.size() >= kMost)
            break;
        looks.set(
            field, of,
            {icon,
             valueOf(kShows, one.value("shows"_L1).toString()).value_or(PillLook::Shows::Name),
             cleanName(one.value("text"_L1).toString(), PillLook::kMostText)});
    }
    return looks;
}

} // namespace highraven
