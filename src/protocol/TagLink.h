#pragma once

#include "protocol/Time.h"

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

// A tag that a session pushed, which as a rule names a release (docs/protocol.md, "Tags"). The
// collector polls the checks of the commit it names.
struct TagLink {
    QString repo;    // "github.com/example/shop"
    QString name;    // "v1.7.0"
    Time linkedAt{}; // in a session: the last time it was pushed

    QJsonObject toJson() const;
    // Nothing for one whose repository or name is not one that isRepoName() and isTagName() take.
    static std::optional<TagLink> fromJson(const QJsonObject &json);
    bool operator==(const TagLink &) const = default;
};

// A tag's name that an address can hold as it is: letters, digits and . _ - + /, at most 100, with
// no "..", "//" or "@{", not beginning with - . or /, and not ending with / . or .lock. Git allows
// more, which is never seen in a release's name.
bool isTagName(const QString &name);
// "host/path" as a repository is named here: a host of letters, digits, . and - with an optional
// :port, then at least two parts of letters, digits, _ . and -, none of them "." or "..".
bool isRepoName(const QString &repo);
// Whether a tag's page, which the collector makes from the repository's name, may be opened: a web
// page, and nothing else.
bool isTagPage(const QString &url);

} // namespace highraven
