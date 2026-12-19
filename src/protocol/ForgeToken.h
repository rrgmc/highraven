#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace highraven
{

// A token for GitHub or GitLab as the collector's settings show it: what it is for and whether it
// works, never its value (docs/protocol.md, "The tokens for GitHub and GitLab").
struct ForgeToken {
    QString id;         // names it in a request; another one after a change of what it is for
    QString host;       // "github.com"
    QString kind;       // "github" or "gitlab"
    QString api;        // the address of the forge's API, when it is not the usual one
    QStringList owners; // none for the host's fallback
    // "new" before its first answer, "works", "rejected", "rate_limited", or "failed" when the
    // forge could not be reached.
    QString state;
    Time until{}; // when one that is rejected or rate limited is tried again

    QJsonObject toJson() const;
    static ForgeToken fromJson(const QJsonObject &json);
    bool operator==(const ForgeToken &) const = default;
};

} // namespace highraven
