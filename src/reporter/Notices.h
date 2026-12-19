#pragma once

#include "reporter/FollowedCollector.h"
#include "reporter/NoticePresenter.h"
#include "reporter/NoticeState.h"
#include "reporter/NoticeStream.h"

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QTimer>

#include <functional>
#include <memory>
#include <vector>

namespace highraven
{

// Shows the notices of the collector that Reporter follows (docs/reporter.md, "Notifications").
//
// It listens to every collector, and shows what the followed one says. So after a move nothing has
// to be connected first, and what the next one said while the last was already gone is not lost. A
// wait shows once, whichever collector tells of it.
class Notices : public QObject
{
    Q_OBJECT

public:
    struct Options {
        NoticeStream::Timing timing;
        std::function<FollowedCollector::Time()> clock = std::chrono::steady_clock::now;
        // The time of day, for how old a notice is.
        std::function<Time()> now = [] {
            return std::chrono::time_point_cast<Time::duration>(std::chrono::system_clock::now());
        };
    };

    // `notifier` may be null: then it does nothing, and `whyNone` says why.
    Notices(const AppPaths &paths, const ReporterConfig &config, std::unique_ptr<Notifier> notifier,
            const QString &whyNone, Options options, QObject *parent = nullptr);
    ~Notices() override;

    void start();
    void stop();

    // Whether this copy can show any at all.
    bool canShow() const { return m_presenter != nullptr; }
    // My switch, kept across restarts.
    bool isOn() const { return !m_state.isOff(); }
    bool setOn(bool on, QString *error = nullptr);

    // Looks again at which one to follow. By itself it does so as the time passes.
    void update();

    // For `status`: {"on", "why_none", "from", "system", "last_shown", "last_error"}.
    QJsonObject status() const;

signals:
    void clicked(const QString &sessionId);

private:
    struct Source {
        std::unique_ptr<NoticeStream> stream;
        // What it said while another one was followed.
        struct Held {
            Notice notice;
            FollowedCollector::Time at;
        };
        std::vector<Held> held;
    };

    void listen();
    void take(int index, const Notice &notice);
    void show(const Source &source, const Notice &notice);
    void save();

    const ReporterConfig m_config;
    const QString m_whyNone;
    const Options m_options;
    NoticeState m_state;
    std::vector<Source> m_sources;
    std::unique_ptr<FollowedCollector> m_followed;
    std::unique_ptr<NoticePresenter> m_presenter;
    QTimer m_look;
    QDateTime m_lastShown;
    QString m_lastError;
    bool m_running = false;
};

} // namespace highraven
