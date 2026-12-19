#pragma once

#include <QFile>
#include <QQueue>
#include <QSet>
#include <QString>

namespace highraven
{

class AppPaths;

// The IDs of the events handled last, also from before a restart, so that an event handed over
// twice is handled once. The hook makes the second copy within a second, so some thousands are many
// more than enough; after a long stop all its copies are read at once.
class HandledIds
{
public:
    explicit HandledIds(const AppPaths &paths, int limit = 20000);

    bool contains(const QString &id) const { return m_known.contains(id); }
    // Also writes it down. When that fails it is known until Reporter stops.
    void add(const QString &id);

private:
    void remember(const QString &id);
    void rewrite();

    QFile m_file;
    int m_limit;
    int m_lines = 0;
    QSet<QString> m_known;
    QQueue<QString> m_order; // oldest first
};

} // namespace highraven
