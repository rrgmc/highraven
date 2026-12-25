// The settings of what an account's links to its app open, and that the commands follow them.
#include "InMemorySessionPanelFixture.h"
#include "UrlSink.h"
#include "platform/gui/Desktop.h"
#include "ui/AppLinksPage.h"
#include "ui/SettingsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionView.h"

#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>

using namespace highraven;
using namespace highraven::testing;

class AppLinksTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    void eachAccountHasItsAddress()
    {
        addAccount(one.get(), "0a1b", "Work");
        addAccount(two.get(), "2c3d", "Home");
        UiSettings before;
        before.linkTemplates.set("4e5f", "switcher://open/old/{link}"); // of another collector
        UiSettings applied;
        int calls = 0;
        SettingsDialog dialog(
            before, std::nullopt, true, nullptr, nullptr, false,
            [&](const UiSettings &settings, bool) {
                ++calls;
                applied = settings;
                return QString();
            },
            nullptr);
        dialog.addAppLinks(live->data());
        dialog.show();
        dialog.showPage("appLinks");
        auto *list = dialog.findChild<QTreeWidget *>("linkAccounts");
        auto *address = dialog.findChild<QLineEdit *>("linkTemplate");
        const auto *hint = dialog.findChild<QLabel *>("linkHint");
        QVERIFY(list && address && hint);
        QVERIFY(hint->isVisible() && !address->isEnabled()); // no collector yet
        QVERIFY(live->connect());
        QCOMPARE(list->topLevelItemCount(), 2);
        QVERIFY(!hint->isVisible() && address->isEnabled());

        const auto choose = [list](const QString &name) {
            list->setCurrentItem(list->findItems(name, Qt::MatchExactly).value(0));
        };
        const auto type = [address](const QString &text) {
            address->selectAll();
            address->insert(text);
        };
        choose("Work");
        type(" switcher://open/work/{link} ");
        choose("Home");
        QCOMPARE(address->text(), QString());
        type("switcher://open/home");

        // One without a place for the link is told, and nothing is taken.
        choose("Work");
        dialog.showPage("general");
        dialog.okButton()->click();
        QCOMPARE(calls, 0);
        QCOMPARE(dialog.findChild<QTabWidget *>("pages")->currentWidget()->objectName(),
                 QStringLiteral("appLinks"));
        QCOMPARE(address->text(), QStringLiteral("switcher://open/home"));
        QVERIFY(dialog.findChild<QLabel *>("problem")->text().contains("Home"));

        type("");
        auto *middleClick = dialog.findChild<QCheckBox *>("middleClickCustom");
        QVERIFY(middleClick && middleClick->isChecked());
        middleClick->click();
        dialog.okButton()->click();
        QCOMPARE(calls, 1);
        LinkTemplates wanted = before.linkTemplates;
        wanted.set("0a1b", "switcher://open/work/{link}");
        QCOMPARE(applied.linkTemplates, wanted);
        QVERIFY(!applied.middleClickCustom);
    }

    // A window without that page takes nothing away.
    void staysWithoutItsPage()
    {
        UiSettings before;
        before.middleClickCustom = false;
        before.linkTemplates.set("0a1b", "switcher://open/work/{link}");
        UiSettings applied;
        SettingsDialog dialog(
            before, std::nullopt, true, nullptr, nullptr, false,
            [&](const UiSettings &settings, bool) {
                applied = settings;
                return QString();
            },
            nullptr);
        dialog.okButton()->click();
        QCOMPARE(applied.linkTemplates, before.linkTemplates);
        QVERIFY(!applied.middleClickCustom);
    }

    void bothLinksCanBeOpened()
    {
        if (!desktop::hasProgramFor("https"))
            QSKIP("This system does not say which programs it has.");
        addAccount(one.get(), "0a1b", "Work");
        Event open = one->turn(live->now());
        open.open = OpenLinks{{}, "claude://claude.ai/code/session_01AB", {}};
        live->board().apply({open});
        QVERIFY(live->connect());
        LinkTemplates templates;
        templates.set("0a1b", "https://example.com/open?url={link_encoded}");
        live->data().setLinkTemplates(templates);
        UrlSink sink;
        QMenu menu;
        SessionCommands::addOpen(&menu, live->data(), session(*one));
        auto *item = menu.findChild<QAction *>("openInApp");
        QVERIFY(item);
        item->trigger();
        QCOMPARE(sink.opened.toEncoded(),
                 QByteArray("https://example.com/open?url="
                            "claude%3A%2F%2Fclaude.ai%2Fcode%2Fsession_01AB"));

        // The fixture has sessions of another account, so the items name this one.
        // The link itself has an item of its own where the app is on this computer.
        const bool hasApp = desktop::hasProgramFor("claude");
        auto *plain = menu.findChild<QAction *>("openDefault");
        QCOMPARE(plain != nullptr, hasApp);
        QCOMPARE(item->text(), hasApp ? QStringLiteral("Open in Claude (Work) with the Custom Link")
                                      : QStringLiteral("Open in Claude (Work)"));
        if (plain) {
            QCOMPARE(plain->text(), QStringLiteral("Open in Claude (Work)"));
            plain->trigger();
            QCOMPARE(sink.opened, QUrl(open.open->app));
        }

        // A middle click takes the one that the settings say, and the custom one at first.
        const auto middleClick = [&](Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            sink.opened.clear();
            return SessionCommands::openAtMiddleClick(live->data(), one->key(), modifiers);
        };
        QVERIFY(middleClick());
        QCOMPARE(sink.opened.host(), QStringLiteral("example.com"));
        live->data().setMiddleClickCustom(false);
        QVERIFY(middleClick());
        // Without the app there is only the custom one.
        QCOMPARE(sink.opened.host(),
                 hasApp ? QStringLiteral("claude.ai") : QStringLiteral("example.com"));
        QVERIFY(!middleClick(Qt::ShiftModifier)); // it has no page

        // So has the arrow of the button in the details, which follows the settings.
        SessionView view(live->data(), one->key());
        auto *button = view.findChild<QToolButton *>("openButton");
        auto *ofView = view.findChild<QAction *>("openDefault");
        QVERIFY(button && ofView);
        QCOMPARE(ofView->isVisible(), hasApp);
        QCOMPARE(button->text(), item->text()); // each text has one meaning
        sink.opened.clear();
        button->click();
        QCOMPARE(sink.opened.host(), QStringLiteral("example.com"));
        if (hasApp) {
            ofView->trigger();
            QCOMPARE(sink.opened, QUrl(open.open->app));
        }
        live->data().setLinkTemplates({});
        QVERIFY(!ofView->isVisible());
        QCOMPARE(button->text().contains("Custom"), false);
        QMenu without;
        SessionCommands::addOpen(&without, live->data(), session(*one));
        QVERIFY(!without.findChild<QAction *>("openDefault"));
    }

private:
    void addAccount(Script *script, const QString &id, const QString &name)
    {
        Event event = script->turn(live->now());
        event.accountId = id;
        event.accountPlace = "~/.claude";
        live->board().apply({event});
        live->board().setAccountName(id, name);
    }
};

QTEST_MAIN(AppLinksTest)
#include "tst_applinks.moc"
