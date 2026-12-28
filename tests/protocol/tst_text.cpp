#include "protocol/PullRequestUrl.h"
#include "protocol/Text.h"
#include "protocol/Time.h"

#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using namespace std::chrono_literals;

class TextTest : public QObject
{
    Q_OBJECT

private slots:
    void readsTimes_data();
    void readsTimes();
    void refusesOtherTimes_data();
    void refusesOtherTimes();
    void cleansLines_data();
    void cleansLines();
    void cutsLongLines();
    void neverCutsACharacterInHalf();
    void cleansSummaries_data();
    void cleansSummaries();
    void cutsLongSummaries();
    void readsPullRequests_data();
    void readsPullRequests();
    void refusesOtherAddresses_data();
    void refusesOtherAddresses();
};

void TextTest::readsTimes_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("expected");
    QTest::newRow("utc") << u"2026-12-18T10:30:05Z"_s << u"2026-12-18T10:30:05.000Z"_s;
    QTest::newRow("milliseconds") << u"2026-12-18T10:30:05.250Z"_s << u"2026-12-18T10:30:05.250Z"_s;
    QTest::newRow("one digit") << u"2026-12-18T10:30:05.2Z"_s << u"2026-12-18T10:30:05.200Z"_s;
    QTest::newRow("cut, not rounded")
        << u"2026-12-18T10:30:05.9999999Z"_s << u"2026-12-18T10:30:05.999Z"_s;
    QTest::newRow("west") << u"2026-12-18T22:30:05-03:00"_s << u"2026-12-19T01:30:05.000Z"_s;
    QTest::newRow("east") << u"2026-12-18T02:30:05.1+05:30"_s << u"2026-12-17T21:00:05.100Z"_s;
    QTest::newRow("leap day") << u"2028-02-29T00:00:00Z"_s << u"2028-02-29T00:00:00.000Z"_s;
}

void TextTest::readsTimes()
{
    QFETCH(const QString, text);
    QFETCH(const QString, expected);
    QCOMPARE(timeToText(timeFromText(text)), expected);
}

void TextTest::refusesOtherTimes_data()
{
    QTest::addColumn<QString>("text");
    QTest::newRow("empty") << u""_s;
    QTest::newRow("a date") << u"2026-12-18"_s;
    QTest::newRow("no zone") << u"2026-12-18T10:30:05"_s;
    QTest::newRow("no such day") << u"2026-02-29T10:30:05Z"_s;
    QTest::newRow("no such hour") << u"2026-12-18T24:30:05Z"_s;
    QTest::newRow("no digits") << u"2026-12-18T10:30:05.Z"_s;
    QTest::newRow("more behind it") << u"2026-12-18T10:30:05Z!"_s;
    QTest::newRow("words") << u"yesterday"_s;
}

void TextTest::refusesOtherTimes()
{
    QFETCH(const QString, text);
    QVERIFY(!isSet(timeFromText(text)));
    QCOMPARE(timeToText(timeFromText(text)), QString());
}

void TextTest::cleansLines_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("expected");
    QTest::newRow("plain") << u"Add a cart"_s << u"Add a cart"_s;
    QTest::newRow("lines") << u"  Add\n\n a\tcart \r\n"_s << u"Add a cart"_s;
    QTest::newRow("controls") << u"Add\x1b[31m a\x07 cart"_s << u"Add[31m a cart"_s;
    QTest::newRow("only space") << u" \n "_s << u""_s;
    QTest::newRow("turned around") << u"Open \u202egpj.exe\u202c now"_s << u"Open gpj.exe now"_s;
    QTest::newRow("isolates and marks") << u"\u2066a\u2069 \u200eb\u200f"_s << u"a b"_s;
    QTest::newRow("no width") << u"\ufeffgit\u200b pu\u00adsh\u2060"_s << u"git push"_s;
    QTest::newRow("only hidden between spaces") << u"a \u200b b"_s << u"a b"_s;
    QTest::newRow("tags") << u"Add\U000E0072\U000E006D a cart"_s << u"Add a cart"_s;
    QTest::newRow("joined emoji") << u"\U0001F469\u200d\U0001F4BB \u2764\ufe0f"_s
                                  << u"\U0001F469\u200d\U0001F4BB \u2764\ufe0f"_s;
}

void TextTest::cleansLines()
{
    QFETCH(const QString, text);
    QFETCH(const QString, expected);
    QCOMPARE(cleanLine(text), expected);
    QCOMPARE(cleanLine(cleanLine(text)), expected);
}

