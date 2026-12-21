#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/Autostart.h"
#include "tray/CollectorRole.h"
#include "tray/CollectorStarter.h"
#include "tray/TrayView.h"

#include <QObject>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

namespace highraven
{

// This computer's collector, as the one app has it (docs/one-app.md, "The app and the collector"):
// its role, and while that is not Off, the headless collector that the app keeps running. A
// collector that runs as a service is shown, and left alone.
//
// Its first start, while config.json has no role, gives the collector of 0.4.0 its role
// (roleFromBefore()) and writes it, so that this happens once. The entry at sign-in of the
// collector's own app goes, as the app starts it now. Its folder, key and port stay, so every
// paired computer stays paired.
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
        // The entry at sign-in of the collector's own app of 0.4.0, for the first start. Empty for
        // the system's, which is none for a copy that stays off the system (SystemChanges.h).
        std::function<std::unique_ptr<Autostart>()> oldSignIn;
        // Puts the app itself at sign-in, unless it is there already or was turned off in the
        // system's settings: for a collector that started at sign-in. Empty for none. On failure
        // gives false and says why in `error`.
        std::function<bool(QString *error)> appToSignIn;
        // After the collector stepped down for another one (docs/protocol.md, "Stepping down"), it
        // goes on for this long, so that the new primary learns the answer, and then starts again
        // as that one's secondary, or stops for Off.
        std::chrono::milliseconds afterSteppingDown = std::chrono::seconds(30);
    };

    // Starts the collector when its role is not Off, after the first start where it is one.
    OwnCollector(const AppPaths &paths, Options options, QObject *parent = nullptr);

    CollectorRole role() const { return m_role.role; }
    // The collector's name, where its config.json has one.
    QString name() const { return m_role.name; }
    // The name of the primary that a secondary copies from, where its config.json has one.
    QString primary() const { return m_role.primary; }
    // Its fingerprint, as config.json has it.
    QString primaryId() const { return m_role.primaryId; }
    // Why the role could not be read, as with a config.json that is not JSON.
    QString roleError() const { return m_role.error; }
    // Keeps the role, and starts or stops the collector for it. On failure gives false, says why
    // in `error`, and has changed nothing.
    bool setRole(CollectorRole role, QString *error);
    // Makes it a secondary of that primary, whose token for it is in the list of collectors
    // already (docs/one-app.md, "Becoming a secondary"), and starts it, or starts it again. On
    // failure gives false, says why in `error`, and has changed nothing.
    bool becomeSecondary(const QString &primaryName, const QString &primaryId, QString *error);
    // Make This the Primary (docs/one-app.md, "When the primary is gone for good"): a secondary
    // stops copying, keeps what it has and becomes the primary, and starts again for it. This
    // computer then uses it as its main collector, and moves to it from the old primary once it
    // answers (docs/protocol.md, "A computer moving"); the other computers move after their
    // user's yes. On failure gives false, says why in `error`, and has changed nothing.
    bool becomePrimary(QString *error);
    // Whether it has kept sessions or settings of its own: it has run before, here.
    bool wasUsed() const;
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
    // The secondary whose question to step down for it waits for this computer's user, as the
    // collector said last (docs/protocol.md, "Stepping down"). Empty for none.
    QString stepDownQuestion() const;
    // Its lines of the icon's menu; none when it is Off.
    TrayView view() const;
    // Asks the collector for its status again, for the next view; changed() follows.
    void refresh();

signals:
    void changed();

private:
    void firstStart();
    void startIfWanted();
    // The collector stepped down, and wrote another role: that role, after a while.
    void followStepDown();
    // And this computer moves to the one in its place.
    void moveAfterSteppingDown();

    const AppPaths m_paths;
    const Options m_options;
    CollectorRoleFile m_role;
    CollectorStarter m_starter;
    bool m_startAfterStop = false; // restarting
    QTimer m_afterEnd;
    QTimer m_afterStepDown;
};

// The worse of the two views, with the lines of both.
TrayView joinedView(const TrayView &first, const TrayView &second);

} // namespace highraven
