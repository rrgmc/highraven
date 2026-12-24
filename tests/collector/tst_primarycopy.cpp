// A secondary collector copies its primary's settings over the primary's stream (docs/one-app.md,
// "Copying"), and its marks of sessions go both ways over that connection ("Sessions' marks"): a
// whole collector in this process, with a primary that is the collector's API in this process too,
// or a fake one for what a real one never does.
#include "Events.h"
#include "TestServer.h"
#include "collector/Collector.h"
#include "paired/PairedList.h"
#include "protocol/SessionMark.h"
#include "support/AskCollector.h"
#include "support/TestFolder.h"
#include "support/Wait.h"

#include <QDateTime>
#include <QFile>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

constexpr auto kLong = 30s;

const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

// Short pauses, so that nothing waits for the usual ones.
PrimaryConnection::Timing quick()
{
    PrimaryConnection::Timing timing;
    timing.link.lookEvery = 2s;
    timing.link.firstPause = 100ms;
    timing.link.lastPause = 500ms;
    timing.link.searchFor = 100ms;
    timing.link.lookAtFiles = 100ms;
    timing.firstPause = 100ms;
    timing.longestPause = 500ms;
    timing.lookAtList = 100ms;
    timing.newerToken = 1s;
    return timing;
}

PrimaryMarks::Timing quickMarks()
{
    PrimaryMarks::Timing timing;
    timing.afterMark = 50ms;
    timing.every = 300ms;
    timing.batch = 2; // so that three marks take two requests
    return timing;
}

Time now()
{
    return std::chrono::time_point_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now());
}

// A secondary collector in a folder of its own, whose computer's list of collectors has its
// primary.
class Secondary
{
public:
    Secondary(const Fingerprint &primary, quint16 port, const QByteArray &token)
    {
        const QJsonObject config{
            {"name"_L1, "Laptop"_L1},
            {"port"_L1, 0},
            {"role"_L1, "secondary"_L1},
            {"primary"_L1,
             QJsonObject{{"name"_L1, "Home"_L1}, {"fingerprint"_L1, primary.toString()}}}};
        QString error;
        if (!ensurePrivateFolder(m_paths.dataFolder(App::Collector), &error) ||
            !writePrivateFile(m_paths.configFile(App::Collector), QJsonDocument(config).toJson(),
                              &error))
            qFatal("cannot configure the secondary: %s", qPrintable(error));
        // Its computer's name, as the primary has it, and its Watcher names the sessions' machine.
        if (!ensurePrivateFolder(m_paths.dataFolder(App::Watcher), &error) ||
            !writePrivateFile(m_paths.configFile(App::Watcher),
                              QJsonDocument(QJsonObject{{"machine"_L1, "laptop"_L1}}).toJson(),
                              &error))
            qFatal("cannot configure the secondary's Watcher: %s", qPrintable(error));
        putTestIdentity(m_paths.dataFolder(App::Collector), u"secondary"_s);
        KnownCollector known;
        known.id = primary;
        known.name = u"Home"_s;
        known.watcherToken = "watcher-token";
        known.uiToken = "ui-token";
        known.collectorToken = token;
        known.last = HostPort{u"127.0.0.1"_s, port};
        if (!PairedList(m_paths).change([&known](PairedList::Content &list) { list.add(known); },
                                        &error))
            qFatal("cannot write the list: %s", qPrintable(error));
    }

    void start()
    {
        Collector::Options options;
        options.primary = quick();
        options.marks = quickMarks();
        m_collector = std::make_unique<Collector>(m_paths, std::move(options));
        if (m_collector->start() != InstanceLock::Result::Taken)
            qFatal("the secondary does not start: %s", qPrintable(m_collector->errorString()));
    }

    void stop() { m_collector.reset(); }

    // The machine has a new token for it.
    bool giveToken(const QByteArray &token) const
    {
        QString error;
        const bool done = PairedList(m_paths).change(
            [&token](PairedList::Content &list) {
                for (KnownCollector &known : list.collectors)
                    known.collectorToken = token;
            },
            &error);
        if (!done)
            qWarning("%s", qPrintable(error));
        return done;
    }

    // This computer moves from its primary to `to`, as Watcher does after its user's yes
    // (docs/protocol.md, "A computer moving").
    bool move(const Fingerprint &from, const KnownCollector &to) const
    {
        QString error;
        bool isThere = false;
        const bool done = PairedList(m_paths).change(
            [&](PairedList::Content &list) {
                isThere = list.moveTo(from, to, QDateTime::currentDateTimeUtc());
            },
            &error);
        if (!done)
            qWarning("%s", qPrintable(error));
        return done && isThere;
    }
    // Also with a token for this collector, from another primary.
    bool pairWith(const KnownCollector &other) const
    {
        QString error;
        return PairedList(m_paths).change([&other](PairedList::Content &list) { list.add(other); },
                                          &error);
    }

