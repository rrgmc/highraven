// What the agents' programs answer about a plan, with invented numbers.
#include "watcher/AntigravityUsage.h"
#include "watcher/ClaudeUsage.h"
#include "watcher/CodexUsage.h"

#include <QJsonDocument>
#include <QTest>

using namespace highraven;
using namespace Qt::StringLiterals;
using Trouble = UsageReading::Trouble;

namespace
{

Time at(const QString &text)
{
    return timeFromText(text);
}

const QString kNow = u"2026-12-30T10:30:00Z"_s;

QByteArray claudeSays(const QString &text)
{
    return QJsonDocument(QJsonObject{{"type"_L1, "result"_L1},
                                     {"local_command"_L1, "usage"_L1},
                                     {"num_turns"_L1, 0},
                                     {"result"_L1, text}})
        .toJson();
}

QJsonObject object(const QByteArray &json)
{
    return QJsonDocument::fromJson(json).object();
}

} // namespace

class UsageAnswersTest : public QObject
{
    Q_OBJECT

private slots:
    void claude()
    {
        const UsageAnswer answer = claudeUsageIn(
            claudeSays(u"You are using your subscription\n"
                       "\n"
                       "Current session: 0% used\n"
                       "Current week (all models): 40% used \u00B7 day 3 of 7 \u00B7 resets Jan 2 at "
                       "3pm (UTC)\n"
                       "Current week (Fable): 12% used \u00B7 resets Jan 2 at 11:30pm (UTC)\n"
                       "Current week (Sonnet only): 3% used \u00B7 resets Jan 2 at 3pm (UTC)\n"
                       "\n"
                       "What's contributing to your usage?\n"
                       "Current secret-skill: 90% used\n"_s),
            at(kNow));
        QCOMPARE(answer.trouble, Trouble::None);
        QCOMPARE(answer.why, QString());
        const QList<UsageLimit> expected{
            {.minutes = 300, .used = 0},
            {.minutes = 10080, .used = 40, .resetsAt = at(u"2027-01-02T15:00:00Z"_s)},
            {.minutes = 10080,
             .scope = u"Fable"_s,
             .used = 12,
             .resetsAt = at(u"2027-01-02T23:30:00Z"_s)},
            {.minutes = 10080,
             .scope = u"Sonnet"_s,
             .used = 3,
             .resetsAt = at(u"2027-01-02T15:00:00Z"_s)}};
        QCOMPARE(answer.limits, expected); // and nothing of what comes after them
    }

