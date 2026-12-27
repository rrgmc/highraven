#include "collector/LiveStream.h"

#include "protocol/Account.h"
#include "protocol/Json.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLoggingCategory>

#include <algorithm>
#include <memory>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;

namespace
{

// With more sessions than this to tell, loading them all is cheaper.
constexpr qsizetype kMaxSessions = 200;

// One server-sent event. The data is one line: compact JSON has no line breaks.
QByteArray message(const QByteArray &event, const QJsonObject &data,
                   std::optional<qint64> id = std::nullopt)
{
    QByteArray text = "event: " + event + '\n';
    if (id)
        text += "id: " + QByteArray::number(*id) + '\n';
    return text + "data: " + QJsonDocument(data).toJson(QJsonDocument::Compact) + "\n\n";
}

QHash<QString, QString> namesOf(const QList<Account> &accounts)
{
    QHash<QString, QString> names;
    for (const Account &account : accounts)
        names.insert(account.id, account.name);
    return names;
}

} // namespace

LiveStream::LiveStream(Board &board, const Timing &timing, QObject *parent)
    : QObject(parent), m_board(board), m_timing(timing)
{
    m_gather.setSingleShot(true);
    m_gather.setInterval(timing.gather);
    connect(&m_gather, &QTimer::timeout, this, &LiveStream::flush);
    m_look.setInterval(std::clamp(std::min(timing.comment, timing.patience) / 10, 10ms, 1000ms));
    connect(&m_look, &QTimer::timeout, this, &LiveStream::look);

    connect(&board, &Board::sessionsChanged, this, [this](const QSet<QString> &ids) {
        m_accountsMayDiffer = true; // a name that changes comes with its sessions
        note([&ids](Client &client) {
            client.sessions.unite(ids);
            if (client.sessions.size() > kMaxSessions) {
                client.sessions.clear();
                client.reset = true;
            }
        });
        for (const auto &client : m_clients)
            client->waiting = client->waiting || client->hearsWaiting();
    });
    // No event names a session that is gone, so the clients ask for all of them again.
    connect(&board, &Board::sessionsDeleted, this, [this] {
        note([](Client &client) {
            client.sessions.clear();
            client.reset = true;
        });
    });
    connect(&board, &Board::categoriesChanged, this,
            [this] { note([](Client &client) { client.categories = true; }); });
    connect(&board, &Board::looksChanged, this,
            [this] { note([](Client &client) { client.looks = true; }); });
    connect(&board.usage(), &AccountUsage::changed, this,
            [this] { note([](Client &client) { client.usage = true; }); });
    // The apps for phones do not show it, and every message wakes a phone.
    connect(&board.loads(), &MachineLoads::changed, this, [this] {
        for (const auto &client : m_clients)
            client->load = client->load || client->kind == Kind::Everything;
        gather();
    });
    connect(&board, &Board::activityChanged, this,
            [this] { note([](Client &client) { client.activity = true; }); });
    connect(&board, &Board::forgeTroublesChanged, this,
            [this] { note([](Client &client) { client.forges = true; }); });
    connect(&board, &Board::noticeAdded, this, [this] {
        for (const auto &client : m_clients) {
            if (client->hearsNotices())
                client->notices = true;
        }
        gather();
    });
    connect(&board, &Board::noticesHandled, this, [this](const QList<qint64> &ids) {
        for (const auto &client : m_clients) {
            if (client->hearsNotices())
                client->handled.unite(QSet<qint64>(ids.begin(), ids.end()));
        }
        gather();
    });
    connect(&board, &Board::phonesDecided, this, [this] {
        for (const auto &client : m_clients) {
            if (client->isViewer)
                client->notices = true;
        }
        gather();
    });
}

void LiveStream::add(HttpStream *stream, const Access &access, std::optional<qint64> lastNotice,
                     bool onlyNotices)
{
    const auto client = std::make_shared<Client>();
    client->stream = stream;
    client->machine = access.machine;
    client->kind = access.copySettings ? Kind::Settings
                   : onlyNotices       ? Kind::Notices
                   : access.everything ? Kind::Everything
                   : access.view       ? Kind::Viewer
                                       : Kind::Notices;
    client->isViewer = access.view;
    client->waiting = client->hearsWaiting();
    client->allHandled = client->hearsNotices();
    if (client->kind == Kind::Settings) {
        // It asks for the settings at each of these, and wants nothing else.
        client->reset = client->notices = false;
        client->settings = true;
    }
    // An ID from the future is another database's.
    const qint64 newest =
        client->isViewer ? m_board.newestPhoneNoticeId() : m_board.newestNoticeId();
    client->lastNotice = std::min(lastNotice.value_or(newest), newest);
    client->written = client->progressed = Clock::now();
    // Nobody was told of what changed while there was no client.
    if (m_clients.empty())
        m_accounts = namesOf(m_board.accounts());
    m_clients.push_back(client);

    const std::weak_ptr<Client> weak = client;
    connect(stream, &HttpStream::closed, this, [this, weak] {
        if (const auto known = weak.lock())
            remove(known.get());
    });
    connect(stream, &HttpStream::progressed, this, [this, weak] {
        const auto known = weak.lock();
        if (!known || !known->stream)
            return;
        known->progressed = Clock::now();
        if (known->hasNews() && known->stream->unsent() == 0)
            gather();
    });
    m_look.start();
    // At once: the client waits for it.
    QHash<QString, QByteArray> sessions;
    flushTo(*client, sessions);
}

