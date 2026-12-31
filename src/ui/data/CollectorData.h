#pragma once

#include "protocol/Account.h"
#include "protocol/Category.h"
#include "protocol/ForgeTrouble.h"
#include "protocol/MachineLoad.h"
#include "protocol/PillLook.h"
#include "protocol/Session.h"
#include "protocol/SessionFilter.h"
#include "protocol/Usage.h"
#include "ui/data/CollectorClient.h"
#include "ui/data/ForgeDesk.h"
#include "ui/data/GroupColors.h"
#include "ui/data/LinkTemplates.h"
#include "ui/data/NoticeMarks.h"
#include "ui/data/SessionContext.h"
#include "ui/data/SessionLayouts.h"
#include "ui/data/SessionSearch.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <memory>
#include <optional>

namespace highraven
{

// A session as the collector told it, and when. Never changed: a newer one takes its place, so two
// of them are the same when their addresses are.
struct KnownSession {
    Session session;
    Time receivedAt{};
};
using SessionPointer = std::shared_ptr<const KnownSession>;

// What the UI knows: the one copy of the collector's sessions and categories, for every panel of
// every window (docs/design.md, "Data in the UI"). It follows the live stream. While the collector
// does not answer it keeps what it had, with its time.
class CollectorData : public SessionContext
{
    Q_OBJECT

public:
    explicit CollectorData(CollectorChoice &choice, const CollectorClient::Timing &timing = {},
                           QObject *parent = nullptr);
    CollectorData(CollectorChoice &choice, std::unique_ptr<CollectorClient> client,
                  QObject *parent = nullptr);

    void start() { m_client->start(); }
    CollectorChoice &choice() { return m_choice; }
    const CollectorChoice &choice() const { return m_choice; }
    CollectorClient &client() { return *m_client; }
    const CollectorClient &client() const { return *m_client; }
    // For questions to GitHub and GitLab from this computer.
    ForgeDesk &forges() { return m_forges; }
    // Of the collector, for a sentence.
    QString collectorName() const;

    // For a time without a network: nothing is sent and nothing is tried, what was there stays, and
    // nobody is told that the collector does not answer. Until the user goes on, or the program
    // ends. No notification shows either (Notices). Watcher is another program, and does not stop.
    void setPaused(bool paused);
    bool isPaused() const { return m_client->isPaused(); }

    // What the search field of the windows asks for, which every session list applies to its
    // copy. For the whole program, as there is one copy.
    void setSearch(const QString &text);
    const SessionSearch &search() const { return m_search; }
    // What the quick filters of the toolbar let in, in every panel of every dashboard, on top of
    // the panels' own filters. For the whole program too, and never saved.
    void setQuickFilter(const SessionFilter &filter);
    const SessionFilter &quickFilter() const { return m_quickFilter; }
    // Whether every session list leaves out the lines of the repositories and branches, whatever
    // its own settings say. For the whole program.
    void setFoldsBranches(bool folds);
    bool foldsBranches() const { return m_foldsBranches; }
    // The same for the lines of the summaries, and of my notes, which take their place.
    void setFoldsSummaries(bool folds);
    bool foldsSummaries() const { return m_foldsSummaries; }
    // Whether every panel hides its title bar, whatever its own settings say. Not one that is
    // maximized or whose layout is being edited.
    void setHidesTitleBars(bool hides);
    bool hidesTitleBars() const { return m_hidesTitleBars; }
    // Whether the hidden title bars come back while the layout is being edited. On at first.
    void setShowsHiddenTitleBars(bool shows);
    bool showsHiddenTitleBars() const { return m_showsHiddenTitleBars; }
    // How the sessions look in the lists, which each choose one of these.
    SessionLayouts &layouts() { return m_layouts; }
    const SessionLayouts &layouts() const { return m_layouts; }
    // Whether this program can show a session's page in a tab of the main window, when
    // pageWanted() asks.
    void setShowsPages(bool shows) { m_showsPages = shows; }
    bool showsPages() const { return m_showsPages; }
    // What this computer opens in place of the links to agents' apps. From there too.
    void setLinkTemplates(const LinkTemplates &templates);
    const LinkTemplates &linkTemplates() const { return m_linkTemplates; }
    // Whether a middle click takes the account's custom link, where it has both. From there too.
    void setMiddleClickCustom(bool isCustom) { m_middleClickCustom = isCustom; }
    bool isMiddleClickCustom() const { return m_middleClickCustom; }
    // The colors of the groups, in every session list. From there too, and the lists change them.
    void setGroupColors(const GroupColors &colors);
    const GroupColors &groupColors() const override { return m_groupColors; }
    void chooseGroupColor(GroupLevel level, const QString &value, const QString &color);
    void giveGroupColor(GroupLevel level, const QString &value);

