#pragma once

#include "collector/ForgeStore.h"
#include "collector/ForgeView.h"
#include "collector/SessionTimeline.h"
#include "collector/StatusNews.h"
#include "collector/Store.h"
#include "collector/Waits.h"
#include "protocol/Account.h"
#include "protocol/Activity.h"
#include "protocol/Hours.h"
#include "protocol/Notice.h"
#include "protocol/NoticeRules.h"
#include "protocol/Rules.h"
#include "protocol/SessionFilter.h"

#include <QDate>
#include <QObject>
#include <QSet>
#include <QTimeZone>

#include <functional>
#include <map>
#include <stdexcept>

namespace highraven
{

// What a request asked for is not possible: the caller's mistake, not the database's.
class RequestError : public std::runtime_error
{
public:
    enum class Kind { Invalid, NotFound, Conflict, Failed };

    RequestError(Kind kind, const QString &message)
        : std::runtime_error(message.toStdString()), m_kind(kind)
    {
    }
    Kind kind() const { return m_kind; }
    QString message() const { return QString::fromUtf8(what()); }

private:
    Kind m_kind;
};

// The collector's knowledge: every session with its timeline in memory, over the Store that keeps
// what it is made from. It knows nothing of HTTP. The signals come after the change is stored.
//
// Every function throws a StoreError when the database fails, and then nothing has changed; those
// that take a request's values also throw a RequestError.
class Board : public QObject
{
    Q_OBJECT

public:
    struct Settings {
        Rules rules;
        std::function<Time()> clock; // what time it is now
        QTimeZone timeZone;          // of the days and the hours
        NoticeRules notices = {};
    };

    // The system's clock and time zone.
    static Settings defaultSettings();

    // Goes through the whole log once.
    Board(Store &store, Settings settings, QObject *parent = nullptr);

    // Goes on as after a restart with these: the sessions are made anew from the log, and a kind of
    // notice that was off starts with what begins from now on.
    void setRules(const Rules &rules, const NoticeRules &notices);

    // Logs the events and puts each in its place, all in one transaction. An event that is there
    // already, or older than the log, changes nothing.
    void apply(const QList<Event> &events);
    // Ends a session's wait on CI, for what the collector itself found out. `reason` is "merged",
    // "closed" or "failed". With `waitPr`, only a wait on that pull request ends.
    void endCiWait(const QString &sessionId, const QString &waitPr, const QString &reason);

    // The most recently active first.
    QList<Session> sessions(bool withArchived);
    Session session(const QString &id);
    void setArchived(const QString &id, bool archived);
    // Nothing clears it, so that the project's default counts again; 0 is Uncategorized.
    void setSessionCategory(const QString &id, std::optional<qint64> categoryId);

    const Categories &categories() const { return m_categories; }
    // An empty colour takes one that no category has.
    Category addCategory(const QString &name, const QString &colour);
    // What is not given stays as it is.
    Category updateCategory(qint64 id, const std::optional<QString> &name,
                            const std::optional<QString> &colour);
    void deleteCategory(qint64 id);
    // `ids` names every category once.
    void orderCategories(const QList<qint64> &ids);
    // 0 removes the default.
    void setProjectCategory(const QString &project, qint64 categoryId);

    // A secondary takes its primary's categories, projects' defaults and names of accounts in place
    // of all of its own, in one transaction, with their IDs (docs/one-app.md, "Copying"). They
    // must be right: CopiedSettings checks them. A session keeps the category of its own that it
    // was given by hand where the primary has the same one: by its ID when these are from that
    // primary already, else by its name. Any other goes, as when it is deleted, and the session
    // follows its project's default again. `inTransaction` runs before the end of the transaction,
    // and undoes all of it when it throws.
    void takeCopy(const Categories &categories, const QHash<QString, QString> &accountNames,
                  const QString &from, const std::function<void()> &inTransaction);

    // The accounts of all sessions, the most recently active first.
    QList<Account> accounts() const;
    // An empty name takes it away. Several accounts may have the same one.
    void setAccountName(const QString &id, const QString &name);
    // By the account's ID, also of those that no session has any more.
    const QHash<QString, QString> &accountNames() const { return m_accountNames; }

    // The entries older than the one that the cursor `before` names; empty starts at the newest.
    // Of one kind, or of all.
    ActivityPage activity(const QString &before, int limit, const SessionFilter &filter = {},
                          std::optional<ActivityKind> kind = {});
    SessionHistory history(const QString &sessionId, const QString &before, int limit);
    // An invalid day is today.
    HoursDay hours(QDate day, const SessionFilter &filter = {});

