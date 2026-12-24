#include "protocol/Attention.h"

#include "protocol/Json.h"

namespace highraven
{

using namespace Qt::StringLiterals;

QJsonObject SessionAttention::toJson() const
{
    // Both answers are always said: a reader must not have to know what is meant without them.
    QJsonObject json{{"level"_L1, level}, {"counts"_L1, counts}, {"dimmed"_L1, dimmed}};
    put(json, "note"_L1, note);
    put(json, "since"_L1, since);
    return json;
}

SessionAttention SessionAttention::fromJson(const QJsonObject &json)
{
    return {.level = json.value("level"_L1).toString(),
            .note = json.value("note"_L1).toString(),
            .since = timeAt(json, "since"_L1),
            .counts = json.value("counts"_L1).toBool(),
            .dimmed = json.value("dimmed"_L1).toBool()};
}

QJsonObject AttentionChoice::toJson() const
{
    QJsonObject json{{"id"_L1, id}, {"name"_L1, name}};
    put(json, "about"_L1, about);
    put(json, "icon"_L1, icon);
    put(json, "default"_L1, isDefault);
    return json;
}

AttentionChoice AttentionChoice::fromJson(const QJsonObject &json)
{
    return {.id = json.value("id"_L1).toString(),
            .name = json.value("name"_L1).toString(),
            .about = json.value("about"_L1).toString(),
            .icon = json.value("icon"_L1).toString(),
            .isDefault = json.value("default"_L1).toBool()};
}

QJsonObject AttentionChoices::toJson() const
{
    return {{"levels"_L1, toJsonArray(levels)}, {"switches"_L1, toJsonArray(switches)}};
}

AttentionChoices AttentionChoices::fromJson(const QJsonObject &json)
{
    return {.levels = fromJsonArray<AttentionChoice>(json.value("levels"_L1).toArray()),
            .switches = fromJsonArray<AttentionChoice>(json.value("switches"_L1).toArray())};
}

} // namespace highraven
