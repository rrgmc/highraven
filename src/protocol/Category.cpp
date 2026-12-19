#include "protocol/Category.h"

#include "protocol/Json.h"
#include "protocol/Names.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr NameOf<SessionCategory::Source> kSources[] = {
    {SessionCategory::Source::None, "none"_L1},
    {SessionCategory::Source::Project, "project"_L1},
    {SessionCategory::Source::Manual, "manual"_L1},
};

} // namespace

QJsonObject Category::toJson() const
{
    return {{"id"_L1, id}, {"name"_L1, name}, {"colour"_L1, colour}};
}

Category Category::fromJson(const QJsonObject &json)
{
    return {json.value("id"_L1).toInteger(), json.value("name"_L1).toString(),
            json.value("colour"_L1).toString()};
}

QJsonObject Categories::toJson() const
{
    QJsonObject defaults;
    for (auto it = projects.cbegin(); it != projects.cend(); ++it)
        defaults.insert(it.key(), it.value());
    return {{"categories"_L1, toJsonArray(categories)}, {"projects"_L1, defaults}};
}

Categories Categories::fromJson(const QJsonObject &json)
{
    Categories all;
    all.categories = fromJsonArray<Category>(json.value("categories"_L1).toArray());
    const QJsonObject defaults = json.value("projects"_L1).toObject();
    for (auto it = defaults.begin(); it != defaults.end(); ++it)
        all.projects.insert(it.key(), it.value().toInteger());
    return all;
}

QJsonObject SessionCategory::toJson() const
{
    QJsonObject json{{"id"_L1, id}, {"source"_L1, nameOf(kSources, source)}};
    put(json, "name"_L1, name);
    put(json, "colour"_L1, colour);
    return json;
}

SessionCategory SessionCategory::fromJson(const QJsonObject &json)
{
    return {json.value("id"_L1).toInteger(), json.value("name"_L1).toString(),
            json.value("colour"_L1).toString(),
            valueOf(kSources, json.value("source"_L1).toString()).value_or(Source::None)};
}

} // namespace highraven
