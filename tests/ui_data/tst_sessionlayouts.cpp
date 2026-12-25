// The session layouts: their choices, how they are edited, and their file.
#include "support/Wait.h"
#include "ui/data/SessionLayouts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <algorithm>

using namespace highraven;

namespace
{

using Mark = SessionLook::Mark;

// Each choice with a value that Full does not have, by its key in the file.
std::vector<std::pair<QString, SessionLook>> eachChoice()
{
    using Field = SessionLook::Field;
    return {{"state", {.state = Mark::Symbol}},
            {"state", {.state = Mark::Hidden}},
            {"status", {.status = Mark::Symbol}},
            {"status", {.status = Mark::Hidden}},
            {"title", {.title = SessionLook::Title::Below}},
            {"project", {.project = Field::Always}},
            {"project", {.project = Field::Icon}},
            {"project", {.project = Field::Hidden}},
            {"account", {.account = Field::Always}},
            {"agent", {.agent = Field::Icon}},
            {"machine", {.machine = Field::Hidden}},
            {"pills", {.pills = SessionLook::Pills::Left}},
            {"progress", {.progress = SessionLook::Progress::Count}},
            {"progress", {.progress = SessionLook::Progress::Hidden}},
            {"summary", {.summary = false}},
            {"repositories", {.repositories = SessionLook::Repositories::AtMost}},
            {"repositories", {.repositories = SessionLook::Repositories::Hidden}},
            {"most_repositories", {.mostRepositories = 1}},
            {"pulls", {.pulls = SessionLook::Pulls::Problems}},
            {"pulls", {.pulls = SessionLook::Pulls::Hidden}},
            {"checks", {.checks = SessionLook::Checks::UnlessPassed}},
            {"checks", {.checks = SessionLook::Checks::Hidden}},
            {"context", {.context = SessionLook::Context::Number}},
            {"context", {.context = SessionLook::Context::From80}},
            {"context", {.context = SessionLook::Context::Hidden}},
            {"working_time", {.workingTime = true}},
            {"last_activity", {.lastActivity = false}},
            {"spacing", {.spacing = SessionLook::Spacing::Medium}},
            {"spacing", {.spacing = SessionLook::Spacing::Wide}},
            {"highlight_latest", {.highlightsLatest = false}},
            {"highlight_fades", {.highlightFades = false}},
            {"stripes", {.stripes = false}}};
}

QJsonObject jsonOf(const QByteArray &text)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(text, &error);
    Q_ASSERT(error.error == QJsonParseError::NoError);
    return document.object();
}

QByteArray contentOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void write(const QString &path, const QByteArray &content)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly) && file.write(content) == content.size());
}

// Of those that are not built in.
QStringList namesOf(const SessionLayoutSet &set)
{
    QStringList names;
    for (const SessionLayout &layout : set.layouts()) {
        if (!layout.isBuiltIn)
            names << layout.name;
    }
    return names;
}

} // namespace

class SessionLayoutsTest : public QObject
{
    Q_OBJECT

private slots:
    void everyChoiceIsSaved()
    {
        const QJsonObject full = SessionLook().toJson();
        QSet<QString> keys;
        for (const auto &choice : eachChoice())
            keys.insert(choice.first);
        QCOMPARE(full.size(), keys.size());
        QCOMPARE(SessionLook::fromJson({}), SessionLook());
        for (const auto &[key, look] : eachChoice()) {
            QVERIFY(look != SessionLook());
            const QJsonObject json = look.toJson();
            QCOMPARE(SessionLook::fromJson(json), look);
            QJsonObject expected = full;
            QVERIFY(expected.contains(key));
            expected.insert(key, json.value(key));
            QCOMPARE(json, expected);
            QVERIFY(json != full);
        }
    }

    // A choice that a newer version made shows as in Full, and stays until it is changed here.
    void keepsNewerChoices()
    {
        const QJsonObject newer{{"pulls", "mine"}, {"summary", false}, {"font", "large"}};
        SessionLook look = SessionLook::fromJson(newer);
        QCOMPARE(look, (SessionLook{.summary = false}));
        look.workingTime = true;
        QJsonObject written = look.toJson(newer);
        QCOMPARE(written.value("pulls").toString(), "mine");
        QCOMPARE(written.value("font").toString(), "large");
        QCOMPARE(written.value("working_time"), QJsonValue(true));
        look.pulls = SessionLook::Pulls::Hidden;
        written = look.toJson(written);
        QCOMPARE(written.value("pulls").toString(), "hidden");
        QCOMPARE(written.value("font").toString(), "large");
    }