    const AppPaths &paths() const { return m_paths; }
    QJsonObject copy() const { return m_collector->status()["copy"_L1].toObject(); }
    QJsonObject marks() const { return m_collector->status()["marks"_L1].toObject(); }
    // Its primary's machines, as it keeps them.
    std::optional<SuccessorMachines> primaryMachines() const
    {
        return m_collector->machines().primaryMachines();
    }
    static Fingerprint key() { return testIdentity(u"secondary"_s).fingerprint(); }
    QString state() const { return copy()["state"_L1].toString(); }
    QJsonObject ask(const QByteArray &path) const
    {
        return askCollector(m_paths, "GET", path).json().value_or(QJsonObject());
    }
    int send(const QByteArray &method, const QByteArray &path, const QJsonObject &body) const
    {
        return askCollector(m_paths, method, path, body).status;
    }
    QJsonObject session(const QString &id) const { return ask("/sessions/" + id.toUtf8()); }
    QList<Category> categories() const
    {
        return Categories::fromJson(ask("/categories")).categories;
    }
    QJsonObject file() const
    {
        QFile in(m_paths.configFile(App::Collector));
        return in.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(in.readAll()).object()
                                            : QJsonObject();
    }

private:
    const TestFolder m_folder;
    const AppPaths m_paths{m_folder.path()};
    std::unique_ptr<Collector> m_collector;
};

// A primary that answers as the test says.
class FakePrimary
{
public:
    FakePrimary()
        : m_server(testIdentity(u"fake primary"_s),
                   [this](const QHttpServerRequest &request, QHttpServerResponder &&responder) {
                       answer(request, std::move(responder));
                   })
    {
    }
    ~FakePrimary() { m_streams.clear(); } // before their server goes
    Q_DISABLE_COPY_MOVE(FakePrimary)

    Fingerprint id() const { return testIdentity(u"fake primary"_s).fingerprint(); }
    quint16 port() const { return m_server.port(); }

    // Says on each stream that the settings have changed.
    void tell()
    {
        for (QHttpServerResponder &stream : m_streams)
            stream.writeChunk("event: settings\ndata:\n\n");
    }

    // What GET /settings answers.
    int status = 200;
    QJsonObject settings;
    int asked = 0;
    // The first message of each stream.
    QByteArray first = "event: settings\ndata:\n\n";

    // It takes marks, and refuses each request with a kind that is not among these.
    bool takesMarks = false;
    QStringList kinds{u"archived"_s, u"category"_s};
    bool saysKinds = false;    // as one does that takes more than the first two
    QList<QStringList> posted; // the kinds in each POST /marks
    int refused = 0;
    bool isFetched = false; // since the last POST: then the secondary has seen its answer
    // As after an update: its streams end, and it takes these from now on.
    void restart(const QStringList &takes)
    {
        kinds = takes;
        saysKinds = true;
        for (QHttpServerResponder &stream : m_streams)
            stream.writeEndChunked({});
        m_streams.clear();
    }

private:
    QJsonObject takeMarks(const QJsonArray &marks)
    {
        QStringList given;
        for (const QJsonValue &mark : marks) {
            for (const QString &key : mark.toObject().keys()) {
                if (key != "session"_L1 && key != "at"_L1)
                    given.append(key);
            }
        }
        posted.append(given);
        for (const QString &kind : std::as_const(given)) {
            if (!kinds.contains(kind)) {
                ++refused;
                return {};
            }
        }
        return {{"unknown"_L1, QJsonArray()}};
    }
    void answer(const QHttpServerRequest &request, QHttpServerResponder &&responder)
    {
        const QString path = request.url().path();
        if (path == "/stream"_L1) {
            responder.writeBeginChunked("text/event-stream");
            responder.writeChunk(first);
            m_streams.push_back(std::move(responder));
            return;
        }
        if (path == "/settings"_L1) {
            ++asked;
            responder.write(
                QJsonDocument(status == 200 ? settings : QJsonObject{{"error"_L1, "not_found"_L1}}),
                QHttpServerResponder::StatusCode(status));
            return;
        }
        if (path == "/marks"_L1 && takesMarks) {
            QJsonObject json{{"marks"_L1, QJsonArray()}, {"newest"_L1, 0}};
            if (saysKinds)
                json.insert("kinds"_L1, QJsonArray::fromStringList(kinds));
            isFetched = request.method() == QHttpServerRequest::Method::Get;
            if (request.method() == QHttpServerRequest::Method::Post) {
                json = takeMarks(QJsonDocument::fromJson(request.body())["marks"_L1].toArray());
            }
            responder.write(QJsonDocument(json), json.isEmpty()
                                                     ? QHttpServerResponder::StatusCode::BadRequest
                                                     : QHttpServerResponder::StatusCode::Ok);
            return;
        }
        if (path != "/healthz"_L1) {
            // An older one, which knows nothing of successors.
            responder.write(QJsonDocument(QJsonObject{{"error"_L1, "not_found"_L1}}),
                            QHttpServerResponder::StatusCode::NotFound);
            return;
        }
        responder.write(QJsonDocument(
            QJsonObject{{"app"_L1, "highraven-collector"_L1}, {"name"_L1, "Home"_L1}}));
    }

