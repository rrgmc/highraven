#pragma once

#include "notices/NoticeSounds.h"
#include "notices/ShownNotice.h"

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

class AppPaths;

// What this computer must not forget about notices, in ui/notices.json: whether I turned them off
// or want them all here, of which machines, and their sounds, which waits it has shown, which of
// those notifications may still show, and how far it read in each collector's, by their
// fingerprints.
class NoticeState
{
public:
    explicit NoticeState(const AppPaths &paths);

    bool isOff() const { return m_off; }
    void setOff(bool off);
    // Also while another computer is in use.
    bool isAlways() const { return m_always; }
    void setAlways(bool always) { m_always = always; }
    const NoticeSounds &sounds() const { return m_sounds; }
    void setSounds(const NoticeSounds &sounds) { m_sounds = sounds; }
    // Whose sessions' notices show here; empty for all.
    const QStringList &machines() const { return m_machines; }
    void setMachines(const QStringList &machines) { m_machines = machines; }

    // Whether this wait was shown, here or on the computer in use.
    bool wasShown(const QString &wait) const { return m_shown.contains(wait); }
    void setShown(const QString &wait);

    // The notifications to take away once their matter is settled, the oldest first. The user may
    // have closed one, which nobody tells us.
    const QList<ShownNotice> &showing() const { return m_showing; }
    void setShowing(const QList<ShownNotice> &showing);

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
    NoticeSounds m_sounds;
    QStringList m_machines;
    QStringList m_shown; // the oldest first
    QList<ShownNotice> m_showing;
    QHash<QString, qint64> m_lastIds;
};

} // namespace highraven
