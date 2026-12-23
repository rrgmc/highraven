#include "forge/ForgeConfig.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

QJsonValue forgesIn(const QByteArray &list)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(R"({"forges": )" + list + "}", &error);
    if (error.error != QJsonParseError::NoError)
        qFatal("the test's own JSON is wrong: %s", qPrintable(error.errorString()));
    return document["forges"_L1];
}

// moc takes two slashes in a raw string of several lines for a comment, and then misses the class
// below. JSON lets them be escaped.
QByteArray sample()
{
    return R"([
  {"host": "github.com", "kind": "github", "token": "SECRET-1"},
  {"host": "GitHub.com", "kind": "github", "owners": ["example-org", "example-work"],
   "token": "SECRET-2"},
  {"host": "gitlab.example", "kind": "gitlab", "api": "https:\/\/gitlab.example/api/v4/",
   "token": "SECRET-3"},
  {"host": "gitlab.example", "kind": "gitlab", "owners": ["team/platform"], "token": "SECRET-4"},
  {"host": "gitlab.example", "kind": "gitlab", "owners": ["/team/"], "token": "SECRET-5"},
  {"host": "git.corp.example:8443", "kind": "github", "owners": ["corp"], "token": "SECRET-6"}
])";
}

} // namespace

class ForgeConfigTest : public QObject
{
    Q_OBJECT

private slots:
    void choosesTheLongestOwner_data();
    void choosesTheLongestOwner();
    void fillsInTheAddresses();
    void isEmptyWithoutForges();
    void refusesWhatIsWrong_data();
    void refusesWhatIsWrong();
    void writesWhatItReads();
};

void ForgeConfigTest::choosesTheLongestOwner_data()
{
    QTest::addColumn<int>("entry"); // -1 for none
    QTest::newRow("github.com/example-org/shop") << 1;
    QTest::newRow("github.com/Example-Org/shop") << 1;
    QTest::newRow("GITHUB.COM/example-work/x") << 1;
    QTest::newRow("github.com/someone/tool") << 0;
    QTest::newRow("github.com/example-organization/x") << 0; // whole segments only
    QTest::newRow("gitlab.example/team/platform/api") << 3;
    QTest::newRow("gitlab.example/Team/Platform/sub/deep") << 3;
    QTest::newRow("gitlab.example/team/platformer/x") << 4;
    QTest::newRow("gitlab.example/team/x") << 4;
    QTest::newRow("gitlab.example/other/x") << 2;
    QTest::newRow("git.corp.example:8443/corp/tool") << 5;
    QTest::newRow("git.corp.example:8443/elsewhere/tool") << -1; // no fallback
    QTest::newRow("git.corp.example/corp/tool") << -1;           // another port
    QTest::newRow("bitbucket.example/a/b") << -1;
    QTest::newRow("github.com") << -1;
    QTest::newRow("github.com/") << -1;
    QTest::newRow("") << -1;
}

void ForgeConfigTest::choosesTheLongestOwner()
{
    QFETCH(const int, entry);
    QString error;
    const auto config = ForgeConfig::fromJson(forgesIn(sample()), error);
    QVERIFY2(config, qPrintable(error));
    QCOMPARE(config->choose(QString::fromUtf8(QTest::currentDataTag())).value_or(-1), entry);
}

void ForgeConfigTest::fillsInTheAddresses()
{
    QString error;
    const auto config = ForgeConfig::fromJson(forgesIn(sample()), error);
    QVERIFY2(config, qPrintable(error));
    const QList<ForgeEntry> &entries = config->entries();
    QCOMPARE(entries.at(0).api, u"https://api.github.com"_s);
    QCOMPARE(entries.at(1).host, u"github.com"_s);
    QCOMPARE(entries.at(2).api, u"https://gitlab.example/api/v4"_s);
    QCOMPARE(entries.at(3).api, u"https://gitlab.example/api/v4"_s);
    QCOMPARE(entries.at(4).owners, QStringList{u"team"_s});
    QCOMPARE(entries.at(5).api, u"https://git.corp.example:8443/api"_s);
    QCOMPARE(entries.at(0).name(), u"github.com (fallback)"_s);
    QCOMPARE(entries.at(1).name(), u"github.com (example-org, example-work)"_s);
}

void ForgeConfigTest::isEmptyWithoutForges()
{
    for (const QJsonValue &json :
         {QJsonValue(QJsonValue::Undefined), QJsonValue(), QJsonValue(QJsonArray())}) {
        QString error;
        const auto config = ForgeConfig::fromJson(json, error);
        QVERIFY2(config, qPrintable(error));
        QVERIFY(config->entries().isEmpty());
        QVERIFY(!config->choose(u"github.com/example/shop"_s));
    }
}