    std::vector<QHttpServerResponder> m_streams;
    TlsTestServer m_server;
};

// The new primary as this computer knows it, with a token for its collector there.
KnownCollector newPrimary(const TestServer &laptop, const QByteArray &token)
{
    KnownCollector known;
    known.id = testIdentity(u"new primary"_s).fingerprint();
    known.name = u"Laptop"_s;
    known.watcherToken = "new-watcher-token";
    known.uiToken = "new-ui-token";
    known.collectorToken = token;
    known.last = HostPort{u"127.0.0.1"_s, laptop.server.port()};
    return known;
}

// The new primary: a collector in this process with a key of its own.
std::unique_ptr<TestServer> startNewPrimary()
{
    return std::make_unique<TestServer>(LiveStream::Timing(), QTimeZone::UTC,
                                        QtHttpServer::Limits(), quint16(0),
                                        testIdentity(u"new primary"_s));
}

QJsonObject goodSet()
{
    return {{"revision"_L1, 3},
            {"role"_L1, "primary"_L1},
            {"categories"_L1,
             QJsonObject{{"categories"_L1,
                          QJsonArray{QJsonObject{
                              {"id"_L1, 4}, {"name"_L1, "Work"_L1}, {"colour"_L1, "#0d6efd"_L1}}}},
                         {"projects"_L1, QJsonObject()}}},
            {"accounts"_L1, QJsonArray()},
            {"rules"_L1, QJsonObject{{"stuck"_L1, "1h"_L1}}},
            {"notify"_L1, QJsonObject()},
            {"forges"_L1, QJsonArray()}};
}

} // namespace

#define WAIT_FOR(condition) QVERIFY2(waitUntil([&] { return condition; }, kLong), #condition)

class PrimaryCopyTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { TestServer::identity(); }
    void copiesFromItsPrimary();
    void changesNothingWithAMistake();
    void saysThatAnOlderPrimaryNeedsAnUpgrade();
    void waitsForAToken();
    void sendsAndTakesMarks();
    void keepsTheMarksThatItsPrimaryDoesNotTake();
    void saysThatItsPrimaryIsASecondary();
    void saysThatItsPrimaryIsASecondaryThatTakesOthers();
    void followsItsComputerToANewPrimary();
    void keepsItsCopyWhileItsComputerHasNotMoved();
    void followsAtItsNextStart();
};

