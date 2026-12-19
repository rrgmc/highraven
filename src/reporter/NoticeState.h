#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

class AppPaths;

// What Reporter must not forget about notices, in reporter/notices.json: whether I turned them off
// or want them all here, which waits it has shown, and how far it read in each collector's, by
// their fingerprints.
class NoticeState
{
public:
    explicit NoticeState(const AppPaths &paths);

    bool isOff() const { return m_off; }
    void setOff(bool off);
    // Also while another computer is in use.
    bool isAlways() const { return m_always; }
    void setAlways(bool always) { m_always = always; }

    // Whether this wait was shown, here or on the computer in use.
    bool wasShown(const QString &wait) const { return m_shown.contains(wait); }
    void setShown(const QString &wait);

    std::optional<qint64> lastId(const QString &collector) const;
    void setLastId(const QString &collector, qint64 id);
    // Forgets the others.
    void keepOnly(const QStringList &collectors);

    // False when it could not be written.
    bool save(QString *error = nullptr);

private:
    const QString m_file;
    bool m_off = false;
    bool m_always = false;
    QStringList m_shown; // the oldest first
    QHash<QString, qint64> m_lastIds;
};

} // namespace highraven