    const QHash<QString, SessionPointer> &sessions() const { return m_sessions; }
    SessionPointer find(const QString &id) const { return m_sessions.value(id); }
    const Categories &categories() const { return m_categories; }
    // The categories that a filter asks for and this collector does not have.
    QStringList missingCategories(const SessionFilter &filter) const;
    // How pills look (docs/pills.md).
    const PillLooks &looks() const override { return m_looks; }
    // They have been loaded.
    bool hasLooks() const { return m_hasLooks; }
    // Those of all its sessions, also of the archived ones, whether they are loaded or not.
    const QList<Account> &accounts() const { return m_accounts; }
    // What I can say of a session here (docs/protocol.md, "Attention"). Empty until it is loaded,
    // and then nothing offers it.
    const AttentionChoices &attention() const override { return m_attention; }
    // The tokens for GitHub and GitLab that the collector cannot use now.
    const QList<ForgeTrouble> &forgeTroubles() const { return m_forgeTroubles; }
    // Of what is loaded on its own.
    enum class PartState { Loading, Loaded, Failed };
    // How much of each account's plan is used: one reading for each account.
    const QList<UsageReading> &usage() const { return m_usage; }
    PartState usageState() const { return m_usageState; }
    // How busy each computer is, by name: those that told it since the collector started.
    const QList<MachineLoad> &machineLoads() const { return m_machineLoads; }
    PartState machineLoadsState() const { return m_machineLoadsState; }
    // The collector is a secondary, which copies its settings from the primary of this name: the
    // categories with the projects' defaults, and the names of the accounts are changed there, and
    // only marks of sessions here (docs/one-app.md, "What is copied"). Empty for a primary.
    QString copiedFrom() const { return m_copiedFrom; }
    bool isCopy() const { return !m_copiedFrom.isEmpty(); }
    // Why they cannot be changed here, for a sentence; empty when they can.
    QString whyCopied() const;
    // They can be changed now: it follows the collector, which is no secondary.
    bool canChangeSettings() const { return isLive() && !isCopy(); }

    // Whether there is anything to show, now or from before.
    bool isLoaded() const { return isSet(m_loadedAt); }
    // Whether it follows the collector at this moment.
    bool isLive() const override { return m_live; }
    // The time that what is shown is true for: now, or when the connection was lost.
    Time asOf() const override;
    const Notice *noticeOf(const QString &session) const override
    {
        return m_notices.of(session, asOf());
    }

    // The sessions here are at least as new as this notice of the collector. A newer one can be
    // known already, as Notices has a stream of its own: then its session may be missing here, or
    // be as it was before.
    qint64 upToNotice() const { return m_upToNotice; }

    // The copy holds the archived sessions too while anyone keeps what this gives: they are many,
    // and most of the time nobody looks.
    std::shared_ptr<void> needArchived();

    // What the user changes. The collector tells everyone, so nothing changes here before it does.
    // A failure is told to `done`, or with commandFailed() without one.
    using Done = CollectorClient::Done;
    void setArchived(const QString &session, bool archived);
    void setArchived(const QStringList &sessions, bool archived);
    // Sets the session aside for as long as it waits for `wait` (Session::wait). Without one it
    // counts again.
    void setAside(const QString &session, const QString &wait);
    // Gives it a level. The note goes with it: without one, a session that has the level already
    // keeps its own, and an empty one takes it away.
    void setAttention(const QString &session, const QString &level,
                      const std::optional<QString> &note = std::nullopt);
    void setSwitch(const QString &session, const QString &id, bool isOn);
    // 0 is Uncategorized, and nothing follows the project's default.
    void setCategory(const QString &session, std::optional<qint64> category);
    void setProjectCategory(const QString &project, std::optional<qint64> category);
    // An empty name takes it away.
    void setAccountName(const QString &account, const QString &name, const Done &done);
    // A plain look takes away what was chosen.
    void setLook(const ChosenLook &chosen, const Done &done = {});

    // For the client, and for pictures of what no collector says yet.
    void put(const Session &session);
    void setLooks(const PillLooks &looks, bool areLoaded = true);
    void setAccounts(const QList<Account> &accounts);
    void setAttentionChoices(const AttentionChoices &choices);
    void setUsage(PartState state, const QList<UsageReading> &usage = {});
    void setMachineLoads(PartState state, const QList<MachineLoad> &loads = {});
    // Emits sessionsChanged() from put() at once instead of on a 0 ms timer (for synchronous
    // in-memory tests). Production defaults to false.
    void setImmediateNotifications(bool immediate) { m_immediateNotifications = immediate; }
    void flushNotifications() { tell(); }

signals:
    // Also those of SessionContext. stateChanged() tells of isLoaded() too, and of why not.

