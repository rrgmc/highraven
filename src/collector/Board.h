#pragma once

#include "collector/AccountUsage.h"
#include "collector/AttentionTable.h"
#include "collector/ForgeStore.h"
#include "collector/ForgeView.h"
#include "collector/MachineLoads.h"
#include "collector/SessionTimeline.h"
#include "collector/StatusNews.h"
#include "collector/Store.h"
#include "collector/Waits.h"
#include "protocol/Account.h"
#include "protocol/Activity.h"
#include "protocol/Hours.h"
#include "protocol/Notice.h"
#include "protocol/NoticeRules.h"
#include "protocol/PillLook.h"
#include "protocol/Rules.h"
#include "protocol/SessionFilter.h"
#include "protocol/SessionMark.h"

#include <QDate>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QTimeZone>

#include <chrono>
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

// The machine whose token some events came with (docs/protocol.md, "Whose a session is").
struct EventSender {
    // Its ID, or 0 for none: what the collector found out itself, or what its owner's token sent.
    // That has no session, and may send for any.
    qint64 machine = 0;
    QString name; // that it is paired under
    // Another computer than the collector's own: a secondary never sends or takes the marks of its
    // sessions (docs/one-app.md, "A secondary for other computers").
    bool isOtherComputer = false;
    // The names of the other paired machines by their IDs, but for those that can be this one.
    QHash<qint64, QString> others{};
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
        AttentionTable attention = AttentionTable::builtIn();
    };

    // The system's clock and time zone.
    static Settings defaultSettings();

    // Goes through the whole log once.
    Board(Store &store, Settings settings, QObject *parent = nullptr);

    // Goes on as after a restart with these: the sessions are made anew from the log, and a kind of
    // notice that was off starts with what begins from now on.
    void setRules(const Rules &rules, const NoticeRules &notices);

    // Logs the events and puts each in its place, all in one transaction. An event that is there
    // already, or older than the log, changes nothing. One that is more than ten minutes ahead of
    // the clock here counts with the time it arrived. A session belongs to the machine that sent
    // the first of its events. One of `sender.others` keeps its own: gives which of `events` were
    // not taken, by their place, and why.
    QMap<qsizetype, QString> apply(const QList<Event> &events, const EventSender &sender = {});
    // Ends a session's wait on CI, for what the collector itself found out. `reason` is "merged",
    // "closed" or "failed". With `waitPr`, only a wait on that pull request ends.
    void endCiWait(const QString &sessionId, const QString &waitPr, const QString &reason);

    // The most recently active first.
    QList<Session> sessions(bool withArchived);
    // The IDs of the sessions that wait for me, in a fixed order. None that is archived, set aside,
    // or whose level leaves it out.
    struct WaitingSessions {
        QStringList needInput; // those that the state needs_input is for
        QStringList meanwhile; // asked something, and go on without the answer for now
        bool operator==(const WaitingSessions &) const = default;
    };
    WaitingSessions waitingSessions();
    Session session(const QString &id);
    // By hand: each is a mark, with the time it was made (docs/one-app.md, "Sessions' marks").
    void setArchived(const QString &id, bool archived);
    // Nothing clears it, so that the project's default counts again; 0 is Uncategorized.
    void setSessionCategory(const QString &id, std::optional<qint64> categoryId);
    // A title of mine in place of the agent's, which goes on below it: restoreTitle() shows the one
    // that it has by then. The agent is told nothing. Invalid for one that is empty or too long.
    void setTitle(const QString &id, const QString &title);
    void restoreTitle(const QString &id);

    // Sets the session aside: it no longer counts as one that needs me, for as long as it waits for
    // `wait` (Session::wait), and its notices are handled. A Conflict when it waits for something
    // else by now, which I may not have seen. An empty `wait` takes it back.
    void setAside(const QString &id, const QString &wait);

    // How much sessions may disturb me (docs/collector.md, "Attention").
    const AttentionTable &attentionTable() const { return m_settings.attention; }
    // Gives the session that level until it ends, and handles the notices that the level silences.
    // Without `note` one that it has stays as long as the level does. The level that it has already
    // only gets the note, and goes on from when it was set. Invalid for a level that there is not,
    // and for a note that is too long or with the default level.
    void setAttention(const QString &id, const QString &level, const std::optional<QString> &note);
    // Turns these switches on or off, by their IDs, and leaves the others. All of them or none.
    void setSwitches(const QString &id, const QMap<QString, bool> &switches);
    // The clocks do not archive it. Not for a session that there is not.
    bool isKept(const QString &id) const;

    // What becomes of news of a kind (Notice::kind) about a session.
    enum class NoticeWay {
        Tell,
        Off,   // the kind is off in the settings
        Silent // its level silences it, and it counts as told
    };
    NoticeWay noticeWay(const QString &id, const QString &kind) const;

    // The marks made by hand, between a primary and its secondary (docs/protocol.md, "Marks"). Only
    // those of the sessions of one computer, by its `machine` name, as it was paired: what the
    // clocks archive and what new events bring back are no marks, and never go anywhere. Of each
    // kind of mark of a session the latest counts, and a tie goes to the primary's. How far I have
    // seen a session only ever moves forward on both, so there the later time counts.

    // How long a secondary's mark waits for its session to reach the primary.
    static constexpr std::chrono::days kMarkWait{30};
    struct MarksPage {
        QList<SessionMark> marks;
        qint64 newest = 0; // the number of the last change here: `since` for the next page
    };
    // On a primary, for GET /marks: the marks of `machine`'s sessions that changed here after the
    // change numbered `since`.
    MarksPage marksAfter(qint64 since, const QString &machine) const;
    // On a primary, for POST /marks: takes a secondary's marks that are later than those here.
    // Gives the sessions that are not here, whose marks the secondary keeps and sends again.
    QStringList takeSecondaryMarks(const QList<SessionMark> &marks, const QString &machine);

    // On a secondary, whose computer is `machine`: its marks made by hand that the primary has not
    // taken yet. For POST /marks. No archive and no category that is older than kMarkWait.
    QList<SessionMark> pendingMarks(const QString &machine);
    // The primary took what was sent, but for the sessions that it does not know yet: those are
    // sent again until they are older than kMarkWait. A mark made meanwhile is sent too.
    void acknowledgeMarks(const QList<SessionMark> &sent, const QStringList &unknown);
    // The `since` of the next GET /marks.
    qint64 marksFetched() const { return m_store.marksFetched(); }
    // Takes the answer of GET /marks: the primary's marks where they are as late as those here or
    // later, and `newest` as the next `since`.
    void takePrimaryMarks(const QList<SessionMark> &marks, qint64 newest, const QString &machine);
    // The primary whose category IDs these are, by its fingerprint; empty before the first copy.
    QString categoriesFrom() const { return m_store.categoriesFrom(); }

    const Categories &categories() const { return m_categories; }
    // An empty color takes one that no category has.
    Category addCategory(const QString &name, const QString &color);
    // What is not given stays as it is.
    Category updateCategory(qint64 id, const std::optional<QString> &name,
                            const std::optional<QString> &color);
    void deleteCategory(qint64 id);
    // `ids` names every category once.
    void orderCategories(const QList<qint64> &ids);
    // 0 removes the default.
    void setProjectCategory(const QString &project, qint64 categoryId);

    // A secondary takes its primary's categories, projects' defaults, names of accounts and looks
    // of pills in place of all of its own, in one transaction, with their IDs (docs/one-app.md,
    // "Copying"). They must be right: CopiedSettings checks them. A session keeps the category of
    // its own that it was given by hand where the primary has the same one: by its ID when these
    // are from that primary already, else by its name. Any other goes, as when it is deleted, and
    // the session follows its project's default again. From another primary, the `since` of GET
    // /marks starts again, and what I have seen is to be sent. `inTransaction` runs before the end
    // of the transaction, and undoes all of it when it throws.
    void takeCopy(const Categories &categories, const QHash<QString, QString> &accountNames,
                  const PillLooks &looks, const QString &from,
                  const std::function<void()> &inTransaction);
    // A secondary whose computer moved from the primary `from` to `to`, which took that one's place
    // (docs/protocol.md, "The secondaries move"), copies from `to` now. `to` took the categories of
    // `from` with their IDs, so those that are of `from` here count as those of `to`: its first
    // copy keeps a session's category by its ID, and the marks may go there before it. The `since`
    // of the next GET /marks is of `from`, and goes. The marks that `from` had not taken go to
    // `to`, as they are of the same sessions. So does what I have seen of those on the board, which
    // `to` can have from their computer, without my looks at them.
    void followCopy(const QString &from, const QString &to);
    // A secondary that was made the primary (docs/one-app.md, "When the primary is gone for good")
    // forgets what it kept for the one that it copied from: whose category IDs these are, as they
    // are its own now; the `since` of its next GET /marks; and which of its marks that one has not
    // taken, as they go to no collector now. Once: one that never copied nor fetched has none of
    // it. Gives whether it had.
    bool leaveCopy();

    // The accounts of all sessions, the most recently active first.
    QList<Account> accounts() const;
    // An empty name takes it away. Several accounts may have the same one.
    void setAccountName(const QString &id, const QString &name);
    // By the account's ID, also of those that no session has any more.
    const QHash<QString, QString> &accountNames() const { return m_accountNames; }

    // How the pills look that I chose a look for (docs/pills.md).
    const PillLooks &looks() const { return m_looks; }
    // A plain look takes away what was chosen. Of any name, also one that no session has.
    void setLook(const ChosenLook &chosen);

    // How much of the accounts' plans is used.
    AccountUsage &usage() { return m_usage; }
    const AccountUsage &usage() const { return m_usage; }
    // How busy the computers are.
    MachineLoads &loads() { return m_loads; }
    const MachineLoads &loads() const { return m_loads; }

    // The entries older than the one that the cursor `before` names; empty starts at the newest.
    // Of one kind, or of all; then with the details (protocol/Activity.h) only when they are asked
    // for.
    ActivityPage activity(const QString &before, int limit, const SessionFilter &filter = {},
                          std::optional<ActivityKind> kind = {}, bool hasDetails = false);
    // With the details of its timeline (protocol/Activity.h) only when they are asked for.
    SessionHistory history(const QString &sessionId, const QString &before, int limit,
                           bool hasDetails = false);
    // An invalid day is today. `count` says what counts as time, and which sessions an hour lists.
    HoursDay hours(QDate day, const SessionFilter &filter = {}, const HoursCount &count = {});

    // Tells me something: stores the notice, with an ID, and sends it to whoever listens. The
    // board's own clocks do it for what a session waits for; what else there is to tell, such as
    // what a forge said, comes through here too. Whoever calls this makes sure that it is on
    // (NoticeRules) and told once.
    Notice addNotice(Notice notice);
    // The same in two steps, for a caller with a transaction of its own: the second one only once
    // that is committed, so that nobody hears of a notice that is not kept.
    Notice storeNotice(Notice notice);
    void tellNotice(const Notice &notice);
    // The notices after `id` of the last hour that nobody has handled, oldest first.
    QList<Notice> noticesAfter(qint64 id) const;
    // That one, if it is of the last hour.
    std::optional<Notice> notice(qint64 id) const;
    qint64 newestNoticeId() const { return m_store.newestNoticeId(); }

    // The user has dealt with these notices on one device, or with all that a session has, so the
    // others take them away (docs/collector.md, "Handled on one device"). Nothing for a notice that
    // is not there any more. It changes nothing of the session, but that all of its news is seen
    // when it is about the session, also when it has no notice.
    void handleNotices(const QList<qint64> &ids);
    void handleNoticesOf(const QString &sessionId);
    bool isNoticeHandled(qint64 id) const { return m_store.isNoticeHandled(id); }
    // The newest ones, oldest first, for a device that was away.
    QList<qint64> handledNotices() const;

    // For the phones, which are the viewers and ntfy (docs/collector.md, "Phones only when away").
    // With NoticeRules::Phones::Away a new notice is undecided, until PhoneDesk decides it.

    // The notices after `id` of the last hour that go to them, oldest first: none that was held
    // back or handled, and only up to the first undecided one.
    QList<Notice> phoneNoticesAfter(qint64 id) const;
    // Where one begins that has none yet: the newest, or the last before the first undecided one.
    qint64 newestPhoneNoticeId() const;
    QList<qint64> undecidedForPhones() const { return m_store.undecidedForPhones(); }
    // By the notice, whether it goes to them. For good.
    void decidePhones(const QMap<qint64, bool> &decided);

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
    // The same until the next wait is told. One that is due already is told at the next tick.
    std::optional<std::chrono::milliseconds> untilNextWait() const;
    // The same until the next finished turn is news, or some is news no longer
    // (Session::unseenSince).
    std::optional<std::chrono::milliseconds> untilNextNews() const;
    // Deletes some of what the log keeps no longer, then some of the sessions that are too old
    // (Rules::keepSessions). True while there is more to delete.
    bool prune();