void PrimaryCopyTest::copiesFromItsPrimary()
{
    TestServer primary(TestServer::Config{"{}"}); // with a folder for its config.json
    const auto send = [&primary](const QByteArray &method, const QString &path,
                                 const QJsonObject &body = {}) {
        return primary.send(method, path, body).status;
    };
    QCOMPARE(send("POST", u"/categories"_s, {{"name"_L1, "Garden"_L1}}), 201);
    QCOMPARE(send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}), 201);
    QCOMPARE(send("POST", u"/forges/tokens"_s, kGitHub), 201);
    QVERIFY(primary.machines.allowSecondary(1, true));
    const auto allowed = primary.machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);

    Secondary laptop(TestServer::identity().fingerprint(), primary.server.port(), allowed->token);
    laptop.start();
    WAIT_FOR(laptop.state() == "copied"_L1);
    // With the primary's IDs.
    QCOMPARE(laptop.categories(), primary.board->categories().categories);
    QCOMPARE(laptop.file()["forges"_L1].toArray(), QJsonArray{kGitHub});
    QVERIFY(!laptop.copy()["copied_at"_L1].toString().isEmpty());
    const QJsonObject settings = laptop.ask("/settings");
    QCOMPARE(settings["copy"_L1]["state"_L1].toString(), u"copied"_s);
    QVERIFY(!settings["copied_at"_L1].isNull());

    // It named its collector, and keeps the primary's machines (docs/protocol.md, "Moving to a new
    // primary").
    const Successor named{u"Laptop"_s, Secondary::key()};
    WAIT_FOR(primary.machines.successors().successors == QList{named});
    WAIT_FOR(laptop.primaryMachines() &&
             laptop.primaryMachines()->revision == primary.machines.successorsRevision());
    QCOMPARE(laptop.primaryMachines()->primary,
             (Successor{u"Home"_s, TestServer::identity().fingerprint()}));
    QCOMPARE(laptop.primaryMachines()->machines.size(), 1);
    QCOMPARE(laptop.primaryMachines()->machines.first().collector, named);
    QCOMPARE(laptop.copy()["machines"_L1]["machines"_L1].toInteger(), 1);
    // Another machine is paired there.
    primary.machines.add({u"desk"_s, TokenHash::of("hrr_desk"), TokenHash::of("hru_desk"), false});
    WAIT_FOR(laptop.primaryMachines()->machines.size() == 2);
    QCOMPARE(laptop.primaryMachines()->revision, primary.machines.successorsRevision());

    // A change on the primary arrives.
    QCOMPARE(send("PATCH", u"/categories/2"_s, {{"name"_L1, "Job"_L1}}), 200);
    QCOMPARE(send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "45m"_L1}}}}), 200);
    WAIT_FOR(laptop.categories() == primary.board->categories().categories);
    WAIT_FOR(laptop.ask("/settings")["rules"_L1]["stuck"_L1].toString() == "45m"_L1);

    // The machine asks again, and gets a new token, which ends the streams of the old one. It
    // writes that to its list a little later: the secondary waits for it, and keeps the tokens.
    const auto replaced = primary.machines.askSecondary(1);
    QVERIFY(replaced && replaced->token != allowed->token);
    handleEventsFor(300ms);
    QVERIFY(laptop.giveToken(replaced->token));
    QCOMPARE(send("POST", u"/categories"_s, {{"name"_L1, "Attic"_L1}}), 201);
    WAIT_FOR(laptop.categories().size() == 3);
    QCOMPARE(laptop.state(), u"copied"_s);
    QCOMPARE(laptop.file()["forges"_L1].toArray(), QJsonArray{kGitHub});

    // Taken back: the copied tokens go, and the rest stays.
    QVERIFY(primary.machines.allowSecondary(1, false));
    WAIT_FOR(laptop.state() == "revoked"_L1);
    QVERIFY(!laptop.primaryMachines());
    QVERIFY(primary.machines.successors().successors.isEmpty());
    QVERIFY2(laptop.copy()["error"_L1].toString().contains("took this collector's token back"_L1),
             qPrintable(laptop.copy()["error"_L1].toString()));
    QVERIFY(!laptop.file().contains("forges"_L1));
    QCOMPARE(laptop.categories().size(), 3);
    QCOMPARE(laptop.file()["rules"_L1]["stuck"_L1].toString(), u"45m"_s);

    // Allowed again, it copies again.
    QVERIFY(primary.machines.allowSecondary(1, true));
    const auto again = primary.machines.askSecondary(1);
    QVERIFY(again);
    QVERIFY(laptop.giveToken(again->token));
    WAIT_FOR(laptop.state() == "copied"_L1);
    QCOMPARE(laptop.file()["forges"_L1].toArray(), QJsonArray{kGitHub});
    WAIT_FOR(laptop.primaryMachines() && laptop.primaryMachines()->machines.size() == 2);
    WAIT_FOR(primary.machines.successors().successors == QList{named});
}

void PrimaryCopyTest::changesNothingWithAMistake()
{
    FakePrimary primary;
    primary.settings = goodSet();
    primary.settings.insert("rules"_L1, QJsonObject{{"stuck"_L1, "soon"_L1}});
    Secondary laptop(primary.id(), primary.port(), "hrc_token");
    laptop.start();
    WAIT_FOR(laptop.state() == "failed"_L1);
    const QString error = laptop.copy()["error"_L1].toString();
    QVERIFY2(error.contains("\"Home\""_L1) && error.contains("stuck"_L1), qPrintable(error));
    QCOMPARE(laptop.ask("/settings")["copy"_L1]["error"_L1].toString(), error);
    QVERIFY(laptop.categories().isEmpty());
    QVERIFY(!laptop.file()["primary"_L1].toObject().contains("copied_at"_L1));

    // The next one is right.
    primary.settings = goodSet();
    primary.tell();
    WAIT_FOR(laptop.state() == "copied"_L1);
    QCOMPARE(laptop.categories().size(), 1);
    QCOMPARE(laptop.categories().first().id, qint64(4));
}

// docs/one-app.md, "Copying": one too old to know /settings answers 404.
void PrimaryCopyTest::saysThatAnOlderPrimaryNeedsAnUpgrade()
{
    FakePrimary primary;
    primary.status = 404;
    primary.first = "event: reset\ndata:\n\n";
    Secondary laptop(primary.id(), primary.port(), "hrc_token");
    laptop.start();
    WAIT_FOR(laptop.state() == "upgrade"_L1);
    QVERIFY2(laptop.copy()["error"_L1].toString().contains("upgrade"_L1),
             qPrintable(laptop.copy()["error"_L1].toString()));
    QCOMPARE(primary.asked, 1);
    QVERIFY(laptop.categories().isEmpty());
}