    // Anything can be different: after connecting, and for another collector.
    void reloaded();
    void sessionsChanged(const QSet<QString> &ids);
    void upToNoticeChanged();
    void categoriesChanged();
    void accountsChanged();
    void usageChanged();
    void machineLoadsChanged();
    void activityChanged();
    void forgeTroublesChanged();
    void copiedFromChanged();
    void searchChanged();
    void quickFilterChanged();
    void linkTemplatesChanged();
    void foldsBranchesChanged();
    void foldsSummariesChanged();
    void hidesTitleBarsChanged();
    void showsHiddenTitleBarsChanged();
    void commandFailed(const QString &message);
    // The user archived these here, and the collector did it. `title` is the first one's.
    void sessionsHidden(const QStringList &sessions, const QString &title);
    // The user wants the page of a session in a tab of this program (web/SessionPages.h).
    void pageWanted(const Session &session);
    // The user wants the terminal of a session in front (ui/sessions/TerminalShower.h).
    void terminalWanted(const QString &session);
    // The user wants to see where these are: the session lists in sight flash their rows for a
    // moment, in this color ("#3b82f6"), or in that of a selection when it is empty.
    void flashWanted(const QStringList &sessions, const QString &color);
    // The user went to this session: its details, its app, its page or its terminal, or its row by
    // a click on a notification. Selecting a row is none, unless that shows the details for a while
    // (ui/sessions/SelectionSeen.h).
    void sessionOpened(const QString &session);
    // That went wrong, or only in part.
    void terminalAnswered(const QString &session, const QString &message);

private:
    void load();
    void loadForgeTroubles();
    void loadLooks();
    void loadAccounts();
    void loadUsage();
    void loadMachineLoads();
    // Those that come without a history get the one that is known here, with the reading added.
    QList<MachineLoad> withHistory(QList<MachineLoad> loads) const;
    void loadAttention();
    void loadNotices();
    // Which of them are over, by the sessions as they are now.
    void lookAtNotices();
    void setForgeTroubles(const QList<ForgeTrouble> &troubles);
    void loadRole();
    void setCopiedFrom(const QString &primary);
    void stopLoading();
    void loaded();
    void setLive(bool live);
    void setUpToNotice(qint64 notice);
    void forget();
    void send(const QByteArray &method, const QString &path, const QJsonObject &body,
              const Done &done = {});
    void tell();

    CollectorChoice &m_choice;
    std::unique_ptr<CollectorClient> m_client;
    ForgeDesk m_forges;
    QString m_collector; // the ID of the one that the copy is from

    QHash<QString, SessionPointer> m_sessions;
    SessionSearch m_search;
    SessionFilter m_quickFilter;
    SessionLayouts m_layouts;
    bool m_showsPages = false;
    LinkTemplates m_linkTemplates;
    bool m_middleClickCustom = true;
    GroupColors m_groupColors;
    bool m_foldsBranches = false;
    bool m_foldsSummaries = false;
    bool m_hidesTitleBars = false;
    bool m_showsHiddenTitleBars = true;
    Categories m_categories;
    PillLooks m_looks;
    bool m_hasLooks = false;
    QList<Account> m_accounts;
    AttentionChoices m_attention;
    QList<ForgeTrouble> m_forgeTroubles;
    QList<UsageReading> m_usage;
    PartState m_usageState = PartState::Loading;
    QList<MachineLoad> m_machineLoads;
    PartState m_machineLoadsState = PartState::Loading;
    NoticeMarks m_notices;
    qint64 m_newestNotice = 0; // that the stream told of
    qint64 m_upToNotice = 0;   // the same, once the sessions are loaded
    Time m_loadedAt{};
    Time m_lostAt{};
    bool m_live = false;

    // A load under way: both answers, and what the stream said meanwhile, which is newer.
    QPointer<PinnedReply> m_sessionsReply;
    QPointer<PinnedReply> m_categoriesReply;
    QPointer<PinnedReply> m_forgesReply;    // on its own: the sessions do not wait for it
    QPointer<PinnedReply> m_roleReply;      // so is this
    QPointer<PinnedReply> m_looksReply;     // and this
    QPointer<PinnedReply> m_accountsReply;  // and this
    QPointer<PinnedReply> m_usageReply;     // and this
    QPointer<PinnedReply> m_loadsReply;     // and this
    QPointer<PinnedReply> m_attentionReply; // and this
    QPointer<PinnedReply> m_noticesReply;   // and this
    QString m_copiedFrom;
    std::optional<QList<Session>> m_loadedSessions;
    std::optional<Categories> m_loadedCategories;
    QHash<QString, Session> m_meanwhile;
    bool m_loading = false;

    std::weak_ptr<void> m_archivedNeed;
    bool m_hasArchived = false; // what the copy was loaded with

    QSet<QString> m_changed; // not told yet
    bool m_immediateNotifications = false;
    QTimer m_tell;
    QTimer m_clock;
};

// The time now, as sessions carry it.
Time currentTime();

} // namespace highraven
