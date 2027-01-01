#pragma once

#include "collector/StoreError.h"
#include "protocol/Category.h"
#include "protocol/Event.h"
#include "protocol/Notice.h"
#include "protocol/PillLook.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QSqlDatabase>
#include <QVariant>

#include <functional>
#include <optional>

namespace highraven
{

// The collector's SQLite file (docs/collector.md, "Storage"): what it must not forget, and no rule.
// Every function throws a StoreError when the database fails.
class Store
{
public:
    // A session's marks made by hand, beside what they did (docs/one-app.md, "Sessions' marks").
    struct Marks {
        // The kinds of marks, as bits of `unsent`.
        enum Kind { Archive = 1, Category = 2 };

        bool archived = false; // the last archive by hand, or bringing back, at `archivedAt`
        Time archivedAt{};     // kNoTime when there was none
        // When the category by hand (StoredSession::isCategoryManual and categoryId) was given.
        Time categoryAt{};
        qint64 changed = 0; // the number of their last change here, from nextMarkNumber()
        int unsent = 0;     // the Kinds made here that the primary has not taken yet

        bool operator==(const Marks &) const = default;
    };

    // What I said of a session by hand: its level, or one switch (docs/collector.md, "Attention").
    struct Attention {
        // The name of the level's row. That of a switch is its ID.
        static inline const QString kLevel = QStringLiteral("level");

        QString value; // the level's ID; kOn or kOff of a switch
        QString note;
        // What ends the level comes after this. It is when I set it, but for the clock of the
        // session's computer: see Board::setAttention().
        Time since{};
        Time setAt{}; // the last change by hand, also of the note alone
        QString wait; // what the session waited for then; empty for nothing
        // How far the session had come then, by its computer's clock: its last event, or its last
        // state where the clock alone made that. What came after was not seen by who set the level.
        Time knownUntil{};
        // As a mark (docs/protocol.md, "Marks"), like those of Marks.
        qint64 changed = 0;
        bool isUnsent = false;

        static inline const QString kOn = QStringLiteral("1");
        static inline const QString kOff = QStringLiteral("0");

        bool operator==(const Attention &) const = default;
    };

    // How far a session had come when I last looked at it (docs/collector.md, "Seen and unseen").
    struct Seen {
        Time until{}; // by the clock of the session's computer; kNoTime for never
        Time at{};    // when I looked, or when this collector heard of it
        // As a mark (docs/protocol.md, "A look as a mark"), like those of Marks. The number stays
        // for what the other collector has already.
        qint64 changed = 0;
        bool isUnsent = false;

        bool operator==(const Seen &) const = default;
    };

    // The title that I gave a session in place of the agent's (docs/collector.md, "My own titles").
    struct Title {
        QString text; // empty for the agent's own
        Time at{};    // when I gave it or took it back; kNoTime for never
        // As a mark (docs/protocol.md, "Marks"), like those of Marks.
        qint64 changed = 0;
        bool isUnsent = false;

        bool operator==(const Title &) const = default;
    };

    // What is stored of a session besides its events.
    struct StoredSession {
        QString id;
        bool archived = false; // by hand, by the clocks or by new events
        Time unarchivedAt{};
        bool isCategoryManual = false;
        qint64 categoryId = 0;     // 0 for none
        QJsonObject base;          // SessionTimeline::toBase(), or empty
        QHash<QString, Time> told; // see setTold()
        Marks marks;
        bool isOtherComputers = false;      // see setOtherComputers()
        qint64 owner = 0;                   // see setOwner()
        QString asideWait;                  // see setAside()
        QMap<QString, Attention> attention; // by its name
        // Nothing for a session from before that was kept.
        std::optional<Seen> seen;
        Title title;
    };

    // Several changes that are made together or not at all. Without commit() they are undone.
    class Transaction
    {
    public:
        explicit Transaction(Store &store);
        ~Transaction();
        Q_DISABLE_COPY_MOVE(Transaction)
        void commit();

    private:
        QSqlDatabase m_database;
        bool m_open = true;
    };

    // Opens the file, makes it when it is missing, and brings it to the newest schema.
    explicit Store(const QString &file);
    // Closes it properly: no -wal file stays behind.
    ~Store();
    Q_DISABLE_COPY_MOVE(Store)

    QList<StoredSession> sessions() const;
    // Leaves a row that is there as it is: one can be there that the board does not know.
    void addSession(const QString &id, bool archived);
    // With all that belongs to it. Its notices go by their own age. Within a Transaction.
    void deleteSession(const QString &id);
    void setArchived(const QString &id, bool archived, Time unarchivedAt);
    void setSessionCategory(const QString &id, bool isManual, qint64 categoryId);
    void setMarks(const QString &id, const Marks &marks);
    // What the session needed me for when I set it aside (Session::wait); empty for nothing.
    void setAside(const QString &id, const QString &wait);
    void setSeen(const QString &id, const Seen &seen);
    void setTitle(const QString &id, const Title &title);
    void setAttention(const QString &id, const QString &name, const Attention &attention);
    // The session had an event from another computer's token, not from the collector's own
    // computer. It stays so.
    void setOtherComputers(const QString &id);
    // The machine that the session belongs to, by its ID.
    void setOwner(const QString &id, qint64 machine);
    // The number of a change of marks, one more than the last one given.
    qint64 nextMarkNumber();
    // The last one given; 0 before the first.
    qint64 newestMarkNumber() const;
    // Of a secondary: the newest number of the primary's marks that it has taken; 0 for none.
    qint64 marksFetched() const;
    void setMarksFetched(qint64 number);
    // Of a secondary made the primary: no mark is for another collector any more.
    void forgetUnsentMarks();
    QJsonObject base(const QString &id) const;
    void setBase(const QString &id, const QJsonObject &base);