    void claudesTimes_data()
    {
        QTest::addColumn<QString>("line");
        QTest::addColumn<QString>("now");
        QTest::addColumn<QString>("expected"); // empty for none
        const QString week = u"Current week (all models): 40% used \u00B7 resets "_s;
        const QString session = u"Current session: 40% used \u00B7 resets "_s;
        QTest::newRow("as 2.1.353 wrote it")
            << week + u"Jan 2, 3pm (UTC)"_s << kNow << u"2027-01-02T15:00:00Z"_s;
        QTest::newRow("this year") << week + u"Dec 31 at 12am (UTC)"_s << kNow
                                   << u"2026-12-31T00:00:00Z"_s;
        QTest::newRow("another year") << week + u"Jan 2, 2027 at 3pm (UTC)"_s << kNow
                                      << u"2027-01-02T15:00:00Z"_s;
        QTest::newRow("another year, with minutes and a comma")
            << week + u"Jan 2, 2027, 3:30pm (UTC)"_s << kNow << u"2027-01-02T15:30:00Z"_s;
        QTest::newRow("noon") << week + u"Dec 31 at 12pm (UTC)"_s << kNow
                              << u"2026-12-31T12:00:00Z"_s;
        QTest::newRow("another zone") << week + u"Jan 2 at 3pm (Asia/Calcutta)"_s << kNow
                                      << u"2027-01-02T09:30:00Z"_s;
        QTest::newRow("no day") << session + u"2pm (UTC)"_s << kNow << u"2026-12-30T14:00:00Z"_s;
        QTest::newRow("no day, after midnight")
            << session + u"1:15am (UTC)"_s << u"2026-12-31T22:00:00Z"_s << u"2027-01-01T01:15:00Z"_s;
        // None of these is a time that the limit can have.
        QTest::newRow("too late for the limit") << week + u"Jan 12 at 3pm (UTC)"_s << kNow << u""_s;
        QTest::newRow("too late for five hours") << session + u"9pm (UTC)"_s << kNow << u""_s;
        QTest::newRow("over") << week + u"Dec 29 at 3pm (UTC)"_s << kNow << u""_s;
        QTest::newRow("the wrong year") << week + u"Jan 2, 2028 at 3pm (UTC)"_s << kNow << u""_s;
        QTest::newRow("no such day") << week + u"Feb 30 at 3pm (UTC)"_s << kNow << u""_s;
        QTest::newRow("no such zone") << week + u"Jan 2 at 3pm (Nowhere)"_s << kNow << u""_s;
        QTest::newRow("another form") << week + u"in 3 days"_s << kNow << u""_s;
    }
    void claudesTimes()
    {
        QFETCH(QString, line);
        QFETCH(QString, now);
        QFETCH(QString, expected);
        const UsageAnswer answer = claudeUsageIn(claudeSays(line), at(now));
        QCOMPARE(answer.trouble, Trouble::None);
        QCOMPARE(answer.limits.size(), 1);
        QCOMPARE(answer.limits.first().used, std::optional(40)); // which counts all the same
        QCOMPARE(answer.limits.first().resetsAt, expected.isEmpty() ? kNoTime : at(expected));
        QCOMPARE(answer.why.isEmpty(), !expected.isEmpty());
        QVERIFY(!answer.why.contains("Nowhere"_L1)); // it goes to the log
    }

    void claudesOtherLimits()
    {
        // One that is not known keeps the name that it has there.
        UsageAnswer answer =
            claudeUsageIn(claudeSays(u"Current month (extra): 7% used\n"_s), at(kNow));
        const QList<UsageLimit> month{
            {.name = u"Current month"_s, .scope = u"extra"_s, .used = 7}};
        QCOMPARE(answer.limits, month);
        QCOMPARE(answer.why, QString());

        // Unknown is not 0, and more than all is all.
        answer = claudeUsageIn(
            claudeSays(u"Current session: a lot\nCurrent week (all models): 104% used"_s), at(kNow));
        QCOMPARE(answer.limits.size(), 2);
        QCOMPARE(answer.limits.at(0).used, std::nullopt);
        QCOMPARE(answer.limits.at(1).used, std::optional(100));
        QVERIFY(!answer.why.isEmpty());
        QVERIFY(!answer.why.contains("a lot"_L1));
    }

    void claudesTroubles_data()
    {
        QTest::addColumn<QByteArray>("output");
        QTest::addColumn<UsageReading::Trouble>("trouble");
        QTest::newRow("nobody signed in")
            << claudeSays(u"Estimated cost: $0.00\nDuration: 0s"_s) << Trouble::NoPlan;
        QTest::newRow("another command")
            << QByteArray(R"({"result": "Current session: 3% used", "local_command": "cost"})")
            << Trouble::Unreadable;
        QTest::newRow("a reply of the model")
            << QByteArray(R"({"result": "Current session: 3% used"})") << Trouble::Unreadable;
        QTest::newRow("no JSON") << QByteArray("Current session: 3% used") << Trouble::Unreadable;
        QTest::newRow("nothing") << QByteArray() << Trouble::Unreadable;
        QTest::newRow("another wording")
            << claudeSays(u"This session: 3% used"_s) << Trouble::Unreadable;
        QTest::newRow("another form")
            << claudeSays(u"Current session 3% used"_s) << Trouble::Unreadable;
    }
    void claudesTroubles()
    {
        QFETCH(QByteArray, output);
        QFETCH(UsageReading::Trouble, trouble);
        const UsageAnswer answer = claudeUsageIn(output, at(kNow));
        QCOMPARE(answer.trouble, trouble);
        QVERIFY(answer.limits.isEmpty());
        QCOMPARE(answer.why.isEmpty(), trouble == Trouble::NoPlan);
    }