void PrimaryCopyTest::waitsForAToken()
{
    FakePrimary primary;
    primary.settings = goodSet();
    Secondary laptop(primary.id(), primary.port(), {});
    laptop.start();
    WAIT_FOR(laptop.state() == "no_token"_L1);
    QCOMPARE(primary.asked, 0);
    QVERIFY(laptop.giveToken("hrc_token"));
    WAIT_FOR(laptop.state() == "copied"_L1);
}

// docs/protocol.md, "Marks": the secondary sends its own, in batches, and takes the primary's.
void PrimaryCopyTest::sendsAndTakesMarks()
{
    TestServer primary(TestServer::Config{"{}"});
    const auto send = [&primary](const QByteArray &method, const QString &path,
                                 const QJsonObject &body = {}) {
        return primary.send(method, path, body);
    };
    const qint64 garden =
        send("POST", u"/categories"_s, {{"name"_L1, "Garden"_L1}}).json["id"_L1].toInteger();
    const qint64 work =
        send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).json["id"_L1].toInteger();
    QVERIFY(garden > 0 && work > 0);
    QVERIFY(primary.machines.allowSecondary(1, true));
    const auto allowed = primary.machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);

    // The laptop's sessions, on both, but the third one has not reached the primary yet.
    const Time at = now();
    primary.board.setTime(at);
    Script one(u"one"_s), two(u"two"_s), three(u"three"_s);
    const QList<Event> events{one.start(at), two.start(at), three.start(at)};
    primary.board->apply(events.first(2));
    Secondary laptop(TestServer::identity().fingerprint(), primary.server.port(), allowed->token);
    laptop.start();
    QJsonArray posted;
    for (const Event &event : events)
        posted.append(event.toJson());
    QCOMPARE(laptop.send("POST", "/events", {{"events"_L1, posted}}), 200);
    WAIT_FOR(laptop.state() == "copied"_L1);

    // Made on the secondary: they reach the primary, in two requests.
    QCOMPARE(laptop.send("PUT", "/sessions/claude:one/archived", {{"archived"_L1, true}}), 204);
    QCOMPARE(laptop.send("PUT", "/sessions/claude:two/category", {{"category"_L1, work}}), 204);
    QCOMPARE(laptop.send("PUT", "/sessions/claude:three/category", {{"category"_L1, garden}}), 204);
    WAIT_FOR(primary.board->session(one.key()).archived &&
             primary.board->session(two.key()).category.id == work);
    WAIT_FOR(!laptop.marks()["synced_at"_L1].toString().isEmpty());
    QCOMPARE(laptop.marks()["error"_L1].toString(), QString());

    // The primary did not know the third session: its mark is sent again once it does.
    primary.board->apply({events.last()});
    WAIT_FOR(primary.board->session(three.key()).category.id == garden);

    // Made later on the primary: it reaches the secondary.
    primary.board.setTime(now() + 1min);
    QCOMPARE(send("PUT", u"/sessions/claude:one/archived"_s, {{"archived"_L1, false}}).status, 204);
    WAIT_FOR(!laptop.session(one.key())["archived"_L1].toBool());

    // How much a session may disturb me, in both directions.
    QCOMPARE(laptop.send("PUT", "/sessions/claude:two/attention",
                         {{"level"_L1, "on_hold"_L1}, {"note"_L1, "The vendor"_L1}}),
             204);
    WAIT_FOR(primary.board->session(two.key()).attention.has_value());
    QCOMPARE(primary.board->session(two.key()).attention->note, u"The vendor"_s);
    QCOMPARE(send("PUT", u"/sessions/claude:two/attention"_s, {{"level"_L1, "muted"_L1}}).status,
             204);
    WAIT_FOR(laptop.session(two.key())["attention"_L1]["level"_L1] == "muted"_L1);

    // Made on the primary at the time of the secondary's: the primary's counts on both.
    const QList<SessionMark> marks = primary.board->marksAfter(0, u"laptop"_s).marks;
    const auto made = std::ranges::find_if(marks, [&two](const SessionMark &mark) {
        return mark.session == two.key() && mark.kind == SessionMark::Kind::Category;
    });
    QVERIFY(made != marks.end() && made->category == work);
    primary.board.setTime(made->at);
    QCOMPARE(send("PUT", u"/sessions/claude:two/category"_s, {{"category"_L1, garden}}).status,
             204);
    WAIT_FOR(laptop.session(two.key())["category"_L1]["id"_L1].toInteger() == garden);
    QCOMPARE(primary.board->session(two.key()).category.id, garden);
    QCOMPARE(primary.board->sessions(true).size(), 3);
}