    // Logs the event. False when its ID is there already, and then nothing changes.
    bool addEvent(const Event &event);
    bool hasEvent(const QString &id) const;
    // When that event was. Nothing for one that is not in the log.
    std::optional<Time> eventTime(const QString &id) const;
    // Gives each logged event of one session, or of all when `sessionId` is empty, ordered by
    // session and time, those older than `before` only when that is set. `take` must not use the
    // store.
    void readEvents(const QString &sessionId, const std::function<void(Event &&)> &take,
                    Time before = kNoTime) const;
    // Some of the sessions with events older than `time`.
    QStringList sessionsWithEventsBefore(Time time, int limit) const;
    void deleteEvents(const QString &sessionId, Time before);
    qint64 eventCount() const;

    Categories categories() const;
    qint64 addCategory(const QString &name, const QString &color);
    void updateCategory(const Category &category);
    void deleteCategory(qint64 id);
    void orderCategories(const QList<qint64> &ids);
    // 0 removes the project's default.
    void setProjectCategory(const QString &project, qint64 categoryId);

    // A secondary's copy of its primary's (docs/one-app.md, "Copying"), in place of every category,
    // project's default and account's name there is: the categories with their IDs and in their
    // order. A session's category of its own that is not among them is taken away, as when it is
    // deleted. Within a Transaction, with setSessionCategory() for those that keep theirs.
    void replaceCopied(const Categories &categories, const QHash<QString, QString> &accountNames,
                       const PillLooks &looks);
    // The fingerprint of the primary whose categories these are; empty while they are this
    // collector's own.
    QString categoriesFrom() const;
    void setCategoriesFrom(const QString &fingerprint);

    // By the account's ID.
    QHash<QString, QString> accountNames() const;
    // An empty name removes it.
    void setAccountName(const QString &id, const QString &name);

    // How the pills look, all of them at once: they are few.
    PillLooks looks() const;
    void setLooks(const PillLooks &looks);

    // Stores the notice and gives its ID. With `phonesWait` it is not decided yet whether it goes
    // to the phones, the viewers and ntfy: see decidePhones().
    qint64 addNotice(const Notice &notice, bool phonesWait = false);
    // The notices after `id` that are not older than `since`, oldest first.
    QList<Notice> noticesAfter(qint64 id, Time since) const;
    // Of those, the ones that nobody has handled.
    QList<Notice> openNoticesAfter(qint64 id, Time since) const;
    QList<Notice> notice(qint64 id, Time since) const; // one or none
    // The newest ID that was ever given out; 0 before the first.
    qint64 newestNoticeId() const;
    // Those that go to the phones: without the handled ones and the ones held back, and only up to
    // the first that is not decided yet, so that they come in the order of their IDs.
    QList<Notice> phoneNoticesAfter(qint64 id, Time since) const;
    // The ones that are not decided yet, oldest first.
    QList<qint64> undecidedForPhones() const;
    // Whether an undecided one goes to the phones, or is held back for good. Nothing for others.
    void decidePhones(qint64 id, bool goes);
    // The user has dealt with these. Gives those that were not handled before.
    QList<qint64> handleNotices(const QList<qint64> &ids);
    // All that the session has and nobody has handled, oldest first.
    QList<Notice> openNoticesOf(const QString &sessionId) const;
    // The same as handleNotices() for all of those.
    QList<qint64> handleNoticesOf(const QString &sessionId);
    bool isNoticeHandled(qint64 id) const;
    // The newest `count` that are handled, oldest first.
    QList<qint64> handledNotices(int count) const;
    void deleteNotices(Time before);
    // Remembers that I was told of the session's wait of that kind which began at `since`.
    void setTold(const QString &sessionId, const QString &kind, Time since);
    // The kinds of waits that were on when the collector last looked.
    QStringList watchedKinds() const;
    void setWatchedKinds(const QStringList &kinds);

    // Of the settings that GET /settings gives (collector/SettingsDesk.h).
    struct SettingsRevision {
        qint64 number = 0; // 0 before the first
        // What config.json said of them at that revision, to see a change made by hand.
        QString configDigest;
    };
    SettingsRevision settingsRevision() const;
    void setSettingsRevision(const SettingsRevision &revision);

    // Everything before this was deleted from the log; kNoTime when nothing was.
    Time logStart() const;
    void setLogStart(Time time);

private:
    friend class AccountUsage; // the readings of the accounts' plans
    friend class ForgeStore;   // the tables for GitHub and GitLab
    friend class MachineStore; // the paired machines

    QString setting(const QString &name) const;
    void setSetting(const QString &name, const QString &value);
    QSqlQuery run(const QString &statement, const QVariantList &values = {}) const;
    void close();

    QString m_connection;
    QSqlDatabase m_database;
};

} // namespace highraven
