#pragma once

#include "protocol/CollectorSettings.h"
#include "protocol/Time.h"

#include <QJsonObject>
#include <QObject>
#include <QPointer>

#include <functional>

namespace highraven
{

class PinnedReply;
class PrimaryConnection;
class SettingsCopy;
class SettingsDesk;
struct PinnedAnswer;

// A secondary copies its primary's settings (docs/one-app.md, "Copying"): at the beginning of each
// stream, and again at each "settings" on it, it asks for them and takes the whole set, or nothing
// of a set with a mistake in it. Without the primary it goes on with the last copy. A primary too
// old to know /settings needs an upgrade. When the primary takes the token back, the copied tokens
// for GitHub and GitLab go. Each of these is logged, and shown in the settings window through
// GET /settings.
class PrimaryCopy : public QObject
{
    Q_OBJECT

public:
    // All of them must outlive this. `name` is the primary's, and `clock` the collector's.
    PrimaryCopy(PrimaryConnection &connection, SettingsCopy &copy, SettingsDesk &settings,
                const QString &name, std::function<Time()> clock, QObject *parent = nullptr);
    ~PrimaryCopy() override;

    const SharedSettings::Copy &state() const { return m_state; }
    // For the collector's status: the state, its error, when it was copied last, and where the
    // primary is.
    QJsonObject status() const;

signals:
    // The primary answered a request for its settings, which were taken or not, and knew the token.
    // The marks go after it, so that the categories are the primary's first.
    void answered();

private:
    void connectionChanged();
    void ask();
    void heard(const PinnedAnswer &answer);
    void setState(const QString &state, const QString &error = {});
    // Why a primary that is a secondary itself is not copied from.
    QString isASecondary() const;

    PrimaryConnection &m_connection;
    SettingsCopy &m_copy;
    SettingsDesk &m_settings;
    const QString m_name;
    const std::function<Time()> m_clock;
    QPointer<PinnedReply> m_reply;
    bool m_askAgain = false; // something changed while it asked
    bool m_droppedForges = false;
    SharedSettings::Copy m_state{.state = QStringLiteral("waiting"), .error = {}};
};

} // namespace highraven
