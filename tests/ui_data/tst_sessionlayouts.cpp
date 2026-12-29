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

using Status = SessionLook::Status;

// Each choice with a value that Full does not have, by its key in the file.
std::vector<std::pair<QString, SessionLook>> eachChoice()
{
    using Field = SessionLook::Field;
    using Branches = SessionLook::Branches;
    return {{"status", {.status = Status::Label}},
            {"status", {.status = Status::Symbol}},
            {"title", {.title = SessionLook::Title::Beside}},
            {"project", {.project = Field::Icon}},
            {"project", {.project = Field::Hidden}},
            {"account", {.account = Field::Hidden}},
            {"agent", {.agent = Field::Icon}},
            {"machine", {.machine = Field::Hidden}},
            {"pills", {.pills = SessionLook::Pills::Right}},
            {"progress", {.progress = SessionLook::Progress::Numbers}},
            {"progress", {.progress = SessionLook::Progress::Count}},
            {"progress", {.progress = SessionLook::Progress::Hidden}},
            {"wide_bars", {.wideBars = true}},
            {"branches", {.branches = Branches::UpTo1}},
            {"branches", {.branches = Branches::UpTo2}},
            {"branches", {.branches = Branches::UpTo3}},
            {"branches", {.branches = Branches::UpTo5}},
            {"branches", {.branches = Branches::Hidden}},
            {"pulls", {.pulls = SessionLook::Pulls::ChecksUnlessPassed}},
            {"pulls", {.pulls = SessionLook::Pulls::Problems}},
            {"pulls", {.pulls = SessionLook::Pulls::Summary}},
            {"pulls", {.pulls = SessionLook::Pulls::Hidden}},
            {"context", {.context = SessionLook::Context::From80}},
            {"context", {.context = SessionLook::Context::Hidden}},
            {"summary", {.summary = false}},
            {"last_activity", {.lastActivity = false}},
            {"working_time", {.workingTime = true}},
            {"equal_heights", {.equalHeights = true}}};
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

    // Up to version 1.14 there was a look for the state and one for the status, and a third place
    // for the title.
    void readsTheOldChoices_data()
    {
        using Title = SessionLook::Title;
        QTest::addColumn<QByteArray>("json");
        QTest::addColumn<SessionLook::Status>("status");
        QTest::addColumn<SessionLook::Title>("title");
        const auto row = [](const char *name, const QByteArray &json, Status status, Title title) {
            QTest::newRow(name) << json << status << title;
        };
        row("as in Full", R"({"state": "symbol", "status": "label", "title": "below_with_state"})",
            Status::SymbolAndLabel, Title::Below);
        row("pills at the right",
            R"({"state": "symbol", "status": "label", "title": "below_with_state",
                "pills": "right"})",
            Status::SymbolAndLabel, Title::Below);
        row("title beside", R"({"state": "symbol", "status": "label", "title": "beside"})",
            Status::SymbolAndLabel, Title::Beside);
        row("labels after the pills",
            R"({"state": "label", "status": "label", "title": "below_with_state",
                "pills": "left"})",
            Status::Label, Title::Below);
        // Nothing would be at the left of the first line.
        row("labels, pills at the right",
            R"({"state": "label", "status": "label", "title": "below_with_state",
                "pills": "right"})",
            Status::Label, Title::Beside);
        row("symbols, no pills",
            R"({"state": "symbol", "status": "symbol", "title": "below_with_state",
                "project": "hidden", "account": "hidden", "agent": "hidden",
                "machine": "hidden"})",
            Status::Symbol, Title::Beside);
        row("the state in words", R"({"state": "label", "status": "symbol", "title": "below"})",
            Status::Label, Title::Below);
        row("a hidden status", R"({"state": "symbol", "status": "hidden", "title": "beside"})",
            Status::Symbol, Title::Beside);
        row("a hidden state", R"({"state": "hidden", "status": "label", "title": "below"})",
            Status::Label, Title::Below);
        // Of the versions between 1.14 and the next.
        row("an old state beside a new choice",
            R"({"state": "label", "status": "symbol_and_label", "title": "below"})",
            Status::SymbolAndLabel, Title::Below);
        row("after the status",
            R"({"status": "label", "title": "below_with_status", "pills": "right"})", Status::Label,
            Title::Beside);
        row("circle after the status",
            R"({"status": "symbol_and_label", "title": "below_with_status", "pills": "right"})",
            Status::SymbolAndLabel, Title::Below);
    }

    void readsTheOldChoices()
    {
        QFETCH(const QByteArray, json);
        QFETCH(const SessionLook::Status, status);
        QFETCH(const SessionLook::Title, title);
        const QJsonObject stored = jsonOf(json);
        const SessionLook look = SessionLook::fromJson(stored);
        QCOMPARE(look.status, status);
        QCOMPARE(look.title, title);
        // It is written as it was read, also after another change.
        QVERIFY(!look.toJson(stored).contains("state"));
        QCOMPARE(SessionLook::fromJson(look.toJson(stored)), look);
        for (const Status other : {Status::Label, Status::Symbol, Status::SymbolAndLabel}) {
            SessionLook changed = look;
            changed.status = other;
            QCOMPARE(SessionLook::fromJson(changed.toJson(stored)), changed);
        }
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
        const SessionLook full = set.find("full")->look;
        QCOMPARE(full, SessionLook());
        QCOMPARE(full.status, Status::SymbolAndLabel);
        // Only Full has more than one line for every session.
        for (const SessionLayout &layout : set.layouts()) {
            const bool isFull = layout.id == "full";
            QCOMPARE(layout.look.title,
                     isFull ? SessionLook::Title::Below : SessionLook::Title::Beside);
            QCOMPARE(layout.look.pills,
                     isFull ? SessionLook::Pills::Left : SessionLook::Pills::Right);
        }
        QCOMPARE(set.toJson().value("layouts").toArray().size(), 0);
        // The working time is a choice of one's own.
        QVERIFY(std::ranges::none_of(
            set.layouts(), [](const SessionLayout &layout) { return layout.look.workingTime; }));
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
        theirs.setLook("full", {.lastActivity = false});
        const QJsonObject changed = SessionLayoutSet::toExport(*theirs.find("full"));

        SessionLayoutSet set;
        const QString copy = set.take(changed);
        QVERIFY(copy != "full");
        QCOMPARE(set.find(copy)->name, "Full 2");
        QCOMPARE(set.find(copy)->look, (SessionLook{.lastActivity = false}));
        QVERIFY(!set.find("full")->isChanged() && !set.find(copy)->isBuiltIn);
        QCOMPARE(set.take(changed), copy); // once
        QVERIFY(!SessionLayoutSet::toExport(*set.find(copy)).contains("changed"));

        // Changed in the same way here, it is that one.
        SessionLayoutSet same;
        same.setLook("full", {.lastActivity = false});
        QCOMPARE(same.take(changed), "full");
        // Changed only here, theirs comes as a copy.
        const QString plain = same.take(asItCame);
        QVERIFY(plain != "full");
        QCOMPARE(same.find(plain)->look, SessionLook());

        // Another version can have other choices for one that nobody changed.
        QJsonObject other = asItCame;
        other.insert("choices", QJsonObject{{"last_activity", false}});
        QCOMPARE(set.take(other), "full");
    }

    // A file from before a built-in layout had that name.
    void ownLayoutNamedLikeABuiltInOne()
    {
        const QJsonObject json{
            {"default", "mine"},
            {"layouts",
             QJsonArray{QJsonObject{{"id", "mine"},
                                    {"name", "Calm"},
                                    {"choices", QJsonObject{{"last_activity", false}}}}}}};
        SessionLayoutSet set = SessionLayoutSet::fromJson(json);
        QCOMPARE(namesOf(set), QStringList{"Calm 2"});
        QCOMPARE(set.standard().id, "mine"); // the lists still find it
        QCOMPARE(set.standard().look, (SessionLook{.lastActivity = false}));
        QCOMPARE(namesOf(SessionLayoutSet::fromJson(set.toJson())), QStringList{"Calm 2"});

        // One that comes with a dashboard, too.
        const QJsonObject theirs{{"id", "theirs"},
                                 {"name", "Compact"},
                                 {"choices", QJsonObject{{"last_activity", false}}}};
        QCOMPARE(set.find(set.take(theirs))->name, "Compact 2");
        // Unless it has the choices of the built-in one.
        QJsonObject same = theirs;
        same.insert("id", "same");
        same.insert("choices", set.find("compact")->choices());
        QCOMPARE(set.take(same), "compact");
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

        set.setLook(copy, {.lastActivity = false});
        QCOMPARE(set.find(copy)->look, (SessionLook{.lastActivity = false}));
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

    void takesWhatIsMissing()
    {
        SessionLayoutSet theirs;
        const QString work = theirs.add("Work", {.lastActivity = false});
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
        QCOMPARE(set.find(other)->look, (SessionLook{.lastActivity = false}));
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
            QVERIFY(!QFile::exists(path));
            const QSignalSpy changed(&layouts, &SessionLayouts::changed);
            SessionLayoutSet set = layouts.set();
            work = set.add("Work", {.lastActivity = false});
            set.setDefault(work);
            QVERIFY(layouts.change(set));
            QVERIFY(layouts.change(set)); // the same
            QCOMPARE(changed.count(), 1);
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
        QCOMPARE(layouts.set().standard().id, work);
        QCOMPARE(layouts.set().standard().look, (SessionLook{.lastActivity = false}));
        SessionLayoutSet set = layouts.set();
        set.setLook(work, {.workingTime = true});
        QVERIFY(layouts.change(set));
        const QJsonObject written = jsonOf(contentOf(path));
        QCOMPARE(written.value("later").toInt(), 2);
        layout = written.value("layouts").toArray().first().toObject();
        QCOMPARE(layout.value("later").toInt(), 1);
        choices = layout.value("choices").toObject();
        QCOMPARE(choices.value("font").toString(), "large");
        QCOMPARE(choices.value("context").toString(), "from_50");
        QCOMPARE(choices.value("last_activity"), QJsonValue(true));
        QCOMPARE(choices.value("working_time"), QJsonValue(true));
    }

    // How the rows look is beside the layouts, and no part of one that leaves this computer.
    void theRowsOfAllLists()
    {
        const QTemporaryDir folder;
        const QString path = folder.filePath("layouts.json");
        const RowsLook changed{.highlight = RowsLook::Highlight::Stays,
                               .spacing = RowsLook::Spacing::Wide,
                               .stripes = false,
                               .edges = false};
        {
            SessionLayouts layouts;
            QVERIFY(layouts.load(path).isEmpty());
            QCOMPARE(layouts.set().rows(), RowsLook());
            const QSignalSpy told(&layouts, &SessionLayouts::changed);
            SessionLayoutSet set = layouts.set();
            set.setRows(changed);
            QVERIFY(layouts.change(set));
            QCOMPARE(told.count(), 1);
        }
        QJsonObject json = jsonOf(contentOf(path));
        QCOMPARE(json.value("rows").toObject(), (QJsonObject{{"highlight", "stays"},
                                                             {"spacing", "wide"},
                                                             {"stripes", false},
                                                             {"edges", false}}));
        QCOMPARE(json.value("layouts").toArray().size(), 0);

        // What a newer version put there stays.
        json.insert("rows", QJsonObject{{"highlight", "glows"}, {"font", "large"}});
        write(path, QJsonDocument(json).toJson());
        SessionLayouts layouts;
        QVERIFY(layouts.load(path).isEmpty());
        QCOMPARE(layouts.set().rows(), RowsLook());
        SessionLayoutSet set = layouts.set();
        set.setRows({.stripes = false});
        QVERIFY(layouts.change(set));
        const QJsonObject rows = jsonOf(contentOf(path)).value("rows").toObject();
        QCOMPARE(rows.value("highlight").toString(), "glows");
        QCOMPARE(rows.value("font").toString(), "large");
        QCOMPARE(rows.value("stripes"), QJsonValue(false));
        for (const SessionLayout &layout : set.layouts())
            QVERIFY(!SessionLayoutSet::toExport(layout).contains("rows"));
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
