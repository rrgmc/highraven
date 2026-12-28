#include "notices/NoticeSounds.h"

namespace highraven
{

using namespace Qt::StringLiterals;

const QString &NoticeSounds::of(const QString &kind) const
{
    if (kind == "needs_input"_L1 || kind == "may_need_input"_L1)
        return questions;
    return kind == "error"_L1 || kind == "stuck"_L1 ? failures : others;
}

QJsonObject NoticeSounds::toJson() const
{
    return {{"questions"_L1, questions}, {"failures"_L1, failures}, {"others"_L1, others}};
}

NoticeSounds NoticeSounds::fromJson(const QJsonObject &json)
{
    const NoticeSounds first;
    return {.questions = json.value("questions"_L1).toString(first.questions),
            .failures = json.value("failures"_L1).toString(first.failures),
            .others = json.value("others"_L1).toString(first.others)};
}

} // namespace highraven
