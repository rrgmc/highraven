// The cases that the phone apps share (tests/cases/README.md): reading a session, its status and
// what depends on me, its list of tasks, and the links that may be opened.
#include "protocol/Activity.h"
#include "protocol/PullRequestUrl.h"
#include "protocol/Session.h"
#include "support/SharedCases.h"

#include <QJsonArray>
#include <QTest>

using namespace highraven;
using namespace highraven::testing;
using namespace Qt::StringLiterals;

namespace
{

Session sessionOf(const QJsonObject &input)
{
    return Session::fromJson(input.value("session"_L1).toObject());
}

bool opens(const QString &kind, const QString &link)
{
    const auto isKept = [&](QString OpenLinks::*field) {
        return OpenLinks::fromJson({{kind, link}}).*field == link && !link.isEmpty();
    };
    if (kind == "web"_L1)
        return isKept(&OpenLinks::web);
    if (kind == "app"_L1)
        return isKept(&OpenLinks::app);
    if (kind == "local"_L1)
        return isKept(&OpenLinks::local);
    if (kind == "pull_request"_L1)
        return PullRequestUrl::parse(link).has_value();
    return isTagPage(link);
}

} // namespace

class ProtocolCasesTest : public QObject
{
    Q_OBJECT

private slots:
    void readsASession_data() { addSharedCases(u"session.json"_s, {u"session"_s}); }
    // What is expected names only the fields that the case is about.
    void readsASession()
    {
        const QJsonObject read = sessionOf(caseInput()).toJson();
        const QStringList keys = caseExpected().toObject().keys();
        QVERIFY(!keys.isEmpty());
        QJsonObject named;
        for (const QString &key : keys)
            named.insert(key, read.contains(key) ? read.value(key) : QJsonValue());
        COMPARE_WITH_CASE(named);
    }

    void knowsWhoseMoveItIs_data() { addSharedCases(u"status.json"_s, {u"session"_s}); }
    void knowsWhoseMoveItIs()
    {
        const Session session = sessionOf(caseInput());
        QJsonObject said{{"status"_L1, session.status.toJson()},
                         {"depends_on_me"_L1, dependsOnMe(session)}};
        if (session.statusAfterWork)
            said.insert("status_after_work"_L1, session.statusAfterWork->toJson());
        COMPARE_WITH_CASE(said);
    }

    // Those of the levels, which the phones do not run yet.
    void knowsWhatALevelLeavesOut_data()
    {
        addSharedCases(u"attention/status.json"_s, {u"session"_s});
    }
    void knowsWhatALevelLeavesOut() { knowsWhoseMoveItIs(); }

    void followsTheTasks_data() { addSharedCases(u"tasks.json"_s, {u"session"_s, u"now"_s}); }
    void followsTheTasks()
    {
        const Session session = sessionOf(caseInput());
        const Time now = timeFromText(caseInput().value("now"_L1).toString());
        QVERIFY(isSet(now));
        const Task *current = currentTask(session.tasks);
        const auto left = session.timeLeft(now);
        COMPARE_WITH_CASE(
            (QJsonObject{{"completed"_L1, completedTasks(session.tasks)},
                         {"current"_L1, current ? QJsonValue(current->text) : QJsonValue()},
                         {"may_be_out_of_date"_L1, session.tasksMayBeOutOfDate()},
                         {"left_ms"_L1, left ? QJsonValue(qint64(left->count())) : QJsonValue()}}));
    }

    void saysWhenTheNextOneComes_data()
    {
        addSharedCases(u"schedules.json"_s, {u"session"_s, u"now"_s});
    }
    void saysWhenTheNextOneComes()
    {
        const Time now = timeFromText(caseInput().value("now"_L1).toString());
        QVERIFY(isSet(now));
        const Session session = sessionOf(caseInput());
        const auto time = [](std::optional<Time> at) {
            return at ? QJsonValue(timeToText(*at)) : QJsonValue();
        };
        const auto toJson = [&](const std::optional<ReportSchedule> &its) {
            return its ? QJsonValue(
                             QJsonObject{{"due"_L1, time(its->due)}, {"ends"_L1, time(its->ends)}})
                       : QJsonValue();
        };
        const QJsonObject both{{"progress"_L1, toJson(session.progressSchedule(now))},
                               {"summary"_L1, toJson(session.summarySchedule(now))}};
        COMPARE_WITH_CASE(both);
    }