bool LiveStream::hasRoomFor(qint64 machine) const
{
    return std::ranges::count(m_clients, machine,
                              [](const auto &client) { return client->machine; }) < kMaxOfOne;
}

void LiveStream::dismiss(qint64 machine)
{
    endFor(machine, "removed", [](const Client &) { return true; });
}

void LiveStream::revoke(qint64 machine)
{
    endFor(machine, "revoked", [](const Client &client) { return client.kind == Kind::Settings; });
}

void LiveStream::moveAway(const QJsonObject &data)
{
    // 0 stands for every machine there.
    endFor(
        0, "moved",
        [](const Client &client) { return client.machine != 0 && client.kind != Kind::Settings; },
        data);
}

void LiveStream::endFor(qint64 machine, const QByteArray &event,
                        bool (*matches)(const Client &client), const QJsonObject &data)
{
    for (const auto &client : Clients(m_clients)) {
        if (!client->stream || (machine != 0 && client->machine != machine) || !matches(*client))
            continue;
        HttpStream *stream = client->stream;
        remove(client.get()); // it gets no change any more, also if it does not read this
        // One that is behind would hold the connection open.
        if (stream->unsent() > 0) {
            stream->abort();
            continue;
        }
        stream->write(message(event, data));
        stream->end();
    }
}

void LiveStream::tellSettings()
{
    for (const auto &client : m_clients) {
        if (client->kind == Kind::Everything || client->kind == Kind::Settings)
            client->settings = true;
    }
    gather();
}

void LiveStream::tellForgeAccess()
{
    for (const auto &client : m_clients) {
        if (client->kind == Kind::Viewer)
            client->forgeAccess = true;
    }
    gather();
}

void LiveStream::tellSuccessors()
{
    for (const auto &client : m_clients) {
        if (client->kind == Kind::Settings)
            client->successors = true;
    }
    gather();
}

bool LiveStream::follow(const Access &access, bool following)
{
    if (following && !((access.everything || access.view) && hasStream(access.machine)))
        return false;
    const bool changed = following != m_followers.contains(access.machine);
    if (following)
        m_followers.insert(access.machine);
    else
        m_followers.remove(access.machine);
    if (changed)
        emit followersChanged();
    return true;
}

bool LiveStream::hasStream(qint64 machine) const
{
    return std::ranges::any_of(m_clients, [machine](const auto &client) {
        return client->stream && client->showsBoard() && client->machine == machine;
    });
}

void LiveStream::end()
{
    m_ended = true;
    m_gather.stop();
    m_look.stop();
    for (const auto &client : Clients(m_clients)) {
        if (client->stream)
            client->stream->end();
    }
}

void LiveStream::remove(const Client *client)
{
    const auto it = std::find_if(m_clients.begin(), m_clients.end(),
                                 [client](const auto &known) { return known.get() == client; });
    if (it == m_clients.end())
        return;
    const qint64 machine = (*it)->machine;
    // The stream can live on for a while, to end properly, and has nothing to say here any more.
    disconnect(std::exchange((*it)->stream, nullptr), nullptr, this, nullptr);
    m_clients.erase(it);
    if (m_clients.empty())
        m_look.stop();
    // Its last stream took its following with it.
    const bool hasLeft = !hasStream(machine) && m_followers.remove(machine);
    emit clientLeft();
    if (hasLeft)
        emit followersChanged();
}

template <typename Change>
void LiveStream::note(Change change)
{
    for (const auto &client : m_clients) {
        if (client->showsBoard())
            change(*client);
    }
    gather();
}

void LiveStream::gather()
{
    if (!m_ended && !m_clients.empty() && !m_gather.isActive())
        m_gather.start();
}

void LiveStream::lookAtAccounts()
{
    if (!std::exchange(m_accountsMayDiffer, false))
        return;
    QHash<QString, QString> now = namesOf(m_board.accounts());
    if (now == m_accounts)
        return;
    m_accounts = std::move(now);
    for (const auto &client : m_clients)
        client->accounts = client->accounts || client->showsBoard();
}

void LiveStream::flush()
{
    lookAtAccounts();
    QHash<QString, QByteArray> sessions; // each is written down once, for all clients
    // A copy: a client can leave meanwhile.
    for (const auto &client : Clients(m_clients)) {
        // One that is behind keeps folding its changes until it has caught up.
        if (client->stream && client->hasNews() && client->stream->unsent() == 0)
            flushTo(*client, sessions);
    }
}

