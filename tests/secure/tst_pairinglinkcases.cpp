#include "secure/PairingLink.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

// docs/protocol.md, "The pairing link". What is read is in tests/cases/pairing_link.json, which the
// apps run too.
class PairingLinkCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void reads_data();
    void reads();
    void writes();
    void writesWhatItReads_data();
    void writesWhatItReads();
    void leadsSomewhere();
};

namespace
{

const Fingerprint kKey = Fingerprint::ofPublicKey("a key");

QList<QHostAddress> hosts(const QStringList &all)
{
    QList<QHostAddress> hosts;
    for (const QString &one : all)
        hosts.append(QHostAddress(one));
    return hosts;
}

} // namespace

void PairingLinkCasesTest::reads_data()
{
    QTest::addColumn<QString>("link");
    QTest::addColumn<QJsonObject>("expected");
    QFile file(QStringLiteral(HIGHRAVEN_CASES "/pairing_link.json"));
    QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.errorString()));
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    QVERIFY2(error.error == QJsonParseError::NoError, qPrintable(error.errorString()));
    const QJsonArray cases = document["cases"_L1].toArray();
    QVERIFY(!cases.isEmpty());
    for (const QJsonValue &one : cases) {
        const QJsonObject input = one["input"_L1].toObject();
        QCOMPARE(input.keys(), QStringList{u"link"_s});
        QTest::newRow(qPrintable(one["name"_L1].toString()))
            << input["link"_L1].toString() << one["expected"_L1].toObject();
    }
}

void PairingLinkCasesTest::reads()
{
    QFETCH(QString, link);
    QFETCH(QJsonObject, expected);
    PairingLink::Problem problem{};
    const auto read = PairingLink::fromString(link, &problem);
    QJsonObject result;
    if (read) {
        QJsonArray places;
        for (const QHostAddress &host : read->hosts)
            places.append(host.toString());
        result = {{"hosts"_L1, places},
                  {"port"_L1, read->port},
                  {"name"_L1, read->name},
                  {"key"_L1, read->fingerprint.toString()}};
    } else {
        result = {{"refused"_L1, problem == PairingLink::Problem::OtherVersion ? "other_version"_L1
                                                                               : "not_a_link"_L1}};
    }
    QCOMPARE(result, expected);
}

void PairingLinkCasesTest::writes()
{
    PairingLink link{hosts({u"192.0.2.10"_s, u"2001:db8::10"_s}), 47611, u"Büro & more"_s, kKey};
    QCOMPARE(link.toString(), u"highraven:pair?v=1&host=192.0.2.10,2001:db8::10&port=47611"
                              "&name=B%C3%BCro%20%26%20more&key="_s +
                                  kKey.toString());

    // What leads to no other device is left out, and a zone, which means something here only.
    QHostAddress zoned(u"2001:db8::10"_s);
    zoned.setScopeId(u"eth0"_s);
    link.hosts = hosts({u"127.0.0.1"_s, u"169.254.7.7"_s, u"fe80::10"_s, u"::1"_s, u"0.0.0.0"_s});
    link.hosts.append(zoned);
    QVERIFY(link.toString().contains("&host=2001:db8::10&"_L1));

    // Nothing is better than a code that leads nowhere.
    link.hosts.removeLast();
    QCOMPARE(link.toString(), QString());
    link.hosts = hosts({u"192.0.2.10"_s});
    link.port = 0;
    QCOMPARE(link.toString(), QString());
    link.port = 47611;
    link.fingerprint = {};
    QCOMPARE(link.toString(), QString());
}

void PairingLinkCasesTest::writesWhatItReads_data()
{
    QTest::addColumn<QString>("name");
    QTest::newRow("a word") << u"Home"_s;
    QTest::newRow("signs") << u"a+b=c&d%20#?/:@\"'"_s;
    QTest::newRow("the longest") << QString(64, u'ラ');
    QTest::newRow("beyond the first plane") << QString::fromUcs4(U"\U0001F426").repeated(32);
}

void PairingLinkCasesTest::writesWhatItReads()
{
    QFETCH(QString, name);
    const PairingLink link{hosts({u"192.0.2.10"_s, u"198.51.100.4"_s, u"203.0.113.7"_s}), 65535,
                           name, kKey};
    const QString text = link.toString();
    QVERIFY(text.size() < 1000); // a code of a size that a camera still reads
    QCOMPARE(PairingLink::fromString(text), link);
}

void PairingLinkCasesTest::leadsSomewhere()
{
    for (const QHostAddress &host :
         hosts({u"192.0.2.1"_s, u"10.0.0.1"_s, u"100.64.0.1"_s, u"2001:db8::1"_s, u"fd00::1"_s}))
        QVERIFY2(leadsToAnother(host), qPrintable(host.toString()));
    for (const QHostAddress &host :
         hosts({u""_s, u"0.0.0.0"_s, u"0.1.2.3"_s, u"127.0.0.2"_s, u"169.254.0.1"_s, u"224.0.0.1"_s,
                u"255.255.255.255"_s, u"::"_s, u"::1"_s, u"fe80::1"_s, u"ff02::1"_s,
                u"::ffff:192.0.2.1"_s}))
        QVERIFY2(!leadsToAnother(host), qPrintable(host.toString()));
}

QTEST_GUILESS_MAIN(PairingLinkCasesTest)
#include "tst_pairinglinkcases.moc"