void ForgeConfigTest::refusesWhatIsWrong_data()
{
    QTest::addColumn<QByteArray>("json");
    QTest::addColumn<QStringList>("says");

    QTest::newRow("not a list") << QByteArray(R"({"host": "github.com", "token": "SECRET"})")
                                << QStringList{u"not a list"_s};
    QTest::newRow("not an object") << QByteArray(R"(["SECRET"])") << QStringList{u"entry 1"_s};
    QTest::newRow("two fallbacks")
        << QByteArray(R"([{"host": "github.com", "kind": "github", "token": "SECRET"},
                          {"host": "github.com", "kind": "github", "token": "SECRET2"}])")
        << QStringList{u"entries 1 and 2"_s, u"github.com"_s, u"fallback"_s};
    QTest::newRow("an owner in two")
        << QByteArray(R"([{"host": "a.example", "kind": "github", "token": "SECRET"},
            {"host": "github.com", "kind": "github", "owners": ["Example"], "token": "SECRET"},
            {"host": "github.com", "kind": "github", "owners": ["x", "example"],
             "token": "SECRET2"}])")
        << QStringList{u"entries 2 and 3"_s, u"Example"_s};
    QTest::newRow("two kinds") << QByteArray(R"([
            {"host": "g.example", "kind": "github", "owners": ["a"], "token": "SECRET"},
            {"host": "g.example", "kind": "gitlab", "owners": ["b"], "token": "SECRET"}])")
                               << QStringList{u"entries 1 and 2"_s, u"kind"_s};
    QTest::newRow("two addresses") << QByteArray(R"([
            {"host": "g.example", "kind": "github", "owners": ["a"], "token": "SECRET"},
            {"host": "g.example", "kind": "github", "owners": ["b"], "token": "SECRET",
             "api": "https:\/\/other.example"}])")
                                   << QStringList{u"entries 1 and 2"_s, u"api"_s};
    const auto one = [](const char *name, const QByteArray &fields, const QString &says) {
        QTest::newRow(name) << QByteArray("[{" + fields + "}]") << QStringList{u"entry 1"_s, says};
    };
    one("an owner of two lines",
        R"("host": "github.com", "kind": "github", "owners": ["a\nb"], "token": "SECRET")",
        u"owners"_s);
    one("an unknown kind", R"("host": "g.example", "kind": "bitbucket", "token": "SECRET")",
        u"kind"_s);
    one("no token", R"("host": "github.com", "kind": "github")", u"token"_s);
    one("an empty token", R"("host": "github.com", "kind": "github", "token": "  ")", u"token"_s);
    one("a token of two lines",
        R"("host": "github.com", "kind": "github", "token": "SECRET\r\nX: y")", u"token"_s);
    one("no owners in the list",
        R"("host": "github.com", "kind": "github", "owners": [], "token": "SECRET")", u"owners"_s);
    one("a blank owner",
        R"("host": "github.com", "kind": "github", "owners": [" / "], "token": "SECRET")",
        u"owners"_s);
    one("a host with a scheme",
        R"("host": "https://github.com", "kind": "github", "token": "SECRET")", u"host"_s);
    one("a host with a path", R"("host": "github.com/x", "kind": "github", "token": "SECRET")",
        u"host"_s);
    one("no host", R"("kind": "github", "token": "SECRET")", u"host"_s);
    one("an address without a scheme",
        R"("host": "github.com", "kind": "github", "api": "api.github.com", "token": "SECRET")",
        u"api"_s);
    one("an address with a password",
        R"("host": "g.example", "kind": "github", "api": "https://me:SECRET@g.example",
           "token": "SECRET")",
        u"api"_s);
    one("an unknown field",
        R"("host": "github.com", "kind": "github", "token": "SECRET", "SECRET": "x")", u"field"_s);
}

void ForgeConfigTest::refusesWhatIsWrong()
{
    QFETCH(const QByteArray, json);
    QFETCH(const QStringList, says);
    QString error;
    QVERIFY(!ForgeConfig::fromJson(forgesIn(json), error));
    for (const QString &part : says)
        QVERIFY2(error.contains(part), qPrintable(error));
    QVERIFY2(!error.contains("SECRET"_L1), qPrintable(error));
}

void ForgeConfigTest::writesWhatItReads()
{
    QString error;
    const auto config = ForgeConfig::fromJson(forgesIn(sample()), error);
    QVERIFY2(config, qPrintable(error));
    QJsonArray written;
    QSet<QString> ids;
    for (const ForgeEntry &entry : config->entries()) {
        written.append(entry.toJson());
        ids.insert(entry.id());
        QVERIFY(entry.hasUsualApi());
        QVERIFY(!entry.toJson().contains("api"_L1));
    }
    QCOMPARE(ids.size(), config->entries().size());
    const auto again = ForgeConfig::fromJson(written, error);
    QVERIFY2(again, qPrintable(error));
    QCOMPARE(again->entries(), config->entries());

    ForgeEntry entry = config->entries().first();
    const QString id = entry.id();
    entry.token = "ANOTHER";
    QCOMPARE(entry.id(), id); // it says nothing of the token
    entry.api = u"https://forge.example/api"_s;
    QVERIFY(entry.id() != id);
    QCOMPARE(entry.toJson()["api"_L1].toString(), entry.api);
}

QTEST_GUILESS_MAIN(ForgeConfigTest)
#include "tst_forgeconfig.moc"
