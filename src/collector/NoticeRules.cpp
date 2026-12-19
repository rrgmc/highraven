#include "collector/NoticeRules.h"

#include <QJsonObject>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

struct NamedKind {
    QLatin1StringView name; // Notice::kind
    bool NoticeRules::*value;
};

// M7 adds its kinds here.
constexpr NamedKind kKinds[] = {
    {"ci_failed"_L1, &NoticeRules::ciFailed},
    {"pr_merged"_L1, &NoticeRules::prMerged},
};

} // namespace

std::optional<NoticeRules> NoticeRules::fromJson(const QJsonValue &json, QString &error)
{
    NoticeRules rules;
    if (json.isUndefined())
        return rules;
    if (!json.isObject()) {
        error = u"\"notify\" is not an object such as {\"ci_failed\": true}"_s;
        return std::nullopt;
    }
    const QJsonObject object = json.toObject();
    for (auto it = object.begin(); it != object.end(); ++it) {
        const auto kind =
            std::find_if(std::begin(kKinds), std::end(kKinds),
                         [&it](const NamedKind &known) { return known.name == it.key(); });
        if (kind == std::end(kKinds)) {
            error = u"unknown notice \"%1\" in \"notify\""_s.arg(it.key());
            return std::nullopt;
        }
        if (!it.value().isBool()) {
            error = u"\"%1\" in \"notify\" is not true or false"_s.arg(it.key());
            return std::nullopt;
        }
        rules.*(kind->value) = it.value().toBool();
    }
    return rules;
}

} // namespace highraven