    void codex()
    {
        const UsageAnswer answer = codexUsageIn(object(R"({"rateLimits": {"limitId": "codex"},
            "rateLimitsByLimitId": {
              "codex": {"limitId": "codex", "limitName": null, "planType": "plus",
                "primary": {"usedPercent": 12, "windowDurationMins": 300, "resetsAt": 1798900000},
                "secondary": {"usedPercent": 40.6, "windowDurationMins": 10080, "resetsAt": null}},
              "codex_other": {"limitName": "Other-Model",
                "primary": {"usedPercent": 3, "windowDurationMins": null, "resetsAt": null},
                "secondary": null}}})"));
        const QList<UsageLimit> expected{
            {.minutes = 300, .used = 12, .resetsAt = Time(std::chrono::seconds(1798900000))},
            {.minutes = 10080, .used = 41},
            {.name = u"Primary"_s, .scope = u"Other-Model"_s, .used = 3}};
        QCOMPARE(answer.limits, expected);
        QCOMPARE(answer.why, QString());
    }

    void codexsTroubles()
    {
        // An older one has only the first.
        const UsageAnswer old = codexUsageIn(
            object(R"({"rateLimits": {"primary": {"windowDurationMins": 43200}}})"));
        const QList<UsageLimit> month{{.minutes = 43200}};
        QCOMPARE(old.limits, month);
        QVERIFY(!old.why.isEmpty());
        QCOMPARE(codexUsageIn(object(R"({"rateLimits": {"primary": null}})")).trouble,
                 Trouble::NoPlan);
        QCOMPARE(codexUsageIn(object(R"({"limits": []})")).trouble, Trouble::Unreadable);
    }

    void antigravity()
    {
        const UsageAnswer answer = antigravityUsageIn(R"({"status": "SUCCESS", "command": {
            "name": "usage", "data": {"groups": [
              {"name": "Gemini Models", "buckets": [
                {"window": "weekly", "remaining_fraction": 0.88, "reset_time": "2027-01-02T15:00:00Z"},
                {"window": "5h", "remaining_fraction": 1, "reset_time": "2026-12-30T15:30:00Z"}]},
              {"name": "Other models", "buckets": [
                {"window": "fortnight", "remaining_fraction": 0},
                {"window": "2d"}]}]}}})");
        const QList<UsageLimit> expected{
            {.minutes = 10080,
             .scope = u"Gemini Models"_s,
             .used = 12,
             .resetsAt = at(u"2027-01-02T15:00:00Z"_s)},
            // Its time is only that of the call.
            {.minutes = 300, .scope = u"Gemini Models"_s, .used = 0},
            {.name = u"fortnight"_s, .scope = u"Other models"_s, .used = 100},
            {.minutes = 2880, .scope = u"Other models"_s}};
        QCOMPARE(answer.limits, expected);
        QVERIFY(!answer.why.isEmpty()); // the last one does not say
    }

    void antigravitysTroubles()
    {
        QCOMPARE(antigravityUsageIn("not signed in").trouble, Trouble::Unreadable);
        QCOMPARE(antigravityUsageIn(R"({"command": {"name": "help", "data": {"groups": []}}})")
                     .trouble,
                 Trouble::Unreadable);
        QCOMPARE(antigravityUsageIn(R"({"command": {"name": "usage", "data": {"groups": []}}})")
                     .trouble,
                 Trouble::NoPlan);
    }
};

QTEST_GUILESS_MAIN(UsageAnswersTest)
#include "tst_usageanswers.moc"