    // The first files had one choice for the working time and the last activity.
    void readsBothTimes()
    {
        const SessionLook neither{.lastActivity = false};
        const QJsonObject old{{"times", false}, {"summary", true}};
        QCOMPARE(SessionLook::fromJson(old), neither);
        QCOMPARE(SessionLook::fromJson({{"times", true}}), (SessionLook{.workingTime = true}));
        // It goes with the first change, so that it never speaks against the new ones.
        const QJsonObject written = neither.toJson(old);
        QVERIFY(!written.contains("times"));
        QCOMPARE(written, neither.toJson());
        // The new ones say more.
        QCOMPARE(SessionLook::fromJson({{"times", false}, {"last_activity", true}}), SessionLook());

        const QTemporaryDir folder;
        const QString path = folder.filePath("layouts.json");
        write(path, "{\"version\": 1, \"default\": \"a\", \"layouts\": "
                    "[{\"id\": \"a\", \"name\": \"Quiet\", \"choices\": {\"times\": false}}]}");
        SessionLayouts layouts;
        QVERIFY(layouts.load(path).isEmpty());
        QCOMPARE(layouts.set().standard().look, neither);
        SessionLayoutSet set = layouts.set();
        QCOMPARE(set.withLook(neither, "Other"), "a");
    }

    // Any other number leaves the usual one.
    void limitsTheRepositories()
    {
        const auto most = [](const QJsonValue &number) {
            return SessionLook::fromJson({{"most_repositories", number}}).mostRepositories;
        };
        QCOMPARE(most(1), 1);
        QCOMPARE(most(SessionLook::kMostRepositories), SessionLook::kMostRepositories);
        for (const QJsonValue &wrong :
             {QJsonValue(0), QJsonValue(-2), QJsonValue(SessionLook::kMostRepositories + 1),
              QJsonValue("five"), QJsonValue(1.5)})
            QCOMPARE(most(wrong), SessionLook().mostRepositories);
    }

    // Each looks different. They keep their names, and cannot go.
    void builtIn()
    {
        const SessionLayoutSet set;
        QStringList ids;
        for (const SessionLayout &layout : set.layouts()) {
            QVERIFY(layout.isBuiltIn);
            QCOMPARE(std::ranges::count(set.layouts(), layout.look, &SessionLayout::look), 1);
            QCOMPARE(std::ranges::count(set.layouts(), layout.name, &SessionLayout::name), 1);
            SessionLayoutSet changed = set;
            changed.rename(layout.id, "Mine");
            changed.remove(layout.id);
            QCOMPARE(changed, set);
            ids << layout.id;
        }
        // They are in the settings of the lists, so they stay as they are.
        QCOMPARE(ids, (QStringList{"full", "compact", "calm", "pull_requests"}));
        QCOMPARE(set.find("full")->look, SessionLook());
        QCOMPARE(set.toJson().value("layouts").toArray().size(), 0);
        // The working time is a choice of one's own.
        QVERIFY(std::ranges::none_of(set.layouts(), [](const SessionLayout &layout) {
            return layout.look.workingTime || layout.look.project == SessionLook::Field::Always;
        }));
    }

    // One that is changed is saved, and can look again as it came.
    void changesABuiltInOne()
    {
        SessionLayoutSet set;
        const SessionLook original = set.find("calm")->look;
        SessionLook changed = original;
        changed.summary = false;
        set.setLook("calm", changed);
        QVERIFY(set.find("calm")->isChanged() && set.find("calm")->isBuiltIn);
        QVERIFY(!set.find("full")->isChanged());
        QCOMPARE(set.used("calm").look, changed);

        // Alone, as the others follow the version.
        const QJsonObject json = set.toJson();
        const QJsonArray saved = json.value("layouts").toArray();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().toObject().value("id").toString(), "calm");
        SessionLayoutSet read = SessionLayoutSet::fromJson(json);
        QCOMPARE(read.layouts().size(), set.layouts().size());
        QCOMPARE(read.find("calm")->look, changed);
        QCOMPARE(read.find("calm")->name, "Calm");
        QVERIFY(read.find("calm")->isBuiltIn && read.find("calm")->isChanged());

        // A copy is one's own, and stays as it is.
        const QString copy = read.duplicate("calm");
        read.reset(copy);
        QCOMPARE(read.find(copy)->look, changed);
        QVERIFY(!read.find(copy)->isChanged());
        read.reset("calm");
        QCOMPARE(read.find("calm")->look, original);
        QVERIFY(!read.find("calm")->isChanged());
        QCOMPARE(namesOf(read), QStringList{"Calm 2"});
        QCOMPARE(read.toJson().value("layouts").toArray().size(), 1);

