// What I say of a session by hand, in the session list and the details: the menu, the note, the
// line, the groups and the filter. It goes over a list of levels that only this test has: the
// program knows none by its name (docs/protocol.md, "Attention").
#include "InMemorySessionPanelFixture.h"
#include "ui/rows/PartsWidget.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/AttentionNoteDialog.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/IconLibrary.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QToolButton>

#include <algorithm>
#include <functional>

using namespace highraven;
using namespace highraven::testing;

namespace
{

const QString kUnknownIcon = QStringLiteral("lucide:no-such-icon");

AttentionTable ownTable()
{
    AttentionTable table;
    table.levels = {
        {.choice = {.id = "usual", .name = "As Usual", .isDefault = true}},
        {.choice = {.id = "wait_for_it",
                    .name = "Wait & See",
                    .about = "Only what is new.",
                    .icon = "lucide:clock"},
         .counts = AttentionLevel::Counts::New,
         .open = AttentionLevel::Open::SetAside},
        {.choice = {.id = "away", .name = "Away", .about = "Never counts.", .icon = kUnknownIcon},
         .counts = AttentionLevel::Counts::None,
         .open = AttentionLevel::Open::LeftOut,
         .isDimmed = true}};
    table.switches = {
        {.choice = {
             .id = "starred", .name = "Starred", .about = "A favorite.", .icon = "lucide:star"}}};
    return table;
}

QAction *named(const QMenu &menu, const QString &name)
{
    return menu.findChild<QAction *>(name);
}

} // namespace

class AttentionPanelTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    void init()
    {
        setUp(InMemoryPanels::Config{.attention = ownTable()});
        m_failed = std::make_unique<QSignalSpy>(&live->data(), &CollectorData::commandFailed);
    }
    void cleanup()
    {
        const qsizetype failed = m_failed->size();
        m_failed.reset();
        panel.reset();
        live.reset();
        QCOMPARE(failed, 0);
    }

    void theMenuIsTheCollectorsList()
    {
        startWithLevels();
        const auto menu = menuOf({"Second"});
        const auto *levels = menu->findChild<QMenu *>("attentionMenu");
        QVERIFY(levels && levels->isEnabled() && levels->toolTipsVisible());
        QCOMPARE(levels->title(), QStringLiteral("Attention"));
        QStringList texts;
        QStringList ticked;
        for (const QAction *action : levels->actions()) {
            texts << action->text();
            if (action->isChecked())
                ticked << action->text();
        }
        // "&" in a name is no key.
        QCOMPARE(texts, (QStringList{"As Usual", "Wait && See", "Away", "", "Note..."}));
        QCOMPARE(ticked, QStringList{"As Usual"});
        QVERIFY(levels->actions().at(2)->toolTip().contains("Never counts."));
        QVERIFY(!levels->actions().at(2)->icon().isNull());
        QVERIFY(!named(*menu, "attentionNote")->isEnabled()); // not for the default level
        const QAction *starred = named(*menu, "switch-starred");
        QCOMPARE(starred->text(), QStringLiteral("Starred"));
        QVERIFY(starred->isCheckable() && !starred->isChecked());

        named(*menu, "level-away")->trigger();
        QVERIFY(session(*two).attention);
        QCOMPARE(session(*two).attention->level, QStringLiteral("away"));
        const auto again = menuOf({"Second"});
        QVERIFY(named(*again, "level-away")->isChecked());
        QVERIFY(!named(*again, "level-usual")->isChecked());
        QVERIFY(named(*again, "attentionNote")->isEnabled());
        named(*again, "level-usual")->trigger();
        QVERIFY(!session(*two).attention);
    }

    // They count for all, and what only some have shows no tick.
    void severalSessions()
    {
        startWithLevels();
        {
            const auto menu = menuOf({"Second"});
            named(*menu, "level-away")->trigger();
            named(*menu, "switch-starred")->trigger();
        }
        QVERIFY(session(*two).attention && !session(*two).switches.isEmpty());
        const auto mixed = menuOf({"Second", "Third"});
        for (const char *name : {"level-usual", "level-wait_for_it", "level-away"})
            QVERIFY(!named(*mixed, name)->isChecked());
        QVERIFY(!named(*mixed, "switch-starred")->isChecked());
        QVERIFY(!named(*mixed, "attentionNote")->isEnabled()); // one has the default level

        const Time since = session(*two).attention->since;
        live->setTime(live->now() + std::chrono::minutes(1));
        named(*mixed, "level-away")->trigger();
        named(*mixed, "switch-starred")->trigger();
        QVERIFY(session(*three).attention && !session(*three).switches.isEmpty());
        QCOMPARE(session(*two).attention->since, since); // it had it already
        const auto same = menuOf({"Second", "Third"});
        QVERIFY(named(*same, "level-away")->isChecked());
        QVERIFY(named(*same, "switch-starred")->isChecked());
        QVERIFY(named(*same, "attentionNote")->isEnabled());
        named(*same, "switch-starred")->trigger();
        QVERIFY(session(*two).switches.isEmpty() && session(*three).switches.isEmpty());
    }

    void theNote()
    {
        startWithLevels();
        live->data().setAttention(two->key(), "away");
        live->data().setAttention(three->key(), "wait_for_it", "The vendor");
        QVERIFY(session(*two).attention && session(*three).attention);
        write({"Second"}, "  waits for\tthe design team ", [](const QLineEdit *line) {
            QCOMPARE(line->text(), QString());
            QCOMPARE(line->maxLength(), 200);
        });
        QCOMPARE(session(*two).attention->note, QStringLiteral("waits for the design team"));
        QCOMPARE(session(*two).attention->level, QStringLiteral("away"));

        // Two notes: neither is shown, and nothing changes unless one is written.
        write({"Second", "Third"}, {}, [](const QLineEdit *line) {
            QCOMPARE(line->text(), QString());
            QCOMPARE(line->placeholderText(), QStringLiteral("The sessions have different notes"));
        });
        write({"Second", "Third"}, "Both", [this](const QLineEdit *) {
            QCOMPARE(session(*three).attention->note, QStringLiteral("The vendor"));
        });
        QVERIFY(session(*two).attention->note == "Both" &&
                session(*three).attention->note == "Both");
        QCOMPARE(session(*three).attention->level, QStringLiteral("wait_for_it")); // each its own

        write({"Second"}, "",
              [](const QLineEdit *line) { QCOMPARE(line->text(), QStringLiteral("Both")); });
        QCOMPARE(session(*two).attention->note, QString());
    }

    // The level can end while the window is open. The note does not bring it back.
    void theLevelEndsMeanwhile()
    {
        startWithLevels();
        live->data().setAttention(two->key(), "away");
        QVERIFY(session(*two).attention);
        write({"Second"}, "Too late", [this](const QLineEdit *) {
            live->data().setAttention(two->key(), "usual");
            QVERIFY(!session(*two).attention);
        });
        QVERIFY(!session(*two).attention.has_value());
    }

    void nothingUntilTheLevelsAreLoaded()
    {
        startWithLevels();
        live->data().setAttentionChoices({});
        const auto menu = menuOf({"Second"});
        QVERIFY(!menu->findChild<QMenu *>("attentionMenu"));
        QVERIFY(!named(*menu, "attentionNote") && !named(*menu, "switch-starred"));
        QVERIFY(named(*menu, "archive"));
        const SessionDetails *details = live->windows.open(two->key());
        QVERIFY(details->findChild<QToolButton *>("archiveButton")->isVisible());
        QVERIFY(!details->findChild<QToolButton *>("attentionButton")->isVisible());
        QVERIFY(!details->findChild<QWidget *>("sessionAttention")->isVisible());

        const PanelSettingsDialog dialog(live->data(), SessionListSettings(), nullptr);
        QVERIFY(!dialog.findChild<QWidget *>("filterAttention"));
        QVERIFY(!dialog.findChild<QWidget *>("filterSwitches"));
    }

    void withoutTheCollector()
    {
        startWithLevels();
        live->choice.known[0].address = "127.0.0.1:1";
        live->data().client().reconnect();
        QVERIFY(!live->data().isLive());
        const auto menu = menuOf({"Second"});
        QVERIFY(!menu->findChild<QMenu *>("attentionMenu")->isEnabled());
        QVERIFY(!named(*menu, "switch-starred")->isEnabled());
    }

    // In each layout, and in a wide and a narrow list.
    void theLine_data()
    {
        QTest::addColumn<QString>("layout");
        QTest::addColumn<int>("width");
        const SessionLayoutSet builtIn;
        for (const SessionLayout &layout : builtIn.layouts()) {
            for (const int width : {1400, 420})
                QTest::addRow("%s, %d", qPrintable(layout.id), width) << layout.id << width;
        }
    }
    void theLine()
    {
        QFETCH(QString, layout);
        QFETCH(int, width);
        startWithLevels({{"group", QJsonArray()}, {"layout", layout}});
        Session changed = session(*two);
        changed.summary = "What the agent said";
        changed.summaryAt = live->now();
        const RowDrawing before = drawn(changed, width);
        QVERIFY(!before.isFaded);
        QVERIFY(!iconWith(before, "Away"));

        changed.attention = SessionAttention{.level = "away",
                                             .note = "waits for the design team",
                                             .since = live->now() - std::chrono::days(12),
                                             .counts = false,
                                             .dimmed = true};
        changed.switches = {"starred"};
        const RowDrawing drawing = drawn(changed, width);
        QVERIFY(drawing.isFaded);
        const auto level = iconWith(drawing, "Away");
        QVERIFY(level);
        QCOMPARE(level->toolTip,
                 QStringLiteral("Away for 12 days: waits for the design team\nNever counts."));
        QCOMPARE(level->chosenIcon, kUnknownIcon);
        QCOMPARE(level->icon, icons::Icon::Level); // which is drawn in its place
        const auto starred = iconWith(drawing, "Starred");
        QVERIFY(starred);
        QCOMPARE(starred->chosenIcon, QStringLiteral("lucide:star"));
        // Beside the title.
        const auto title =
            std::ranges::find(drawing.parts, QStringLiteral("Second"), &RowPart::text);
        QVERIFY(title != drawing.parts.end());
        QVERIFY(level->rect.left() >= title->rect.right());
        QVERIFY(starred->rect.left() > level->rect.right());
        QVERIFY(title->rect.top() <= level->rect.center().y() &&
                title->rect.bottom() >= level->rect.center().y());

        // The note is there where the summary was, and the summary is not.
        const auto has = [](const RowDrawing &of, const QString &text) {
            return std::ranges::find(of.parts, text, &RowPart::text) != of.parts.end();
        };
        QCOMPARE(has(drawing, "waits for the design team"), has(before, "What the agent said"));
        QVERIFY(!has(drawing, "What the agent said"));
    }

    // All that the collector really has works like that by itself, with an icon that there is.
    void theCollectorsOwnList()
    {
        m_failed.reset();
        setUp({});
        m_failed = std::make_unique<QSignalSpy>(&live->data(), &CollectorData::commandFailed);
        startWithLevels({{"group", QJsonArray()}});
        const AttentionChoices choices = live->data().attention();
        QVERIFY(choices.levels.size() > 1 && !choices.switches.isEmpty());
        for (const AttentionChoice &level : choices.levels) {
            if (level.isDefault)
                continue;
            QVERIFY2(iconlibrary::find(level.icon), qPrintable(level.id));
            named(*menuOf({"Second"}), "level-" + level.id)->trigger();
            QVERIFY(session(*two).attention && session(*two).attention->level == level.id);
            QVERIFY2(iconWith(arranged("Second", 700), level.name), qPrintable(level.id));
        }
        for (const AttentionChoice &toggle : choices.switches) {
            QVERIFY2(iconlibrary::find(toggle.icon), qPrintable(toggle.id));
            named(*menuOf({"Second"}), "switch-" + toggle.id)->trigger();
            QVERIFY(session(*two).switches.contains(toggle.id));
            const auto icon = iconWith(arranged("Second", 700), toggle.name);
            QVERIFY2(icon, qPrintable(toggle.id));
            // Quiet, as nothing here is an alarm.
            QVERIFY2(!icon->color.isValid(), qPrintable(toggle.id));
        }
        // The star, with its name in the tooltip. A click for several sessions counts for all.
        const auto star = iconWith(arranged("Second", 700), "Favorite");
        QVERIFY(star);
        QCOMPARE(star->chosenIcon, QStringLiteral("lucide:star"));
        named(*menuOf({"Second", "Third"}), "switch-favorite")->trigger();
        QVERIFY(session(*two).switches.contains("favorite"));
        QCOMPARE(session(*three).switches, QStringList{"favorite"});
        QVERIFY(named(*menuOf({"Second", "Third"}), "switch-favorite")->isChecked());
        // The groups are in the order of the list. "First" keeps the default level.
        named(*menuOf({"Second"}), "level-" + choices.levels.first().id)->trigger();
        named(*menuOf({"Third"}), "level-" + choices.levels.last().id)->trigger();
        panel->setSettings({{"group", QJsonArray{"attention"}}});
        const AttentionChoice *usual = choices.levelOf(std::nullopt);
        QVERIFY(usual && usual != &choices.levels.first() && usual != &choices.levels.last());
        QCOMPARE(titles(), (QStringList{choices.levels.first().name, "Second", usual->name, "First",
                                        choices.levels.last().name, "Third"}));

        const PanelSettingsDialog dialog(live->data(), SessionListSettings(), nullptr);
        QCOMPARE(dialog.findChild<QWidget *>("filterAttention")->findChildren<ValueChip *>().size(),
                 choices.levels.size());
        QCOMPARE(dialog.findChild<QWidget *>("filterSwitches")->findChildren<ValueChip *>().size(),
                 choices.switches.size());
    }

    // What does not count is not to stand out, and has its colors again when it does.
    void quietWhileItDoesNotCount()
    {
        startWithLevels({{"group", QJsonArray()}});
        Session asks = session(*one);
        QCOMPARE(asks.status.kind, SessionStatus::Kind::NeedsYou);
        const auto badge = [this](const Session &of) {
            const RowDrawing drawing = drawn(of, 1400);
            const auto found =
                std::ranges::find(drawing.parts, RowPart::Kind::Badge, &RowPart::kind);
            return found == drawing.parts.end() ? QColor() : found->color;
        };
        QCOMPARE(drawn(asks, 1400).edge, rowcolors::attention);
        QCOMPARE(badge(asks), rowcolors::attention);
        asks.attention = SessionAttention{.level = "away", .since = live->now(), .dimmed = true};
        QVERIFY(!drawn(asks, 1400).edge.isValid());
        QCOMPARE(badge(asks), rowcolors::neutral);
        asks.attention->counts = true;
        QCOMPARE(drawn(asks, 1400).edge, rowcolors::attention);
        QCOMPARE(badge(asks), rowcolors::attention);
    }

    void groupsAndCounts()
    {
        startWithLevels({{"group", QJsonArray{"attention"}}});
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        live->data().setAttention(one->key(), "away");
        QCOMPARE(titles(), (QStringList{"As Usual", "Second", "Third", "Away", "First"}));
        QCOMPARE(panel->counts(), QStringLiteral("3")); // it still asks
        QCOMPARE(session(*one).state, SessionState::NeedsInput);
        // The header has the level's icon.
        const RowDrawing header = arranged("Away", 700);
        const auto icon = std::ranges::find(header.parts, kUnknownIcon, &RowPart::chosenIcon);
        QVERIFY(icon != header.parts.end());

        panel->setSettings({{"group", QJsonArray{"status"}}});
        QCOMPARE(titles().indexOf("First"), titles().indexOf("Away") + 1);
        // One that sets aside what it asks stays in the group of its status.
        live->data().setAttention(one->key(), "wait_for_it");
        QVERIFY(rowOf(list(), "Set aside") >= 0);
        QCOMPARE(titles().indexOf("First"), titles().indexOf("Set aside") + 1);
        QCOMPARE(rowOf(list(), "Away"), -1);
    }

    void itIsSaid()
    {
        startWithLevels();
        Session changed = session(*two);
        changed.attention = SessionAttention{
            .level = "away", .note = "The vendor", .since = currentTime() - std::chrono::hours(50)};
        changed.switches = {"starred"};
        live->data().put(changed);
        const QString said = "Away for 2 days: The vendor, Starred";
        QVERIFY(indexOf(list(), "Second").data(Qt::AccessibleTextRole).toString().endsWith(said));
    }

    void theDetails()
    {
        startWithLevels();
        const SessionDetails *details = live->windows.open(two->key());
        auto *button = details->findChild<QToolButton *>("attentionButton");
        const auto *line = details->findChild<PartsWidget *>("sessionAttention");
        QVERIFY(button->isVisible());
        QCOMPARE(button->text(), QStringLiteral("Attention"));
        QVERIFY(!line->isVisible());

        emit button->menu()->aboutToShow();
        named(*button->menu(), "level-away")->trigger();
        QVERIFY(line->isVisible());
        const QString note(200, u'x');
        live->data().setAttention(two->key(), "away", note);
        QCOMPARE(session(*two).attention->note, note);
        emit button->menu()->aboutToShow();
        QVERIFY(named(*button->menu(), "level-away")->isChecked());
        named(*button->menu(), "switch-starred")->trigger();
        // The switch keeps its room beside a long note.
        const auto says = [line](const QString &text) {
            return std::ranges::any_of(line->shown().parts, [&text](const RowPart &part) {
                return part.kind == RowPart::Kind::Text && part.text.startsWith(text);
            });
        };
        QVERIFY(says("Starred"));
        QVERIFY(says("Away since just now: xxx"));
        // Whole among the facts.
        const auto labels = details->findChildren<QLabel *>();
        QVERIFY(std::ranges::any_of(labels, [&note](const QLabel *label) {
            return label->text() == "Away since just now: " + note;
        }));
    }

    void theFilterOfAPanel()
    {
        startWithLevels({{"group", QJsonArray()}});
        live->data().setAttention(two->key(), "away");
        live->data().setSwitch(three->key(), "starred", true);
        QVERIFY(session(*two).attention && !session(*three).switches.isEmpty());
        SessionListSettings settings;
        settings.group.clear();
        settings.filter.attention.exclude = {"no_more"};
        PanelSettingsDialog dialog(live->data(), settings, nullptr);
        const auto levels =
            dialog.findChild<QWidget *>("filterAttention")->findChildren<ValueChip *>();
        const auto switches =
            dialog.findChild<QWidget *>("filterSwitches")->findChildren<ValueChip *>();
        QStringList values;
        for (const ValueChip *chip : levels)
            values << chip->value();
        QCOMPARE(values, (QStringList{"", "wait_for_it", "away", "no_more"})); // "": the default
        QVERIFY(levels.at(3)->isGone() && !levels.at(2)->isGone());
        QCOMPARE(switches.size(), 1);
        QVERIFY(dialog.findChild<QComboBox *>("groupLevel0")->findText("Attention") > 0);

        const auto *button =
            qobject_cast<QToolButton *>(qobject_cast<DataPanel *>(panel.get())->headerWidget());
        levels.at(2)->click();
        levels.at(3)->click(); // from "not" to "any"
        QCOMPARE(dialog.settings().filter.attention, (SessionFilter::Field{{"away"}, {}}));
        panel->setSettings(dialog.settings().toJson());
        QCOMPARE(titles(), QStringList{"Second"});
        QCOMPARE(button->toolTip(), QStringLiteral("Filter: Away"));

        levels.at(2)->click();
        levels.at(2)->click();
        switches.at(0)->click();
        QCOMPARE(dialog.settings().filter.switches, (SessionFilter::Field{{"starred"}, {}}));
        panel->setSettings(dialog.settings().toJson());
        QCOMPARE(titles(), QStringList{"Third"});
        QCOMPARE(button->toolTip(), QStringLiteral("Filter: Starred"));
    }