void LiveStream::flushTo(Client &client, QHash<QString, QByteArray> &sessions)
{
    // Reading the board can bring new changes, which then go out with the next write.
    const bool reset = std::exchange(client.reset, false);
    const bool notices = std::exchange(client.notices, false);
    const bool categories = std::exchange(client.categories, false);
    const bool looks = std::exchange(client.looks, false);
    const bool accounts = std::exchange(client.accounts, false);
    const bool usage = std::exchange(client.usage, false);
    const bool load = std::exchange(client.load, false);
    const bool activity = std::exchange(client.activity, false);
    const bool forges = std::exchange(client.forges, false);
    const bool settings = std::exchange(client.settings, false);
    const bool forgeAccess = std::exchange(client.forgeAccess, false);
    const bool successors = std::exchange(client.successors, false);
    const bool waiting = std::exchange(client.waiting, false);
    const QSet<QString> changed = std::exchange(client.sessions, {});
    const bool allHandled = std::exchange(client.allHandled, false);
    const QSet<qint64> newlyHandled = std::exchange(client.handled, {});
    QByteArray text;
    try {
        if (reset) {
            // With the cursor, so that a client that leaves right after it still goes on from here.
            text += message("reset", {}, client.lastNotice);
        } else {
            for (const QString &id : changed) {
                auto it = sessions.find(id);
                if (it == sessions.end())
                    it = sessions.insert(id, message("session", m_board.session(id).toJson()));
                text += *it;
            }
            if (categories)
                text += message("categories", m_board.categories().toJson());
            if (looks)
                text += message("looks", {{QStringLiteral("looks"), m_board.looks().toJson()}});
            if (accounts) {
                text += message("accounts",
                                {{QStringLiteral("accounts"), toJsonArray(m_board.accounts())}});
            }
            if (usage) {
                text += message(
                    "usage", {{QStringLiteral("usage"), toJsonArray(m_board.usage().current())}});
            }
            if (load) {
                text += message("load",
                                {{QStringLiteral("load"), toJsonArray(m_board.loads().current())}});
            }
            if (activity)
                text += message("activity", {});
            if (forges) {
                text += message(
                    "forges", {{QStringLiteral("troubles"), toJsonArray(m_board.forgeTroubles())}});
            }
            if (settings)
                text += message("settings", {});
            if (forgeAccess)
                text += message("forge_access", {});
            if (successors)
                text += message("successors", {});
        }
        if (notices) {
            // A viewer's end before the first that is not decided: phonesDecided() brings the rest.
            const QList<Notice> missed = client.isViewer
                                             ? m_board.phoneNoticesAfter(client.lastNotice)
                                             : m_board.noticesAfter(client.lastNotice);
            for (const Notice &notice : missed) {
                text += message("notice", notice.toJson(), notice.id);
                client.lastNotice = notice.id;
            }
        }
        // Of those that it was told before. What it has missed comes without them (above).
        QList<qint64> handled =
            allHandled ? m_board.handledNotices() : QList<qint64>(newlyHandled.values());
        if (!handled.isEmpty()) {
            std::ranges::sort(handled);
            QJsonArray ids;
            for (const qint64 id : std::as_const(handled))
                ids.append(id);
            text += message("handled", {{QStringLiteral("notices"), ids}});
        }
        // After the notices: it says which of them are over.
        if (waiting) {
            Board::WaitingSessions now = m_board.waitingSessions();
            if (client.toldWaiting != now) {
                text += message(
                    "waiting",
                    {{QStringLiteral("sessions"), QJsonArray::fromStringList(now.needInput)},
                     {QStringLiteral("meanwhile"), QJsonArray::fromStringList(now.meanwhile)}});
                client.toldWaiting = std::move(now);
            }
        }
    } catch (const StoreError &error) {
        qWarning("cannot read what changed: %s", qPrintable(error.message()));
        // Nothing is lost: it loads everything again once this works. look() tries again.
        if (client.kind == Kind::Settings) {
            client.settings = true;
            client.successors = successors;
        } else
            client.reset = client.notices = client.allHandled = true;
        client.waiting = client.hearsWaiting();
        client.toldWaiting.reset();
        return;
    }
    if (text.isEmpty())
        return;
    client.written = client.progressed = Clock::now();
    client.stream->write(text);
}

void LiveStream::look()
{
    const Clock::time_point now = Clock::now();
    for (const auto &client : Clients(m_clients)) {
        if (!client->stream)
            continue;
        if (client->stream->unsent() > 0) {
            if (now - client->progressed >= m_timing.patience)
                client->stream->abort();
        } else if (client->hasNews()) {
            gather();
        } else if (now - client->written >= m_timing.comment) {
            client->written = client->progressed = now;
            client->stream->write(": still here\n\n");
        }
    }
}

} // namespace highraven
