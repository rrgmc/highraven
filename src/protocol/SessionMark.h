#pragma once

#include "protocol/Time.h"

#include <QFlags>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// A session's mark made by hand, such as its archive or its category, with when it was made, as
// /marks carries it between a primary and its secondary (docs/protocol.md, "Marks"). Of each kind
// the latest one counts, and of each switch for itself. Of Kind::Seen the later `seenUntil` counts,
// whatever `at` says.
struct SessionMark {
    // The most entries of one POST /marks.
    static constexpr qsizetype kMostInRequest = 500;

    enum class Kind { Archived, Category, Attention, Switch, Seen, Title };

    QString session; // its ID, as Session::id
    Kind kind = Kind::Archived;
    bool archived = false; // of Kind::Archived: archived, or brought back
    // Of Kind::Category: a category's ID, 0 for Uncategorized, or none for the project's default.
    std::optional<qint64> category;
    Time at{};
    // Of Kind::Attention the ID of the level, also of the default one, and of Kind::Switch that of
    // the switch. This collector may have neither.
    QString id{};
    bool isOn = false; // of Kind::Switch
    // Of Kind::Attention, as Store::Attention has them.
    QString note{};
    Time since{};
    QString wait{};
    Time knownUntil{};
    // Of Kind::Seen: how far the session had come when I looked, by the clock of its computer.
    Time seenUntil{};
    // Of Kind::Title: the title that I gave it, or empty for the agent's own again.
    QString title{};

    // One entry of the list, with the one kind that it is of.
    QJsonObject toJson() const;
    // An entry can hold several kinds, made at the same time: then it gives one for each. None, and
    // `error`, when it is malformed.
    static QList<SessionMark> fromJson(const QJsonObject &json, QString *error = nullptr);
    bool operator==(const SessionMark &) const = default;
};
} // namespace highraven
