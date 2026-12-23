#pragma once

#include "platform/core/AppPaths.h"
#include "protocol/Category.h"
#include "protocol/PillLook.h"
#include "protocol/Time.h"
#include "secure/Fingerprint.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>

#include <optional>

namespace highraven
{

class Board;
class ForgePoller;
class SettingsDesk;

// What a secondary takes over from its primary's GET /settings (docs/one-app.md, "What is
// copied"), checked whole before anything of it is used.
struct CopiedSettings {
    Categories categories; // with the primary's IDs, in its order
    QHash<QString, QString> accountNames;
    PillLooks looks; // none from a primary that is too old for them
    // As the primary gives them, with what this collector is too old to know: that is kept and not
    // used.
    QJsonObject rules;
    QJsonObject notify;
    QJsonArray forges; // the entries as config.json has them, with their tokens
    // Which of them another computer than the primary's own added, by their digests: this one asks
    // nothing off limits for them either (ForgeEntry::isByOther).
    QSet<QString> forgesOfOthers;

    // Gives nothing for a set with a mistake in it, and says what in `error`.
    static std::optional<CopiedSettings> fromJson(const QJsonObject &json, QString &error);
};

// Takes the settings of a secondary's primary in place of its own, all of them or none
// (docs/one-app.md, "Copying"): the categories, the projects' defaults, the names of accounts and
// the looks of pills in the database, and the rules, notify and the tokens for GitHub and GitLab in
// config.json, which is written before the end of the database's transaction. Then they count at
// once.
class SettingsCopy
{
public:
    // All of them must outlive this. `primary` is the collector that this one copies from.
    SettingsCopy(const AppPaths &paths, const Fingerprint &primary, Board &board,
                 SettingsDesk &settings, ForgePoller &forges);

    // `json` is the answer of GET /settings to this collector's token, and `now` the time it is
    // copied at. False when it changed nothing, with the reason in `error`: a set with a mistake in
    // it, or one that cannot be stored.
    bool take(const QJsonObject &json, Time now, QString &error);
    // The primary has taken this collector's token back: the copied tokens for GitHub and GitLab
    // go, and the rest stays. False, with the reason, when config.json could not be changed.
    bool dropForges(QString &error);

private:
    const AppPaths m_paths;
    const Fingerprint m_primary;
    Board &m_board;
    SettingsDesk &m_settings;
    ForgePoller &m_forges;
};

} // namespace highraven
