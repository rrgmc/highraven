#include "discovery/DiscoveryMessage.h"
#include "discovery/DiscoveryResponder.h"
#include "discovery/DiscoveryScope.h"
#include "discovery/LocalNetworks.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace highraven;
using namespace std::chrono_literals;

// What discovery says, whom it answers and how often, with made-up networks and no socket.
class DiscoveryRulesTest : public QObject
{
    Q_OBJECT

private slots:
    void writesAndReadsAnAnswer();
    void fitsTheLongestAnswer();
    void saysWhoseSecondaryItIs();
    void shortensThePrimaryToFit();
    void refusesAnAnswer_data();
    void refusesAnAnswer();
    void knowsTheBroadcastAddress_data();
    void knowsTheBroadcastAddress();
    void picksTheTargets();
    void listensWhereTheCollectorDoes_data();
    void listensWhereTheCollectorDoes();
    void answersOnlyTheLocalNetwork_data();
    void answersOnlyTheLocalNetwork();
    void answersASenderOnceASecond();
    void answersOneAddressOnlySoOften();
    void answersOnlySoManyInAll();
};

namespace
{

const QString kKey(64, QLatin1Char('a'));

DiscoveryAnswer home()
{
    return {47611, *Fingerprint::fromString(kKey), QStringLiteral("0.4.0"), QStringLiteral("home"),
            true};
}

InterfaceAddress at(const char *address, int prefix)
{
    return {QHostAddress(QString::fromLatin1(address)), prefix};
}

// A machine with a home network, a company's, one given out by nobody, and a public address.
const QList<InterfaceAddress> kAddresses{at("172.20.1.5", 24), at("10.0.0.8", 16),
                                         at("169.254.7.7", 16), at("203.0.113.5", 24)};

} // namespace

void DiscoveryRulesTest::writesAndReadsAnAnswer()
{
    const auto datagram = home().toDatagram();
    QVERIFY(datagram);
    const QJsonObject json = QJsonDocument::fromJson(*datagram).object();
    QCOMPARE(json, QJsonObject({{QStringLiteral("port"), 47611},
                                {QStringLiteral("fingerprint"), kKey},
                                {QStringLiteral("version"), QStringLiteral("0.4.0")},
                                {QStringLiteral("name"), QStringLiteral("home")},
                                {QStringLiteral("pairing"), true}}));
    QCOMPARE(DiscoveryAnswer::parse(*datagram), home());
    QVERIFY(!DiscoveryAnswer().toDatagram());
}

void DiscoveryRulesTest::fitsTheLongestAnswer()
{
    for (const QString &character :
         {QStringLiteral("\""), QStringLiteral("\u30e9"), QString::fromUtf8("\xF0\x9F\x90\xA6")}) {
        DiscoveryAnswer answer = home();
        answer.port = 65535;
        answer.name = character.repeated(64 / character.size());
        answer.version = QString(64, QLatin1Char('9'));
        const auto datagram = answer.toDatagram();
        QVERIFY(datagram);
        QCOMPARE(DiscoveryAnswer::parse(*datagram), answer);
    }
}

// docs/one-app.md, "A secondary for other computers": the list that a new machine picks from can
// tell a secondary from a primary.
void DiscoveryRulesTest::saysWhoseSecondaryItIs()
{
    QVERIFY(!QJsonDocument::fromJson(*home().toDatagram())
                 .object()
                 .contains(QStringLiteral("secondary_of")));
    DiscoveryAnswer laptop = home();
    laptop.name = QStringLiteral("laptop");
    laptop.secondaryOf = QStringLiteral("home");
    const auto datagram = laptop.toDatagram();
    QVERIFY(datagram);
    QCOMPARE(QJsonDocument::fromJson(*datagram).object().value(QStringLiteral("secondary_of")),
             QJsonValue(QStringLiteral("home")));
    QCOMPARE(DiscoveryAnswer::parse(*datagram), laptop);

    // What it does not know, an app skips, as one older than the field does with it.
    QJsonObject later = QJsonDocument::fromJson(*datagram).object();
    later.insert(QStringLiteral("later"), QStringLiteral("something"));
    QCOMPARE(DiscoveryAnswer::parse(QJsonDocument(later).toJson(QJsonDocument::Compact)), laptop);
}

void DiscoveryRulesTest::shortensThePrimaryToFit()
{
    int shortened = 0;
    for (const QString &character :
         {QStringLiteral("\""), QStringLiteral("\u30e9"), QString::fromUtf8("\xF0\x9F\x90\xA6")}) {
        DiscoveryAnswer answer = home();
        answer.port = 65535;
        answer.name = character.repeated(64 / character.size());
        answer.version = QString(64, QLatin1Char('9'));
        answer.secondaryOf = QStringLiteral("x ") + character.repeated(62 / character.size());
        const auto datagram = answer.toDatagram();
        QVERIFY(datagram);
        QVERIFY(datagram->size() <= kLargestDiscoveryAnswer);
        const auto parsed = DiscoveryAnswer::parse(*datagram);
        QVERIFY(parsed);
        QCOMPARE(parsed->name, answer.name); // what it is picked by stays whole
        const QString &primary = parsed->secondaryOf;
        if (primary == answer.secondaryOf)
            continue;
        ++shortened;
        QVERIFY2(primary.startsWith(QStringLiteral("x ")), qPrintable(primary));
        QVERIFY2(primary.endsWith(QChar(0x2026)), qPrintable(primary));
        QVERIFY(answer.secondaryOf.startsWith(primary.chopped(1)));
    }
    QVERIFY(shortened > 0);
}

