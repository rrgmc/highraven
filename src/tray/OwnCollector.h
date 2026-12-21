#pragma once

#include "platform/core/AppPaths.h"
#include "tray/CollectorRole.h"
#include "tray/CollectorStarter.h"
#include "tray/TrayView.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <optional>

namespace highraven
{

// This computer's collector, as the one app has it (docs/one-app.md, "The app and the collector"):
// its role, and while that is not Off, the headless collector that the app keeps running. A
// collector that runs as a service is shown, and left alone.
class OwnCollector : public QObject
{
    Q_OBJECT

public:
    struct Options {
        CollectorStarter::Options starter;
        // How long the end of the app or of the session waits for the collector to stop.
        std::chrono::milliseconds stopAtEnd = std::chrono::seconds(5);
        // After the system said that the session ends, it starts again if the app still runs then:
        // the sign-out was cancelled.
        std::chrono::milliseconds afterCancelledEnd = std::chrono::minutes(1);
    };

    // Starts the collector when its role is not Off.
    OwnCollector(const AppPaths &paths, Options options, QObject *parent = nullptr);

    CollectorRole role() const { return m_role.role; }
    // The collector's name, where its config.json has one.
    QString name() const { return m_role.name; }
    // Why the role could not be read, as with a config.json that is not JSON.
    QString roleError() const { return m_role.error; }
    // Keeps the role, and starts or stops the collector for it. On failure gives false, says why
    // in `error`, and has changed nothing.
    bool setRole(CollectorRole role, QString *error);
    // For settings that count only after it starts again.
    void restart();
    // As the app ends, where events may not be handled any more: stops it, the stop limit at most.
    // Asks nothing, as on macOS a quit by the Dock comes as the end of the session too.
    void stopNow();
    // The system ends the session: stopNow(), since on Windows nothing else tells the collector.
    // When the app is still there after a while, the end was cancelled, and it starts again.
    void sessionEnds();

    const CollectorStarter &starter() const { return m_starter; }
    // Other computers can pair with it: it runs, and listens beyond loopback.
    bool canPair() const;
    // The computers that report to it, besides this one, once it has said.
    std::optional<int> otherMachines() const { return m_starter.otherMachines(); }
    // Its lines of the icon's menu; none when it is Off.
    TrayView view() const;
    // Asks the collector for its status again, for the next view; changed() follows.
    void refresh();

signals:
    void changed();

private:
    void startIfWanted();

    const AppPaths m_paths;
    const Options m_options;
    CollectorRoleFile m_role;
    CollectorStarter m_starter;
    bool m_startAfterStop = false; // restarting
    QTimer m_afterEnd;
};

// The worse of the two views, with the lines of both.
TrayView joinedView(const TrayView &first, const TrayView &second);

} // namespace highraven