// docs/protocol.md, "Marks": an older primary refuses a whole request with a kind that it does not
// know. The secondary asks first, sends the others, and the rest once the primary is updated.
void PrimaryCopyTest::keepsTheMarksThatItsPrimaryDoesNotTake()
{
    FakePrimary primary;
    primary.settings = goodSet();
    primary.takesMarks = true;
    Secondary laptop(primary.id(), primary.port(), "collector-token");
    laptop.start();
    Script one(u"one"_s);
    QCOMPARE(laptop.send("POST", "/events", {{"events"_L1, QJsonArray{one.turn(now()).toJson()}}}),
             200);
    // Before it could ask what the primary takes.
    QCOMPARE(laptop.send("PUT", "/sessions/claude:one/attention", {{"level"_L1, "on_hold"_L1}}),
             204);
    WAIT_FOR(laptop.state() == "copied"_L1);
    QCOMPARE(laptop.send("PUT", "/sessions/claude:one/category", {{"category"_L1, 4}}), 204);
    WAIT_FOR(!primary.posted.isEmpty());
    // And after it had.
    QCOMPARE(laptop.send("PUT", "/sessions/claude:one/attention", {{"level"_L1, "muted"_L1}}), 204);
    QCOMPARE(laptop.send("PUT", "/sessions/claude:one/archived", {{"archived"_L1, true}}), 204);
    WAIT_FOR(primary.posted.size() == 2 && primary.isFetched);
    QCOMPARE(primary.posted, (QList<QStringList>{{u"category"_s}, {u"archived"_s}}));
    WAIT_FOR(!laptop.marks()["synced_at"_L1].toString().isEmpty());
    QCOMPARE(laptop.marks()["error"_L1].toString(), QString());

    // The secondary was started again meanwhile.
    laptop.stop();
    laptop.start();
    primary.restart({u"archived"_s, u"category"_s, u"attention"_s});
    WAIT_FOR(primary.posted.size() == 3 && primary.isFetched);
    QCOMPARE(primary.posted.last(), QStringList{u"attention"_s});
    QCOMPARE(primary.refused, 0);
    QCOMPARE(laptop.session(one.key())["attention"_L1]["level"_L1].toString(), u"muted"_s);
}

// A "primary" that is a secondary itself, which takes no other computers (docs/one-app.md, "A
// secondary for other computers"): it answers 503 others_off, which says as much as read_only.
void PrimaryCopyTest::saysThatItsPrimaryIsASecondary()
{
    TestServer primary(TestServer::secondary({}, false));
    QVERIFY(primary.machines.allowSecondary(1, true));
    const auto allowed = primary.machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);
    Secondary laptop(TestServer::identity().fingerprint(), primary.server.port(), allowed->token);
    laptop.start();
    WAIT_FOR(laptop.state() == "failed"_L1);
    const QString error = laptop.copy()["error"_L1].toString();
    QVERIFY2(error.contains("is a secondary itself"_L1), qPrintable(error));
    QVERIFY2(laptop.copy()["connection_error"_L1].toString().contains("no other computers"_L1),
             qPrintable(laptop.copy()["connection_error"_L1].toString()));
    QVERIFY(laptop.categories().isEmpty());
}

// One that takes other computers answers this computer's token, and its secondary's token 409
// read_only, on the stream too (docs/protocol.md, "A secondary's token"). The token is from when
// it was a primary.
void PrimaryCopyTest::saysThatItsPrimaryIsASecondaryThatTakesOthers()
{
    TestServer primary(TestServer::secondary());
    QVERIFY(primary.machines.allowSecondary(1, true));
    const auto allowed = primary.machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);
    Secondary laptop(TestServer::identity().fingerprint(), primary.server.port(), allowed->token);
    laptop.start();
    WAIT_FOR(laptop.state() == "failed"_L1);
    const QString error = laptop.copy()["error"_L1].toString();
    QVERIFY2(error.contains("is a secondary itself"_L1), qPrintable(error));
    QVERIFY2(laptop.copy()["connection_error"_L1].toString().contains("secondary itself"_L1),
             qPrintable(laptop.copy()["connection_error"_L1].toString()));
    QVERIFY(laptop.categories().isEmpty());
}

