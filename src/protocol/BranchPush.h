#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

// A branch that a session pushed (docs/protocol.md, "pushes"). The collector knows which branch is
// the repository's default one: a push to that one lands the work without a pull request.
struct BranchPush {
    QString repo;    // "github.com/example/shop"
    QString branch;  // "main"
    QString sha;     // what it is at since, as short as git writes it. Empty when it is not known
    Time pushedAt{}; // in a session: the last time it was pushed

    QJsonObject toJson() const;
    // Nothing for one whose repository or branch is not one that isRepoName() and isTagName() take.
    static std::optional<BranchPush> fromJson(const QJsonObject &json);
    bool operator==(const BranchPush &) const = default;
};

} // namespace highraven
