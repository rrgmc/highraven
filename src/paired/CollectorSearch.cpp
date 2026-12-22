#include "paired/CollectorSearch.h"

#include <QLoggingCategory>

#include <algorithm>

namespace highraven
{

void aimAt(CollectorSeeker &seeker, const AppPaths &paths)
{
    if (paths.isTest()) {
        const QHostAddress here(QHostAddress::LocalHost);
        seeker.setTargets(here, {here});
        seeker.endAtFirstAnswer(); // nobody else can have the port there
    }
}

CollectorSearch::CollectorSearch(const AppPaths &paths, QObject *parent)
    : QObject(parent), m_seeker(paths.ports().discovery)
{
    aimAt(m_seeker, paths);
    connect(&m_seeker, &CollectorSeeker::finished, this,
            [this](const QList<FoundCollector> &found, const QString &error) {
                if (!error.isEmpty())
                    qInfo("cannot look for collectors: %s", qPrintable(error));
                m_found = found;
                emit finished(m_found);
            });
}

void CollectorSearch::setPauses(std::chrono::milliseconds first, std::chrono::milliseconds longest)
{
    m_firstPause = first;
    m_longestPause = longest;
    m_pause = first;
}

void CollectorSearch::ask()
{
    if (m_seeker.isRunning())
        return;
    const Clock::time_point now = Clock::now();
    if (m_asked && now - *m_asked < m_pause) {
        QMetaObject::invokeMethod(this, [this] { emit finished(m_found); }, Qt::QueuedConnection);
        return;
    }
    const bool isAnew = !m_asked || now - *m_asked >= 2 * m_longestPause;
    m_pause = isAnew ? m_firstPause : std::min(m_pause * 2, m_longestPause);
    m_asked = now;
    m_seeker.start();
}

} // namespace highraven
