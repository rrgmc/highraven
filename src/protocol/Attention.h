#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// How much I let a session disturb me (docs/protocol.md, "Attention"), as GET /sessions has it. The
// collector works out what that means, so a program that does not know the level still counts and
// draws the session rightly. A session that I said nothing of has none.
struct SessionAttention {
    // The longest note, in characters.
    static constexpr qsizetype kMaxNote = 200;

    QString level;     // AttentionChoice::id
    QString note = {}; // one line of mine, or empty
    Time since{};      // when I set the level
    // What the session waits for now depends on me. False too while it waits for nothing.
    bool counts = false;
    bool dimmed = false; // how its line is drawn
    // The level puts the session off, so a list can have it last (Session::isPutOff()).
    bool held = false;

    QJsonObject toJson() const;
    static SessionAttention fromJson(const QJsonObject &json);
    bool operator==(const SessionAttention &) const = default;
};

// The switch of a session that I want to find again (docs/protocol.md, "Attention"): the only one
// that an app knows by its ID, as a list can put these sessions first.
inline constexpr QLatin1StringView kFavoriteSwitch{"favorite"};

// One level or one switch that the collector has, for the menus.
struct AttentionChoice {
    QString id;
    QString name;
    QString about = {}; // one short sentence: iOS cuts it after three lines of a menu
    QString icon = {};  // an ID of the icon set (docs/pills.md, "The icon set")
    // The level of a session that has no SessionAttention.
    bool isDefault = false;

    QJsonObject toJson() const;
    static AttentionChoice fromJson(const QJsonObject &json);
    bool operator==(const AttentionChoice &) const = default;
};

// GET /attention: what there is to choose from, in the order of the menu.
struct AttentionChoices {
    QList<AttentionChoice> levels;
    QList<AttentionChoice> switches;

    bool isEmpty() const { return levels.isEmpty() && switches.isEmpty(); }
    // Where the level of `attention` is in the list: the default one for a session without. -1 for
    // one that is not in it.
    qsizetype indexOf(const std::optional<SessionAttention> &attention) const;
    // Null for one that is not in the list, such as before it is loaded.
    const AttentionChoice *levelOf(const std::optional<SessionAttention> &attention) const;
    const AttentionChoice *switchOf(const QString &id) const;

    QJsonObject toJson() const;
    static AttentionChoices fromJson(const QJsonObject &json);
    bool operator==(const AttentionChoices &) const = default;
};

} // namespace highraven
