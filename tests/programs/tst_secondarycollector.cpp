// A secondary collector and its primary, both as the real programs, on loopback and in folders of
// the test (docs/one-app.md, "Copying"): the copy with the primary's IDs in place of what the
// secondary had, a change that arrives, the primary away and back, the marks of sessions both ways
// ("Sessions' marks"), and the token taken back.
#include "CollectorPrograms.h"
#include "collector/Events.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <optional>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

// The primary in the laptop's list of collectors, which has only that one.
std::optional<KnownCollector> primaryOf(const Machine &laptop)
{
    QString error;
    const auto content = PairedList(laptop.paths()).load(&error);
    if (!content || content->collectors.size() != 1) {
        qWarning("no list: %s", qPrintable(error));
        return std::nullopt;
    }
    return content->collectors.first();
}

// Asks the primary with one of the laptop's tokens, as its programs do.
PinnedAnswer askAs(const KnownCollector &known, const QByteArray &token,
                   const CollectorProgram &primary, const QByteArray &method,
                   const QByteArray &path)
{
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, primary.port());
    client.setToken(token);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send(method, path, {}, 30s), &PinnedReply::finished, &loop,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    return answer;
}

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token"): it asks the primary with its UI's token, and keeps the answer in its list.
QString askForToken(const Machine &laptop, const CollectorProgram &primary)
{
    QString error;
    const PairedList list(laptop.paths());
    const auto known = primaryOf(laptop);
    if (!known)
        return u"no list"_s;
    const PinnedAnswer answer =
        askAs(*known, known->uiToken, primary, "POST", "/machines/this/secondary");
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    const bool kept = list.change(
        [&](PairedList::Content &now) {
            if (KnownCollector *found = now.find(known->id))
                found->collectorToken = token;
        },
        &error);
    return kept ? QString() : error;
}

QJsonArray categoriesOf(const CollectorProgram &collector)
{
    return collector.ask("GET", "/categories")["categories"_L1].toArray();
}

Time now()
{
    return std::chrono::time_point_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now());
}

// As Watcher would send them to each collector that the laptop is paired with.
bool post(const CollectorProgram &collector, const QList<Event> &events)
{
    QJsonArray array;
    for (const Event &event : events)
        array.append(event.toJson());
    return askCollector(collector.paths(), "POST", "/events", {{"events"_L1, array}}).status == 200;
}

QJsonObject sessionOf(const CollectorProgram &collector, const Script &script)
{
    return collector.ask("GET", "/sessions/" + script.key().toUtf8());
}

qint64 categoryOf(const CollectorProgram &collector, const Script &script)
{
    return sessionOf(collector, script)["category"_L1]["id"_L1].toInteger(-1);
}

bool isArchived(const CollectorProgram &collector, const Script &script)
{
    return sessionOf(collector, script)["archived"_L1].toBool();
}

QJsonObject attentionOf(const CollectorProgram &collector, const Script &script)
{
    return sessionOf(collector, script)["attention"_L1].toObject();
}

int sessionCount(const CollectorProgram &collector)
{
    return int(collector.ask("GET", "/sessions?archived=1")["sessions"_L1].toArray().size());
}

// A category given by hand at that time, that the primary has not taken yet: as if it was made on
// the stopped collector at the very time of one on the primary.
bool giveCategoryAt(const CollectorProgram &collector, const Script &script, qint64 category,
                    const QString &at)
{
    bool isDone = false;
    {
        QSqlDatabase database = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"mark"_s);
        database.setDatabaseName(collector.paths().dataFolder(App::Collector) + u"/collector.db"_s);
        if (database.open()) {
            QSqlQuery query(database);
            query.prepare(u"UPDATE sessions SET category_manual = 1, category_id = ?, "
                          "category_at = ?, marks_unsent = marks_unsent | 2 WHERE id = ?"_s);
            query.addBindValue(category);
            query.addBindValue(at);
            query.addBindValue(script.key());
            isDone = query.exec() && query.numRowsAffected() == 1;
        }
    }
    QSqlDatabase::removeDatabase(u"mark"_s);
    return isDone;
}

QJsonObject fileOf(const CollectorProgram &collector)
{
    QFile file(collector.paths().configFile(App::Collector));
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object()
                                          : QJsonObject();
}

} // namespace