    // Tells me something: stores the notice, with an ID, and sends it to whoever listens. The
    // board's own clocks do it for what a session waits for; what else there is to tell, such as
    // what a forge said, comes through here too. Whoever calls this makes sure that it is on
    // (NoticeRules) and told once.
    Notice addNotice(Notice notice);
    // The notices after `id` of the last hour, oldest first.
    QList<Notice> noticesAfter(qint64 id) const;
    qint64 newestNoticeId() const { return m_store.newestNoticeId(); }

    // Where the sessions get what the forges say (ForgePoller), which then tells what is new. Null
    // for nowhere.
    void setForges(const ForgeView *forges) { m_forges = forges; }
    QList<ForgeTrouble> forgeTroubles() const;
    void tellForgeNews(const QSet<QString> &sessionIds);
    void tellForgeTroubles() { emit forgeTroublesChanged(); }

    // Applies the clocks (docs/collector.md, "Clocks"), and tells of the waits that are due. To be
    // called every tickInterval().
    void tick();
    std::chrono::milliseconds tickInterval() const;
    // How long until the next silent tool counts as waiting for me, which the ticks would tell
    // late. Nothing when there is none. It changes only with sessionsChanged().
    std::optional<std::chrono::milliseconds> untilNextGuess() const;
    // Deletes some of what the log keeps no longer. True while there is more to delete.
    bool prune();

signals:
    void sessionsChanged(const QSet<QString> &ids);
    void categoriesChanged(); // or the projects' defaults
    void accountNamesChanged();
    void activityChanged();
    void noticeAdded();
    void forgeTroublesChanged();

private:
    // What there is to tell of a session's status, and since when it has been so.
    struct Standing {
        std::optional<StatusNews> news;
        Time since{};
        Time polledAt{};       // the latest word of a forge on it
        bool isToTell = false; // it was seen to happen, and nobody was told
    };
    struct Member {
        SessionTimeline timeline;
        bool archived = false;
        Time unarchivedAt{};
        bool isCategoryManual = false;
        qint64 categoryId = 0;
        bool stale = false;                          // as it was last told
        QHash<QString, Time> told;                   // by kind, when the last wait told of began
        std::vector<SessionTimeline::Entry> notices; // for the feed
        std::optional<Standing> standing;
    };
    using Members = std::map<QString, Member>;

    struct Place; // of an entry in the feed

    Time now() const { return m_settings.clock(); }
    Member &member(const QString &id);
    void load();
    SessionTimeline rebuilt(const QString &id) const;
    void settle(Time now);
    void archiveWhatIsDue(Time now);
    void tellWhatIsDue(Time now);
    void tellStatuses(Time now);
    bool isDue(Member &member, const Session &session, Time now);
    static Notice noticeOf(const Session &session, const QString &kind, Time now);
    QList<Wait> untoldWaits(const Member &member, Time now) const;
    void storeTold(const QString &id, const QList<Wait> &waits);
    static void countAsTold(Member &member, const QList<Wait> &waits);
    void watchKinds(Time now);
    static void addToFeed(Member &member, const Notice &notice);
    bool mustClaim() const { return m_settings.notices.computers == NoticeRules::Computers::InUse; }
    Session described(const Member &member, Time now) const;
    // labelled(), with its status when `filter` asks for that.
    Session filterable(const Member &member, const SessionFilter &filter) const;
    void addStatus(Session &session) const;
    SessionCategory categoryOf(const Member &member) const;
    QString accountOf(const Member &member) const;
    // With what is not the timeline's to know, and a filter asks for.
    Session labelled(const Member &member) const;
    bool isStale(const Session &session, Time now) const;
    ActivityPage pageOf(QList<Place> &places, const QString &before, int limit) const;
    Hour hour(Time start, Time end, Time now, const SessionFilter &filter) const;
    Time hourStart(Time time) const;
    Time dayStart(QDate day) const;
    QDate dateOf(Time time) const;
    void requireCategory(qint64 id) const;
    QString cleanCategoryName(const QString &name, qint64 ownId) const;
    template <typename Change>
    void changeCategories(Change change);

    Store &m_store;
    ForgeStore m_toldStatuses{m_store};
    QStringList m_newKinds; // of statuses, that are on since this start
    Settings m_settings;
    const ForgeView *m_forges = nullptr;
    Members m_members;
    Categories m_categories;
    QHash<QString, QString> m_accountNames; // by ID
    Time m_logStart{};
    Time m_currentHour{};
};

} // namespace highraven
