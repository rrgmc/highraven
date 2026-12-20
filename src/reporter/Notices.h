#pragma once

#include "paired/CollectorRanking.h"
#include "platform/notify/IdleTime.h"
#include "reporter/NoticeClaim.h"
#include "reporter/NoticePresenter.h"
#include "reporter/NoticeState.h"
#include "reporter/NoticeStream.h"
#include "reporter/ReporterConfig.h"
#include "secure/Fingerprint.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

namespace highraven
{

class CollectorWatch;

// Shows the notices of the collector that this computer follows, which CollectorWatch decides
// (docs/reporter.md, "Notifications").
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
    Notices(const AppPaths &paths, const ReporterConfig::Notifications &config,
            CollectorWatch &collectors, std::unique_ptr<Notifier> notifier, const QString &whyNone,
            Options options, QObject *parent = nullptr);
    ~Notices() override;

    void start();
    void stop();

    // Whether this copy can show any at all.
    bool canShow() const { return m_presenter != nullptr; }
    // My switch, kept across restarts.
    bool isOn() const { return !m_state.isOff(); }
    bool setOn(bool on, QString *error = nullptr);
    // Whether it leaves a notice to another computer that is in use. Kept across restarts too.
    bool isOnlyInUse() const { return !m_state.isAlways(); }
    bool setOnlyInUse(bool only, QString *error = nullptr);

    void setConfig(const ReporterConfig::Notifications &config) { m_config = config; }

    // The collector has yet to say whether this computer shows a notice.
    bool isDeciding() const { return !m_claims.empty(); }

    // For `status`: {"on", "only_in_use", "why_none", "from", "system", "last_shown",
    // "last_error"}.
    QJsonObject status() const;

signals:
    void clicked(const QString &sessionId);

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
    Source *find(const Fingerprint &id);
    // The one that is followed, when there is one.
    Source *followed();
    void follow();
    void take(const Fingerprint &id, const Notice &notice);
    void show(const Source &source, const Notice &notice);
    void claim(CollectorLink &link, const Notice &notice, const QString &wait);
    void decided(const NoticeClaim *claim, bool show);
    void save();
    void lookAtOffer();
    void tellOfOffer();

    ReporterConfig::Notifications m_config;
    CollectorWatch &m_collectors;
    const QString m_whyNone;
    const Options m_options;
    NoticeState m_state;
    std::vector<Source> m_sources;
    std::vector<std::unique_ptr<NoticeClaim>> m_claims; // that wait for the verdict
    std::unique_ptr<NoticePresenter> m_presenter;
    QTimer m_offer;
    bool m_hasToldOffer = false; // since the main collector went away
    QDateTime m_lastShown;
    QString m_lastError;
    bool m_running = false;
};

} // namespace highraven
