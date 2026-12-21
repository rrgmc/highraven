#pragma once

#include "secure/Fingerprint.h"
#include "secure/Tokens.h"

#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace highraven
{

// What a primary prepares for its secondaries to take its place (docs/protocol.md, "Moving to a new
// primary"). Each list has the revision of both: the primary's clock in milliseconds at the change,
// which only grows. A list replaces another only with a greater one, from the same collector.

// A collector by its name and key: a secondary that may take the primary's place, or the primary.
struct Successor {
    QString name;
    Fingerprint id;

    QJsonObject toJson() const;
    // Nothing for one without a key, or with a name that may not be shown.
    static std::optional<Successor> fromJson(const QJsonValue &json);

    bool operator==(const Successor &) const = default;
};

// GET /successors: the secondaries, for every computer that is paired with the primary.
struct Successors {
    qint64 revision = 0; // 0 for none yet
    QList<Successor> successors;

    QJsonObject toJson() const;
    // Nothing for anything with a mistake in it, or without a revision.
    static std::optional<Successors> fromJson(const QJsonObject &json);

    bool operator==(const Successors &) const = default;
};

// GET /successors/machines: the computers that are paired with the primary, for its secondaries
// alone. A hash lets a secondary know a computer again, not act as one.
struct SuccessorMachines {
    struct Machine {
        QString name;
        TokenHash reporterToken;
        TokenHash uiToken;
        bool isLocal = false;                 // the primary's own computer
        bool mayBeSecondary = false;          // its collector may be a secondary now
        std::optional<Successor> collector{}; // a secondary's, once it named it

        bool operator==(const Machine &) const = default;
    };

    qint64 revision = 0;
    Successor primary;
    QList<Machine> machines;

    QJsonObject toJson() const;
    static std::optional<SuccessorMachines> fromJson(const QJsonObject &json);

    bool operator==(const SuccessorMachines &) const = default;
};

} // namespace highraven
