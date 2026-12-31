#include "ui/data/CollectorData.h"

#include "platform/core/WallClock.h"
#include "protocol/Json.h"
#include "ui/data/CollectorChoice.h"

#include <QHash>

#include <algorithm>
#include <memory>
#include <utility>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kTickMs = 30000;

QJsonValue orNull(std::optional<qint64> category)
{
    return category ? QJsonValue(*category) : QJsonValue(QJsonValue::Null);
}

} // namespace

Time currentTime()
{
    return std::chrono::floor<std::chrono::milliseconds>(WallClock::now());
}

CollectorData::CollectorData(CollectorChoice &choice, const CollectorClient::Timing &timing,
                             QObject *parent)
    : CollectorData(choice, std::make_unique<CollectorClient>(choice, timing), parent)
{
}

CollectorData::CollectorData(CollectorChoice &choice, std::unique_ptr<CollectorClient> client,
                             QObject *parent)
    : SessionContext(parent), m_choice(choice), m_client(std::move(client)), m_forges(*m_client)
{
    if (const auto current = choice.current())
        m_collector = current->id;
    // The changes of one message from the collector are told at once.
    m_tell.setSingleShot(true);
    m_tell.setInterval(0);
    connect(&m_tell, &QTimer::timeout, this, &CollectorData::tell);
    m_clock.setInterval(kTickMs);
    connect(&m_clock, &QTimer::timeout, this, &CollectorData::clockTicked);
    m_clock.start();

    connect(this, &CollectorData::pageWanted, this,
            [this](const Session &session) { emit sessionOpened(session.id); });
    connect(this, &CollectorData::terminalWanted, this, &CollectorData::sessionOpened);

    connect(m_client.get(), &CollectorClient::reset, this, [this](qint64 newestNotice) {
        m_newestNotice = newestNotice;
        load();
    });
    connect(m_client.get(), &CollectorClient::sessionChanged, this, [this](const Session &session) {
        if (m_loading)
            m_meanwhile.insert(session.id, session);
        put(session);
    });
    connect(m_client.get(), &CollectorClient::categoriesChanged, this,
            [this](const Categories &categories) {
                if (m_loading)
                    m_loadedCategories = categories;
                if (std::exchange(m_categories, categories) != categories)
                    emit categoriesChanged();
            });
    connect(m_client.get(), &CollectorClient::activityChanged, this,
            &CollectorData::activityChanged);
    connect(m_client.get(), &CollectorClient::forgeTroublesChanged, this,
            [this](const QList<ForgeTrouble> &troubles) {
                CollectorClient::cancel(std::exchange(m_forgesReply, nullptr)); // this is newer
                setForgeTroubles(troubles);
            });
    connect(m_client.get(), &CollectorClient::looksChanged, this, [this](const PillLooks &looks) {
        CollectorClient::cancel(std::exchange(m_looksReply, nullptr)); // this is newer
        setLooks(looks);
    });
    connect(m_client.get(), &CollectorClient::accountsChanged, this,
            [this](const QList<Account> &accounts) {
                CollectorClient::cancel(std::exchange(m_accountsReply, nullptr)); // this is newer
                setAccounts(accounts);
            });
    connect(m_client.get(), &CollectorClient::usageChanged, this,
            [this](const QList<UsageReading> &usage) {
                CollectorClient::cancel(std::exchange(m_usageReply, nullptr)); // this is newer
                setUsage(PartState::Loaded, usage);
            });
    connect(m_client.get(), &CollectorClient::machineLoadsChanged, this,
            [this](const QList<MachineLoad> &loads) {
                const bool wasLoading = m_loadsReply;
                CollectorClient::cancel(std::exchange(m_loadsReply, nullptr)); // this is newer
                setMachineLoads(PartState::Loaded, withHistory(loads));
                if (wasLoading)
                    loadMachineLoads(); // only that answer has the history
            });
    connect(m_client.get(), &CollectorClient::settingsChanged, this, &CollectorData::loadRole);
    connect(m_client.get(), &CollectorClient::noticeSent, this, [this](const Notice &notice) {
        if (m_notices.add(notice, currentTime()))
            emit noticesChanged();
        // The stream tells of the sessions first, and what it tells while they load is kept.
        m_newestNotice = std::max(m_newestNotice, notice.id);
        if (!m_loading) {
            setUpToNotice(m_newestNotice);
            lookAtNotices(); // GET /notices can have told of it before its session came
        }
    });
    connect(m_client.get(), &CollectorClient::noticesHandled, this,
            [this](const QList<qint64> &notices) {
                if (m_notices.remove(notices))
                    emit noticesChanged();
            });
    connect(m_client.get(), &CollectorClient::stateChanged, this, [this] {
        if (m_client->state() != CollectorClient::State::Connected) {
            stopLoading();
            setLive(false);
        }
        emit stateChanged();
    });
    connect(&choice, &CollectorChoice::currentChanged, this, [this] {
        const auto current = m_choice.current();
        // The same one at another address still has the same sessions.
        if (current && std::exchange(m_collector, current->id) != current->id)
            forget();
    });
    connect(&choice, &CollectorChoice::changed, this, &CollectorData::stateChanged);
}

