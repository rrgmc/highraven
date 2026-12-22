// The dialogs that the menu of the session list opens, for the names of the accounts.
#include "SessionPanelFixture.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRadioButton>
#include <QTreeWidget>

using namespace highraven;
using namespace highraven::testing;

class PanelDialogsTest : public SessionPanelFixture
{
    Q_OBJECT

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
            QTRY_COMPARE(accounts->topLevelItemCount(), 2);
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
            QTRY_COMPARE(accounts->currentItem()->text(0), QStringLiteral("my office"));
            QTRY_COMPARE(live->data().find(one->key())->session.account,
                         QStringLiteral("my office"));
            QVERIFY(!save->isEnabled());
            QVERIFY(dialog->isVisible()); // Enter closes nothing
            done = true;
            qobject_cast<QDialog *>(dialog)->reject();
        });
        QMenu menu;
        panel->addMenuActions(&menu);
        menu.findChild<QAction *>("nameAccounts")->trigger();
        // A failed check returns from the function above, with the dialog open.
        if (QWidget *open = windowNamed("accountsDialog"))
            open->close();
        QVERIFY(done);
    }

    // docs/pills.md: from the menu of a session and of a group, for everybody.
    void customizesAPill()
    {
        start();
        QTRY_VERIFY(live->data().hasLooks());
        auto *list = panel->findChild<RowListView *>("sessionList");
        const auto menuOf = [&](const QString &text) {
            const QModelIndex index = indexOf(list, text);
            list->setCurrentIndex(index);
            auto menu = std::make_unique<QMenu>();
            qobject_cast<SessionListPanel *>(panel.get())->fillMenu(menu.get(), index);
            return menu;
        };
        const auto customize = [&](const QString &row, const QString &field, auto does) {
            bool done = false;
            inDialog("pillLookDialog", [&](QWidget *dialog) {
                does(dialog);
                done = true;
                qobject_cast<QDialog *>(dialog)->accept();
            });
            const auto menu = menuOf(row);
            auto *action = menu->findChild<QAction *>("customize_" + field);
            QVERIFY(action && action->isEnabled());
            action->trigger();
            QVERIFY(done);
        };
        customize("First", "machine",
                  [](QWidget *dialog) { dialog->findChild<QRadioButton *>("showsIcon")->click(); });
        const PillLook icon{{}, PillLook::Shows::Icon, {}};
        QTRY_COMPARE(live->data().looks().of("machine", "laptop"), icon);
        QCOMPARE(live->board().looks().of("machine", "laptop"), icon);
        customize("example/shop", "project", [](QWidget *dialog) {
            dialog->findChild<QRadioButton *>("showsText")->click();
            dialog->findChild<QLineEdit *>("text")->setText("Shop");
        });
        QTRY_COMPARE(live->data().looks().of("project", "example/shop"),
                     (PillLook{{}, PillLook::Shows::Text, "Shop"}));
        // It begins with what was chosen, and the full name takes it away.
        customize("Second", "machine", [](QWidget *dialog) {
            QVERIFY(dialog->findChild<QRadioButton *>("showsIcon")->isChecked());
            dialog->findChild<QRadioButton *>("showsName")->click();
        });
        QTRY_VERIFY(live->data().looks().of("machine", "laptop").isPlain());
    }

    // A secondary copies them from its primary, which is where they are changed. Its sessions' own
    // marks stay (docs/one-app.md, "What is copied").
    void onASecondary()
    {
        setUp(TestServer::secondary());
        live->board().addCategory("Work", "#3b82f6");
        Event event = one->tool(live->now());
        event.accountId = "0a1b";
        event.accountPlace = "~/.claude-work";
        live->board().apply({event});
        start();
        QTRY_VERIFY(live->data().isCopy());
        QCOMPARE(live->data().copiedFrom(), QStringLiteral("Home"));
        QVERIFY(!live->data().canChangeSettings());

        bool done = false;
        inDialog("accountsDialog", [&](QWidget *dialog) {
            auto *accounts = dialog->findChild<QTreeWidget *>("accounts");
            QTRY_COMPARE(accounts->topLevelItemCount(), 1);
            accounts->setCurrentItem(accounts->topLevelItem(0));
            QVERIFY(!dialog->findChild<QLineEdit *>("name")->isEnabled());
            QVERIFY(!dialog->findChild<QPushButton *>("save")->isEnabled());
            QVERIFY(dialog->findChild<QLabel *>("copied")->isVisible());
            done = true;
            qobject_cast<QDialog *>(dialog)->reject();
        });
        QMenu menu;
        panel->addMenuActions(&menu);
        menu.findChild<QAction *>("nameAccounts")->trigger();
        if (QWidget *open = windowNamed("accountsDialog"))
            open->close();
        QVERIFY(done);

        // A project's default is copied; a session's category and archive are its own.
        const auto menuOf = [this](const QString &text) {
            auto *list = panel->findChild<RowListView *>("sessionList");
            const QModelIndex index = indexOf(list, text);
            list->setCurrentIndex(index);
            auto menu = std::make_unique<QMenu>();
            qobject_cast<SessionListPanel *>(panel.get())->fillMenu(menu.get(), index);
            return menu;
        };
        {
            const auto project = menuOf("example/shop");
            auto *choices = project->findChild<QMenu *>("projectCategoryMenu");
            QVERIFY(choices);
            QVERIFY(choices->findChild<QAction *>("copied"));
            QVERIFY(!actionOf(*choices, "Work")->isEnabled());
            QVERIFY(!actionOf(*choices, "None")->isEnabled());
        }
        const auto session = menuOf("First");
        QVERIFY(session->findChild<QMenu *>("categoryMenu")->isEnabled());
        QTRY_VERIFY(live->data().hasLooks());
        const auto pills = menuOf("First");
        QVERIFY(pills->findChild<QMenu *>("customizeMenu")->findChild<QAction *>("copied"));
        QVERIFY(!pills->findChild<QAction *>("customize_machine")->isEnabled());
        QAction *work = actionOf(*session->findChild<QMenu *>("categoryMenu"), "Work");
        QVERIFY(work->isEnabled());
        work->trigger();
        QTRY_COMPARE(live->data().find(one->key())->session.category.name, QStringLiteral("Work"));
        QAction *archive = session->findChild<QAction *>("archive");
        QVERIFY(archive->isEnabled());
        archive->trigger();
        QTRY_VERIFY(live->board().session(one->key()).archived);
    }
};

QTEST_MAIN(PanelDialogsTest)
#include "tst_paneldialogs.moc"
