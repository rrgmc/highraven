#pragma once

#include "paired/CollectorLink.h"
#include "paired/CollectorRanking.h"
#include "paired/CollectorSearch.h"
#include "paired/PairedList.h"

#include <QDateTime>
#include <QFileSystemWatcher>
#include <QObject>

#include <functional>
#include <memory>
#include <vector>

namespace highraven
{

class OwnPairer;

// What a program of this computer knows of the paired collectors, as it is now: the list, which of
// them answer, and which one to follow. Reporter and the UI each have one, with their own token.
// The list is the file they share, so what one of them pairs shows up in the other.
//
// It also pairs with the collector of this computer by itself, as that needs no user.
class CollectorWatch : public QObject
{
    Q_OBJECT

public:
    // What time it is for the choice of the one to follow; a test may bring its own.
    using Clock = std::function<CollectorRanking::Time()>;

    CollectorWatch(const AppPaths &paths, TokenKind kind, const CollectorLink::Timing &timing = {},
                   Clock clock = CollectorRanking::Clock::now, QObject *parent = nullptr);
    ~CollectorWatch() override;

    // False when the file cannot be read. It goes on all the same, and reads it once it is mended.
    bool start(QString *error = nullptr);

    const AppPaths &paths() const { return m_paths; }

    // The preferred one first.
    const std::vector<std::unique_ptr<CollectorLink>> &links() const { return m_links; }
    CollectorLink *link(const Fingerprint &id) const;

    // The one to follow (CollectorRanking): whose notifications are shown, and whose board the UI
    // shows. It may be silent, when none answers. Null without any, and for a moment at the start.
    CollectorLink *current() const { return link(m_current); }
    bool isAutomatic() const { return m_ranking.isAutomatic(); }
    void choose(const Fingerprint &id);
    void chooseAutomatically();
    // Looks again at which one to follow. By itself it does so when the time has come.
    void decide();

    // Looks at all of them now.
    void lookNow();

    // Changes of the list, for every program of this computer. False, with the reason, when the
    // file could not be changed.
    bool change(const std::function<void(PairedList::Content &)> &change, QString *error);
    // Takes a collector off the list, and tells it so that its list is right too: then forgotten().
    bool forget(const Fingerprint &id, QString *error);

    // Why the list is not what the file says. Empty while all is well.
    QString error() const { return m_error; }

signals:
    void listChanged();  // which collectors there are, their order and their names
    void stateChanged(); // of one of them
    // After forget(). When it was not told, its list still has this computer.
    void forgotten(const QString &name, bool wasTold);
    // Another collector is followed now, or none: current(). Also when one is paired again, as its
    // token is another one.
    void currentChanged();

private:
    void readList();
    void readWhenChanged();
    void apply(const PairedList::Content &content);
    void note(const CollectorLink &link);

    const AppPaths m_paths;
    const TokenKind m_kind;
    const CollectorLink::Timing m_timing;
    const Clock m_clock;
    PairedList m_list;
    CollectorSearch m_search;
    std::vector<std::unique_ptr<CollectorLink>> m_links;
    CollectorRanking m_ranking;
    Fingerprint m_current;
    QTimer m_decide;
    QFileSystemWatcher m_files;
    QTimer m_look;
    std::pair<QDateTime, qint64> m_seen; // the file's time and size
    std::unique_ptr<OwnPairer> m_ownPairer;
    QString m_error;
    bool m_started = false;
};

} // namespace highraven
