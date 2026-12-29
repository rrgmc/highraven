// The window for the names of the accounts, over a session list.
#include "InMemorySessionPanelFixture.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/PillsDialog.h"
#include "ui/sessions/SessionCommands.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QTreeWidget>

using namespace highraven;
using namespace highraven::testing;

class PanelDialogsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

    std::unique_ptr<QMenu> menuOf(const QString &text) const
    {
        const QModelIndex index = indexOf(list(), text);
        list()->setCurrentIndex(index);
        auto menu = std::make_unique<QMenu>();
        sessions()->fillMenu(menu.get(), index);
        return menu;
    }

    // Does something with the window for the pills, opened from a menu.
    template <typename Does>
    static void inPills(const QMenu *menu, Does does)
    {
        auto *action = menu->findChild<QAction *>("customizePills");
        QVERIFY(action && action->isEnabled());
        bool done = false;
        inDialog("pillsDialog", [&](QWidget *dialog) {
            does(qobject_cast<QDialog *>(dialog));
            done = true;
            // A failed check leaves it open.
            qobject_cast<QDialog *>(dialog)->reject();
        });
        action->trigger();
        QVERIFY(done);
    }

    static QStringList rowsOf(const QDialog *dialog)
    {
        const auto *list = dialog->findChild<QListWidget *>("pills");
        QStringList texts;
        for (int row = 0; row < list->count(); ++row) {
            if (!list->item(row)->isHidden())
                texts << list->item(row)->text();
        }
        return texts;
    }

    static void choose(const QDialog *dialog, const QString &text)
    {
        auto *list = dialog->findChild<QListWidget *>("pills");
        const QList<QListWidgetItem *> found = list->findItems(text, Qt::MatchExactly);
        QCOMPARE(found.size(), 1);
        list->setCurrentItem(found.first());
    }

    static QPushButton *okOf(const QDialog *dialog)
    {
        return dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
    }

