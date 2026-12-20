#pragma once

#include "discovery/CollectorSeeker.h"
#include "platform/core/AppPaths.h"

#include <QObject>

#include <chrono>
#include <optional>

namespace highraven
{

// Makes a seeker ask where it may: a test copy only asks its own computer.
void aimAt(CollectorSeeker &seeker, const AppPaths &paths);

// Discovery for the collectors that do not answer where they were. One for a program, as one
// question finds them all, and it is asked at most once a minute.
class CollectorSearch : public QObject
{
    Q_OBJECT

public:
    explicit CollectorSearch(const AppPaths &paths, QObject *parent = nullptr);

    // Asks, unless that was less than a minute ago. finished() comes either way, and then says what
    // is known from the last time.
    void ask();

    // For the tests.
    void setPause(std::chrono::milliseconds pause) { m_pause = pause; }
    void setWait(std::chrono::milliseconds wait) { m_seeker.setWait(wait); }

signals:
    void finished(const QList<highraven::FoundCollector> &found);

private:
    using Clock = std::chrono::steady_clock;

    CollectorSeeker m_seeker;
    std::chrono::milliseconds m_pause = std::chrono::minutes(1);
    std::optional<Clock::time_point> m_asked;
    QList<FoundCollector> m_found;
};

} // namespace highraven