signals:
    void sessionsChanged(const QSet<QString> &ids);
    void sessionsDeleted();   // once for all the steps of prune()
    void categoriesChanged(); // or the projects' defaults
    void accountNamesChanged();
    void looksChanged();
    void activityChanged();
    void noticeAdded();
    void noticesHandled(const QList<qint64> &ids); // each once
    void phonesDecided(); // after noticeAdded(), and only for notices that were undecided
    void forgeTroublesChanged();
    // A mark made by hand here, such as by setArchived() or setAttention(), after
    // sessionsChanged().
    void markMade();
    // The same for a look at a session that said more than the one before, and came with no other
    // mark: such as by handleNoticesOf(). There are many of them.
    void lookMade();

private:
    using AttentionRows = QMap<QString, Store::Attention>; // by their name

    // What there is to tell of a session's status, and since when it has been so.
    struct Standing {
        std::optional<StatusNews> news;
        Time since{};
        Time polledAt{};        // the latest word of a forge on it
        bool isToTell = false;  // it was seen to happen, and nobody was told
        bool isSettled = false; // it was told, or counts as such for good
    };
    // How long its list of tasks may still take. It is worked out once for each step, by the lists
    // that were over when the step began: so the end of a list changes no other session.
    struct StepEstimate {
        Time listSince{};
        Time stepSince{};
        int left = 0;
        QList<TasksEstimate> estimates;
    };

    struct Member {
        SessionTimeline timeline;
        bool archived = false;
        Time unarchivedAt{};
        bool isCategoryManual = false;
        qint64 categoryId = 0;
        Store::Marks marks;
        bool isOtherComputers = false;               // had an event from another computer's token
        qint64 owner = 0;                            // the machine that it belongs to; 0 for none
        QString asideWait;                           // what it needed me for when I set it aside
        Store::Seen seen;                            // how far it had come when I last looked
        AttentionRows attention;                     // what I said of it
        Store::Title title;                          // mine, in place of the agent's
        bool stale = false;                          // as it was last told
        Time unseenSince{};                          // the same
        Time seenUntil{};                            // the same
        QHash<QString, Time> told;                   // by kind, when the last wait told of began
        std::vector<SessionTimeline::Entry> notices; // for the feed
        std::optional<Standing> standing;
        StepEstimate estimate;
    };
    using Members = std::map<QString, Member>;

    struct Place; // of an entry in the feed

    Time now() const { return m_settings.clock(); }
    Member &member(const QString &id);
    void load();
    SessionTimeline rebuilt(const QString &id) const;
    Event dated(Event event, Time now);
    void estimateTasks(Member &member) const;
    void settle(Time now);
    void archiveWhatIsDue(Time now);
    void tellWhatIsDue(Time now);
    void tellStatuses(Time now);
    bool isDue(Member &member, const Session &session, Time now);
    static Notice noticeOf(const Member &member, const QString &kind, Time now);
    static QString titleOf(const Member &member); // mine, or else the agent's
    void changeTitle(const QString &id, const QString &text);
    // What it waits for and nobody was told, whichever kinds are on. That its turn finished is one
    // too, for as long as it stays so.
    QList<Wait> openUntold(const Member &member, Time now) const;
    // Those of them that are to be told.
    QList<Wait> untoldWaits(const Member &member, Time now) const;
    void storeTold(const QString &id, const QList<Wait> &waits);
    static void countAsTold(Member &member, const QList<Wait> &waits);
    void watchKinds(Time now);
    static void addToFeed(Member &member, const Notice &notice);
    bool mustClaim() const { return m_settings.notices.computers == NoticeRules::Computers::InUse; }
    bool mustPhonesWait() const { return m_settings.notices.phones == NoticeRules::Phones::Away; }
    void setMustClaim(QList<Notice> &notices) const;
    Session described(const Member &member, Time now) const;
    // Archived by hand or by a clock, or it ended empty.
    bool isArchived(const Member &member) const;
    // The level that counts for it now: the default one also once another has ended.
    const AttentionLevel &levelOf(const Member &member) const;
    bool isKept(const Member &member) const;
    NoticeWay noticeWay(const Member &member, const QString &kind) const;
    // The first turn that finished after I set its level, and held until the next one began.
    std::optional<Wait> pastFinish(const Member &member) const;
    // It waited for `wait`, as it does now, already when I set its level, which leaves that out.
    bool isLeftOut(const Member &member, const QString &wait) const;
    // What it waits for now depends on me.
    bool counts(const Member &member, Time now) const;
    // `at` is when I said it, which is earlier than now for a mark from another collector. With
    // `seenUntil` I have seen the session until then.
    void changeAttention(const QString &id, Member &found, const AttentionRows &next, Time now,
                         Time at, Time seenUntil = kNoTime);
    // Whether the rules of the archive are due, by the last sign of life or bringing back.
    bool isToArchive(const Member &member, Time now) const;
    bool pruneEvents();
    bool deleteOldSessions();
    bool isToDelete(const Member &member, Time now) const;
    // A mark made here that the primary has not taken, and that is not too old to wait for it.
    static bool hasMarkToSend(const Member &member, Time now);
    // labeled(), with its status when `filter` asks for that.
    Session filterable(const Member &member, const SessionFilter &filter, Time now) const;
    // What it needs me for now. A stale one that may be stuck is old news.
    QString waitOf(const Member &member, Time now) const;
    // With its status goes what it waits for.
    void addStatus(Session &session, const Member &member) const;
    // Of the switches that are on.
    bool hasSwitch(const Member &member, bool AttentionSwitch::*effect) const;
    bool isGraceOver(const Session &session, Time from, Time to) const;
    SessionCategory categoryOf(const Member &member) const;
    QString accountOf(const Member &member) const;
    // With what is not the timeline's to know, and a filter asks for.
    Session labeled(const Member &member) const;
    bool isStale(const Member &member, Time now) const;
    // Session::unseenSince.
    Time unseenSince(const Member &member, Time now) const;
    // What the details of the session show by now: also a summary and a merge, which can come after
    // all that the session did.
    Time shownUntil(const Member &member, Time now) const;
    // Session::seenUntil.
    static Time seenUntil(const Member &member);
    // Whether what the clock changes differs from what was last told, which is this from now on.
    bool noteClock(Member &member, Time now) const;
    // What Member::seen is once I have seen the session until `until` too: `before` when that is
    // not later, as it never goes back. Else stored, within a transaction. A look `isMine` when I
    // made it here, which makes it a mark for the other collector.
    Store::Seen storeSeen(const QString &id, const Store::Seen &before, Time until, Time at,
                          bool isMine);
    // For another primary than before: Member::seen of the sessions on the board, to be sent.
    std::map<QString, Store::Seen> seenToSendAnew() const;
    ActivityPage pageOf(QList<Place> &places, const QString &before, int limit) const;
    Hour hour(Time start, Time end, Time now, const SessionFilter &filter,
              const HoursCount &count) const;
    Time hourStart(Time time) const;
    Time dayStart(QDate day) const;
    QDate dateOf(Time time) const;
    // Who wins when a mark from elsewhere has the time of the one here.
    enum class Tie { KeepOwn, TakeTheirs };
    QStringList applyMarks(const QList<SessionMark> &marks, const QString &machine, Tie tie);
    // One of a level or a switch, with all that setting it here does.
    void applyAttention(const SessionMark &mark, Tie tie, Time now);
    static bool isOf(const Member &member, const QString &machine);
    static QList<SessionMark> marksOf(const QString &id, const Member &member, int kinds);
    static SessionMark markOf(const QString &id, const QString &name, const Store::Attention &said);
    static SessionMark markOf(const QString &id, const Store::Seen &seen);
    static SessionMark markOf(const QString &id, const Store::Title &title);
    bool knowsCategory(qint64 id) const;
    void requireCategory(qint64 id) const;
    QString cleanCategoryName(const QString &name, qint64 ownId) const;
    template <typename Change>
    void changeCategories(Change change);

    Store &m_store;
    ForgeStore m_toldStatuses{m_store};
    QStringList m_newKinds; // of statuses, that are on since this start
    Settings m_settings;
    AccountUsage m_usage{m_store, m_settings.clock};
    MachineLoads m_loads{m_settings.clock};
    const ForgeView *m_forges = nullptr;
    Members m_members;
    Categories m_categories;
    QHash<QString, QString> m_accountNames; // by ID
    PillLooks m_looks;
    Time m_logStart{};
    bool m_hasDeleted = false; // sessions, which sessionsDeleted() has not told yet
    Time m_currentHour{};
    Time m_settledAt{};   // the last settle()
    Time m_lastArrival{}; // the last time that dated() gave in place of an event's own
};

} // namespace highraven
