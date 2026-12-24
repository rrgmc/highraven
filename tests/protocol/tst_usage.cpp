#include "protocol/Usage.h"

#include <QJsonArray>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;

namespace
{

Time at(const char *text)
{
    return timeFromText(QString::fromLatin1(text));
}

QJsonObject limit(const QJsonObject &more = {})
{
    QJsonObject json{{"minutes"_L1, 300}, {"used"_L1, 12}};
    for (auto it = more.begin(); it != more.end(); ++it) {
        if (it->isNull())
            json.remove(it.key());
        else
            json.insert(it.key(), *it);
    }
    return json;
}

QJsonObject reading(const QJsonObject &more = {})
{
    QJsonObject json{{"agent"_L1, "claude"_L1},
                     {"account_id"_L1, "0a1b"_L1},
                     {"account_place"_L1, "~/.claude-work"_L1},
                     {"taken_at"_L1, "2026-12-24T10:30:00.000Z"_L1},
                     {"limits"_L1, QJsonArray{limit()}}};
    for (auto it = more.begin(); it != more.end(); ++it) {
        if (it->isNull())
            json.remove(it.key());
        else
            json.insert(it.key(), *it);
    }
    return json;
}

} // namespace

class UsageTest : public QObject
{
    Q_OBJECT

private slots:
    void goesThroughJson()
    {
        const QJsonObject json = reading(
            {{"limits"_L1,
              QJsonArray{limit({{"used"_L1, 0}}),
                         limit({{"minutes"_L1, 10080},
                                {"scope"_L1, "Fable"_L1},
                                {"resets_at"_L1, "2027-01-02T15:00:00.000Z"_L1}}),
                         limit({{"minutes"_L1, QJsonValue()},
                                {"name"_L1, "Current season"_L1},
                                {"used"_L1, QJsonValue()}})}}});
        QString error;
        const auto read = UsageReading::checked(json, error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->toJson(), json);
        QCOMPARE(UsageReading::fromJson(json), *read);
        QCOMPARE(read->limits.at(0).used, std::optional(0)); // nothing used is not unknown
        QCOMPARE(read->limits.at(2).used, std::nullopt);
        QCOMPARE(read->limits.at(2).name, u"Current season"_s);
    }

    void saysWhyThereAreNoLimits_data()
    {
        using enum UsageReading::Trouble;
        QTest::addColumn<QString>("word");
        QTest::addColumn<UsageReading::Trouble>("trouble");
        QTest::newRow("no plan") << u"no_plan"_s << NoPlan;
        QTest::newRow("unreadable") << u"unreadable"_s << Unreadable;
        QTest::newRow("no answer") << u"no_answer"_s << NoAnswer;
        QTest::newRow("of a newer watcher") << u"on_holiday"_s << NoAnswer;
    }
    void saysWhyThereAreNoLimits()
    {
        QFETCH(QString, word);
        QFETCH(UsageReading::Trouble, trouble);
        const QJsonObject json = reading({{"trouble"_L1, word}, {"limits"_L1, QJsonValue()}});
        QString error;
        const auto read = UsageReading::checked(json, error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->trouble, trouble);
        QCOMPARE(UsageReading::fromJson(read->toJson()), *read);
    }