private:
    void startWithLevels(const QJsonObject &settings = {})
    {
        start(settings);
        QVERIFY(!live->data().attention().isEmpty());
        QCOMPARE(live->data().sessions().size(), 3);
    }
    // The menu of these sessions, which are selected.
    std::unique_ptr<QMenu> menuOf(const QStringList &titles) const
    {
        list()->setCurrentIndex(indexOf(list(), titles.first()));
        for (const QString &title : titles)
            list()->selectionModel()->select(indexOf(list(), title), QItemSelectionModel::Select);
        auto menu = std::make_unique<QMenu>();
        sessions()->fillMenu(menu.get(), indexOf(list(), titles.first()));
        return menu;
    }
    // Opens the window for the note of these sessions, writes `note` when it is given, and accepts.
    void write(const QStringList &titles, const QString &note,
               const std::function<void(const QLineEdit *)> &check)
    {
        const auto menu = menuOf(titles);
        bool wasOpen = false;
        inDialog("attentionNoteDialog", [&wasOpen, note, check](QWidget *dialog) {
            wasOpen = true;
            auto *line = dialog->findChild<QLineEdit *>("note");
            check(line);
            if (!note.isNull())
                line->setText(note);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        named(*menu, "attentionNote")->trigger();
        QVERIFY(wasOpen);
    }
    RowDrawing arranged(const QString &title, int width) const
    {
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        return delegate->arrange(indexOf(list(), title), width, width, delegate->styleOf(*list()));
    }
    RowDrawing drawn(const Session &changed, int width) const
    {
        live->data().put(changed);
        return arranged(changed.title, width);
    }
    static std::optional<RowPart> iconWith(const RowDrawing &drawing, const QString &toolTip)
    {
        const auto found = std::ranges::find_if(drawing.parts, [&toolTip](const RowPart &part) {
            return part.icon == icons::Icon::Level && part.toolTip.startsWith(toolTip);
        });
        return found == drawing.parts.end() ? std::nullopt : std::optional(*found);
    }

    std::unique_ptr<QSignalSpy> m_failed;
};

QTEST_MAIN(AttentionPanelTest)
#include "tst_attentionpanel.moc"