        // Changed back by hand, it is as it came too.
        set.setLook("calm", original);
        QCOMPARE(set, SessionLayoutSet());

        // What a newer version chose for it stays.
        const QJsonObject newer{
            {"layouts",
             QJsonArray{QJsonObject{
                 {"id", "full"}, {"name", "Other"}, {"choices", QJsonObject{{"pulls", "mine"}}}}}}};
        const SessionLayoutSet kept = SessionLayoutSet::fromJson(newer);
        QCOMPARE(kept.find("full")->name, "Full");
        QVERIFY(kept.find("full")->isChanged());
        QCOMPARE(kept.toJson().value("layouts").toArray().first()["choices"]["pulls"], "mine");
        QCOMPARE(SessionLayoutSet::fromJson(kept.toJson()).toJson(), kept.toJson());
    }

    // With a dashboard comes a built-in one that was changed: here it is a layout of its own.
    void takesAChangedBuiltInOne()
    {
        SessionLayoutSet theirs;
        const QJsonObject asItCame = SessionLayoutSet::toExport(*theirs.find("full"));
        theirs.setLook("full", {.stripes = false});
        const QJsonObject changed = SessionLayoutSet::toExport(*theirs.find("full"));

        SessionLayoutSet set;
        const QString copy = set.take(changed);
        QVERIFY(copy != "full");
        QCOMPARE(set.find(copy)->name, "Full 2");
        QCOMPARE(set.find(copy)->look, (SessionLook{.stripes = false}));
        QVERIFY(!set.find("full")->isChanged() && !set.find(copy)->isBuiltIn);
        QCOMPARE(set.take(changed), copy); // once
        QVERIFY(!SessionLayoutSet::toExport(*set.find(copy)).contains("changed"));

        // Changed in the same way here, it is that one.
        SessionLayoutSet same;
        same.setLook("full", {.stripes = false});
        QCOMPARE(same.take(changed), "full");
        // Changed only here, theirs comes as a copy.
        const QString plain = same.take(asItCame);
        QVERIFY(plain != "full");
        QCOMPARE(same.find(plain)->look, SessionLook());

        // Another version can have other choices for one that nobody changed.
        QJsonObject other = asItCame;
        other.insert("choices", QJsonObject{{"stripes", false}});
        QCOMPARE(set.take(other), "full");
    }

    // A file from before a built-in layout had that name.
    void ownLayoutNamedLikeABuiltInOne()
    {
        const QJsonObject json{
            {"default", "mine"},
            {"layouts",
             QJsonArray{QJsonObject{
                 {"id", "mine"}, {"name", "Calm"}, {"choices", QJsonObject{{"stripes", false}}}}}}};
        SessionLayoutSet set = SessionLayoutSet::fromJson(json);
        QCOMPARE(namesOf(set), QStringList{"Calm 2"});
        QCOMPARE(set.standard().id, "mine"); // the lists still find it
        QCOMPARE(set.standard().look, (SessionLook{.stripes = false}));
        QCOMPARE(namesOf(SessionLayoutSet::fromJson(set.toJson())), QStringList{"Calm 2"});

        // One that comes with a dashboard, too.
        const QJsonObject theirs{
            {"id", "theirs"}, {"name", "Compact"}, {"choices", QJsonObject{{"stripes", false}}}};
        QCOMPARE(set.find(set.take(theirs))->name, "Compact 2");
        // Unless it has the choices of the built-in one.
        QJsonObject same = theirs;
        same.insert("id", "same");
        same.insert("choices", set.find("compact")->choices());
        QCOMPARE(set.take(same), "compact");
        // A list of an older version that looks like a built-in one gets that.
        QCOMPARE(set.withLook(set.find("calm")->look, "Work"), "calm");
    }

    // Each switch that a list had, and what File > Settings had for every list.
    void switches()
    {
        using enum SessionLook::Title;
        const SessionLook full;
        const auto look = [&](const QJsonObject &settings, const SessionLook &inSettings = {}) {
            QJsonObject striped = settings;
            if (!striped.contains("stripes"))
                striped.insert("stripes", true); // as in Full
            return lookOfSwitches(striped, inSettings);
        };
        QVERIFY(!lookOfSwitches({}, {}).stripes); // there were none unless the list said so
        QCOMPARE(look({}), full);
        QCOMPARE(look({{"tasks", false}}),
                 (SessionLook{.progress = SessionLook::Progress::Hidden}));
        QCOMPARE(look({{"summaries", false}}), (SessionLook{.summary = false}));
        const SessionLook noPulls{.pulls = SessionLook::Pulls::Hidden};
        QCOMPARE(look({{"pulls", false}}), noPulls);
        const SessionLook onlyPulls{.repositories = SessionLook::Repositories::Hidden};
        QCOMPARE(look({{"repositories", false}, {"pulls", true}}), onlyPulls);
        // Before the switch for them there were none without the repositories.
        SessionLook neither = onlyPulls;
        neither.pulls = SessionLook::Pulls::Hidden;
        QCOMPARE(look({{"repositories", false}}), neither);
        QCOMPARE(look({{"context", false}}),
                 (SessionLook{.context = SessionLook::Context::Hidden}));
        QCOMPARE(look({{"times", false}}), (SessionLook{.lastActivity = false}));
        QCOMPARE(look({{"times", true}}), (SessionLook{.workingTime = true}));
        QCOMPARE(look({{"highlight_latest", false}}), (SessionLook{.highlightsLatest = false}));
        QCOMPARE(look({{"stripes", false}}), (SessionLook{.stripes = false}));

        // As in Settings, unless the list says it.
        const SessionLook inSettings{.state = Mark::Symbol, .status = Mark::Symbol, .title = Below};
        QCOMPARE(look({}, inSettings), inSettings);
        for (const bool isOn : {false, true}) {
            const Mark mark = isOn ? Mark::Symbol : Mark::Label;
            for (const SessionLook &all : {SessionLook(), inSettings}) {
                SessionLook expected = all;
                expected.state = mark;
                QCOMPARE(look({{"state_as_circle", isOn}}, all), expected);
                expected = all;
                expected.status = mark;
                QCOMPARE(look({{"status_as_square", isOn}}, all), expected);
                expected = all;
                expected.title = isOn ? Below : Beside;
                QCOMPARE(look({{"title_below", isOn}}, all), expected);
            }
        }
    }

    void editing()
    {
        SessionLayoutSet set;
        QCOMPARE(namesOf(set), QStringList());
        QCOMPARE(set.standard().id, "full");
        QCOMPARE(set.used("gone").id, "full");

        const QString calm = set.add("  Quiet\n one ", {.summary = false});
        const QString copy = set.duplicate(calm);
        const QString own = set.duplicate("full");
        QCOMPARE(namesOf(set), (QStringList{"Quiet one", "Quiet one 2", "Full 2"}));
        QCOMPARE(set.find(copy)->look, (SessionLook{.summary = false}));
        QVERIFY(set.find("full")->isBuiltIn && !set.find(own)->isBuiltIn);

        set.setLook(copy, {.stripes = false});
        QCOMPARE(set.find(copy)->look, (SessionLook{.stripes = false}));
        QCOMPARE(set.find(calm)->look, (SessionLook{.summary = false}));
        set.rename(copy, "Quiet one"); // taken
        QCOMPARE(set.find(copy)->name, "Quiet one 2");
        set.rename(copy, " ");
        QCOMPARE(set.find(copy)->name, "Quiet one 2");
        set.rename(copy, "Striped");
        QCOMPARE(set.find(copy)->name, "Striped");

        set.setDefault("gone");
        QCOMPARE(set.standard().id, "full");
        set.setDefault(copy);
        QCOMPARE(set.used({}).id, copy);
        QCOMPARE(set.used(calm).id, calm);
        set.remove(copy); // a list that had it follows the default
        QCOMPARE(set.standard().id, "full");
        QCOMPARE(set.used(copy).id, "full");
    }

    void equalLooksShareALayout()
    {
        SessionLayoutSet set;
        QCOMPARE(set.withLook({}, "Work"), "full");
        const QString first = set.withLook({.stripes = false}, "Work");
        QCOMPARE(set.withLook({.stripes = false}, "Other"), first);
        const QString second = set.withLook({.workingTime = true}, "Work");
        QVERIFY(second != first);
        QCOMPARE(namesOf(set), (QStringList{"Work", "Work 2"}));
    }

    void takesWhatIsMissing()
    {
        SessionLayoutSet theirs;
        const QString work = theirs.add("Work", {.stripes = false});
        const QJsonObject exported = SessionLayoutSet::toExport(*theirs.find(work));

        SessionLayoutSet set;
        QCOMPARE(set.take(SessionLayoutSet::toExport(theirs.standard())), "full");
        QCOMPARE(set.take(exported), work); // the same ID, so that a second time finds it
        QCOMPARE(set.take(exported), work);
        QCOMPARE(namesOf(set), QStringList{"Work"});

        // It was changed here since: both stay.
        set.setLook(work, {.workingTime = true});
        const QString other = set.take(exported);
        QVERIFY(other != work);
        QCOMPARE(set.find(other)->look, (SessionLook{.stripes = false}));
        QCOMPARE(set.find(work)->look, (SessionLook{.workingTime = true}));
        QCOMPARE(set.take(exported), other);
        QCOMPARE(namesOf(set), (QStringList{"Work", "Work 2"}));

        // One that is built into a newer version, with a choice that is not known here.
        const QJsonObject newer{{"id", "loud"},
                                {"name", "Loud"},
                                {"built_in", true},
                                {"choices", QJsonObject{{"pulls", "mine"}}}};
        const QString loud = set.take(newer);
        QVERIFY(!loud.isEmpty() && loud != "loud" && loud != "full");
        QVERIFY(!set.find(loud)->isBuiltIn);
        QVERIFY(!SessionLayoutSet::toExport(*set.find(loud)).contains("built_in"));
        QCOMPARE(set.find(loud)->choices().value("pulls").toString(), "mine");
        QVERIFY(set.take({{"name", "No ID"}}).isEmpty());
    }

    // What is in the file comes back, also what a newer version put there.
    void theFile()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath("ui/layouts.json");
        QString work;
        {
            SessionLayouts layouts;
            QVERIFY(layouts.load(path).isEmpty());
            QVERIFY(!layouts.isConverted());
            QVERIFY(!QFile::exists(path));
            const QSignalSpy changed(&layouts, &SessionLayouts::changed);
            SessionLayoutSet set = layouts.set();
            work = set.add("Work", {.stripes = false});
            set.setDefault(work);
            QVERIFY(layouts.change(set));
            QVERIFY(layouts.change(set)); // the same
            QCOMPARE(changed.count(), 1);
            layouts.setConverted();
        }
        QJsonObject json = jsonOf(contentOf(path));
        QCOMPARE(json.value("version").toInt(), 1);
        QCOMPARE(json.value("layouts").toArray().size(), 1); // not the built-in one
        QJsonObject layout = json.value("layouts").toArray().first().toObject();
        QJsonObject choices = layout.value("choices").toObject();
        choices.insert("font", "large");
        choices.insert("context", "from_50");
        layout.insert("choices", choices);
        layout.insert("later", 1);
        json.insert("layouts", QJsonArray{layout});
        json.insert("later", 2);
        write(path, QJsonDocument(json).toJson());

        SessionLayouts layouts;
        QVERIFY(layouts.load(path).isEmpty());
        QVERIFY(layouts.isConverted());
        QCOMPARE(layouts.set().standard().id, work);
        QCOMPARE(layouts.set().standard().look, (SessionLook{.stripes = false}));
        SessionLayoutSet set = layouts.set();
        set.setLook(work, {.workingTime = true});
        QVERIFY(layouts.change(set));
        const QJsonObject written = jsonOf(contentOf(path));
        QCOMPARE(written.value("later").toInt(), 2);
        QCOMPARE(written.value("converted"), QJsonValue(true));
        layout = written.value("layouts").toArray().first().toObject();
        QCOMPARE(layout.value("later").toInt(), 1);
        choices = layout.value("choices").toObject();
        QCOMPARE(choices.value("font").toString(), "large");
        QCOMPARE(choices.value("context").toString(), "from_50");
        QCOMPARE(choices.value("stripes"), QJsonValue(true));
        QCOMPARE(choices.value("working_time"), QJsonValue(true));
    }

    void leavesAFileAloneThatItCannotUse_data()
    {
        QTest::addColumn<QByteArray>("content");
        QTest::newRow("not JSON") << QByteArray("not json");
        QTest::newRow("newer") << QByteArray(R"({"version": 2, "layouts": []})");
    }
    void leavesAFileAloneThatItCannotUse()
    {
        QFETCH(const QByteArray, content);
        const QTemporaryDir folder;
        const QString path = folder.filePath("layouts.json");
        write(path, content);
        SessionLayouts layouts;
        QVERIFY(!layouts.load(path).isEmpty());
        QCOMPARE(layouts.set(), SessionLayoutSet());
        const QSignalSpy failed(&layouts, &SessionLayouts::failed);
        SessionLayoutSet set;
        set.add("Work", {});
        QVERIFY(!layouts.change(set)); // it counts until the end of the program
        QCOMPARE(layouts.set(), set);
        QCOMPARE(failed.count(), 1);
        QCOMPARE(contentOf(path), content);
    }
};

QTEST_GUILESS_MAIN(SessionLayoutsTest)
#include "tst_sessionlayouts.moc"
