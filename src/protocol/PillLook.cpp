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

QJsonArray PillLooks::toJson() const
{
    QJsonArray array;
    for (auto it = m_looks.cbegin(); it != m_looks.cend(); ++it) {
        QJsonObject json{{"field"_L1, it.key().first},
                         {"value"_L1, it.key().second},
                         {"shows"_L1, nameOf(kShows, it->shows)}};
        put(json, "icon"_L1, it->icon);
        put(json, "text"_L1, it->text);
        array.append(json);
    }
    return array;
}

PillLooks PillLooks::fromJson(const QJsonArray &json)
{
    PillLooks looks;
    for (const auto &value : json) {
        const QJsonObject one = value.toObject();
        const QString field = one.value("field"_L1).toString();
        const QString of = one.value("value"_L1).toString();
        if (field.isEmpty() || of.isEmpty())
            continue;
        looks.set(
            field, of,
            {one.value("icon"_L1).toString(),
             valueOf(kShows, one.value("shows"_L1).toString()).value_or(PillLook::Shows::Name),
             cleanName(one.value("text"_L1).toString(), PillLook::kMostText)});
    }
    return looks;
}

} // namespace highraven
