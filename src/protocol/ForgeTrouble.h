#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace highraven
{

// A token for GitHub or GitLab that the collector cannot use now (docs/protocol.md, "The tokens for
// GitHub and GitLab"), so that what the sessions show of its repositories is old. It names the
// token by what it is for, never by its value.
struct ForgeTrouble {
    QString host;       // "github.com"
    QString kind;       // "github" or "gitlab"
    QStringList owners; // none for the host's fallback
    QString trouble;    // "rejected" or "rate_limited"
    Time until{};       // when the collector tries it again

    QJsonObject toJson() const;
    static ForgeTrouble fromJson(const QJsonObject &json);
    bool operator==(const ForgeTrouble &) const = default;
};

} // namespace highraven
