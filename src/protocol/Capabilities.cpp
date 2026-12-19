#include "protocol/Capabilities.h"

#include "protocol/Json.h"
#include "protocol/Names.h"
#include "protocol/Text.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr qsizetype kMaxTitleSource = 100;

constexpr NameOf<Capabilities::Wait> kWaits[] = {
    {Capabilities::Wait::Announced, "announced"_L1},
    {Capabilities::Wait::Inferred, "inferred"_L1},
    {Capabilities::Wait::None, "none"_L1},
};

constexpr NameOf<Capabilities::TokenUse> kTokenUses[] = {
    {Capabilities::TokenUse::Totals, "totals"_L1},
    {Capabilities::TokenUse::PerTurn, "per_turn"_L1},
    {Capabilities::TokenUse::None, "none"_L1},
};

} // namespace

QString toText(Capabilities::Wait wait)
{
    return nameOf(kWaits, wait);
}

QString toText(Capabilities::TokenUse use)
{
    return nameOf(kTokenUses, use);
}

QJsonObject Capabilities::toJson() const
{
    // Whole, unlike the rest: that something is not reported has to be said.
    QJsonObject json{{"needs"_L1, QJsonObject{{"approval"_L1, toText(approval)},
                                              {"question"_L1, toText(question)}}},
                     {"subagents"_L1, subagents},
                     {"session_end"_L1, sessionEnd},
                     {"tokens"_L1, toText(tokens)},
                     {"context_window"_L1, contextWindow},
                     {"background"_L1, background}};
    put(json, "title"_L1, title);
    return json;
}

Capabilities Capabilities::fromJson(const QJsonObject &json)
{
    Capabilities read;
    const QJsonObject needs = json.value("needs"_L1).toObject();
    read.approval = valueOf(kWaits, needs.value("approval"_L1).toString()).value_or(read.approval);
    read.question = valueOf(kWaits, needs.value("question"_L1).toString()).value_or(read.question);
    read.subagents = json.value("subagents"_L1).toBool(read.subagents);
    read.sessionEnd = json.value("session_end"_L1).toBool(read.sessionEnd);
    read.tokens = valueOf(kTokenUses, json.value("tokens"_L1).toString()).value_or(read.tokens);
    read.contextWindow = json.value("context_window"_L1).toBool(read.contextWindow);
    read.background = json.value("background"_L1).toBool(read.background);
    read.title = cleanName(json.value("title"_L1).toString(), kMaxTitleSource);
    return read;
}

} // namespace highraven
