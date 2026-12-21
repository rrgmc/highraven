#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// A session's mark made by hand, its archive or its category, with when it was made, as /marks
// carries it between a primary and its secondary (docs/protocol.md, "Marks"). Of each kind the
// latest one counts.
struct SessionMark {
    enum class Kind { Archived, Category };

    QString session; // its ID, as Session::id
    Kind kind = Kind::Archived;
    bool archived = false; // of Kind::Archived: archived, or brought back
    // Of Kind::Category: a category's ID, 0 for Uncategorized, or none for the project's default.
    std::optional<qint64> category;
    Time at{};

    // One entry of the list, with `archived` or `category`.
    QJsonObject toJson() const;
    // An entry can hold both kinds, made at the same time: then it gives two. None, and `error`,
    // when it is malformed.
    static QList<SessionMark> fromJson(const QJsonObject &json, QString *error = nullptr);
    bool operator==(const SessionMark &) const = default;
};

} // namespace highraven
