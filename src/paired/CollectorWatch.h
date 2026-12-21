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

    // The main one first.
    const std::vector<std::unique_ptr<CollectorLink>> &links() const { return m_links; }
    CollectorLink *link(const Fingerprint &id) const;

    // The one to follow (CollectorRanking): whose board and notifications the UI shows. That is the
    // main one, which may be silent, or the one that the user wants meanwhile. Null without any.
    CollectorLink *current() const { return link(m_current); }
    CollectorLink *main() const { return m_links.empty() ? nullptr : m_links.front().get(); }
    // The main one is away, and this one could be used meanwhile: ask the user. Null otherwise.
    CollectorLink *offered() const { return m_offered ? link(*m_offered) : nullptr; }
    // The user's yes, for every program of this computer, until the main one is back.
    bool useInstead(const Fingerprint &id, QString *error);
    // Takes that back.
    bool useMain(QString *error);

    // Only for this program: stays with one, whatever answers.
    bool isAutomatic() const { return m_ranking.isAutomatic(); }
    void choose(const Fingerprint &id);
    void chooseAutomatically();
    // Looks again at which one to follow. By itself it does so when the time has come.
    void decide();

    // Looks at all of them now.
    void lookNow();
    // While paused it asks none of them and does not search, and which one to follow stays as it
    // was. Then it begins again as after a start. The list is still read: that is only a file.
    void setPaused(bool paused);
    bool isPaused() const { return m_isPaused; }

    // Changes of the list, for every program of this computer. False, with the reason, when the
    // file could not be changed.
    bool change(const std::function<void(PairedList::Content &)> &change, QString *error);
    // Takes a collector off the list, and tells it so that its list is right too: then forgotten().
    bool forget(const Fingerprint &id, QString *error);

    // It has been silent as long as the main one must be before another is offered
    // (docs/design.md, "The main collector"). Not one that answers, or refuses this computer.
    bool isSilent(const Fingerprint &id) const { return m_ranking.isSilent(id, m_clock()); }
    // Discovery, for whoever looks for other collectors too.
    CollectorSearch &search() { return m_search; }
    // The collectors that this computer moved away from, and the user's yes to moves that are not
    // done yet (docs/protocol.md, "A computer moving"), as the file says.
    const QList<PairedList::Moved> &moved() const { return m_moved; }
    const QList<PairedList::Moving> &moving() const { return m_moving; }

    // Why the list is not what the file says. Empty while all is well.
    QString error() const { return m_error; }

signals:
    void listChanged();  // which collectors there are, their order and their names
    void stateChanged(); // of one of them, or offered()
    // After forget(). When it was not told, its list still has this computer.
    void forgotten(const QString &name, bool wasTold);
    // moved() or moving().
    void movesChanged();
    // Another collector is followed now, or none: current(). Also when one is paired again, as its
    // token is another one.
    void currentChanged();

private:
    void readList();
    void readWhenChanged();
    void apply(const PairedList::Content &content);
    void note(const CollectorLink &link);
    void keepSuccessors(const Fingerprint &id, const Successors &successors);
    void endStandIn();

    const AppPaths m_paths;
    const TokenKind m_kind;
    const CollectorLink::Timing m_timing;
    const Clock m_clock;
    PairedList m_list;
    CollectorSearch m_search;
    std::vector<std::unique_ptr<CollectorLink>> m_links;
    CollectorRanking m_ranking;
    Fingerprint m_current;
    std::optional<Fingerprint> m_offered;
    QTimer m_decide;
    QFileSystemWatcher m_files;
    QTimer m_look;
    std::pair<QDateTime, qint64> m_seen; // the file's time and size
    std::unique_ptr<OwnPairer> m_ownPairer;
    QList<PairedList::Moved> m_moved;
    QList<PairedList::Moving> m_moving;
    QString m_error;
    bool m_started = false;
    bool m_isPaused = false;
};

} // namespace highraven