void DiscoveryRulesTest::refusesAnAnswer_data()
{
    QTest::addColumn<QByteArray>("datagram");
    const QJsonObject good = QJsonDocument::fromJson(*home().toDatagram()).object();
    const auto row = [&](const char *name, const char *key, const QJsonValue &value) {
        QJsonObject json = good;
        json.insert(QString::fromLatin1(key), value);
        QTest::newRow(name) << QJsonDocument(json).toJson(QJsonDocument::Compact);
    };
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("no JSON") << QByteArray("hello");
    QTest::newRow("a list") << QByteArray("[]");
    QTest::newRow("nothing in it") << QByteArray("{}");
    row("port 0", "port", 0);
    row("a large port", "port", 70000);
    row("a port as text", "port", QStringLiteral("47611"));
    row("no fingerprint", "fingerprint", {});
    row("a short fingerprint", "fingerprint", kKey.chopped(1));
    row("a fingerprint in upper case", "fingerprint", kKey.toUpper());
    row("no version", "version", {});
    row("no name", "name", {});
    row("a name of two lines", "name", QStringLiteral("home\nnot really"));
    row("a name that turns the text", "name", QStringLiteral("ho\u202eme"));
    row("a long name", "name", QString(65, QLatin1Char('x')));
    row("a primary that is no text", "secondary_of", true);
    row("a primary of two lines", "secondary_of", QStringLiteral("home\nnot really"));
    row("too much", "more", QString(600, QLatin1Char('x')));
}

void DiscoveryRulesTest::refusesAnAnswer()
{
    QFETCH(QByteArray, datagram);
    QVERIFY(!DiscoveryAnswer::parse(datagram));
}

void DiscoveryRulesTest::knowsTheBroadcastAddress_data()
{
    QTest::addColumn<QString>("address");
    QTest::addColumn<int>("prefix");
    QTest::addColumn<QString>("broadcast");
    const auto row = [](const char *address, int prefix, const char *broadcast) {
        QTest::addRow("%s/%d", address, prefix)
            << QString::fromLatin1(address) << prefix << QString::fromLatin1(broadcast);
    };
    row("172.20.1.20", 24, "172.20.1.255");
    row("10.1.2.3", 8, "10.255.255.255");
    row("172.16.5.4", 20, "172.16.15.255");
    row("192.0.2.1", 30, "192.0.2.3");
    row("192.0.2.1", 31, "");
    row("192.0.2.1", 32, "");
    row("192.0.2.1", 0, "");
    row("192.0.2.1", -1, ""); // the system does not say
    row("fd00::1", 64, "");
}

void DiscoveryRulesTest::knowsTheBroadcastAddress()
{
    QFETCH(QString, address);
    QFETCH(int, prefix);
    QFETCH(QString, broadcast);
    QCOMPARE(InterfaceAddress({QHostAddress(address), prefix}).broadcast(),
             QHostAddress(broadcast));
}

void DiscoveryRulesTest::picksTheTargets()
{
    QList<InterfaceAddress> addresses = kAddresses;
    addresses.append(at("172.20.1.6", 24)); // two in one network
    addresses.append(at("100.64.0.3", 10)); // Tailscale
    addresses.append(at("192.168.9.1", 32));
    QStringList targets;
    const QList<QHostAddress> all = discoveryTargets(addresses);
    for (const QHostAddress &target : all)
        targets.append(target.toString());
    QCOMPARE(targets, QStringList({QStringLiteral("127.0.0.1"), QStringLiteral("255.255.255.255"),
                                   QStringLiteral("172.20.1.255"), QStringLiteral("10.0.255.255"),
                                   QStringLiteral("169.254.255.255")}));
    QCOMPARE(discoveryTargets({}).size(), 2);
}

void DiscoveryRulesTest::listensWhereTheCollectorDoes_data()
{
    QTest::addColumn<QString>("host");
    QTest::addColumn<QString>("bind");
    QTest::addColumn<bool>("hasNote");
    const auto row = [](const char *host, const char *bind, bool hasNote) {
        QTest::newRow(*host ? host : "nothing")
            << QString::fromLatin1(host) << QString::fromLatin1(bind) << hasNote;
    };
    row("", "0.0.0.0", false);
    row("0.0.0.0", "0.0.0.0", false);
    row("::", "0.0.0.0", false);
    row("127.0.0.1", "127.0.0.1", true);
    row("127.0.0.2", "127.0.0.1", true);
    row("localhost", "127.0.0.1", true);
    row("LocalHost", "127.0.0.1", true);
    row("172.20.1.5", "0.0.0.0", true);
    row("collector.example", "0.0.0.0", true);
    row("fd00::1", "", true);
    row("::1", "", true);
}