// docs/protocol.md, "The secondaries move": this computer moves from Home to the one that took its
// place, and its collector, a secondary of Home, copies from that one from then on. Categories by
// their IDs, marks that waited for Home, and the new one's marks and list of machines.
void PrimaryCopyTest::followsItsComputerToANewPrimary()
{
    auto home = std::make_unique<TestServer>(TestServer::Config{"{}"});
    const Fingerprint homeId = TestServer::identity().fingerprint();
    const qint64 garden =
        home->send("POST", u"/categories"_s, {{"name"_L1, "Garden"_L1}}).json["id"_L1].toInteger();
    const qint64 work =
        home->send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).json["id"_L1].toInteger();
    QVERIFY(garden > 0 && work > 0);
    QVERIFY(home->machines.allowSecondary(1, true));
    const auto allowed = home->machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);

    const Time at = now();
    home->board.setTime(at);
    Script one(u"one"_s), two(u"two"_s), three(u"three"_s);
    const QList<Event> events{one.start(at), two.start(at), three.start(at)};
    home->board->apply(events);
    QJsonArray posted;
    for (const Event &event : events)
        posted.append(event.toJson());
    Secondary desk(homeId, home->server.port(), allowed->token);
    desk.start();
    QCOMPARE(desk.send("POST", "/events", {{"events"_L1, posted}}), 200);
    WAIT_FOR(desk.state() == "copied"_L1);
    // Marks made on Home, so that the numbers of its GET /marks are past those of the new one.
    for (const qint64 category : {work, garden, work}) {
        QCOMPARE(home->send("PUT", u"/sessions/claude:two/category"_s, {{"category"_L1, category}})
                     .status,
                 204);
    }
    WAIT_FOR(desk.session(two.key())["category"_L1]["id"_L1].toInteger() == work &&
             !desk.marks()["synced_at"_L1].toString().isEmpty());
    const QString copiedAt = desk.file()["primary"_L1]["copied_at"_L1].toString();
    QVERIFY(!copiedAt.isEmpty());

    // Home is lost. A mark made on the desk meanwhile waits for it.
    home.reset();
    WAIT_FOR(desk.state() == "waiting"_L1);
    QCOMPARE(desk.send("PUT", "/sessions/claude:one/archived", {{"archived"_L1, true}}), 204);

    // The laptop's collector was made the primary: it has Home's categories with their IDs, and
    // one was renamed there since. The desk's sessions have reached it.
    const auto laptop = startNewPrimary();
    QCOMPARE(laptop->send("POST", u"/categories"_s, {{"name"_L1, "Garden"_L1}})
                 .json["id"_L1]
                 .toInteger(),
             garden);
    QCOMPARE(
        laptop->send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).json["id"_L1].toInteger(),
        work);
    QCOMPARE(laptop->send("PATCH", u"/categories/%1"_s.arg(work), {{"name"_L1, "Job"_L1}}).status,
             200);
    laptop->board.setTime(at);
    laptop->board->apply(events);
    QVERIFY(laptop->machines.allowSecondary(1, true));
    const auto given = laptop->machines.askSecondary(1);
    QVERIFY(given && given->isAllowed);
    // A mark made there before the desk's collector follows, numbered below Home's last one.
    laptop->board.setTime(now() + 1min);
    QCOMPARE(
        laptop->send("PUT", u"/sessions/claude:three/category"_s, {{"category"_L1, garden}}).status,
        204);

    // The desk moves, with a token for its collector.
    const KnownCollector moved = newPrimary(*laptop, given->token);
    QVERIFY(desk.move(homeId, moved));
    WAIT_FOR(desk.copy()["primary"_L1] == "Laptop"_L1 && desk.state() == "copied"_L1);
    const QJsonObject primary = desk.file()["primary"_L1].toObject();
    QCOMPARE(primary["name"_L1].toString(), u"Laptop"_s);
    QCOMPARE(primary["fingerprint"_L1].toString(), moved.id.toString());
    QVERIFY(primary["copied_at"_L1].toString() >= copiedAt);
    QCOMPARE(desk.ask("/settings")["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
    // By their IDs: the session keeps its category, renamed.
    QCOMPARE(desk.categories(), laptop->board->categories().categories);
    QCOMPARE(desk.session(two.key())["category"_L1]["id"_L1].toInteger(), work);
    QCOMPARE(desk.session(two.key())["category"_L1]["name"_L1].toString(), u"Job"_s);

    // The mark that waited for Home reaches the laptop, once.
    WAIT_FOR(laptop->board->session(one.key()).archived);
    WAIT_FOR(!desk.marks()["synced_at"_L1].toString().isEmpty() &&
             desk.marks()["error"_L1].toString().isEmpty());
    const QList<SessionMark> taken = laptop->board->marksAfter(0, u"laptop"_s).marks;
    QCOMPARE(std::ranges::count_if(taken,
                                   [&one](const SessionMark &mark) {
                                       return mark.session == one.key() &&
                                              mark.kind == SessionMark::Kind::Archived;
                                   }),
             1);
    // The laptop's own marks are numbered anew: all of them reach the desk.
    QCOMPARE(laptop->board->marksAfter(0, u"laptop"_s).newest, 2);
    WAIT_FOR(desk.session(three.key())["category"_L1]["id"_L1].toInteger() == garden);
    QCOMPARE(desk.session(two.key())["category"_L1]["id"_L1].toInteger(), work);

    // Its list of machines, in place of Home's, and it is named there.
    WAIT_FOR(desk.primaryMachines() && desk.primaryMachines()->primary.id == moved.id);
    const QList<Successor> named{{u"Laptop"_s, Secondary::key()}};
    WAIT_FOR(laptop->machines.successors().successors == named);

    // A change on the laptop arrives, and one on the desk is refused.
    QCOMPARE(
        laptop->send("PUT", u"/settings"_s, {{"rules"_L1, QJsonObject{{"stuck"_L1, "45m"_L1}}}})
            .status,
        200);
    WAIT_FOR(desk.ask("/settings")["rules"_L1]["stuck"_L1].toString() == "45m"_L1);
    QCOMPARE(desk.send("POST", "/categories", {{"name"_L1, "Mine"_L1}}), 409);
}

// docs/protocol.md, "The secondaries move": while this computer has not moved, its collector goes
// on with its last copy from Home, read-only, as when Home is offline; also when it is paired with
// the new primary. Moved with no token for its collector, it says so. With one, it follows.
void PrimaryCopyTest::keepsItsCopyWhileItsComputerHasNotMoved()
{
    auto home = std::make_unique<TestServer>(TestServer::Config{"{}"});
    const Fingerprint homeId = TestServer::identity().fingerprint();
    QCOMPARE(home->send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).status, 201);
    QCOMPARE(home->send("POST", u"/forges/tokens"_s, kGitHub).status, 201);
    QVERIFY(home->machines.allowSecondary(1, true));
    const auto allowed = home->machines.askSecondary(1);
    QVERIFY(allowed && allowed->isAllowed);
    Secondary desk(homeId, home->server.port(), allowed->token);
    desk.start();
    WAIT_FOR(desk.state() == "copied"_L1);
    const QList<Category> categories = desk.categories();

    home.reset();
    const auto laptop = startNewPrimary();
    QVERIFY(laptop->machines.allowSecondary(1, true));
    const auto given = laptop->machines.askSecondary(1);
    QVERIFY(given && given->isAllowed);
    const KnownCollector other = newPrimary(*laptop, given->token);
    QVERIFY(desk.pairWith(other));
    WAIT_FOR(desk.state() == "waiting"_L1);
    // Only to see that nothing happens.
    QVERIFY(staysFalse([&desk] { return desk.copy()["primary"_L1] != "Home"_L1; }, 1s));
    QCOMPARE(desk.state(), u"waiting"_s);
    QCOMPARE(desk.categories(), categories);
    QCOMPARE(desk.file()["forges"_L1].toArray(), QJsonArray{kGitHub});
    QCOMPARE(desk.file()["primary"_L1]["fingerprint"_L1].toString(), homeId.toString());
    QCOMPARE(desk.send("POST", "/categories", {{"name"_L1, "Mine"_L1}}), 409);
    QVERIFY(laptop->machines.successors().successors.isEmpty());

    // Moved, but with no token for its collector: it says so, and keeps its copy.
    KnownCollector withoutToken = other;
    withoutToken.collectorToken.clear();
    {
        QString error;
        QVERIFY(PairedList(desk.paths())
                    .change(
                        [&](PairedList::Content &list) {
                            list.remove(other.id);
                            list.add(withoutToken);
                        },
                        &error));
    }
    QVERIFY(desk.move(homeId, withoutToken));
    WAIT_FOR(desk.state() == "no_token"_L1);
    QVERIFY2(desk.copy()["error"_L1].toString().contains("moved from \"Home\" to \"Laptop\""_L1),
             qPrintable(desk.copy()["error"_L1].toString()));
    QCOMPARE(desk.categories(), categories);
    QCOMPARE(desk.file()["forges"_L1].toArray(), QJsonArray{kGitHub});

    // The token arrives, as after a yes on the laptop: it follows.
    QVERIFY(desk.giveToken(given->token));
    WAIT_FOR(desk.copy()["primary"_L1] == "Laptop"_L1 && desk.state() == "copied"_L1);
    QCOMPARE(desk.file()["primary"_L1]["fingerprint"_L1].toString(), other.id.toString());
}

// A computer that moved while its collector was off: the collector follows as it starts.
void PrimaryCopyTest::followsAtItsNextStart()
{
    const auto laptop = startNewPrimary();
    QCOMPARE(laptop->send("POST", u"/categories"_s, {{"name"_L1, "Work"_L1}}).status, 201);
    QVERIFY(laptop->machines.allowSecondary(1, true));
    const auto given = laptop->machines.askSecondary(1);
    QVERIFY(given && given->isAllowed);
    const Fingerprint homeId = TestServer::identity().fingerprint();
    Secondary desk(homeId, 1, "hrc_home");
    QVERIFY(desk.move(homeId, newPrimary(*laptop, given->token)));
    desk.start();
    WAIT_FOR(desk.copy()["primary"_L1] == "Laptop"_L1 && desk.state() == "copied"_L1);
    QCOMPARE(desk.categories(), laptop->board->categories().categories);
    QCOMPARE(desk.file()["primary"_L1]["name"_L1].toString(), u"Laptop"_s);
}

QTEST_GUILESS_MAIN(PrimaryCopyTest)
#include "tst_primarycopy.moc"
