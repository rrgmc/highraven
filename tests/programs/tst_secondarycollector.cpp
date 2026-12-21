// A secondary collector and its primary, both as the real programs, on loopback and in folders of
// the test (docs/one-app.md, "Copying"): the copy with the primary's IDs in place of what the
// secondary had, a change that arrives, the primary away and back, and the token taken back.
#include "CollectorPrograms.h"
#include "paired/PairedList.h"
#include "protocol/ProtocolVersion.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"

#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include <cstdio>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

const QJsonObject kGitHub{
    {"host"_L1, "github.com"_L1}, {"kind"_L1, "github"_L1}, {"token"_L1, "SECRET-1"_L1}};

// What the machine's app does to let its collector be a secondary (docs/protocol.md, "A
// secondary's token"): it asks the primary with its UI's token, and keeps the answer in its list.
QString askForToken(const Machine &laptop, const CollectorProgram &primary)
{
    QString error;
    const PairedList list(laptop.paths());
    const auto content = list.load(&error);
    if (!content || content->collectors.size() != 1)
        return u"no list: "_s + error;
    const KnownCollector known = content->collectors.first();
    PinnedClient client(known.id);
    client.setAddress(u"127.0.0.1"_s, primary.port());
    client.setToken(known.uiToken);
    client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
    PinnedAnswer answer;
    QEventLoop loop;
    QObject::connect(client.send("POST", "/machines/this/secondary"), &PinnedReply::finished, &loop,
                     [&](const PinnedAnswer &given) {
                         answer = given;
                         loop.quit();
                     });
    loop.exec();
    const QByteArray token =
        answer.json().value_or(QJsonObject())["collector_token"_L1].toString().toLatin1();
    if (token.isEmpty())
        return u"no token: %1 %2"_s.arg(answer.status).arg(QString::fromUtf8(answer.body));
    const bool kept = list.change(
        [&](PairedList::Content &now) {
            if (KnownCollector *found = now.find(known.id))
                found->collectorToken = token;
        },
        &error);
    return kept ? QString() : error;
}

QJsonArray categoriesOf(const CollectorProgram &collector)
{
    return collector.ask("GET", "/categories")["categories"_L1].toArray();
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
        if (!QTest::qWaitFor([&] { return condition; }, limit)) {                                  \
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