QString CollectorData::collectorName() const
{
    const auto current = m_choice.current();
    return current ? current->name : tr("The collector");
}

void CollectorData::setPaused(bool paused)
{
    // The choice first when going on, so that a collector that has moved is looked for at once.
    if (!paused)
        m_choice.setPaused(false);
    m_client->setPaused(paused);
    if (paused)
        m_choice.setPaused(true);
}

void CollectorData::setSearch(const QString &text)
{
    SessionSearch search(text);
    if (search.text() == m_search.text())
        return;
    m_search = std::move(search);
    emit searchChanged();
}

void CollectorData::setQuickFilter(const SessionFilter &filter)
{
    if (filter == m_quickFilter)
        return;
    m_quickFilter = filter;
    emit quickFilterChanged();
}

void CollectorData::setFoldsBranches(bool folds)
{
    if (folds == m_foldsBranches)
        return;
    m_foldsBranches = folds;
    emit foldsBranchesChanged();
}

void CollectorData::setFoldsSummaries(bool folds)
{
    if (folds == m_foldsSummaries)
        return;
    m_foldsSummaries = folds;
    emit foldsSummariesChanged();
}

void CollectorData::setHidesTitleBars(bool hides)
{
    if (hides == m_hidesTitleBars)
        return;
    m_hidesTitleBars = hides;
    emit hidesTitleBarsChanged();
}

void CollectorData::setShowsHiddenTitleBars(bool shows)
{
    if (shows == m_showsHiddenTitleBars)
        return;
    m_showsHiddenTitleBars = shows;
    emit showsHiddenTitleBarsChanged();
}

void CollectorData::setLinkTemplates(const LinkTemplates &templates)
{
    if (templates == m_linkTemplates)
        return;
    m_linkTemplates = templates;
    emit linkTemplatesChanged();
}

void CollectorData::setGroupColors(const GroupColors &colors)
{
    if (colors == m_groupColors)
        return;
    m_groupColors = colors;
    emit groupColorsChanged();
}

void CollectorData::chooseGroupColor(GroupLevel level, const QString &value, const QString &color)
{
    GroupColors colors = m_groupColors;
    colors.choose(level, value, color);
    setGroupColors(colors);
}

void CollectorData::giveGroupColor(GroupLevel level, const QString &value)
{
    if (m_groupColors.give(level, value))
        emit groupColorsChanged();
}

QString CollectorData::whyCopied() const
{
    return isCopy()
               ? tr("Copied from \"%1\", the primary collector: change it there.").arg(m_copiedFrom)
               : QString();
}

