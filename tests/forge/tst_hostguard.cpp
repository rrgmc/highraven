#include "forge/ForgeHttp.h"
#include "forge/HostGuard.h"
#include "support/Wait.h"

#include "FakeServer.h"

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

namespace
{

QHostAddress at(const char *text)
{
    return QHostAddress(QString::fromLatin1(text));
}

// Finds `addresses` for every name, or nothing.
ForgeHttp::Lookup finds(const QList<QHostAddress> &addresses)
{
    return [addresses](const QString &, const QObject *,
                       const std::function<void(const QHostInfo &)> &found) {
        QHostInfo info;
        info.setAddresses(addresses);
        if (addresses.isEmpty()) {
            info.setError(QHostInfo::HostNotFound);
            info.setErrorString(u"Host not found"_s);
        }
        found(info);
    };
}

} // namespace

class HostGuardTest : public QObject
{
    Q_OBJECT

private slots:
    void knowsEverySpelling_data();
    void knowsEverySpelling();
    void looksAtAllAddressesOfAName();
    void asksNothingOffLimits();
    void waitsForANameOnlySoLong();
};

void HostGuardTest::knowsEverySpelling_data()
{
    QTest::addColumn<bool>("isOff");
    for (const char *host :
         {"localhost", "LOCALHOST", "localhost.", "gitlab.localhost", "127.0.0.1", "127.0.0.1.",
          "127.1.2.3", "127.1", "127.0.1", "2130706433", "0x7f000001", "0x7F.1", "017700000001",
          "0177.0.0.1", "0177.1", "0", "0.0.0.0", "0.1.2.3", "0x0", "169.254.169.254", "169.254.1",
          "0xa9fea9fe", "2852039166", "[::1]", "[::]", "[0:0:0:0:0:0:0:1]", "[fe80::1]",
          "[fe80::1%25eth0]", "[febf::1]", "[::ffff:127.0.0.1]", "[::ffff:7f00:1]",
          "[::ffff:0.0.0.0]", "[::ffff:169.254.169.254]", "[::127.0.0.1]", "[fd00:ec2::254]",
          // Digits and dots of full width.
          "\uff11\uff12\uff17.0.0.1", "127\u30020\u30020\u30021", "%31%32%37.0.0.1"})
        QTest::newRow(host) << true;
    for (const char *host : {"github.com",      "gitlab.example",    "gitlab",
                             "gitlab.local",    "localhost.example", "mylocalhost",
                             "10.0.0.5",        "192.168.1.5",       "172.16.0.5",
                             "0xc0a80105",      "3232235781",        "128.0.0.1",
                             "126.255.255.255", "169.253.1.1",       "169.255.1.1",
                             "100.64.0.1",      "1.0.0.1",           "[fd00::5]",
                             "[2001:db8::5]",   "[fec0::1]",         "[::ffff:192.168.1.5]",
                             "127.example",     "0x7f.example"})
        QTest::newRow(host) << false;
}

void HostGuardTest::knowsEverySpelling()
{
    QFETCH(const bool, isOff);
    const QString host = QString::fromUtf8(QTest::currentDataTag());
    for (const QString &address : {u"http://%1:3000/api/v4"_s, u"https://%1"_s}) {
        const QUrl url(address.arg(host));
        QVERIFY2(!url.host().isEmpty(), qPrintable(url.errorString()));
        QCOMPARE(isOffLimits(url), isOff);
    }
}

void HostGuardTest::looksAtAllAddressesOfAName()
{
    QVERIFY(isOffLimits(QList{at("127.0.0.1")}));
    QVERIFY(isOffLimits(QList{at("192.168.1.5"), at("127.0.0.1")}));
    QVERIFY(isOffLimits(QList{at("::1"), at("192.168.1.5")}));
    QVERIFY(isOffLimits(QList{at("169.254.169.254")}));
    QVERIFY(isOffLimits(QList{at("fe80::5")}));
    QVERIFY(isOffLimits(QList{at("::ffff:127.0.0.1")}));
    QVERIFY(!isOffLimits(QList{at("192.168.1.5"), at("fd00::5")}));
    // As a computer of the local network announces itself.
    QVERIFY(!isOffLimits(QList{at("fe80::5"), at("192.168.1.5")}));
}

void HostGuardTest::asksNothingOffLimits()
{
    int asked = 0;
    FakeServer server([&asked](const FakeRequest &) {
        ++asked;
        return FakeReply{200, "{}", {}, {}};
    });
    const QUrl address(server.address());
    const auto ask = [](const QUrl &url, bool isGuarded, const ForgeHttp::Lookup &lookup) {
        ForgeHttp http({}, isGuarded, lookup);
        return http.get(QNetworkRequest(url));
    };
    const auto nothing = finds({});
    QCOMPARE(ask(address, false, nothing).status, 200);
    QCOMPARE(asked, 1);

    QUrl named = address;
    for (const QString &host : {address.host(), u"localhost"_s, u"2130706433"_s}) {
        named.setHost(host);
        const auto answer = ask(named, true, nothing);
        QCOMPARE(answer.status, 0);
        QVERIFY(answer.error.contains("the collector's own computer"_L1));
    }
    // A name with such an address, whatever it was when the token was added.
    named.setHost(u"forge.invalid"_s);
    auto answer = ask(named, true, finds({QHostAddress::LocalHost}));
    QCOMPARE(answer.status, 0);
    QVERIFY(answer.error.contains("the collector's own computer"_L1));
    // Nor one that is not found: the connection could find it a moment later.
    answer = ask(named, true, nothing);
    QCOMPARE(answer.status, 0);
    QCOMPARE(answer.error, u"Host not found"_s);
    QCOMPARE(asked, 1);
}

void HostGuardTest::waitsForANameOnlySoLong()
{
    ForgeLimits limits;
    limits.request = 50ms;
    ForgeHttp http(
        limits, true,
        [](const QString &, const QObject *, const std::function<void(const QHostInfo &)> &) {});
    const auto answer = http.get(QNetworkRequest(QUrl(u"http://forge.invalid/"_s)));
    QCOMPARE(answer.status, 0);
    QCOMPARE(answer.error, u"no answer in time"_s);
}

QTEST_GUILESS_MAIN(HostGuardTest)
#include "tst_hostguard.moc"
