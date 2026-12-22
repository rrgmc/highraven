#pragma once

#include "forge/ForgeConfig.h"
#include "platform/core/AppPaths.h"
#include "protocol/ForgeToken.h"

#include <QJsonArray>
#include <QJsonObject>

#include <functional>
#include <optional>

namespace highraven
{

class ForgePoller;

// The tokens for GitHub and GitLab as their user changes them in the UI (docs/protocol.md, "The
// tokens for GitHub and GitLab"). They stay in config.json, under "forges", where they can be
// edited by hand too, and a change reaches the poller at once. The rest of the file stays as it is.
//
// Every change throws a RequestError when it cannot be made, and then nothing has changed.
class ForgeSettings
{
public:
    // The poller must outlive it.
    ForgeSettings(const AppPaths &paths, ForgePoller &poller);

    QList<ForgeToken> tokens() const;
    // The entries as config.json has them, with their tokens: only for a secondary, which copies
    // them, and for a paired computer or viewer, which asks with them (docs/protocol.md, "A
    // secondary's token" and "The tokens for a paired computer").
    QJsonArray copies() const;
    // The places in copies() of those that another computer than the collector's own added.
    QJsonArray placesOfOthers() const;

    // `entry` is one as in the file: "host", "kind", "token", and maybe "owners" and "api". With
    // `isFromOther`, another computer than the collector's own asks: it must not send a token to
    // where only that one gets (forge/HostGuard.h), unless one of its owner goes there already.
    void add(const QJsonObject &entry, bool isFromOther);
    // Without a "token" the known one stays, but only for the same forge: it must not be possible
    // to have it sent somewhere else without knowing it.
    void change(const QString &id, const QJsonObject &entry, bool isFromOther);
    void remove(const QString &id);

private:
    ForgeConfig read() const;
    // `edit` gets the entries of the file, and those that it has read from them, in the same order.
    // It gives the one that it has added or changed, if any: that is asked with at once, even when
    // it was rejected before.
    using Edit = std::function<std::optional<ForgeEntry>(QJsonArray &array,
                                                         const QList<ForgeEntry> &entries)>;
    void edit(const Edit &edit);

    const AppPaths m_paths;
    ForgePoller &m_poller;
};

} // namespace highraven
