#pragma once

#include "discovery/CollectorSeeker.h"
#include "platform/core/AppPaths.h"
#include "platform/core/SteadyClock.h"

#include <QObject>

#include <chrono>
#include <optional>

namespace highraven
{

// How many addresses of one collector are tried side by side. Answers to discovery can be made up,
// and name as many as they like.
inline constexpr int kMostProbes = 8;

// Makes a seeker ask where it may: a test copy only asks its own computer.
void aimAt(CollectorSeeker &seeker, const AppPaths &paths);

// Discovery for the collectors that do not answer where they were. One for a program, as one
// question finds them all. It is asked again soon after the first time, as an answer can be lost or
// come too late, then ever more rarely, down to once a minute.
class CollectorSearch : public QObject
{
    Q_OBJECT

public:
    explicit CollectorSearch(const AppPaths &paths, QObject *parent = nullptr);

    // Asks, unless the last time was too short ago. finished() comes either way, and then says what
    // is known from the last time.
    void ask();

    // Between two questions: from the first to the longest, doubling. After twice the longest
    // without one, it begins with the first again.
    void setPauses(std::chrono::milliseconds first, std::chrono::milliseconds longest);
    void setWait(std::chrono::milliseconds wait) { m_seeker.setWait(wait); }

signals:
    void finished(const QList<highraven::FoundCollector> &found);

private:
    using Clock = SteadyClock;

    CollectorSeeker m_seeker;
    std::chrono::milliseconds m_firstPause = std::chrono::seconds(5);
    std::chrono::milliseconds m_longestPause = std::chrono::minutes(1);
    std::chrono::milliseconds m_pause = m_firstPause; // after the last question
    std::optional<Clock::time_point> m_asked;
    QList<FoundCollector> m_found;
};

} // namespace highraven