    void saysWhatHappenedSince_data()
    {
        addSharedCases(u"since_look.json"_s, {u"entries"_s, u"forge"_s, u"look"_s});
    }
    void saysWhatHappenedSince()
    {
        QList<Activity> entries;
        for (const QJsonValue &entry : caseInput().value("entries"_L1).toArray())
            entries.append(Activity::fromJson(entry.toObject()));
        QList<RepoStatus> forge;
        for (const QJsonValue &repo : caseInput().value("forge"_L1).toArray())
            forge.append(RepoStatus::fromJson(repo.toObject()));
        QJsonArray found;
        const Time look = timeFromText(caseInput().value("look"_L1).toString());
        for (const Activity &entry : sinceLook(entries, forge, look)) {
            QJsonObject json{{"kind"_L1, toText(entry.kind)}};
            if (entry.kind == ActivityKind::Steps)
                json.insert("steps"_L1, QJsonArray::fromStringList(entry.steps));
            if (entry.kind == ActivityKind::Pull) {
                json.insert("pull"_L1, entry.pull);
                json.insert("merged"_L1, entry.isMerged);
            }
            if (entry.kind == ActivityKind::Need) {
                json.insert("question"_L1, entry.question);
                json.insert("reason"_L1, entry.reason);
            }
            if (entry.kind == ActivityKind::Summary)
                json.insert("summary"_L1, entry.summary);
            found.append(json);
        }
        COMPARE_WITH_CASE(found);
    }

    void showsTheProgress_data() { addSharedCases(u"progress.json"_s, {u"session"_s, u"now"_s}); }
    void showsTheProgress()
    {
        const Time now = timeFromText(caseInput().value("now"_L1).toString());
        QVERIFY(isSet(now));
        const auto shown = sessionOf(caseInput()).shownProgress(now);
        using Source = ShownProgress::Source;
        QJsonArray steps;
        if (shown) {
            for (const Task::Status step : shown->steps)
                steps.append(toText(step));
        }
        COMPARE_WITH_CASE(
            shown ? QJsonValue(QJsonObject{
                        {"source"_L1, shown->source == Source::Both     ? u"both"_s
                                      : shown->source == Source::Report ? u"report"_s
                                                                        : u"tasks"_s},
                        {"percent"_L1, shown->percent ? QJsonValue(*shown->percent) : QJsonValue()},
                        {"guess"_L1, shown->isGuess},
                        {"done"_L1, shown->done},
                        {"total"_L1, shown->total},
                        {"step"_L1, shown->step},
                        {"step_from"_L1, shown->isStepReported ? u"report"_s : u"tasks"_s},
                        {"steps"_L1, steps.isEmpty() ? QJsonValue() : QJsonValue(steps)},
                        {"old"_L1, shown->isOld},
                        {"at_least"_L1, shown->isLeftAtLeast},
                        {"left_s"_L1,
                         shown->left ? QJsonValue(qint64(shown->left->count())) : QJsonValue()}})
                  : QJsonValue());
    }

    void opensOnlyKnownLinks_data()
    {
        const QStringList link{u"link"_s};
        addSharedCases(u"link.json"_s, u"kind"_s,
                       {{u"web"_s, link},
                        {u"app"_s, link},
                        {u"local"_s, link},
                        {u"pull_request"_s, link},
                        {u"tag"_s, link}});
    }
    void opensOnlyKnownLinks()
    {
        const QJsonObject input = caseInput();
        COMPARE_WITH_CASE(
            opens(input.value("kind"_L1).toString(), input.value("link"_L1).toString()));
    }
};

QTEST_GUILESS_MAIN(ProtocolCasesTest)
#include "tst_protocolcases.moc"
