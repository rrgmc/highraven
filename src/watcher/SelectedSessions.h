#pragma once

#include "protocol/Time.h"
#include "watcher/Aside.h"

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class Agent;
class AppPaths;
class SessionCache;
class SessionQueues;
struct CachedSession;
struct Event;

// What a file of an agent's app holds. Nothing when it cannot be read, or is far too large.
std::optional<QByteArray> readAppFile(const QString &path);

// Tells the collectors when I selected a session in its agent's desktop app after something new had
// happened in it, where only a file of that app says so (docs/watcher.md, "A session that I read in
// the desktop app"). It looks only while a session has something new, and only at that one's file.
class SelectedSessions : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // The folders in which the agent's app has its data. None: nothing is looked at.
        std::function<QStringList(const Agent &)> places;
        std::function<std::optional<QByteArray>(const QString &path)> read = readAppFile;
        std::chrono::milliseconds limit{2000}; // of one look
        // Between two looks: a twentieth of the time since the news, within these.
        std::chrono::milliseconds least{3000};
        std::chrono::milliseconds most{std::chrono::minutes(5)};
        // How long after the last news it stops looking. So a session that is left on Friday, or
        // before a short holiday, still counts.
        std::chrono::milliseconds end{std::chrono::days(7)};
    };

    // All of these must outlive it. `places` and `read` run in other threads.
    SelectedSessions(const AppPaths &paths, SessionCache &cache, SessionQueues &queues,
                     const Options &options, QObject *parent = nullptr);
    ~SelectedSessions() override;

    // With the sessions that had something new before a restart.
    void start();

    // Whether it waits for a file.
    bool isLooking() const { return m_looking; }

private:
    // A file as it was read last.
    struct File {
        qint64 written = -1; // -1: it could not be read, so it is read again
        qint64 size = 0;
        Time selected{}; // kNoTime when it says nothing of this session
    };
    using Files = QHash<QString, File>; // by their paths
    struct Watch {
        std::chrono::milliseconds since{0}; // the last news, by SteadyClock
        std::chrono::milliseconds next{0};
        bool toFind = true; // which files are the session's
        Files files;
        Time last{};  // the session's last event that went out
        Time acted{}; // what was until then, I have seen: I prompted it or broke it off
        // What it waits for, until it goes on.
        Time askedAt{};
        QString askedBy; // a subagent's ID
        QString askedTool;
        // The last turn left something running, whose end is news.
        bool leftWork = false;
    };
    struct Job {
        QString session; // its agent's ID
        QString link;
        const Agent *agent = nullptr; // there for as long as the program runs
        bool toFind = false;
        Files files;
    };

    static Files lookAt(const Job &job, const Options &options);

    void follow(const Event &event);
    void noteNews(CachedSession &session, Watch &watch, Time at);
    void begin(Watch &watch, Time news) const;
    void setTimer();
    void look();
    void looked(const QStringList &keys, const std::optional<QHash<QString, Files>> &found);
    void tell(const QString &key, const Watch &watch);
    void forgetEnded();

    const AppPaths &m_paths;
    SessionCache &m_cache; // which has the news that I have not seen, for after a restart
    SessionQueues &m_queues;
    Options m_options;
    QHash<QString, Watch> m_watches; // of the sessions of such an app
    QTimer m_timer; // runs while there is something to look for, but not during a look
    bool m_looking = false;
    Aside m_aside; // ends first, so nothing comes back to a half-gone object
};

} // namespace highraven
