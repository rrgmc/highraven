// The numbers on the icon in the Dock: what they count, and their page in the settings. Drawing
// them needs a real Dock.
#include "SessionPanelFixture.h"
#include "ui/DockCounts.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/sessions/ValueChip.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalSpy>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;

class DockCountsTest : public SessionPanelFixture
{
    Q_OBJECT

private slots:
    void oneNumberAtFirst()
    {
        const DockCounts counts = DockCounts::fromJson({});
        QCOMPARE(counts, DockCounts::standard());
        QVERIFY(counts.right.isOn && !counts.left.isOn);
        QCOMPARE(counts.right.filter.state.include, QStringList{"needs_input"});
        // Not "your_turn", a draft or one without checks: it asks nothing of the user.
        QCOMPARE(counts.left.filter.status.include, (QStringList{"pr_blocked", "ready_to_merge"}));
    }

    void comesBack()
    {
        DockCounts counts = DockCounts::standard();
        counts.left.isOn = true;
        counts.left.filter = {}; // all sessions, and not the standard filter again
        counts.right.isOn = false;
        counts.right.filter.project.exclude = {"example/site"};
        const QJsonObject stored{{"later", 5}, {"left", QJsonObject{{"colour", "green"}}}};
        const QJsonObject json = counts.toJson(stored);
        QCOMPARE(DockCounts::fromJson(json), counts);
        QCOMPARE(json.value("later").toInt(), 5);
        QCOMPARE(json.value("left")["colour"].toString(), QStringLiteral("green"));
    }

    void followsTheSessions()
    {
        DockCounter counter(live->data());
        QSignalSpy changes(&counter, &DockCounter::changed);
        counter.setCounts(DockCounts::standard());
        QCOMPARE(changes.size(), 0); // nothing is loaded
        QVERIFY(live->connect());
        QTRY_COMPARE(counter.right(), 1); // "First" asks something
        QCOMPARE(counter.left(), 0);
        QCOMPARE(changes.size(), 1);

        live->board().apply({two->question(live->now(), "And this?")});
        QTRY_COMPARE(counter.right(), 2);

        // What narrows the panels for a while changes nothing here.
        SessionFilter nothing;
        nothing.project.include = {"nothing"};
        live->data().setQuickFilter(nothing);
        live->data().setSearch("nothing");
        QCOMPARE(counter.right(), 2);

        // Set aside, it still waits, and no longer counts.
        live->data().setAside(two->key(), live->data().find(two->key())->session.wait);
        QTRY_COMPARE(counter.right(), 1);
        QCOMPARE(live->data().find(two->key())->session.state, SessionState::NeedsInput);
        live->data().setAside(two->key(), {});
        QTRY_COMPARE(counter.right(), 2);

        live->data().setArchived(one->key(), true);
        QTRY_COMPARE(counter.right(), 1);
        // Also while a panel has the archived ones in the copy.
        const auto need = live->data().needArchived();
        QTRY_VERIFY(live->data().find(one->key()));
        QCOMPARE(counter.right(), 1);
    }

    void whatALevelLeavesOut()
    {
        QVERIFY(live->connect());
        QTRY_COMPARE(live->data().sessions().size(), 3);
        DockCounter counter(live->data());
        DockCounts counts = DockCounts::standard();
        counts.left.isOn = true;
        counts.left.filter = {}; // all of them
        counter.setCounts(counts);
        QCOMPARE(counter.right(), 1);
        QCOMPARE(counter.left(), 3);
        Session session = live->data().find(one->key())->session;
        session.attention = SessionAttention{.level = "any", .since = live->now()};
        live->data().put(session);
        QTRY_COMPARE(counter.right(), 0); // what it asks does not count
        QCOMPARE(counter.left(), 3);
        session.attention->dimmed = true;
        live->data().put(session);
        QTRY_COMPARE(counter.left(), 2); // nothing of it does
        counts.left.filter.attention.include = {"any"};
        counter.setCounts(counts);
        QCOMPARE(counter.left(), 1); // but where the level is asked for
        session.attention->counts = true;
        live->data().put(session);
        QTRY_COMPARE(counter.right(), 1);
    }

    void eachHasItsFilter()
    {
        QVERIFY(live->connect());
        QTRY_COMPARE(live->data().sessions().size(), 3);
        DockCounter counter(live->data());
        QSignalSpy changes(&counter, &DockCounter::changed);
        DockCounts counts;
        counts.left.isOn = true;
        counts.left.filter.project.include = {"example/shop"};
        counts.right.isOn = true;
        counter.setCounts(counts);
        QCOMPARE(changes.takeFirst(), (QVariantList{2, 3}));
        counter.setCounts(counts);
        QCOMPARE(changes.size(), 0);
        counts.right.isOn = false;
        counter.setCounts(counts);
        QCOMPARE(changes.takeFirst(), (QVariantList{2, 0}));
    }

    void settingsPage()
    {
        QVERIFY(live->connect());
        UiSettings applied;
        const auto apply = [&](const UiSettings &settings, bool) {
            applied = settings;
            return QString();
        };
        SettingsDialog dialog({}, std::nullopt, true, nullptr, &live->data(), false, apply,
                              nullptr);
        dialog.show();
        dialog.showPage("dock");
        auto *left = dialog.findChild<QCheckBox *>("dockLeft");
        auto *right = dialog.findChild<QCheckBox *>("dockRight");
        auto *choose = dialog.findChild<QPushButton *>("dockLeftFilter");
        const auto *chosen = dialog.findChild<QLabel *>("dockLeftChosen");
        QVERIFY(left && right && choose && chosen);
        QVERIFY(right->isChecked() && !left->isChecked() && !choose->isEnabled());
        QCOMPARE(dialog.findChild<QLabel *>("dockRightChosen")->text(),
                 QStringLiteral("Counts: needs input"));

        left->click();
        QVERIFY(choose->isEnabled());
        inDialog("filterDialog", [](QWidget *filter) {
            filter->findChild<QPushButton *>("clearFilter")->click();
            const auto chips = filter->findChildren<ValueChip *>();
            const auto shop =
                std::ranges::find(chips, QStringLiteral("example/shop"),
                                  [](const ValueChip *chip) { return chip->value(); });
            if (shop != chips.end())
                (*shop)->click();
            filter->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        choose->click();
        QCOMPARE(chosen->text(), QStringLiteral("Counts: example/shop"));
        right->click();
        dialog.okButton()->click();

        DockCounts wanted = DockCounts::standard();
        wanted.right.isOn = false;
        wanted.left.isOn = true;
        wanted.left.filter = {};
        wanted.left.filter.project.include = {"example/shop"};
        QCOMPARE(applied.dock, wanted);
    }

    void noPageWithoutADock()
    {
        const SettingsDialog dialog({}, std::nullopt, true, nullptr, nullptr, false, {}, nullptr);
        QVERIFY(!dialog.findChild<QCheckBox *>("dockLeft"));
    }
};

QTEST_MAIN(DockCountsTest)
#include "tst_dockcounts.moc"