void TextTest::cutsLongLines()
{
    const QString exact(80, u'x');
    QCOMPARE(cleanLine(exact, 80), exact);
    const QString cut = cleanLine(exact + u'y', 80);
    QCOMPARE(cut, QString(79, u'x') + u'…');
    QCOMPARE(cleanLine(cut, 80), cut);
    // No space before the mark.
    QCOMPARE(cleanLine(u"one two three"_s, 5), u"one…"_s);
}

void TextTest::neverCutsACharacterInHalf()
{
    const QString wide = u"😀😀😀"_s; // each takes two places in a QString
    QCOMPARE(cleanLine(wide, 3), wide);
    QCOMPARE(cleanLine(wide, 2), u"😀…"_s);
    QCOMPARE(cleanName(wide, 2), u"😀😀"_s);
    // A folder or an ID with a hidden character is another one without it.
    QCOMPARE(cleanName(u"a\u00adb"_s, 9), u"a\u00adb"_s);
}

void TextTest::cleansSummaries_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<QString>("expected");
    QTest::newRow("one line") << u"  The cart\tworks. "_s << u"The cart works."_s;
    QTest::newRow("lines") << u"The cart works.\r\n\n  Tests  next.\n"_s
                           << u"The cart works.\nTests next."_s;
    QTest::newRow("bullets") << u"It works:\n- cart\n  * form\n• page"_s
                             << u"It works:\n• cart\n• form\n• page"_s;
    QTest::newRow("no bullets") << u"-5 degrees\n--all\n*new*"_s << u"-5 degrees\n--all\n*new*"_s;
    QTest::newRow("empty bullets") << u"-\n* \nIt works\n•"_s << u"It works"_s;
    QTest::newRow("a block") << u"```text\nIt works\n- cart\n```"_s << u"It works\n• cart"_s;
    QTest::newRow("nothing") << u" \n\n"_s << QString();
    QTest::newRow("hidden") << u"\u200b- cart\n\u202e\nIt\u2060 works"_s << u"• cart\nIt works"_s;
}

void TextTest::cleansSummaries()
{
    QFETCH(const QString, text);
    QFETCH(const QString, expected);
    QCOMPARE(cleanSummary(text), expected);
    QCOMPARE(cleanSummary(cleanSummary(text)), expected);
}

void TextTest::cutsLongSummaries()
{
    QString lines = u"Many"_s;
    for (int i = 1; i < kMaxSummaryLines; ++i)
        lines += u"\n• %1"_s.arg(i);
    QCOMPARE(cleanSummary(lines), lines);
    const QString fewer = cleanSummary(lines + u"\n- one more\n- and another"_s);
    QCOMPARE(fewer, lines + u" …"_s);
    QCOMPARE(cleanSummary(fewer), fewer);

    const QString shorter = cleanSummary(u"Long\n- "_s + QString(2 * kMaxSummary, u'x'));
    QCOMPARE(shorter.size(), kMaxSummary);
    QVERIFY(shorter.startsWith(u"Long\n• x"_s) && shorter.endsWith(u'…'));
    QCOMPARE(cleanSummary(shorter), shorter);
}

void TextTest::readsPullRequests_data()
{
    QTest::addColumn<QString>("url");
    QTest::addColumn<QString>("repo");
    QTest::addColumn<int>("number");
    QTest::newRow("github") << u"https://github.com/example/shop/pull/42"_s
                            << u"github.com/example/shop"_s << 42;
    QTest::newRow("host in capitals")
        << u"https://GitHub.com/Example/Shop/pull/1"_s << u"github.com/Example/Shop"_s << 1;
    QTest::newRow("gitlab") << u"https://gitlab.com/example/tools/cli/-/merge_requests/7"_s
                            << u"gitlab.com/example/tools/cli"_s << 7;
    QTest::newRow("own server") << u"http://git.example.test:8080/a/b/-/merge_requests/3"_s
                                << u"git.example.test:8080/a/b"_s << 3;
}

void TextTest::readsPullRequests()
{
    QFETCH(const QString, url);
    const auto parsed = PullRequestUrl::parse(url);
    QVERIFY(parsed);
    QCOMPARE(parsed->url, url);
    QTEST(parsed->repo, "repo");
    QTEST(parsed->number, "number");
}

// Beside those of tests/cases/link.json.
void TextTest::refusesOtherAddresses_data()
{
    QTest::addColumn<QString>("url");
    QTest::newRow("the folder above") << u"https://github.com/../shop/pull/1"_s;
    QTest::newRow("only a project") << u"https://gitlab.com/shop/-/merge_requests/1"_s;
    QTest::newRow("very long") << u"https://github.com/example/%1/pull/1"_s.arg(QString(600, u'x'));
}

void TextTest::refusesOtherAddresses()
{
    QFETCH(const QString, url);
    QVERIFY(!PullRequestUrl::parse(url));
}

QTEST_GUILESS_MAIN(TextTest)
#include "tst_text.moc"
