// The session layouts: their choices, how they are edited, and their file.
#include "support/Wait.h"
#include "ui/data/SessionLayouts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace highraven;

namespace
{

using Mark = SessionLook::Mark;

// Each choice with a value that Full does not have, by its key in the file.
std::vector<std::pair<QString, SessionLook>> eachChoice()
{
    return {{"state", {.state = Mark::Symbol}},
            {"status", {.status = Mark::Symbol}},
            {"title", {.title = SessionLook::Title::Below}},
            {"progress", {.progress = SessionLook::Progress::Hidden}},
            {"summary", {.summary = false}},
            {"repositories", {.repositories = SessionLook::Repositories::Hidden}},
            {"pulls", {.pulls = SessionLook::Pulls::Hidden}},
            {"context", {.context = SessionLook::Context::Hidden}},
            {"times", {.times = false}},
            {"highlight_latest", {.highlightsLatest = false}},
            {"stripes", {.stripes = true}}};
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

QStringList namesOf(const SessionLayoutSet &set)
{
    QStringList names;
    for (const SessionLayout &layout : set.layouts())
        names << layout.name;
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
        QCOMPARE(full.size(), qsizetype(eachChoice().size()));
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
        const QJsonObject newer{{"pulls", "problems"}, {"summary", false}, {"spacing", "wide"}};
        SessionLook look = SessionLook::fromJson(newer);
        QCOMPARE(look, (SessionLook{.summary = false}));
        look.times = false;
        QJsonObject written = look.toJson(newer);
        QCOMPARE(written.value("pulls").toString(), "problems");
        QCOMPARE(written.value("spacing").toString(), "wide");
        QCOMPARE(written.value("times"), QJsonValue(false));
        look.pulls = SessionLook::Pulls::Hidden;
        written = look.toJson(written);
        QCOMPARE(written.value("pulls").toString(), "hidden");
        QCOMPARE(written.value("spacing").toString(), "wide");
    }

    // Each switch that a list had, and what File > Settings had for every list.
    void switches()
    {
        using enum SessionLook::Title;
        const SessionLook full;
        const auto look = [&](const QJsonObject &settings, const SessionLook &inSettings = {}) {
            return lookOfSwitches(settings, inSettings);
        };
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
        QCOMPARE(look({{"times", false}}), (SessionLook{.times = false}));
        QCOMPARE(look({{"highlight_latest", false}}), (SessionLook{.highlightsLatest = false}));
        QCOMPARE(look({{"stripes", true}}), (SessionLook{.stripes = true}));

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
        QCOMPARE(namesOf(set), QStringList{"Full"});
        QCOMPARE(set.standard().id, "full");
        QCOMPARE(set.used("gone").id, "full");

        const QString calm = set.add("  Calm\n one ", {.summary = false});
        const QString copy = set.duplicate(calm);
        const QString own = set.duplicate("full");
        QCOMPARE(namesOf(set), (QStringList{"Full", "Calm one", "Calm one 2", "Full 2"}));
        QCOMPARE(set.find(copy)->look, (SessionLook{.summary = false}));
        QVERIFY(set.find("full")->isBuiltIn && !set.find(own)->isBuiltIn);

        set.setLook(copy, {.stripes = true});
        QCOMPARE(set.find(copy)->look, (SessionLook{.stripes = true}));
        QCOMPARE(set.find(calm)->look, (SessionLook{.summary = false}));
        set.rename(copy, "Calm one"); // taken
        QCOMPARE(set.find(copy)->name, "Calm one 2");
        set.rename(copy, " ");
        QCOMPARE(set.find(copy)->name, "Calm one 2");
        set.rename(copy, "Striped");
        QCOMPARE(set.find(copy)->name, "Striped");

        // The built-in one is as it is.
        set.rename("full", "Mine");
        set.setLook("full", {.stripes = true});
        set.remove("full");
        QCOMPARE(*set.find("full"), *SessionLayoutSet().find("full"));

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
        const QString first = set.withLook({.stripes = true}, "Work");
        QCOMPARE(set.withLook({.stripes = true}, "Other"), first);
        const QString second = set.withLook({.times = false}, "Work");
        QVERIFY(second != first);
        QCOMPARE(namesOf(set), (QStringList{"Full", "Work", "Work 2"}));
    }

    void takesWhatIsMissing()
    {
        SessionLayoutSet theirs;
        const QString work = theirs.add("Work", {.stripes = true});
        const QJsonObject exported = SessionLayoutSet::toExport(*theirs.find(work));

        SessionLayoutSet set;
        QCOMPARE(set.take(SessionLayoutSet::toExport(theirs.standard())), "full");
        QCOMPARE(set.take(exported), work); // the same ID, so that a second time finds it
        QCOMPARE(set.take(exported), work);
        QCOMPARE(namesOf(set), (QStringList{"Full", "Work"}));

        // It was changed here since: both stay.
        set.setLook(work, {.times = false});
        const QString other = set.take(exported);
        QVERIFY(other != work);
        QCOMPARE(set.find(other)->look, (SessionLook{.stripes = true}));
        QCOMPARE(set.find(work)->look, (SessionLook{.times = false}));
        QCOMPARE(set.take(exported), other);
        QCOMPARE(namesOf(set), (QStringList{"Full", "Work", "Work 2"}));

        // One that is built into a newer version, with a choice that is not known here.
        const QJsonObject newer{{"id", "calm"},
                                {"name", "Calm"},
                                {"built_in", true},
                                {"choices", QJsonObject{{"pulls", "problems"}}}};
        const QString calm = set.take(newer);
        QVERIFY(!calm.isEmpty() && calm != "calm" && calm != "full");
        QVERIFY(!set.find(calm)->isBuiltIn);
        QVERIFY(!SessionLayoutSet::toExport(*set.find(calm)).contains("built_in"));
        QCOMPARE(set.find(calm)->choices().value("pulls").toString(), "problems");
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
            work = set.add("Work", {.stripes = true});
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
        choices.insert("spacing", "wide");
        choices.insert("context", "from_80");
        layout.insert("choices", choices);
        layout.insert("later", 1);
        json.insert("layouts", QJsonArray{layout});
        json.insert("later", 2);
        write(path, QJsonDocument(json).toJson());

        SessionLayouts layouts;
        QVERIFY(layouts.load(path).isEmpty());
        QVERIFY(layouts.isConverted());
        QCOMPARE(layouts.set().standard().id, work);
        QCOMPARE(layouts.set().standard().look, (SessionLook{.stripes = true}));
        SessionLayoutSet set = layouts.set();
        set.setLook(work, {.times = false});
        QVERIFY(layouts.change(set));
        const QJsonObject written = jsonOf(contentOf(path));
        QCOMPARE(written.value("later").toInt(), 2);
        QCOMPARE(written.value("converted"), QJsonValue(true));
        layout = written.value("layouts").toArray().first().toObject();
        QCOMPARE(layout.value("later").toInt(), 1);
        choices = layout.value("choices").toObject();
        QCOMPARE(choices.value("spacing").toString(), "wide");
        QCOMPARE(choices.value("context").toString(), "from_80");
        QCOMPARE(choices.value("stripes"), QJsonValue(false));
        QCOMPARE(choices.value("times"), QJsonValue(false));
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