QStringList CollectorData::missingCategories(const SessionFilter &filter) const
{
    QStringList missing;
    if (!isLoaded())
        return missing;
    for (const QString &name : filter.category.include) {
        const auto isIt = [&name](const Category &category) {
            return category.name.compare(name, Qt::CaseInsensitive) == 0;
        };
        if (!name.isEmpty() && std::ranges::none_of(m_categories.categories, isIt))
            missing << name;
    }
    return missing;
}

Time CollectorData::asOf() const
{
    return m_live || !isSet(m_lostAt) ? currentTime() : m_lostAt;
}

std::shared_ptr<void> CollectorData::needArchived()
{
    if (auto need = m_archivedNeed.lock())
        return need;
    const auto need = std::make_shared<char>();
    m_archivedNeed = need;
    if (!m_hasArchived && m_client->state() == CollectorClient::State::Connected)
        load();
    return need;
}

void CollectorData::load()
{
    // One that began before would miss what the collector tells us to load again for.
    stopLoading();
    m_loading = true;
    m_hasArchived = !m_archivedNeed.expired();
    QUrlQuery query;
    if (m_hasArchived)
        query.addQueryItem(u"archived"_s, u"1"_s);
    const auto failed = [this](const CollectorClient::Answer &answer) {
        if (answer.ok())
            return false;
        qWarning("cannot load the sessions: %s", qPrintable(answer.error));
        stopLoading();
        m_client->reconnect(); // which begins with a load
        return true;
    };
    m_sessionsReply =
        m_client->get(u"/sessions"_s, query, this, [this, failed](const auto &answer) {
            if (failed(answer))
                return;
            m_loadedSessions = fromJsonArray<Session>(answer.json.value("sessions"_L1).toArray());
            loaded();
        });
    m_categoriesReply =
        m_client->get(u"/categories"_s, {}, this, [this, failed](const auto &answer) {
            if (failed(answer))
                return;
            if (!m_loadedCategories)
                m_loadedCategories = Categories::fromJson(answer.json);
            loaded();
        });
    loadForgeTroubles();
    loadRole();
    loadLooks();
    loadAccounts();
    loadUsage();
    loadMachineLoads();
    loadAttention();
    loadNotices();
}

void CollectorData::loadRole()
{
    CollectorClient::cancel(std::exchange(m_roleReply, nullptr)); // this is newer
    m_roleReply = m_client->get(u"/settings"_s, {}, this, [this](const auto &answer) {
        m_roleReply = nullptr;
        if (answer.ok())
            setCopiedFrom(answer.json.value("role"_L1) == "secondary"_L1
                              ? answer.json.value("primary"_L1)["name"_L1].toString()
                              : QString());
        else
            qWarning("cannot load the collector's role: %s", qPrintable(answer.error));
    });
}

void CollectorData::setCopiedFrom(const QString &primary)
{
    if (std::exchange(m_copiedFrom, primary) != primary)
        emit copiedFromChanged();
}

void CollectorData::loadLooks()
{
    m_looksReply = m_client->get(u"/looks"_s, {}, this, [this](const auto &answer) {
        m_looksReply = nullptr;
        if (answer.ok()) {
            setLooks(PillLooks::fromJson(answer.json.value("looks"_L1).toArray()));
        } else {
            qWarning("cannot load the looks of the pills: %s", qPrintable(answer.error));
        }
    });
}

void CollectorData::loadAccounts()
{
    m_accountsReply = m_client->get(u"/accounts"_s, {}, this, [this](const auto &answer) {
        m_accountsReply = nullptr;
        if (answer.ok())
            setAccounts(fromJsonArray<Account>(answer.json.value("accounts"_L1).toArray()));
        else
            qWarning("cannot load the accounts: %s", qPrintable(answer.error));
    });
}

void CollectorData::setAccounts(const QList<Account> &accounts)
{
    if (std::exchange(m_accounts, accounts) != accounts)
        emit accountsChanged();
}

