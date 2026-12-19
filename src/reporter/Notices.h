#pragma once

#include "paired/CollectorRanking.h"
#include "reporter/NoticePresenter.h"
#include "reporter/NoticeState.h"
#include "reporter/NoticeStream.h"
#include "reporter/ReporterConfig.h"
#include "secure/Fingerprint.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>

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

    // For `status`: {"on", "why_none", "from", "system", "last_shown", "last_error"}.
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
    void save();

    const ReporterConfig::Notifications m_config;
    CollectorWatch &m_collectors;
    const QString m_whyNone;
    const Options m_options;
    NoticeState m_state;
    std::vector<Source> m_sources;
    std::unique_ptr<NoticePresenter> m_presenter;
    QDateTime m_lastShown;
    QString m_lastError;
    bool m_running = false;
};

} // namespace highraven
