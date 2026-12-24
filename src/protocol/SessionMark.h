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
// the latest one counts, and of each switch for itself.
struct SessionMark {
    enum class Kind { Archived = 1, Category = 2, Attention = 4, Switch = 8 };
    Q_DECLARE_FLAGS(Kinds, Kind)

    // Those that this version knows.
    static Kinds allKinds();
    // Those of a collector that does not say which it takes, as it is from before the others.
    static Kinds firstKinds() { return Kinds(Kind::Archived) | Kind::Category; }
    // As /marks names them. A name that this version does not know is left out.
    static QStringList namesOf(Kinds kinds);
    static Kinds kindsOf(const QStringList &names);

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

    // One entry of the list, with the one kind that it is of.
    QJsonObject toJson() const;
    // An entry can hold several kinds, made at the same time: then it gives one for each. None, and
    // `error`, when it is malformed.
    static QList<SessionMark> fromJson(const QJsonObject &json, QString *error = nullptr);
    bool operator==(const SessionMark &) const = default;
};
Q_DECLARE_OPERATORS_FOR_FLAGS(SessionMark::Kinds)

} // namespace highraven