private slots:
    // Only the collector has the names of the accounts.
    void namesAccounts()
    {
        Event event = one->tool(live->now());
        event.accountId = "0a1b";
        event.accountPlace = "~/.claude-work";
        Event other = two->tool(live->now());
        other.accountId = "2c3d";
        other.accountPlace = "~/.claude";
        live->board().apply({event, other});
        start();
        bool done = false;
        inDialog("accountsDialog", [&](QWidget *dialog) {
            auto *accounts = dialog->findChild<QTreeWidget *>("accounts");
            auto *name = dialog->findChild<QLineEdit *>("name");
            auto *save = dialog->findChild<QPushButton *>("save");
            QCOMPARE(accounts->topLevelItemCount(), 2);
            QVERIFY(accounts->currentItem()); // one that wants a name
            QVERIFY(!save->isEnabled());
            for (int row = 0; row < 2; ++row) {
                if (accounts->topLevelItem(row)->text(2).contains("work"))
                    accounts->setCurrentItem(accounts->topLevelItem(row));
            }
            QCOMPARE(accounts->currentItem()->text(2), QStringLiteral("laptop: ~/.claude-work"));
            name->setText("my office");
            // What comes meanwhile does not take it away.
            Event third = two->tool(live->now());
            third.machine = "desktop";
            third.accountId = "2c3d";
            third.accountPlace = "Claude Desktop";
            live->board().apply({third});
            QTRY_VERIFY(!accounts->findItems("Claude Desktop", Qt::MatchContains, 2).isEmpty());
            QCOMPARE(name->text(), QStringLiteral("my office"));
            QVERIFY(save->isEnabled());
            QTest::keyClick(name, Qt::Key_Return);
            QCOMPARE(accounts->currentItem()->text(0), QStringLiteral("my office"));
            QCOMPARE(live->data().find(one->key())->session.account, QStringLiteral("my office"));
            QVERIFY(!save->isEnabled());
            QVERIFY(dialog->isVisible()); // Enter closes nothing
            done = true;
            qobject_cast<QDialog *>(dialog)->reject();
        });
        SessionCommands::manageAccounts(live->data(), panel.get());
        // A failed check returns from the function above, with the dialog open.
        if (QWidget *open = windowNamed("accountsDialog"))
            open->close();
        QVERIFY(done);
    }

    // docs/pills.md: every pill in one window, for everybody.
    void customizesPills()
    {
        start();
        QVERIFY(live->data().hasLooks());
        // From a session its own come first.
        inPills(menuOf("First").get(), [&](QDialog *dialog) {
            const QStringList rows = rowsOf(dialog);
            QCOMPARE(rows.first(), QStringLiteral("This Session"));
            QCOMPARE(dialog->findChild<QListWidget *>("pills")->verticalScrollBar()->value(), 0);
            QVERIFY(rows.contains("Machine: laptop"));
            QVERIFY(rows.contains("Project: shop"));
            QVERIFY(rows.contains("site"));    // of another one
            QVERIFY(!rows.contains("laptop")); // only once
            choose(dialog, "Machine: laptop");
            dialog->findChild<QRadioButton *>("showsIcon")->click();
            choose(dialog, "site");
            QVERIFY(dialog->findChild<QRadioButton *>("showsName")->isChecked());
            QTest::keyClicks(dialog->findChild<QLineEdit *>("text"), "Site");
            choose(dialog, "Machine: laptop"); // it is kept
            QVERIFY(dialog->findChild<QRadioButton *>("showsIcon")->isChecked());
            QVERIFY(live->board().looks().isEmpty()); // until OK
            okOf(dialog)->click();
            QVERIFY(!dialog->isVisible());
        });
        const PillLook icon{{}, PillLook::Shows::Icon, {}};
        QCOMPARE(live->data().looks().size(), 2);
        QCOMPARE(live->board().looks().of("machine", "laptop"), icon);
        QCOMPARE(live->board().looks().of("project", "example/site"),
                 (PillLook{{}, PillLook::Shows::Text, "Site"}));

        // From a group its own is selected, with what was chosen. The name takes it away.
        inPills(menuOf("Site").get(), [&](QDialog *dialog) {
            auto *list = dialog->findChild<QListWidget *>("pills");
            QCOMPARE(list->currentItem()->text(), QStringLiteral("site"));
            QVERIFY(rowsOf(dialog).contains("laptop"));
            QCOMPARE(dialog->findChild<QLineEdit *>("text")->text(), QStringLiteral("Site"));
            dialog->findChild<QRadioButton *>("showsName")->click();
            okOf(dialog)->click();
            QVERIFY(!dialog->isVisible());
        });
        QCOMPARE(live->data().looks().size(), 1);

        // Cancel saves nothing.
        inPills(menuOf("site").get(), [&](QDialog *dialog) {
            dialog->findChild<QRadioButton *>("showsIcon")->click();
            dialog->reject();
        });
        QCOMPARE(live->board().looks().size(), 1);
    }

    void searchesPills()
    {
        start();
        QVERIFY(live->data().hasLooks());
        // Of a machine that has no session any more.
        live->board().setLook({"machine", "old-desktop", {{}, PillLook::Shows::Icon, {}}});
        QCOMPARE(live->data().looks().size(), 1);
        PillsDialog dialog(live->data());
        dialog.show();
        auto *list = dialog.findChild<QListWidget *>("pills");
        auto *search = dialog.findChild<QLineEdit *>("search");
        auto *editor = dialog.findChild<QWidget *>("pillLookEditor");
        QVERIFY(rowsOf(&dialog).contains("old-desktop"));
        QVERIFY(editor->isEnabled());
        search->setText("DESKTOP");
        QCOMPARE(rowsOf(&dialog), (QStringList{"Machines", "old-desktop"}));
        QCOMPARE(list->currentItem()->text(), QStringLiteral("old-desktop"));
        search->setText("no such name");
        QVERIFY(rowsOf(&dialog).isEmpty());
        QVERIFY(dialog.findChild<QLabel *>("none")->isVisible());
        QVERIFY(!editor->isEnabled());
        // The account finds a project too, and its tooltip has it.
        search->setText("example/sh");
        QCOMPARE(rowsOf(&dialog), (QStringList{"Projects", "shop"}));
        const QModelIndex shop = list->currentIndex();
        const auto *rows = static_cast<const RowDelegate *>(list->itemDelegate());
        const RowDrawing drawing =
            rows->arrange(shop, 400, 400, RowStyle(list->font(), list->palette()));
        QCOMPARE(drawing.parts.size(), std::size_t(2));
        for (const RowPart &part : drawing.parts) {
            QCOMPARE(part.text, QStringLiteral("shop"));
            QCOMPARE(part.toolTip, QStringLiteral("example/shop"));
        }
        search->clear();
        QVERIFY(editor->isEnabled());
        QVERIFY(!dialog.findChild<QLabel *>("none")->isVisible());

        // The arrows pass over the headings.
        list->setCurrentRow(1);
        for (int press = 0; press < list->count(); ++press) {
            QTest::keyClick(list, Qt::Key_Down);
            QVERIFY(list->currentItem()->flags() & Qt::ItemIsEnabled);
        }
        QCOMPARE(list->currentRow(), list->count() - 1);
    }

    // What the archived sessions have is asked for with the window.
    void listsPillsOfArchivedSessions()
    {
        start();
        live->board().setArchived(three->key(), true);
        QVERIFY(!live->data().find(three->key()));
        PillsDialog dialog(live->data());
        QVERIFY(rowsOf(&dialog).contains("site"));
    }

    // docs/design.md, "Old projects".
    void leavesOutOldProjects()
    {
        addOldProject();
        start();
        QVERIFY(live->data().hasLooks());
        {
            PillsDialog dialog(live->data());
            dialog.show();
            auto *search = dialog.findChild<QLineEdit *>("search");
            QVERIFY(rowsOf(&dialog).contains("shop"));
            QVERIFY(!rowsOf(&dialog).contains("try"));
            QVERIFY(search->placeholderText().contains("old projects"));
            search->setText("try");
            QCOMPARE(rowsOf(&dialog), (QStringList{"Projects", "try"}));
            // One that was changed stays, so that it is seen before OK.
            dialog.findChild<QRadioButton *>("showsIcon")->click();
            search->clear();
            QVERIFY(rowsOf(&dialog).contains("try"));
            dialog.findChild<QRadioButton *>("showsName")->click();
            search->setText("shop");
            search->clear();
            QVERIFY(!rowsOf(&dialog).contains("try"));
        }
        {
            // It is what the window was opened for.
            PillsDialog dialog(live->data(), {{GroupLevel::Project, "example/try"}});
            QVERIFY(rowsOf(&dialog).contains("try"));
        }
        live->board().setLook({"project", "example/try", {{}, PillLook::Shows::Icon, {}}});
        PillsDialog dialog(live->data());
        QVERIFY(rowsOf(&dialog).contains("try"));
    }

    void keepsThePillsThatFailed()
    {
        start();
        QVERIFY(live->data().hasLooks());
        // The collector takes no name this long.
        const QString tooLong(ChosenLook::kMostValue + 1, 'x');
        PillsDialog dialog(live->data(), {{GroupLevel::Project, tooLong}});
        dialog.show();
        auto *problem = dialog.findChild<QLabel *>("problem");
        dialog.findChild<QRadioButton *>("showsIcon")->click();
        choose(&dialog, "laptop");
        dialog.findChild<QRadioButton *>("showsIcon")->click();
        live->client().setHoldRequests(true);
        okOf(&dialog)->click();
        QVERIFY(!okOf(&dialog)->isEnabled()); // until all have answered
        live->client().setHoldRequests(false);
        QVERIFY(problem->isVisible());
        QVERIFY(dialog.isVisible());
        QVERIFY(okOf(&dialog)->isEnabled());
        QCOMPARE(dialog.findChild<QListWidget *>("pills")->currentItem()->text(), tooLong);
        QVERIFY(dialog.findChild<QRadioButton *>("showsIcon")->isChecked());
        QVERIFY(!live->data().looks().of("machine", "laptop").isPlain());
        // As it was: nothing is left to save.
        dialog.findChild<QRadioButton *>("showsName")->click();
        QVERIFY(!problem->isVisible());
        okOf(&dialog)->click();
        QVERIFY(!dialog.isVisible());
    }

    // Another computer's change comes in, but not over one that is under way here.
    void pillsFollowTheCollector()
    {
        start();
        QVERIFY(live->data().hasLooks());
        PillsDialog dialog(live->data(), {{GroupLevel::Machine, "laptop"}});
        dialog.show();
        auto *text = dialog.findChild<QLineEdit *>("text");
        live->board().setLook({"machine", "laptop", {{}, PillLook::Shows::Text, "Lap"}});
        QCOMPARE(text->text(), QStringLiteral("Lap"));
        text->clear();
        QTest::keyClicks(text, "Mine");
        live->board().setLook({"machine", "laptop", {{}, PillLook::Shows::Text, "Theirs"}});
        QCOMPARE(live->data().looks().of("machine", "laptop").text, QStringLiteral("Theirs"));
        QCOMPARE(text->text(), QStringLiteral("Mine"));

        // Another collector has looks of its own.
        TestBoard otherBoard;
        live->addBoard(QStringLiteral("other"), otherBoard);
        live->choice.known.append({"two", "The office", QStringLiteral("other"), true, {}});
        live->choice.choose("two");
        QVERIFY(dialog.findChild<QLabel *>("problem")->isVisible());
        QVERIFY(live->data().isLive());
        QVERIFY(text->text().isEmpty());
        QVERIFY(otherBoard->looks().isEmpty());
    }

    // A secondary copies them from its primary, which is where they are changed. Its sessions' own
    // marks stay (docs/one-app.md, "What is copied").
    void onASecondary()
    {
        setUp(InMemoryPanels::secondary());
        live->board().addCategory("Work", "#3b82f6");
        Event event = one->tool(live->now());
        event.accountId = "0a1b";
        event.accountPlace = "~/.claude-work";
        live->board().apply({event});
        start();
        QVERIFY(live->data().isCopy());
        QCOMPARE(live->data().copiedFrom(), QStringLiteral("Home"));
        QVERIFY(!live->data().canChangeSettings());

        bool done = false;
        inDialog("accountsDialog", [&](QWidget *dialog) {
            auto *accounts = dialog->findChild<QTreeWidget *>("accounts");
            QCOMPARE(accounts->topLevelItemCount(), 1);
            accounts->setCurrentItem(accounts->topLevelItem(0));
            QVERIFY(!dialog->findChild<QLineEdit *>("name")->isEnabled());
            QVERIFY(!dialog->findChild<QPushButton *>("save")->isEnabled());
            QVERIFY(dialog->findChild<QLabel *>("copied")->isVisible());
            done = true;
            qobject_cast<QDialog *>(dialog)->reject();
        });
        SessionCommands::manageAccounts(live->data(), panel.get());
        if (QWidget *open = windowNamed("accountsDialog"))
            open->close();
        QVERIFY(done);

        // A project's default is copied; a session's category and archive are its own.
        {
            const auto project = menuOf("shop");
            auto *choices = project->findChild<QMenu *>("projectCategoryMenu");
            QVERIFY(choices);
            QVERIFY(choices->findChild<QAction *>("copied"));
            QVERIFY(!actionOf(*choices, "Work")->isEnabled());
            QVERIFY(!actionOf(*choices, "None")->isEnabled());
        }
        const auto session = menuOf("First");
        QVERIFY(session->findChild<QMenu *>("categoryMenu")->isEnabled());
        QVERIFY(live->data().hasLooks());
        const auto pills = menuOf("First");
        inPills(pills.get(), [](QDialog *dialog) {
            QVERIFY(dialog->findChild<QLabel *>("copied")->isVisible());
            QVERIFY(!dialog->findChild<QWidget *>("pillLookEditor")->isEnabled());
            dialog->reject();
        });
        QAction *work = actionOf(*session->findChild<QMenu *>("categoryMenu"), "Work");
        QVERIFY(work->isEnabled());
        work->trigger();
        QCOMPARE(live->data().find(one->key())->session.category.name, QStringLiteral("Work"));
        QAction *archive = session->findChild<QAction *>("archive");
        QVERIFY(archive->isEnabled());
        archive->trigger();
        QVERIFY(live->board().session(one->key()).archived);
    }
};

QTEST_MAIN(PanelDialogsTest)
#include "tst_paneldialogs.moc"