// Once the limit is over it says why.
#define WAIT_UNTIL(condition, limit)                                                               \
    do {                                                                                           \
        if (!waitUntil([&] { return condition; }, limit)) {                                        \
            step(("in vain: " #condition "\n" + QJsonDocument(laptop.status()).toJson())           \
                     .constData());                                                                \
            QFAIL("waited in vain for " #condition);                                               \
        }                                                                                          \
    } while (false)

class SecondaryCollectorTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QVERIFY(useSystemTls()); }
    void init() { m_since.start(); }
    void copiesFromThePrimary();

private:
    void step(const char *what) const
    {
        std::fprintf(stderr, "%6.1f s: %s\n", static_cast<double>(m_since.elapsed()) / 1000, what);
        std::fflush(stderr);
    }

    QElapsedTimer m_since;
};

void SecondaryCollectorTest::copiesFromThePrimary()
{
    CollectorProgram home(u"Home"_s);
    QVERIFY(home.start());
    const Machine machine(u"laptop"_s);
    pairWith(machine, home, {home.place()});
    if (QTest::currentTestFailed())
        return;

    // The laptop's own collector was used before, with categories of its own.
    CollectorProgram laptop(u"Laptop"_s, machine.data());
    QVERIFY(laptop.start());
    QVERIFY(laptop.ask("POST", "/categories", {{"name"_L1, "Misc"_L1}}).contains("id"_L1));
    QVERIFY(laptop.ask("POST", "/categories", {{"name"_L1, "work"_L1}}).contains("id"_L1));
    QVERIFY(laptop.stop());

    QVERIFY(home.ask("POST", "/categories", {{"name"_L1, "Garden"_L1}}).contains("id"_L1));
    const qint64 work =
        home.ask("POST", "/categories", {{"name"_L1, "Work"_L1}})["id"_L1].toInteger();
    QVERIFY(work > 0);
    QVERIFY(home.ask("POST", "/forges/tokens", kGitHub).contains("tokens"_L1));
    Program allow(u"highraven-collector"_s,
                  home.command({u"machines"_s, u"allow-secondary"_s, u"laptop"_s}));
    QVERIFY(allow.run());
    QVERIFY2(allow.process().exitCode() == 0, allow.errorOutput().constData());
    const QString asked = askForToken(machine, home);
    QVERIFY2(asked.isEmpty(), qPrintable(asked));
    step("the laptop may be a secondary");

    // A secondary now: the primary's categories, with their IDs, take the place of its own.
    QString error;
    const auto content = PairedList(machine.paths()).load(&error);
    QVERIFY(content && !content->collectors.isEmpty());
    laptop.extra = {
        {"role"_L1, "secondary"_L1},
        {"primary"_L1, QJsonObject{{"name"_L1, "Home"_L1},
                                   {"fingerprint"_L1, content->collectors.first().id.toString()}}}};
    QVERIFY(laptop.start());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "copied"_L1, 60000);
    QCOMPARE(categoriesOf(laptop), categoriesOf(home));
    QCOMPARE(fileOf(laptop)["forges"_L1].toArray(), QJsonArray{kGitHub});
    QVERIFY(!laptop.ask("GET", "/settings")["copied_at"_L1].isNull());
    step("copied");

    // A change on the primary arrives; one on the secondary is refused.
    QVERIFY(home.ask("PATCH", "/categories/" + QByteArray::number(work), {{"name"_L1, "Job"_L1}})
                .contains("id"_L1));
    WAIT_UNTIL(categoriesOf(laptop) == categoriesOf(home), 30000);
    QCOMPARE(laptop.ask("POST", "/categories", {{"name"_L1, "Mine"_L1}})["error"_L1].toString(),
             u"read_only"_s);
    step("a change arrived");

    // The primary is away: the secondary goes on with its copy, and copies again when it is back.
    QVERIFY(home.stop());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "waiting"_L1, 60000);
    QCOMPARE(categoriesOf(laptop).size(), 2);
    step("the primary is away");
    QVERIFY(home.start());
    QVERIFY(home.ask("POST", "/categories", {{"name"_L1, "Attic"_L1}}).contains("id"_L1));
    WAIT_UNTIL(categoriesOf(laptop) == categoriesOf(home) && categoriesOf(laptop).size() == 3,
               120000);
    QCOMPARE(laptop.status()["copy"_L1]["state"_L1].toString(), u"copied"_s);
    step("the primary is back");

    // The laptop's sessions, on both, as its Watcher sends them to each.
    const qint64 garden = categoriesOf(home)[0]["id"_L1].toInteger();
    Script one(u"one"_s), two(u"two"_s), three(u"three"_s);
    const Time at = now();
    const QList<Event> events{one.start(at), two.start(at), three.start(at)};
    QVERIFY(post(home, events));
    QVERIFY(post(laptop, events));
    QCOMPARE(sessionCount(laptop), 3);

    // Made on the laptop while the primary is away: the primary has them when it is back.
    QVERIFY(home.stop());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "waiting"_L1, 60000);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:one/archived",
                          {{"archived"_L1, true}})
                 .status,
             204);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:two/category",
                          {{"category"_L1, work}})
                 .status,
             204);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:two/attention",
                          {{"level"_L1, "on_hold"_L1}, {"note"_L1, "The vendor"_L1}})
                 .status,
             204);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:two/switches",
                          {{"ongoing"_L1, true}})
                 .status,
             204);
    step("marks made while the primary is away");
    QVERIFY(home.start());
    WAIT_UNTIL(isArchived(home, one) && categoryOf(home, two) == work &&
                   !attentionOf(home, two).isEmpty(),
               120000);
    QCOMPARE(attentionOf(home, two), attentionOf(laptop, two));
    QCOMPARE(attentionOf(home, two)["note"_L1].toString(), u"The vendor"_s);
    QCOMPARE(sessionOf(home, two)["switches"_L1].toArray(), QJsonArray{"ongoing"_L1});
    WAIT_UNTIL(!laptop.status()["marks"_L1]["synced_at"_L1].toString().isEmpty() &&
                   laptop.status()["marks"_L1]["error"_L1].toString().isEmpty(),
               60000);
    // Nothing doubled: not the events, the sessions, the categories, nor the marks.
    QCOMPARE(home.events().size(), 3);
    QCOMPARE(sessionCount(home), 3);
    QCOMPARE(categoriesOf(home), categoriesOf(laptop));
    QVERIFY(isArchived(laptop, one));
    QCOMPARE(categoryOf(laptop, two), work);
    step("the primary has the marks");

    // Made on the primary: it reaches the laptop with the laptop's next round, here after a mark
    // of its own.
    QCOMPARE(home.ask("GET", "/sessions/claude:three")["id"_L1].toString(), three.key());
    QCOMPARE(askCollector(home.paths(), "PUT", "/sessions/claude:three/category",
                          {{"category"_L1, garden}})
                 .status,
             204);
    QCOMPARE(askCollector(home.paths(), "PUT", "/sessions/claude:two/attention",
                          {{"level"_L1, "muted"_L1}})
                 .status,
             204);
    QCOMPARE(askCollector(laptop.paths(), "PUT", "/sessions/claude:three/archived",
                          {{"archived"_L1, true}})
                 .status,
             204);
    WAIT_UNTIL(categoryOf(laptop, three) == garden && isArchived(home, three) &&
                   attentionOf(laptop, two)["level"_L1] == "muted"_L1,
               60000);
    QCOMPARE(attentionOf(home, two), attentionOf(laptop, two));
    step("the laptop has the primary's mark");

    // As late on both: the primary's counts, on both. The laptop has seen the primary's already,
    // and is stopped, so the stopped one's database gets one at the same time.
    const auto known = primaryOf(machine);
    QVERIFY(known);
    const auto marks = askAs(*known, known->collectorToken, home, "GET", "/marks").json();
    QVERIFY(marks);
    const QJsonArray all = (*marks)["marks"_L1].toArray();
    const auto made = std::ranges::find_if(all, [&three](const QJsonValue &mark) {
        return mark["session"_L1] == three.key() && mark.toObject().contains("category"_L1);
    });
    QVERIFY(made != all.end());
    QCOMPARE((*made)["category"_L1].toInteger(), garden);
    QVERIFY(laptop.stop());
    QVERIFY(giveCategoryAt(laptop, three, work, (*made)["at"_L1].toString()));
    QVERIFY(laptop.start());
    WAIT_UNTIL(categoryOf(laptop, three) == garden, 120000);
    QCOMPARE(categoryOf(home, three), garden);
    QCOMPARE(sessionCount(laptop), 3);
    step("a tie goes to the primary");

    // Taken back: the copied tokens go, and the rest stays.
    Program deny(u"highraven-collector"_s,
                 home.command({u"machines"_s, u"deny-secondary"_s, u"laptop"_s}));
    QVERIFY(deny.run());
    QVERIFY2(deny.process().exitCode() == 0, deny.errorOutput().constData());
    WAIT_UNTIL(laptop.status()["copy"_L1]["state"_L1] == "revoked"_L1, 60000);
    QVERIFY(!fileOf(laptop).contains("forges"_L1));
    QCOMPARE(categoriesOf(laptop).size(), 3);
    step("taken back");

    QVERIFY(laptop.stop());
    QVERIFY(home.stop());
}

QTEST_GUILESS_MAIN(SecondaryCollectorTest)
#include "tst_secondarycollector.moc"
