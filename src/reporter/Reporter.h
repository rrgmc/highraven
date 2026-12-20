#pragma once

#include "platform/channel/UiOpener.h"
#include "platform/core/Autostart.h"
#include "platform/core/EcAppLog.h"
#include "platform/core/InstanceLock.h"
#include "platform/notify/Notifier.h"
#include "reporter/Intake.h"
#include "reporter/ReporterConfig.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>

#include <functional>
#include <memory>

namespace highraven
{

class AccountIds;
class CollectorWatch;
class BrokenTurns;
class Liveness;
class Notices;
class Outbox;
class ProgramChannel;
class SessionCache;
class SessionQueues;
class Summaries;

// The resident app of every machine, with or without an icon: the events come in (Intake), are
// worked on (SessionQueues, Summaries) and go out (Outbox).
class Reporter : public QObject
{
    Q_OBJECT

public:
    // What it has from the system around it.
    struct Options {
        bool tray = false;                    // it has an icon
        std::unique_ptr<Notifier> notifier;   // null shows no notifications,
        QString whyNoNotifier;                // for this reason
        std::unique_ptr<Autostart> autostart; // null stays off the logon entries
        UiOpener::Start startUi;              // empty for the real one
    };
    // The real ones, as far as this copy may have them.
    static Options systemOptions(const AppPaths &paths, bool tray);

    Reporter(const AppPaths &paths, Options options, QObject *parent = nullptr);
    // Stops, if it was not stopped before.
    ~Reporter() override;

    // Takes the lock of the data folder, then starts the work. Without the lock it does nothing.
    InstanceLock::Result start();
    QString errorString() const { return m_error; }

    // Takes no more events, gives those in hand a moment, and spools the rest. It runs the event
    // loop meanwhile. The lock goes with the object.
    void stop();
    // The user wants it stopped, so hooks are not to start it again. The application quits.
    void quitOnPurpose();

    // The paired collectors, and which of them to follow. Only while it runs.
    CollectorWatch &collectors() const { return *m_collectors; }

    // As it was read at the start, or after the last change.
    const ReporterConfig &config() const { return m_config; }
    // Writes what differs between the two to config.json, and goes on with what the file says then.
    // On failure gives false and says why in `error`.
    bool changeConfig(const ReporterConfig &before, const ReporterConfig &after, QString *error);

    // For the `status` command and the icon's menu.
    QJsonObject status() const;
    // While it runs.
    Notices &notices() { return *m_notices; }

    // Null for a copy that stays off the logon entries.
    const Autostart *autostart() const { return m_options.autostart.get(); }
    bool setAutostart(bool on, QString *error);

    // Shows the UI, or a session in it, and starts it when it does not run.
    void openUi(const QString &sessionId = {});

private:
    void answer(const QJsonObject &request, const std::function<void(const QJsonObject &)> &done);
    bool startWork();
    void leave(bool onPurpose);
    void noteWhatToStart();

    AppPaths m_paths;
    Options m_options;
    QString m_error;
    InstanceLock m_lock; // goes last
    EcAppLogScope m_ecAppLog;
    QDateTime m_since;
    ReporterConfig m_config;
    std::unique_ptr<SessionCache> m_cache;
    std::unique_ptr<CollectorWatch> m_collectors;
    std::unique_ptr<Outbox> m_outbox;
    std::unique_ptr<Summaries> m_summaries;
    std::unique_ptr<AccountIds> m_accounts;
    std::unique_ptr<SessionQueues> m_queues;
    std::unique_ptr<Intake> m_intake;
    std::unique_ptr<Liveness> m_liveness;
    std::unique_ptr<BrokenTurns> m_brokenTurns;
    std::unique_ptr<Notices> m_notices;
    std::unique_ptr<UiOpener> m_ui;
    std::unique_ptr<ProgramChannel> m_channel;
    bool m_running = false;
    bool m_leaving = false;
    bool m_onPurpose = false;
};

} // namespace highraven