void CollectorData::loadUsage()
{
    m_usageReply = m_client->get(u"/usage"_s, {}, this, [this](const auto &answer) {
        m_usageReply = nullptr;
        if (answer.ok()) {
            setUsage(PartState::Loaded,
                     fromJsonArray<UsageReading>(answer.json.value("usage"_L1).toArray()));
        } else {
            qWarning("cannot load the usage of the accounts: %s", qPrintable(answer.error));
            // What was there says how old it is.
            setUsage(m_usage.isEmpty() ? PartState::Failed : PartState::Loaded, m_usage);
        }
    });
}

void CollectorData::setUsage(PartState state, const QList<UsageReading> &usage)
{
    const bool isSame = state == m_usageState && usage == m_usage;
    m_usageState = state;
    m_usage = usage;
    if (!isSame)
        emit usageChanged();
}

void CollectorData::loadMachineLoads()
{
    m_loadsReply = m_client->get(u"/load"_s, {}, this, [this](const auto &answer) {
        m_loadsReply = nullptr;
        if (answer.ok()) {
            setMachineLoads(PartState::Loaded, withHistory(fromJsonArray<MachineLoad>(
                                                   answer.json.value("load"_L1).toArray())));
        } else {
            qWarning("cannot load how busy the computers are: %s", qPrintable(answer.error));
            // What was there says how old it is.
            setMachineLoads(m_machineLoads.isEmpty() ? PartState::Failed : PartState::Loaded,
                            m_machineLoads);
        }
    });
}

QList<MachineLoad> CollectorData::withHistory(QList<MachineLoad> loads) const
{
    QHash<QString, int> before; // two computers can have one name, and then their order tells
    for (MachineLoad &load : loads) {
        int toSkip = before[load.machine]++;
        if (!load.history.isEmpty())
            continue;
        const auto known = std::ranges::find_if(m_machineLoads, [&](const MachineLoad &one) {
            return one.machine == load.machine && toSkip-- == 0;
        });
        load.addToHistory(known == m_machineLoads.end() ? QList<LoadReading>() : known->history);
    }
    return loads;
}

void CollectorData::setMachineLoads(PartState state, const QList<MachineLoad> &loads)
{
    const bool isSame = state == m_machineLoadsState && loads == m_machineLoads;
    m_machineLoadsState = state;
    m_machineLoads = loads;
    if (!isSame)
        emit machineLoadsChanged();
}

void CollectorData::loadAttention()
{
    m_attentionReply = m_client->get(u"/attention"_s, {}, this, [this](const auto &answer) {
        m_attentionReply = nullptr;
        if (answer.ok())
            setAttentionChoices(AttentionChoices::fromJson(answer.json));
        else
            qWarning("cannot load the levels of attention: %s", qPrintable(answer.error));
    });
}

// Those that were sent before this program listened, or while it did not.
void CollectorData::loadNotices()
{
    m_noticesReply = m_client->get(u"/notices"_s, {}, this, [this](const auto &answer) {
        m_noticesReply = nullptr;
        if (!answer.ok()) {
            qWarning("cannot load the last notices: %s", qPrintable(answer.error));
            return;
        }
        bool hasNew = false;
        const Time now = currentTime();
        for (const Notice &notice :
             fromJsonArray<Notice>(answer.json.value("notices"_L1).toArray()))
            hasNew = m_notices.add(notice, now) || hasNew;
        if (!hasNew)
            return;
        // Else once the sessions are there.
        if (m_live)
            lookAtNotices();
        emit noticesChanged();
    });
}

void CollectorData::lookAtNotices()
{
    bool isAnyOver = false;
    for (const QString &id : m_notices.sessions()) {
        const SessionPointer known = find(id);
        isAnyOver =
            m_notices.look(id, known ? &known->session : nullptr, m_upToNotice) || isAnyOver;
    }
    if (isAnyOver)
        emit noticesChanged();
}

