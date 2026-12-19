#pragma once

#include <QJsonObject>
#include <QString>

namespace highraven
{

// What an agent can report about its sessions (docs/protocol.md, "Capabilities"). What it does not
// say counts as reported in full, so the defaults here are those of an agent that says nothing.
struct Capabilities {
    // How it becomes known that a session waits for me.
    enum class Wait {
        Announced, // the agent says so
        Inferred,  // it is guessed, from silence or from a text
        None       // it cannot be known
    };
    enum class TokenUse {
        Totals,  // of the whole session
        PerTurn, // of each turn, or each reply
        None
    };

    Wait approval = Wait::Announced;
    Wait question = Wait::Announced;
    bool subagents = true;
    bool sessionEnd = true;
    TokenUse tokens = TokenUse::Totals;
    bool contextWindow = true; // the size of the model's window
    bool background = true;    // that work goes on after the turn's end
    QString title;             // where titles come from, such as "first_prompt"

    QJsonObject toJson() const;
    // A value that only a newer version knows is as if it were not said.
    static Capabilities fromJson(const QJsonObject &json);
    bool operator==(const Capabilities &) const = default;
};

QString toText(Capabilities::Wait wait);
QString toText(Capabilities::TokenUse use);

} // namespace highraven
