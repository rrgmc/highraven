#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

enum class ForgeKind { GitHub, GitLab };
QString toText(ForgeKind kind); // "github"

// One token, and the repositories that it is for.
struct ForgeEntry {
    QString host; // "github.com", in lower case, with its port when it has one
    ForgeKind kind = ForgeKind::GitHub;
    QString api;        // "https://api.github.com", with no slash at the end
    QStringList owners; // "example-org" or "team/platform"; none for the host's fallback
    QByteArray token;
    // Whether another computer than the collector's own added it: then the collector asks nothing
    // of an address that is off limits to that one (HostGuard.h). It is in no JSON.
    bool isByOther = false;

    // Names the entry without its token, for logs: "github.com (example-org)".
    QString name() const;
    // Names it for the API: made from all but the token, so no two entries of a config share one.
    QString id() const;
    // Stands for the entry with its token, so that one which was changed by hand has another.
    QString digest() const;
    // Whether both have their token sent to the same place.
    bool goesWhere(const ForgeEntry &other) const;
    // Whether `api` is where the kind has it.
    bool hasUsualApi() const;

    // As in the config, with its token.
    QJsonObject toJson() const;
    // Gives nothing for a wrong one. `error` then says why, never with the token in it.
    static std::optional<ForgeEntry> fromJson(const QJsonObject &json, QString &error);
    bool operator==(const ForgeEntry &) const = default;
};

// "forges" in the collector's config.json (docs/collector.md, "Tokens and forges").
class ForgeConfig
{
public:
    // Gives nothing when an entry is wrong, or when two of them would leave the choice of a token
    // open. `error` then says which, by number and host, never with a token in it.
    static std::optional<ForgeConfig> fromJson(const QJsonValue &json, QString &error);

    const QList<ForgeEntry> &entries() const { return m_entries; }
    // Sets which entries another computer added, by their digests.
    void markByOthers(const QSet<QString> &digests);

    // The entry for a repository such as "github.com/example/shop": the one with the longest owner
    // that the repository's path begins with, else the host's fallback. Nothing when no token is
    // for it. It depends on nothing else, so a token that is refused is never replaced by another.
    std::optional<int> choose(const QString &repo) const;

private:
    QList<ForgeEntry> m_entries;
};

} // namespace highraven