void CollectorData::setAttentionChoices(const AttentionChoices &choices)
{
    if (std::exchange(m_attention, choices) != choices)
        emit attentionChanged();
}

void CollectorData::setLooks(const PillLooks &looks, bool areLoaded)
{
    const bool isOther = std::exchange(m_looks, looks) != looks;
    if (std::exchange(m_hasLooks, areLoaded) != areLoaded || isOther)
        emit looksChanged();
}

void CollectorData::loadForgeTroubles()
{
    m_forgesReply = m_client->get(u"/forges"_s, {}, this, [this](const auto &answer) {
        m_forgesReply = nullptr;
        if (answer.ok())
            setForgeTroubles(
                fromJsonArray<ForgeTrouble>(answer.json.value("troubles"_L1).toArray()));
        else
            qWarning("cannot load what is wrong with the tokens: %s", qPrintable(answer.error));
    });
}

void CollectorData::setForgeTroubles(const QList<ForgeTrouble> &troubles)
{
    if (std::exchange(m_forgeTroubles, troubles) != troubles)
        emit forgeTroublesChanged();
}

void CollectorData::stopLoading()
{
    m_loading = false;
    CollectorClient::cancel(std::exchange(m_sessionsReply, nullptr));
    CollectorClient::cancel(std::exchange(m_categoriesReply, nullptr));
    CollectorClient::cancel(std::exchange(m_forgesReply, nullptr));
    CollectorClient::cancel(std::exchange(m_roleReply, nullptr));
    CollectorClient::cancel(std::exchange(m_looksReply, nullptr));
    CollectorClient::cancel(std::exchange(m_accountsReply, nullptr));
    CollectorClient::cancel(std::exchange(m_usageReply, nullptr));
    CollectorClient::cancel(std::exchange(m_loadsReply, nullptr));
    CollectorClient::cancel(std::exchange(m_attentionReply, nullptr));
    CollectorClient::cancel(std::exchange(m_noticesReply, nullptr));
    m_loadedSessions.reset();
    m_loadedCategories.reset();
    m_meanwhile.clear();
}

void CollectorData::loaded()
{
    if (!m_loadedSessions || !m_loadedCategories)
        return;
    m_loading = false;
    const Time now = currentTime();
    m_sessions.clear();
    m_sessions.reserve(m_loadedSessions->size());
    const auto keep = [this, now](const Session &session) {
        if (!session.archived || m_hasArchived)
            m_sessions.insert(session.id,
                              std::make_shared<const KnownSession>(KnownSession{session, now}));
        else
            m_sessions.remove(session.id);
    };
    for (const Session &session : std::as_const(*m_loadedSessions))
        keep(session);
    // When the answer was the newer one, the stream says so again.
    for (const Session &session : std::as_const(m_meanwhile))
        keep(session);
    m_categories = *m_loadedCategories;
    m_loadedSessions.reset();
    m_loadedCategories.reset();
    m_meanwhile.clear();
    m_changed.clear();
    m_loadedAt = now;
    m_live = true;
    m_lostAt = kNoTime;
    setUpToNotice(m_newestNotice);
    lookAtNotices();
    emit reloaded();
    emit stateChanged();
    // Asked for while this was under way.
    if (!m_archivedNeed.expired() && !m_hasArchived)
        load();
}

void CollectorData::put(const Session &session)
{
    if (m_notices.look(session.id, session.archived ? nullptr : &session, m_upToNotice))
        emit noticesChanged();
    if (session.archived && !m_hasArchived) {
        if (!m_sessions.remove(session.id))
            return;
    } else {
        m_sessions.insert(
            session.id, std::make_shared<const KnownSession>(KnownSession{session, currentTime()}));
    }
    m_changed.insert(session.id);
    if (m_immediateNotifications) {
        m_tell.stop();
        tell();
    } else {
        m_tell.start();
    }
}

