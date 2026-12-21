#pragma once

#include "collector/CollectorConfig.h"
#include "collector/Store.h"
#include "platform/core/AppPaths.h"
#include "protocol/CollectorSettings.h"

#include <QJsonObject>
#include <QObject>

#include <functional>
#include <optional>

namespace highraven
{

class Board;

// The collector's settings as the API gives and changes them (docs/protocol.md, "Settings"): the
// shared ones of /settings, and its own of /settings/own. A change goes into config.json, and one
// of the shared ones counts at once. Each change of the shared ones, whatever made it, adds one to
// the revision, which the store keeps, and is told by changed(): also one in config.json by hand,
// at the next start.
//
// The changes throw a RequestError when they cannot be made, and then nothing has changed.
class SettingsDesk : public QObject
{
    Q_OBJECT

public:
    // How the collector around it takes a change.
    struct Hooks {
        // Why the collector could not listen as that says, or an empty text.
        std::function<QString(const CollectorConfig &config)> whyNotAt;
        // Takes its rules, notify and ntfy at once. May throw a StoreError.
        std::function<void(const CollectorConfig &config)> apply;
    };

    // `running` is what the collector started with. The board and the store must outlive this.
    // Throws a StoreError when the database fails.
    SettingsDesk(const AppPaths &paths, Board &board, Store &store, const CollectorConfig &running,
                 Hooks hooks, QObject *parent = nullptr);

    // What the collector runs with: what it started with, and the shared settings since.
    const CollectorConfig &running() const { return m_running; }
    qint64 revision() const { return m_revision.number; }

    SharedSettings shared() const;
    // `body` is that of PUT /settings. Gives what shared() gives after it.
    SharedSettings changeShared(const QJsonObject &body);
    OwnSettings own() const;
    // `body` is that of PUT /settings/own. Gives what own() gives after it.
    OwnSettings changeOwn(const QJsonObject &body);

    // A shared setting has changed elsewhere, such as a token for GitHub. Adds one to the revision;
    // a database that fails is logged.
    void noteChange();

    // A secondary has copied what config.json says now from its primary (collector/SettingsCopy.h):
    // its rules and notify count at once, and when it was copied shows.
    void takeCopy(const CollectorConfig &copied);
    // A secondary copies from the collector `id`, called `name`, from now on, as its computer moved
    // there (docs/protocol.md, "The secondaries move"): `primary` in config.json names it, and
    // keeps when the settings in use were copied. It counts at once, also when config.json cannot
    // be written: then the next start finds the move again. False, with the reason, for that.
    bool followPrimary(const Fingerprint &id, const QString &name, QString &error);
    // How the copying goes, for GET /settings. Only on a secondary.
    void setCopy(const SharedSettings::Copy &copy);

signals:
    void changed();

private:
    // What config.json says now. Throws a RequestError when it cannot be read.
    CollectorConfig file() const;
    // Of what config.json says of the shared settings; nothing when it cannot be read.
    std::optional<QString> fileDigest() const;
    void write(const CollectorConfig &before, const CollectorConfig &after) const;

    const AppPaths m_paths;
    Board &m_board;
    Store &m_store;
    CollectorConfig m_running;
    const Hooks m_hooks;
    Store::SettingsRevision m_revision;
    SharedSettings::Copy m_copy{.state = QStringLiteral("waiting"), .error = {}};
};

} // namespace highraven