void DiscoveryRulesTest::listensWhereTheCollectorDoes()
{
    QFETCH(QString, host);
    QFETCH(QString, bind);
    QFETCH(bool, hasNote);
    const DiscoveryScope scope(host);
    QCOMPARE(scope.bindAddress().toString(), bind);
    QCOMPARE(!scope.note().isEmpty(), hasNote);
    if (bind.isEmpty()) {
        DiscoveryResponder responder(scope, home);
        QString error;
        QVERIFY(!responder.listen(0, &error));
        QCOMPARE(error, scope.note());
    }
}

void DiscoveryRulesTest::answersOnlyTheLocalNetwork_data()
{
    QTest::addColumn<QString>("source");
    QTest::addColumn<bool>("everywhere");
    QTest::addColumn<bool>("onThisMachine");
    QTest::addColumn<bool>("onOneAddress");
    const auto row = [](const char *what, const char *source, bool everywhere, bool onThisMachine,
                        bool onOneAddress) {
        QTest::newRow(what) << QString::fromLatin1(source) << everywhere << onThisMachine
                            << onOneAddress;
    };
    row("itself", "127.0.0.1", true, true, false);
    row("the same network", "172.20.1.20", true, false, true);
    row("its own address there", "172.20.1.5", true, false, true);
    row("its other network", "10.0.3.4", true, false, false);
    row("a link-local one", "169.254.10.1", true, false, false);
    row("private, but behind a router", "172.20.2.20", false, false, false);
    row("public", "198.51.100.7", false, false, false);
    row("public, in its own subnet", "203.0.113.7", false, false, false);
    row("Tailscale", "100.64.0.1", false, false, false);
    row("IPv6", "::1", false, false, false);
    row("IPv6 of the network", "fd00::2", false, false, false);
    row("nobody", "", false, false, false);
    row("everybody", "255.255.255.255", false, false, false);
    row("a group", "224.0.0.1", false, false, false);
}

void DiscoveryRulesTest::answersOnlyTheLocalNetwork()
{
    QFETCH(QString, source);
    QFETCH(bool, everywhere);
    QFETCH(bool, onThisMachine);
    QFETCH(bool, onOneAddress);
    const auto allows = [&](const char *host) {
        return DiscoveryScope(QString::fromLatin1(host)).allows(QHostAddress(source), kAddresses);
    };
    QCOMPARE(allows(""), everywhere);
    QCOMPARE(allows("127.0.0.1"), onThisMachine);
    QCOMPARE(allows("172.20.1.5"), onOneAddress);
    // One that the machine does not have (any more).
    QVERIFY(!allows("172.20.1.99"));
}

void DiscoveryRulesTest::answersASenderOnceASecond()
{
    AnswerLimiter limiter;
    const QHostAddress first(QStringLiteral("172.20.1.20"));
    const QHostAddress second(QStringLiteral("172.20.1.21"));
    AnswerLimiter::Time now = AnswerLimiter::Time() + 1h;
    QVERIFY(limiter.allows(first, 5000, now));
    QVERIFY(!limiter.allows(first, 5000, now));
    QVERIFY(!limiter.allows(first, 5000, now + 999ms));
    QVERIFY(limiter.allows(first, 5001, now)); // another program there
    QVERIFY(limiter.allows(second, 5000, now));
    // A refused one does not make it wait longer.
    QVERIFY(limiter.allows(first, 5000, now + 1s));
}

void DiscoveryRulesTest::answersOneAddressOnlySoOften()
{
    AnswerLimiter limiter;
    const QHostAddress greedy(QStringLiteral("172.20.1.20"));
    const AnswerLimiter::Time now = AnswerLimiter::Time() + 1h;
    int answers = 0;
    for (quint16 port = 5000; port < 6000; ++port)
        answers += limiter.allows(greedy, port, now) ? 1 : 0;
    QCOMPARE(answers, AnswerLimiter::kPerAddress);
    QVERIFY(limiter.allows(QHostAddress(QStringLiteral("172.20.1.21")), 5000, now));
    QVERIFY(limiter.allows(greedy, 6000, now + 1s));
}

void DiscoveryRulesTest::answersOnlySoManyInAll()
{
    AnswerLimiter limiter;
    const AnswerLimiter::Time start = AnswerLimiter::Time() + 1h;
    int answers = 0;
    for (int i = 0; i < 10'000; ++i) { // ten seconds of a thousand invented senders each
        const QHostAddress sender(0xac140000U + static_cast<quint32>(i));
        if (limiter.allows(sender, 5000, start + i * 1ms))
            ++answers;
        QVERIFY(limiter.remembered() <= AnswerLimiter::kPerSecond);
    }
    QCOMPARE(answers, 10 * AnswerLimiter::kPerSecond);
}

QTEST_GUILESS_MAIN(DiscoveryRulesTest)
#include "tst_discoveryrules.moc"
