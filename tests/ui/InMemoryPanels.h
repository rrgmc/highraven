#pragma once

#include "../collector/TestBoard.h"
#include "PanelTestHelpers.h"
#include "mirante/dashboard/panels/PanelRegistry.h"
#include "mirante/look/AppStyle.h"
#include "protocol/Json.h"
#include "support/Wait.h"
#include "ui/data/CollectorChoice.h"
#include "ui/data/CollectorData.h"
#include "ui/data/RowModel.h"
#include "ui/panels/DataPanelTypes.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/SessionWindows.h"

#include <QDate>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTimeZone>
#include <QUrlQuery>

#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace highraven::testing
{

// A CollectorChoice with no PinnedClient or QNetworkAccessManager, for in-memory UI tests.
class InMemoryChoice : public CollectorChoice
{
public:
    explicit InMemoryChoice(const QString &address = {})
    {
        if (!address.isEmpty())
            known = {{QStringLiteral("one"), QStringLiteral("Home"), address, true, {}, true}};
    }

    QList<CollectorEntry> collectors() const override { return known; }
    std::optional<CollectorEntry> current() const override
    {
        return known.isEmpty() ? std::nullopt : std::optional(known.at(index));
    }
    bool isAutomatic() const override { return automatic; }
    QString machine() const override { return self; }
    void choose(const QString &id) override
    {
        for (qsizetype i = 0; i < known.size(); ++i) {
            if (known.at(i).id == id)
                index = i;
        }
        automatic = false;
        emit changed();
        emit currentChanged();
    }
    std::optional<CollectorEntry> offered() const override
    {
        return offer < 0 ? std::nullopt : std::optional(known.at(offer));
    }
    QString useInstead(const QString &id) override
    {
        offer = -1;
        choose(id);
        automatic = true;
        emit changed();
        return {};
    }
    QString useMain() override
    {
        index = 0;
        automatic = true;
        emit changed();
        emit currentChanged();
        return {};
    }
    QString problem() const override
    {
        return known.isEmpty() ? QStringLiteral("there is none") : QString();
    }
    using CollectorChoice::client;
    PinnedClient *client(const QString & /*id*/) override { return nullptr; }

    QString self; // this computer
    QList<CollectorEntry> known;
    qsizetype index = 0;
    qsizetype offer = -1;
    bool automatic = true;
};

struct InMemoryClientOptions {
    QString place = QStringLiteral("in-memory");
    QString copiedFrom = {}; // non-empty to act as a secondary collector
};

// A synchronous in-memory CollectorClient backed directly by one or more Boards: zero sockets,
// zero TLS, zero QNetworkAccessManager threads, zero SSE gather timers.
class InMemoryCollectorClient : public CollectorClient
{
public:
    using Options = InMemoryClientOptions;

    InMemoryCollectorClient(CollectorChoice &choice, Board &board, Options options = {},
                            QObject *parent = nullptr)
        : CollectorClient(CustomTransport{}, choice, parent),
          m_defaultPlace(std::move(options.place))
    {
        addBoard(m_defaultPlace, board, options.copiedFrom);
    }

    ~InMemoryCollectorClient() override { disconnectBoard(); }

    // Registers a Board to answer for `place`. Switching CollectorChoice to an entry whose address
    // equals `place` disconnects the previous Board's signals, binds this one, and emits reset().
    // Automatically unregistered if `board` is destroyed before this client.
    void addBoard(const QString &place, Board &board, const QString &copiedFrom = {})
    {
        BoardEntry entry{&board, copiedFrom};
        m_boards.insert(place, entry);
        connect(&board, &QObject::destroyed, this, [this, place, ptr = &board] {
            const auto it = m_boards.constFind(place);
            if (it != m_boards.constEnd() && it->board == ptr)
                m_boards.erase(it);
            if (m_activeBoard == ptr)
                disconnectBoard();
        });
        if (state() == State::Connected && m_activePlace == place)
            bindBoard(place, entry);
    }

    void start() override
    {
        if (!m_choiceConnected) {
            // Connect here (after CollectorData's constructor has connected its own currentChanged
            // slot) so CollectorData::forget() runs before our synchronous reconnect().
            m_choiceConnected = true;
            connect(&choice(), &CollectorChoice::currentChanged, this, [this] {
                if (!m_started || isPaused())
                    return;
                reconnect();
            });
            connect(&choice(), &CollectorChoice::currentAnswers, this, [this] {
                if (m_started && !isPaused() && state() != State::Connected)
                    reconnect();
            });
        }
        m_started = true;
        reconnect();
    }

    void setPaused(bool paused) override
    {
        if (isPaused() == paused)
            return;
        setPausedState(paused);
        if (paused) {
            disconnectBoard();
            setState(State::Paused);
        } else if (m_started) {
            reconnect();
        } else {
            const auto now = choice().current();
            setState(now ? State::Connecting : State::NoCollector, choice().problem());
        }
    }

    void reconnect() override
    {
        if (isPaused())
            return;
        const auto current = choice().current();
        if (!current) {
            disconnectBoard();
            setState(State::NoCollector, choice().problem());
            return;
        }
        const auto it = m_boards.constFind(current->address);
        if (it == m_boards.constEnd() || !it->board) {
            disconnectBoard();
            setState(State::Offline, current->address.isEmpty()
                                         ? tr("The collector was not found.")
                                         : tr("No collector answers at %1.").arg(current->address));
            choice().failed();
            return;
        }
        if (m_activeBoard != it->board || m_activePlace != current->address)
            bindBoard(current->address, *it);
        else
            m_activeCopiedFrom = it->copiedFrom;
        m_lastNotice = m_activeBoard->newestNoticeId();
        setState(State::Connected);
        emit reset(m_lastNotice);
    }

    // Holds outgoing requests instead of running them immediately, so a test can assert what the UI
    // shows before the collector answers. Turning it off delivers every held request synchronously.
    void setHoldRequests(bool hold)
    {
        m_holdRequests = hold;
        if (!hold)
            deliverHeld();
    }

    void deliverHeld()
    {
        while (!m_held.empty()) {
            auto run = std::move(m_held.front());
            m_held.pop_front();
            run();
        }
    }

    const QString &place() const { return m_defaultPlace; }

    PinnedReply *get(const QString &path, const QUrlQuery &query, QObject *context,
                     const Done &done) override
    {
        dispatch("GET", path, query, {}, context, done);
        return nullptr;
    }

    PinnedReply *send(const QByteArray &method, const QString &path, const QJsonObject &body,
                      QObject *context, const Done &done) override
    {
        dispatch(method, path, {}, body, context, done);
        return nullptr;
    }

private:
    struct BoardEntry {
        QPointer<Board> board;
        QString copiedFrom;
    };

    void disconnectBoard()
    {
        for (const QMetaObject::Connection &conn : m_boardConnections)
            QObject::disconnect(conn);
        m_boardConnections.clear();
        m_activeBoard = nullptr;
        m_activePlace.clear();
        m_activeCopiedFrom.clear();
    }

    void bindBoard(const QString &place, const BoardEntry &entry)
    {
        disconnectBoard();
        m_activeBoard = entry.board;
        m_activePlace = place;
        m_activeCopiedFrom = entry.copiedFrom;
        if (!m_activeBoard)
            return;
        Board *board = m_activeBoard.data();
        m_boardConnections.push_back(
            connect(board, &Board::sessionsChanged, this, [this](const QSet<QString> &ids) {
                if (state() != State::Connected || !m_activeBoard)
                    return;
                for (const QString &id : ids) {
                    try {
                        emit sessionChanged(m_activeBoard->session(id));
                    } catch (const RequestError &) {
                    }
                }
                emit accountsChanged(m_activeBoard->accounts());
            }));
        m_boardConnections.push_back(connect(board, &Board::sessionsDeleted, this, [this] {
            if (state() == State::Connected)
                emit reset(m_lastNotice);
        }));
        m_boardConnections.push_back(connect(board, &Board::categoriesChanged, this, [this] {
            if (state() == State::Connected && m_activeBoard)
                emit categoriesChanged(m_activeBoard->categories());
        }));
        m_boardConnections.push_back(connect(board, &Board::looksChanged, this, [this] {
            if (state() == State::Connected && m_activeBoard)
                emit looksChanged(m_activeBoard->looks());
        }));
        m_boardConnections.push_back(connect(&board->usage(), &AccountUsage::changed, this, [this] {
            if (state() == State::Connected && m_activeBoard)
                emit usageChanged(m_activeBoard->usage().current());
        }));
        m_boardConnections.push_back(connect(&board->loads(), &MachineLoads::changed, this, [this] {
            if (state() == State::Connected && m_activeBoard)
                emit machineLoadsChanged(m_activeBoard->loads().current());
        }));
        m_boardConnections.push_back(connect(board, &Board::activityChanged, this, [this] {
            if (state() == State::Connected)
                emit activityChanged();
        }));
        m_boardConnections.push_back(connect(board, &Board::forgeTroublesChanged, this, [this] {
            if (state() == State::Connected && m_activeBoard)
                emit forgeTroublesChanged(m_activeBoard->forgeTroubles());
        }));
        m_boardConnections.push_back(connect(board, &Board::noticeAdded, this, [this] {
            if (state() != State::Connected || !m_activeBoard)
                return;
            for (const Notice &notice : m_activeBoard->noticesAfter(m_lastNotice)) {
                m_lastNotice = notice.id;
                emit noticeSent(notice);
            }
        }));
        m_boardConnections.push_back(
            connect(board, &Board::noticesHandled, this, [this](const QList<qint64> &ids) {
                if (state() == State::Connected)
                    emit noticesHandled(ids);
            }));
    }

    static bool changesCopied(const QByteArray &method, const QString &path,
                              const QJsonObject &body)
    {
        using namespace Qt::StringLiterals;
        if (method == "GET")
            return false;
        if (path == "/categories"_L1 || path.startsWith("/categories/"_L1) ||
            path.startsWith("/projects/"_L1) || path.startsWith("/accounts/"_L1) ||
            path == "/looks"_L1 || path == "/forges/tokens"_L1 ||
            path.startsWith("/forges/tokens/"_L1))
            return true;
        if (path == "/settings"_L1 && method == "PUT")
            return body.contains("rules"_L1) || body.contains("notify"_L1);
        return false;
    }

    static std::optional<QString> between(const QString &path, QLatin1StringView start,
                                          QLatin1StringView end)
    {
        if (path.size() <= start.size() + end.size() || !path.startsWith(start) ||
            !path.endsWith(end))
            return std::nullopt;
        return path.sliced(start.size(), path.size() - start.size() - end.size());
    }

    static QString parameter(const QUrlQuery &query, const QString &name)
    {
        return query.queryItemValue(name, QUrl::FullyDecoded);
    }

    static int pageSize(const QUrlQuery &query)
    {
        using namespace Qt::StringLiterals;
        const QString text = parameter(query, u"limit"_s);
        if (text.isEmpty())
            return 100;
        bool ok = false;
        const int size = text.toInt(&ok);
        if (!ok || size < 1 || size > 1000)
            throw RequestError(RequestError::Kind::Invalid, u"invalid limit"_s);
        return size;
    }

    static SessionFilter filterOf(const QUrlQuery &query)
    {
        using namespace Qt::StringLiterals;
        const QString text = parameter(query, u"filter"_s);
        if (text.isEmpty())
            return {};
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
        if (!doc.isObject())
            throw RequestError(RequestError::Kind::Invalid, u"\"filter\" is not a JSON object"_s);
        return SessionFilter::fromJson(doc.object());
    }

    static HoursCount countOf(const QUrlQuery &query)
    {
        using namespace Qt::StringLiterals;
        const QString text = parameter(query, u"count"_s);
        if (text.isEmpty())
            return {};
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
        if (!doc.isObject())
            throw RequestError(RequestError::Kind::Invalid, u"\"count\" is not a JSON object"_s);
        return HoursCount::fromJson(doc.object());
    }

    static std::optional<ActivityKind> kindOf(const QUrlQuery &query)
    {
        using namespace Qt::StringLiterals;
        const QString text = parameter(query, u"kind"_s);
        if (text.isEmpty())
            return std::nullopt;
        const auto kind = activityKindFromText(text);
        if (!kind)
            throw RequestError(RequestError::Kind::Invalid, u"invalid kind"_s);
        return kind;
    }

    static qint64 idIn(const QJsonValue &value)
    {
        using namespace Qt::StringLiterals;
        const qint64 id = value.toInteger(-1);
        if (id < 0)
            throw RequestError(RequestError::Kind::Invalid, u"a category is not a number"_s);
        return id;
    }

    static std::optional<QString> textIn(const QJsonObject &object, QLatin1StringView key)
    {
        using namespace Qt::StringLiterals;
        const QJsonValue value = object.value(key);
        if (value.isUndefined())
            return std::nullopt;
        if (!value.isString())
            throw RequestError(RequestError::Kind::Invalid, u"\"%1\" is not a text"_s.arg(key));
        return value.toString();
    }

    void dispatch(const QByteArray &method, const QString &path, const QUrlQuery &query,
                  const QJsonObject &body, QObject *context, const Done &done)
    {
        auto execute = [this, method, path, query, body, guard = QPointer<QObject>(context),
                        hasContext = (context != nullptr), done]() {
            if (hasContext && !guard)
                return;
            const Answer answer = handle(method, path, query, body);
            if (done && (!hasContext || guard))
                done(answer);
        };
        if (m_holdRequests) {
            m_held.push_back(std::move(execute));
            return;
        }
        execute();
    }

    Answer handle(const QByteArray &method, const QString &path, const QUrlQuery &query,
                  const QJsonObject &body)
    {
        using namespace Qt::StringLiterals;
        if (state() != State::Connected || !m_activeBoard) {
            return {.status = 0,
                    .json = {},
                    .error = problem().isEmpty() ? tr("No collector.") : problem()};
        }
        try {
            return route(method, path, query, body);
        } catch (const RequestError &error) {
            int status = 500;
            switch (error.kind()) {
            case RequestError::Kind::Invalid:
                status = 400;
                break;
            case RequestError::Kind::NotFound:
                status = 404;
                break;
            case RequestError::Kind::Conflict:
                status = 409;
                break;
            case RequestError::Kind::Failed:
                status = 500;
                break;
            }
            return {.status = status, .json = {}, .error = error.message()};
        }
    }

    Answer route(const QByteArray &method, const QString &path, const QUrlQuery &query,
                 const QJsonObject &body)
    {
        using namespace Qt::StringLiterals;
        const auto ok = [](QJsonObject json = {}, int status = 200) -> Answer {
            return {.status = status, .json = std::move(json), .error = {}};
        };
        const auto noContent = []() -> Answer { return {.status = 204, .json = {}, .error = {}}; };

        if (!m_activeCopiedFrom.isEmpty() && changesCopied(method, path, body)) {
            const QString message =
                u"this collector is a secondary: these settings are copied from \"%1\", and are "
                "changed there"_s.arg(m_activeCopiedFrom);
            return {.status = 409,
                    .json = {{"error"_L1, "read_only"_L1}, {"message"_L1, message}},
                    .error = message};
        }

        Board &board = *m_activeBoard;

        if (path == "/sessions"_L1 && method == "GET") {
            const bool all = parameter(query, u"archived"_s) == "1"_L1;
            return ok({{"sessions"_L1, toJsonArray(board.sessions(all))}});
        }
        if (path.startsWith("/sessions/"_L1))
            return sessionRoute(method, path, query, body);
        if (path == "/categories"_L1) {
            if (method == "GET")
                return ok(board.categories().toJson());
            if (method == "POST") {
                return ok(board
                              .addCategory(textIn(body, "name"_L1).value_or(QString()),
                                           textIn(body, "colour"_L1).value_or(QString()))
                              .toJson(),
                          201);
            }
        }
        if (path == "/categories/order"_L1 && method == "PUT") {
            QList<qint64> ids;
            for (const QJsonValue &v : body.value("ids"_L1).toArray())
                ids.append(idIn(v));
            board.orderCategories(ids);
            return noContent();
        }
        if (path.startsWith("/categories/"_L1)) {
            bool isNumber = false;
            const qint64 id = path.sliced("/categories/"_L1.size()).toLongLong(&isNumber);
            if (isNumber) {
                if (method == "PATCH") {
                    return ok(
                        board.updateCategory(id, textIn(body, "name"_L1), textIn(body, "colour"_L1))
                            .toJson());
                }
                if (method == "DELETE") {
                    board.deleteCategory(id);
                    return noContent();
                }
            }
        }
        if (const auto project = between(path, "/projects/"_L1, "/category"_L1);
            project && method == "PUT") {
            const QJsonValue value = body.value("category"_L1);
            board.setProjectCategory(*project, value.isNull() ? 0 : idIn(value));
            return noContent();
        }
        if (path == "/accounts"_L1 && method == "GET")
            return ok({{"accounts"_L1, toJsonArray(board.accounts())}});
        if (const auto account = between(path, "/accounts/"_L1, "/name"_L1);
            account && method == "PUT") {
            const auto name = textIn(body, "name"_L1);
            if (!name)
                throw RequestError(RequestError::Kind::Invalid, u"\"name\" is missing"_s);
            board.setAccountName(*account, *name);
            return noContent();
        }
        if (path == "/looks"_L1) {
            if (method == "GET")
                return ok({{"looks"_L1, board.looks().toJson()}});
            if (method == "PUT") {
                QString error;
                const auto chosen = ChosenLook::fromJson(body, error);
                if (!chosen)
                    throw RequestError(RequestError::Kind::Invalid, error);
                board.setLook(*chosen);
                return noContent();
            }
        }
        if (path == "/usage"_L1 && method == "GET")
            return ok({{"usage"_L1, toJsonArray(board.usage().current())}});
        if (path == "/load"_L1 && method == "GET")
            return ok({{"load"_L1, toJsonArray(board.loads().withHistory())}});
        if (path == "/attention"_L1 && method == "GET")
            return ok(board.attentionTable().choices().toJson());
        if (path == "/forges"_L1 && method == "GET")
            return ok({{"troubles"_L1, toJsonArray(board.forgeTroubles())}});
        if (path == "/forges/access"_L1 && method == "GET")
            return ok({{"forges"_L1, QJsonArray{}}});
        if (path == "/settings"_L1 && method == "GET") {
            if (!m_activeCopiedFrom.isEmpty()) {
                return ok({{"role"_L1, "secondary"_L1},
                           {"primary"_L1, QJsonObject{{"name"_L1, m_activeCopiedFrom}}}});
            }
            return ok({{"role"_L1, "primary"_L1}});
        }
        if (path == "/notices"_L1 && method == "GET") {
            const qint64 since = parameter(query, u"since"_s).toLongLong();
            return ok({{"notices"_L1, toJsonArray(board.noticesAfter(since))},
                       {"newest"_L1, board.newestNoticeId()}});
        }
        if (path == "/notices/handled"_L1 && method == "POST") {
            const QJsonValue notices = body.value("notices"_L1);
            const QJsonValue session = body.value("session"_L1);
            if (!session.isUndefined()) {
                board.handleNoticesOf(session.toString());
            } else {
                QList<qint64> ids;
                for (const QJsonValue &id : notices.toArray())
                    ids.append(id.toInteger());
                board.handleNotices(ids);
            }
            return noContent();
        }
        if (path == "/activity"_L1 && method == "GET") {
            return ok(board
                          .activity(parameter(query, u"before"_s), pageSize(query), filterOf(query),
                                    kindOf(query), parameter(query, u"details"_s) == "1"_L1)
                          .toJson());
        }
        if (path == "/hours"_L1 && method == "GET") {
            const QString text = parameter(query, u"day"_s);
            const QDate day = QDate::fromString(text, Qt::ISODate);
            if (!text.isEmpty() && !day.isValid())
                throw RequestError(RequestError::Kind::Invalid, u"invalid day"_s);
            return ok(board.hours(day, filterOf(query), countOf(query)).toJson());
        }
        return {.status = 404, .json = {}, .error = u"there is nothing at this path"_s};
    }

    Answer sessionRoute(const QByteArray &method, const QString &path, const QUrlQuery &query,
                        const QJsonObject &body)
    {
        using namespace Qt::StringLiterals;
        constexpr auto kSessions = "/sessions/"_L1;
        const auto noContent = []() -> Answer { return {.status = 204, .json = {}, .error = {}}; };
        Board &board = *m_activeBoard;

        if (const auto id = between(path, kSessions, "/history"_L1); id && method == "GET") {
            return {.status = 200,
                    .json = board
                                .history(*id, parameter(query, u"before"_s), pageSize(query),
                                         parameter(query, u"details"_s) == "1"_L1)
                                .toJson(),
                    .error = {}};
        }
        if (const auto id = between(path, kSessions, "/archived"_L1); id && method == "PUT") {
            const QJsonValue archived = body.value("archived"_L1);
            if (!archived.isBool()) {
                throw RequestError(RequestError::Kind::Invalid,
                                   u"\"archived\" is not true or false"_s);
            }
            board.setArchived(*id, archived.toBool());
            return noContent();
        }
        if (const auto id = between(path, kSessions, "/aside"_L1); id && method == "PUT") {
            const QJsonValue wait = body.value("wait"_L1);
            if (!wait.isNull() && wait.toString().isEmpty()) {
                throw RequestError(RequestError::Kind::Invalid,
                                   u"\"wait\" is not what a session waits for"_s);
            }
            board.setAside(*id, wait.toString());
            return noContent();
        }
        if (const auto id = between(path, kSessions, "/attention"_L1); id && method == "PUT") {
            const auto level = textIn(body, "level"_L1);
            if (!level)
                throw RequestError(RequestError::Kind::Invalid, u"\"level\" is missing"_s);
            board.setAttention(*id, *level, textIn(body, "note"_L1));
            return noContent();
        }
        if (const auto id = between(path, kSessions, "/switches"_L1); id && method == "PUT") {
            QMap<QString, bool> switches;
            for (auto it = body.begin(); it != body.end(); ++it) {
                if (!it.value().isBool()) {
                    throw RequestError(RequestError::Kind::Invalid,
                                       u"\"%1\" is not true or false"_s.arg(it.key()));
                }
                switches.insert(it.key(), it.value().toBool());
            }
            board.setSwitches(*id, switches);
            return noContent();
        }
        if (const auto id = between(path, kSessions, "/category"_L1); id && method == "PUT") {
            const QJsonValue value = body.value("category"_L1);
            std::optional<qint64> category;
            if (!value.isNull())
                category = idIn(value);
            board.setSessionCategory(*id, category);
            return noContent();
        }
        if (const auto id = between(path, kSessions, "/title"_L1); id && method == "PUT") {
            const QJsonValue title = body.value("title"_L1);
            if (title.isNull())
                board.restoreTitle(*id);
            else
                board.setTitle(*id, title.toString());
            return noContent();
        }
        if (const auto id = between(path, kSessions, ""_L1); id && method == "GET")
            return {.status = 200, .json = board.session(*id).toJson(), .error = {}};
        return {.status = 404, .json = {}, .error = u"there is nothing at this path"_s};
    }

    QString m_defaultPlace;
    QHash<QString, BoardEntry> m_boards;
    QPointer<Board> m_activeBoard;
    QString m_activePlace;
    QString m_activeCopiedFrom;
    std::vector<QMetaObject::Connection> m_boardConnections;
    qint64 m_lastNotice = 0;
    bool m_choiceConnected = false;
    bool m_started = false;
    bool m_holdRequests = false;
    std::deque<std::function<void()>> m_held;
};

struct InMemoryPanelsConfig {
    AttentionTable attention = AttentionTable::builtIn();
    Rules rules = {};
    NoticeRules notices = {};
    QString copiedFrom = {};

    static InMemoryPanelsConfig secondary(const QString &from = QStringLiteral("Home"))
    {
        return {.copiedFrom = from};
    }
};

// The real UI panels wired to an in-memory synchronous Board + InMemoryCollectorClient, without
// loopback HTTPS/TLS, QNetworkAccessManager worker threads, or SSE gather timers.
struct InMemoryPanels {
    using Config = InMemoryPanelsConfig;

    static Config secondary(const QString &from = QStringLiteral("Home"))
    {
        return Config::secondary(from);
    }

    explicit InMemoryPanels(const Config &config = {}) : InMemoryPanels(config, currentTime()) {}
    InMemoryPanels(const Config &config, Time startedAt)
        : timeZone(noonZone(startedAt)),
          testBoard(config.rules, timeZone, config.notices, config.attention),
          choice(QStringLiteral("in-memory")),
          m_data(choice, makeClient(config)),
          windows(m_data)
    {
        testBoard.setTime(startedAt);
        m_data.setImmediateNotifications(true);
        addDataPanels(registry, {m_data, windows});
    }

    Board &board() { return *testBoard; }
    CollectorData &data() { return m_data; }
    const CollectorData &data() const { return m_data; }
    InMemoryCollectorClient &client()
    {
        return static_cast<InMemoryCollectorClient &>(m_data.client());
    }
    const InMemoryCollectorClient &client() const
    {
        return static_cast<const InMemoryCollectorClient &>(m_data.client());
    }
    Time now() const { return testBoard.time(); }
    void setTime(Time time) { testBoard.setTime(time); }
    QString place() const { return client().place(); }

    bool connect()
    {
        m_data.start();
        return m_data.isLive();
    }

    void addBoard(const QString &place, Board &board, const QString &copiedFrom = {})
    {
        client().addBoard(place, board, copiedFrom);
    }
    void addBoard(const QString &place, TestBoard &board, const QString &copiedFrom = {})
    {
        client().addBoard(place, *board, copiedFrom);
    }

    std::unique_ptr<mirante::PanelWidget> make(const QString &type,
                                               const QJsonObject &settings = {})
    {
        std::unique_ptr<mirante::PanelWidget> panel(registry.type(type).createWidget(nullptr));
        panel->setSettings(settings);
        return panel;
    }

    QTimeZone timeZone;
    TestBoard testBoard;
    InMemoryChoice choice;

private:
    CollectorData m_data;

public:
    SessionWindows windows;
    mirante::PanelRegistry registry;

private:
    std::unique_ptr<CollectorClient> makeClient(const Config &config)
    {
        return std::make_unique<InMemoryCollectorClient>(
            choice, *testBoard,
            InMemoryCollectorClient::Options{.place = QStringLiteral("in-memory"),
                                             .copiedFrom = config.copiedFrom});
    }
};

} // namespace highraven::testing
