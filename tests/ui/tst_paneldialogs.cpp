// The dialogs that the menu of the session list opens, for the categories and the names of the
// accounts.
#include "SessionPanelFixture.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>

using namespace highraven;
using namespace highraven::testing;

class PanelDialogsTest : public SessionPanelFixture
{
    Q_OBJECT

private slots:
    void managingCategories()
    {
        start();
        bool done = false;
        inDialog("categoriesDialog", [&](QWidget *dialog) {
            auto *names = dialog->findChild<QListWidget *>("categories");
            const auto all = [names] {
                QStringList texts;
                for (int i = 0; i < names->count(); ++i)
                    texts << names->item(i)->text();
                return texts;
            };
            const auto button = [dialog](const char *name) {
                return dialog->findChild<QPushButton *>(name);
            };
            const auto name = [](const QString &text) {
                return [text](QWidget *form) {
                    form->findChild<QLineEdit *>()->setText(text);
                    form->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
                };
            };
            QVERIFY(!button("editCategory")->isEnabled());
            for (const char *text : {"Work", "Home"}) {
                inDialog("categoryDialog", name(text));
                button("newCategory")->click();
            }
            QTRY_COMPARE(all(), (QStringList{"Work", "Home"}));

            // A name that is taken: the form stays, and says so.
            inDialog("categoryDialog", [&](QWidget *form) {
                name("work")(form);
                auto *problem = form->findChild<QLabel *>("problem");
                QTRY_VERIFY(problem->isVisible());
                QVERIFY(!problem->text().isEmpty());
                name("Garden")(form);
            });
            names->setCurrentRow(1);
            button("editCategory")->click();
            QTRY_COMPARE(all(), (QStringList{"Work", "Garden"}));

            QVERIFY(!button("moveDown")->isEnabled());
            button("moveUp")->click();
            QTRY_COMPARE(all(), (QStringList{"Garden", "Work"}));
            QCOMPARE(names->currentItem()->text(), QStringLiteral("Garden"));
            QVERIFY(!button("moveUp")->isEnabled());

            // Asked first.
            inDialog("confirmDelete", [](QWidget *question) {
                qobject_cast<QMessageBox *>(question)->button(QMessageBox::Cancel)->click();
            });
            button("deleteCategory")->click();
            QCOMPARE(all().size(), 2);
            inDialog("confirmDelete", [](QWidget *question) {
                for (QAbstractButton *choice : qobject_cast<QMessageBox *>(question)->buttons()) {
                    if (choice->text() == "Delete")
                        choice->click();
                }
            });
            button("deleteCategory")->click();
            QTRY_COMPARE(all(), QStringList{"Work"});
            done = true;
            qobject_cast<QDialog *>(dialog)->reject();
        });
        QMenu menu;
        panel->addMenuActions(&menu);
        menu.findChild<QAction *>("manageCategories")->trigger();
        // A failed check returns from the function above, with the dialog open.
        if (QWidget *open = windowNamed("categoriesDialog"))
            open->close();
        QVERIFY(done);
    }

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
};

QTEST_MAIN(PanelDialogsTest)
#include "tst_paneldialogs.moc"
