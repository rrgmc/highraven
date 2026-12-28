#pragma once

#include "notices/NoticeClaim.h"
#include "notices/NoticePresenter.h"
#include "notices/NoticeState.h"
#include "notices/NoticeStream.h"
#include "paired/CollectorRanking.h"
#include "platform/notify/IdleTime.h"
#include "secure/Fingerprint.h"

#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

namespace highraven
{

class CollectorWatch;
struct Session;

// Shows the notices of the collector that this computer follows, which CollectorWatch decides
// (docs/design.md, "Notifications").
//
// It listens to every paired collector, and shows what the followed one says. So after a move
// nothing has to be connected first, and what the next one said while the last was already gone is
// not lost. A wait shows once, whichever collector tells of it.
//
// When the main collector has been away for a while and another one answers, it says so once: until
// the user agrees to the other one, no notice comes from there (docs/design.md, "The main
// collector").
//
// The collector can say that only the computer in use is to show a notice. Then this asks it first,
// and shows the notice when the answer is yes, or when there is none in time. Unless the user wants
// them all on this computer: then it shows each at once and tells nobody, so that the one in use is
// chosen among the others.
//
// It takes a notification away once its matter is settled. The streams here do not say that, so
// whoever has the sessions calls settle() (ui/SettledNotices.h). It also takes one away that the
// user has handled on another device, and tells the collector of those handled here
// (docs/collector.md, "Handled on one device").
//
// While CollectorWatch is paused it listens to none. What it missed comes then, except what is old.
class Notices : public QObject
{
    Q_OBJECT

public:
    struct Options {
        NoticeStream::Timing timing;
        std::function<CollectorRanking::Time()> clock = CollectorRanking::Clock::now;
        // The time of day, for how old a notice is.
        std::function<Time()> now = [] {
            return std::chrono::time_point_cast<Time::duration>(std::chrono::system_clock::now());
        };
        NoticeClaim::Idle idle = systemIdleTime;
        // How long the collector may take to say which computer shows a notice.
        std::chrono::milliseconds claimLimit{5000};
        // How long another collector can be offered before a notification says so. A restart, or a
        // network that comes back after a sleep, takes less.
        std::chrono::milliseconds tellOfferAfter{60000};
    };

    // `notifier` may be null: then it does nothing, and `whyNone` says why. The collectors must
    // outlive this.
    Notices(const AppPaths &paths, CollectorWatch &collectors, std::unique_ptr<Notifier> notifier,
            const QString &whyNone, Options options, QObject *parent = nullptr);
    ~Notices() override;

    void start();
    void stop();

    // Whether this copy can show any at all.
    bool canShow() const { return m_presenter != nullptr; }
    QString whyNone() const { return m_whyNone; }
    // My switch, kept across restarts.
    bool isOn() const { return !m_state.isOff(); }
    bool setOn(bool on, QString *error = nullptr);
    // Whether it leaves a notice to another computer that is in use. Kept across restarts too.
    bool isOnlyInUse() const { return !m_state.isAlways(); }
    bool setOnlyInUse(bool only, QString *error = nullptr);
    // Which sounds they make. Kept as well.
    const NoticeSounds &sounds() const { return m_state.sounds(); }
    bool setSounds(const NoticeSounds &sounds, QString *error = nullptr);
    // Shows an example with this sound, in the place of the last one. It stands for no notice.
    void showExample(const QString &sound);

    // The machines whose sessions' notices show here, empty for all. Kept as well.
    const QStringList &machines() const { return m_state.machines(); }
    bool setMachines(const QStringList &machines, QString *error = nullptr);

    // Takes away the notifications whose matter is over, of those that `collector` told of, which
    // is a fingerprint. `find` gives a session as that collector has it, null for one that is
    // archived or gone. Those sessions are as new as the notice `upToNotice`. A later notice stays
    // for now: its session may not be there yet, or be as it was before.
    void settle(const QString &collector, qint64 upToNotice,
                const std::function<const Session *(const QString &id)> &find);
    // The user has opened this session, in High Raven or from a notification. So its notifications
    // go, here and on the user's other devices, of which `collector` tells: the fingerprint of the
    // one that the windows show, or nothing.
    void opened(const QString &collector, const QString &session);
    // What the notifications of a session offer beside their click, asked as each is shown. Set
    // before start(), as the sessions are elsewhere; a null one offers nothing.
    using Action = std::function<NoticeAction(const QString &sessionId)>;
    void setAction(Action action) { m_action = std::move(action); }
    // Whether settle() has anything to look at.
    bool mayShowAny() const { return !m_state.showing().isEmpty(); }

    // The collector has yet to say whether this computer shows a notice.
    bool isDeciding() const { return !m_claims.empty(); }

    // The followed collector, while it is heard. Empty otherwise.
    QString from() const;
    // What the user told the system, as of the last time this was asked.
    Notifier::Setting system() const;
    // Why the last one did not show. Empty when it did.
    QString lastError() const { return m_lastError; }

signals:
    void clicked(const QString &sessionId);
    void acted(const QString &sessionId, const QString &link); // the link is still to be opened
    void presented();                                          // one more for settle()

private:
    struct Source {
        Fingerprint id;
        QString name;
        std::unique_ptr<NoticeStream> stream;
        // What it said while another one was followed.
        struct Held {
            Notice notice;
            CollectorRanking::Time at;
        };
        std::vector<Held> held;
    };

    // Listens to the collectors that are paired now, and to no other.
    void listen();
    void leave(); // them all, for now
    void lookAtPause();
    Source *find(const Fingerprint &id);
    // The one that is followed, when there is one.
    Source *followed();
    void follow();
    void take(const Fingerprint &id, const Notice &notice);
    void show(const Source &source, const Notice &notice);
    void present(const QString &collector, const Notice &notice, const QString &wait);
    void takeHandled(const Fingerprint &id, const QList<qint64> &notices);
    void dismissed(const QString &name);
    // One try: without an answer the other devices keep theirs.
    void tellHandled(const QString &collector, const QJsonObject &what);
    void withdrawOfOthers(const QStringList &collectors); // than these
    void claim(CollectorLink &link, const Notice &notice, const QString &wait);
    void decided(const NoticeClaim *claim, bool show);
    void save();
    void lookAtOffer();
    void tellOfOffer();
    void takeBackOffer();

    CollectorWatch &m_collectors;
    const QString m_whyNone;
    const Options m_options;
    NoticeState m_state;
    std::vector<Source> m_sources;
    std::vector<std::unique_ptr<NoticeClaim>> m_claims; // that wait for the verdict
    std::unique_ptr<NoticePresenter> m_presenter;
    Action m_action;
    QTimer m_offer;
    bool m_hasToldOffer = false; // since the main collector went away
    QString m_lastError;
    int m_examples = 0;            // shown so far
    bool m_isTellingOffer = false; // that notification may still show
    bool m_running = false;
    bool m_isPaused = false;
};

} // namespace highraven