    void refusesAMistake_data()
    {
        QTest::addColumn<QJsonObject>("json");
        const auto withLimit = [](const QJsonObject &more) {
            return reading({{"limits"_L1, QJsonArray{limit(more)}}});
        };
        QJsonArray many;
        for (int i = 0; i <= UsageReading::kMostLimits; ++i)
            many.append(limit());
        QTest::newRow("no agent") << reading({{"agent"_L1, QJsonValue()}});
        QTest::newRow("no account") << reading({{"account_id"_L1, ""_L1}});
        QTest::newRow("no time") << reading({{"taken_at"_L1, "today"_L1}});
        QTest::newRow("no limits") << reading({{"limits"_L1, QJsonArray()}});
        QTest::newRow("too many limits") << reading({{"limits"_L1, many}});
        QTest::newRow("neither length nor name") << withLimit({{"minutes"_L1, QJsonValue()}});
        QTest::newRow("no length") << withLimit({{"minutes"_L1, 0}});
        QTest::newRow("too long") << withLimit({{"minutes"_L1, UsageLimit::kMostMinutes + 1}});
        QTest::newRow("over 100") << withLimit({{"used"_L1, 101}});
        QTest::newRow("below 0") << withLimit({{"used"_L1, -1}});
        QTest::newRow("not whole") << withLimit({{"used"_L1, 1.5}});
        QTest::newRow("a text") << withLimit({{"used"_L1, "12"_L1}});
        QTest::newRow("reset at no time") << withLimit({{"resets_at"_L1, "soon"_L1}});
        QTest::newRow("scope too long")
            << withLimit({{"scope"_L1, QString(UsageLimit::kMostText + 1, u'x')}});
        QTest::newRow("scope no text") << withLimit({{"scope"_L1, 7}});
    }
    void refusesAMistake()
    {
        QFETCH(QJsonObject, json);
        QString error;
        QVERIFY(!UsageReading::checked(json, error));
        QVERIFY(!error.isEmpty());
    }

    void takesWhatItDoesNotKnow()
    {
        QString error;
        QVERIFY(UsageReading::checked(reading({{"mood"_L1, "good"_L1}}), error));
        // Of a newer collector: what can be used is.
        const auto read = UsageReading::fromJson(
            reading({{"limits"_L1, QJsonArray{limit({{"used"_L1, "much"_L1}}), limit()}}}));
        QCOMPARE(read.limits.size(), 1);
        QCOMPARE(UsageReading::fromJson(reading({{"limits"_L1, QJsonArray()}})).trouble,
                 UsageReading::Trouble::NoAnswer);
    }

    void neverShowsTheTimeBefore_data()
    {
        QTest::addColumn<QJsonObject>("json");
        QTest::addColumn<QString>("now");
        QTest::addColumn<UsageLimit::Shown>("shown");
        using enum UsageLimit::Shown;
        const QJsonObject ends = limit({{"resets_at"_L1, "2026-12-24T14:00:00.000Z"_L1}});
        const QJsonObject unread =
            limit({{"resets_at"_L1, "2026-12-24T14:00:00.000Z"_L1}, {"used"_L1, QJsonValue()}});
        QTest::newRow("before") << ends << u"2026-12-24T13:59:59.999Z"_s << Used;
        QTest::newRow("at that time") << ends << u"2026-12-24T14:00:00Z"_s << StartedAgain;
        QTest::newRow("after") << ends << u"2026-12-25T14:00:00Z"_s << StartedAgain;
        QTest::newRow("no time") << limit() << u"2027-12-25T14:00:00Z"_s << Used;
        QTest::newRow("not read") << unread << u"2026-12-24T13:00:00Z"_s << Unknown;
        QTest::newRow("not read, after") << unread << u"2026-12-24T15:00:00Z"_s << StartedAgain;
    }
    void neverShowsTheTimeBefore()
    {
        QFETCH(QJsonObject, json);
        QFETCH(QString, now);
        QFETCH(UsageLimit::Shown, shown);
        QString error;
        const auto read = UsageReading::checked(reading({{"limits"_L1, QJsonArray{json}}}), error);
        QVERIFY2(read, qPrintable(error));
        QCOMPARE(read->limits.first().shownAt(timeFromText(now)), shown);
    }

    void isOldAfterHalfAnHour()
    {
        const UsageReading read = UsageReading::fromJson(reading());
        QVERIFY(!read.isOldAt(at("2026-12-24T11:00:00Z")));
        QVERIFY(read.isOldAt(at("2026-12-24T11:00:01Z")));
        QVERIFY(!read.isOldAt(at("2026-12-24T10:00:00Z"))); // another computer's clock
    }
};

QTEST_GUILESS_MAIN(UsageTest)
#include "tst_usage.moc"