void CollectorData::tell()
{
    if (!m_changed.isEmpty())
        emit sessionsChanged(std::exchange(m_changed, {}));
}

void CollectorData::setLive(bool live)
{
    if (std::exchange(m_live, live) && !live)
        m_lostAt = currentTime();
}

void CollectorData::setUpToNotice(qint64 notice)
{
    if (std::exchange(m_upToNotice, notice) != notice)
        emit upToNoticeChanged();
}

void CollectorData::forget()
{
    stopLoading();
    m_sessions.clear();
    m_categories = {};
    m_changed.clear();
    m_live = false;
    m_loadedAt = m_lostAt = kNoTime;
    setForgeTroubles({});
    setCopiedFrom({});
    setLooks({}, false);
    setAccounts({});
    setAttentionChoices({}); // the next collector has its own
    m_notices = {};          // and its own IDs
    m_newestNotice = m_upToNotice = 0;
    setUsage(PartState::Loading);
    setMachineLoads(PartState::Loading);
    emit reloaded();
    emit stateChanged();
}

void CollectorData::send(const QByteArray &method, const QString &path, const QJsonObject &body,
                         const Done &done)
{
    m_client->send(method, path, body, this, [this, done](const auto &answer) {
        if (done)
            done(answer);
        else if (!answer.ok())
            emit commandFailed(answer.error);
    });
}

void CollectorData::setArchived(const QString &session, bool archived)
{
    setArchived(QStringList{session}, archived);
}

void CollectorData::setArchived(const QStringList &sessions, bool archived)
{
    struct Round {
        qsizetype left = 0;
        QStringList done;
        QHash<QString, QString> titles; // the copy may lose the session with the answer
    };
    const auto round = std::make_shared<Round>();
    round->left = sessions.size();
    for (const QString &session : sessions) {
        if (const SessionPointer known = find(session))
            round->titles.insert(session, known->session.title);
    }
    for (const QString &session : sessions) {
        send("PUT", u"/sessions/%1/archived"_s.arg(session), {{"archived"_L1, archived}},
             [this, round, session, archived](const auto &answer) {
                 if (answer.ok())
                     round->done << session;
                 else
                     emit commandFailed(answer.error);
                 if (--round->left == 0 && archived && !round->done.isEmpty())
                     emit sessionsHidden(round->done,
                                         round->titles.value(round->done.constFirst()));
             });
    }
}

void CollectorData::setAside(const QString &session, const QString &wait)
{
    const QJsonValue value = wait.isEmpty() ? QJsonValue(QJsonValue::Null) : QJsonValue(wait);
    send("PUT", u"/sessions/%1/aside"_s.arg(session), {{"wait"_L1, value}});
}

void CollectorData::setAttention(const QString &session, const QString &level,
                                 const std::optional<QString> &note)
{
    QJsonObject body{{"level"_L1, level}};
    if (note)
        body.insert("note"_L1, *note);
    send("PUT", u"/sessions/%1/attention"_s.arg(session), body);
}

void CollectorData::setSwitch(const QString &session, const QString &id, bool isOn)
{
    send("PUT", u"/sessions/%1/switches"_s.arg(session), {{id, isOn}});
}

void CollectorData::setCategory(const QString &session, std::optional<qint64> category)
{
    send("PUT", u"/sessions/%1/category"_s.arg(session), {{"category"_L1, orNull(category)}});
}

void CollectorData::setProjectCategory(const QString &project, std::optional<qint64> category)
{
    send("PUT", u"/projects/%1/category"_s.arg(project), {{"category"_L1, orNull(category)}});
}

void CollectorData::setAccountName(const QString &account, const QString &name, const Done &done)
{
    send("PUT", u"/accounts/%1/name"_s.arg(account), {{"name"_L1, name}}, done);
}

void CollectorData::setLook(const ChosenLook &chosen, const Done &done)
{
    send("PUT", u"/looks"_s, chosen.toJson(), done);
}

} // namespace highraven
