// The session list as a widget, over the real collector: what it shows, its menus, dragging, and
// the dialogs that change it.
#include "LivePanels.h"
#include "UrlSink.h"
#include "platform/gui/Desktop.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/rows/SessionParts.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/ValueChip.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDropEvent>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>
#include <QToolButton>
#include <QTreeWidget>

using namespace highraven;
using namespace highraven::testing;

namespace
{

struct FixedRow {
    QString key;
    bool operator==(const FixedRow &) const = default;
};

class FixedRows : public RowModelOf<FixedRow>
{
public:
    FixedRows() { setRows({{"a"}, {"b"}, {"c"}}); }
    QVariant data(const QModelIndex &index, int role) const override
    {
        return role == Qt::DisplayRole ? keyAt(index.row()) : QVariant();
    }
};

// Its rows have a second line in a narrow view.
class FoldingDelegate : public RowDelegate
{
public:
    using RowDelegate::RowDelegate;

    RowDrawing arrange(const QModelIndex &index, int /*width*/, int viewWidth,
                       const RowStyle &style) const override
    {
        RowDrawing drawing;
        drawing.height = heightOf(index, viewWidth, style);
        return drawing;
    }
    int heightOf(const QModelIndex & /*index*/, int viewWidth,
                 const RowStyle & /*style*/) const override
    {
        return viewWidth < 400 ? 40 : 20;
    }
};

} // namespace

class SessionPanelTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<LivePanels>();
        const Time now = live->now();
        one = std::make_unique<Script>("one");
        two = std::make_unique<Script>("two");
        three = std::make_unique<Script>("three", "example/site");
        QList<Event> events;
        const auto titled = [&](Event event, const QString &title) {
            event.title = title;
            event.titleSource = TitleSource::Custom;
            events << event;
        };
        titled(one->start(now - std::chrono::hours(1)), "First");
        titled(two->start(now - std::chrono::minutes(50)), "Second");
        titled(three->start(now - std::chrono::minutes(40)), "Third");
        events << one->turn(now - std::chrono::minutes(30))
               << two->turn(now - std::chrono::minutes(9))
               << one->question(now - std::chrono::minutes(5), "Which of the two?");
        Event link = two->event(EventType::PullRequestLink, now - std::chrono::minutes(8));
        link.prUrls = QStringList{"https://github.com/example/shop/pull/7"};
        events << link;
        live->board().apply(events);
    }

    void cleanup()
    {
        panel.reset();
        live.reset();
    }

    void showsGroupsAndCounts()
    {
        start();
        QCOMPARE(titles(), (QStringList{"example/shop", "laptop", "First", "Second", "example/site",
                                        "laptop", "Third"}));
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        QSignalSpy counts(panel.get(), &PanelWidget::countsChanged);
        live->board().apply({two->ask(live->now(), "May I?")});
        QTRY_COMPARE(panel->counts(), QStringLiteral("3 · 2 need input"));
        QVERIFY(!counts.isEmpty());
    }

    // A click on a header closes the group and the settings keep that. A session does not react.
    void collapsing()
    {
        start();
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        click("example/shop");
        QCOMPARE(titles(), (QStringList{"example/shop", "example/site", "laptop", "Third"}));
        QCOMPARE(saved.size(), 1);
        const QJsonObject settings = panel->saved(); // without asking to save
        click("Third");
        QCOMPARE(saved.size(), 1);

        panel = live->make("sessions", settings); // as after a restart
        show();
        QTRY_COMPARE(titles(), (QStringList{"example/shop", "example/site", "laptop", "Third"}));

        // By the keys, too.
        list()->setCurrentIndex(indexOf(list(), "example/shop"));
        QTest::keyClick(list(), Qt::Key_Left); // is closed already
        QCOMPARE(list()->model()->rowCount(), 4);
        QTest::keyClick(list(), Qt::Key_Right);
        QCOMPARE(list()->model()->rowCount(), 7);
        QCOMPARE(list()->currentIndex().data().toString(), QStringLiteral("example/shop"));
        QTest::keyClick(list(), Qt::Key_Return);
        QCOMPARE(list()->model()->rowCount(), 4);

        QMenu menu;
        sessions()->fillMenu(&menu, {});
        actionOf(menu, "Collapse All Groups")->trigger();
        QCOMPARE(titles(), (QStringList{"example/shop", "example/site"}));
        actionOf(menu, "Expand All Groups")->trigger();
        QCOMPARE(list()->model()->rowCount(), 7);
    }

    void opensTheDetails()
    {
        start();
        const QPoint at = middleOf(list(), "Third");
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QVERIFY(!windowNamed("sessionDetails"));
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), three->key());
        // One for each session.
        QTest::keyClick(list(), Qt::Key_Return);
        int count = 0;
        for (const QWidget *widget : QApplication::topLevelWidgets())
            count += widget->objectName() == "sessionDetails" && widget->isVisible() ? 1 : 0;
        QCOMPARE(count, 1);
        details->close();
    }

    void opensLinks()
    {
        start();
        QUrl opened;
        list()->setOpenLink([&](const QUrl &url) { opened = url; });
        const QModelIndex index = indexOf(list(), "Second");
        const QRect row = list()->visualRect(index);
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        QPoint link;
        const RowDrawing drawing =
            delegate->arrange(index, row.width(), list()->width(), delegate->styleOf(*list()));
        for (const RowPart &part : drawing.parts) {
            if (!part.link.isEmpty())
                link = row.topLeft() + part.rect.center();
        }
        QVERIFY(!link.isNull());
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, link);
        QCOMPARE(opened, QUrl("https://github.com/example/shop/pull/7"));
        // Two quick clicks on it are not a double click on the row.
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, link);
        QVERIFY(!windowNamed("sessionDetails"));
    }

    void opensItInItsApp()
    {
        Event open = one->turn(live->now());
        open.open =
            OpenLinks{"https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB",
                      "claude://claude.ai/epitaxy/local_1a"};
        live->board().apply({open});
        live->panels.choice.self = "laptop"; // where the session is
        start();
        QVERIFY(!menuOf("Second")->findChild<QAction *>("openInApp")); // has no links

        UrlSink sink;
        const auto menu = menuOf("First");
        auto *item = menu->findChild<QAction *>("openInApp");
        QVERIFY(item);
        QCOMPARE(item->text(), QStringLiteral("Open in Claude"));
        item->trigger();
        // The app is on this computer, or it is not.
        const bool hasApp = desktop::hasProgramFor("claude");
        QCOMPARE(sink.opened, QUrl(hasApp ? open.open->local : open.open->web));
        auto *page = menu->findChild<QAction *>("openPage");
        QCOMPARE(page != nullptr, hasApp);
        if (page) {
            page->trigger();
            QCOMPARE(sink.opened, QUrl(open.open->web));
        }

        // With a second account, it says which one the app must show.
        Script other("other");
        Event start = other.start(live->now());
        start.account = "home";
        live->board().apply({start});
        QTRY_COMPARE(menuOf("First")->findChild<QAction *>("openInApp")->text(),
                     QStringLiteral("Open in Claude (work)"));
    }

    void middleClickOpensItInItsApp()
    {
        Event open = one->turn(live->now());
        open.open = OpenLinks{
            "https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB", {}};
        Event onlyPage = three->turn(live->now());
        onlyPage.open = OpenLinks{"https://claude.ai/code/session_02CD", {}, {}};
        live->board().apply({open, onlyPage});
        start();
        UrlSink sink;
        const auto middle = [this](const QString &text,
                                   Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QTest::mouseClick(list()->viewport(), Qt::MiddleButton, modifiers,
                              middleOf(list(), text));
        };
        click("Third"); // selected, and stays so
        middle("First");
        // Never the page in place of the app, which this computer has or has not.
        QCOMPARE(sink.opened, desktop::hasProgramFor("claude") ? QUrl(open.open->app) : QUrl());
        sink.opened.clear();
        middle("Third");
        QVERIFY(sink.opened.isEmpty());
        // With Shift always the page.
        middle("Third", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(onlyPage.open->web));
        middle("First", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(open.open->web));
        QCOMPARE(list()->selectionModel()->selectedIndexes(),
                 QModelIndexList{indexOf(list(), "Third")});
        QVERIFY(!windowNamed("sessionDetails"));

        // Nothing for a session without links, for a group, or when let go on another row.
        sink.opened.clear();
        middle("Second");
        middle("Second", Qt::ShiftModifier);
        const int rows = list()->model()->rowCount();
        middle("example/shop");
        QCOMPARE(list()->model()->rowCount(), rows);
        QTest::mousePress(list()->viewport(), Qt::MiddleButton, Qt::ShiftModifier,
                          middleOf(list(), "First"));
        QTest::mouseRelease(list()->viewport(), Qt::MiddleButton, Qt::ShiftModifier,
                            middleOf(list(), "Third"));
        QVERIFY(sink.opened.isEmpty());
    }

    void categoriesFromTheMenu()
    {
        const Category work = live->board().addCategory("Client & work", "#3b82f6");
        start();
        QTRY_COMPARE(live->data().categories().categories.size(), 1);
        {
            const auto menu = menuOf("First");
            QAction *choice = actionOf(*menu, "Client && work");
            QVERIFY(choice && !choice->isChecked());
            QVERIFY(actionOf(*menu, "The Project's Default")->isChecked());
            choice->trigger();
        }
        QTRY_COMPARE(session(*one).category.id, work.id);
        QCOMPARE(session(*one).category.source, SessionCategory::Source::Manual);
        // The lists hear of a change a moment after the data has it.
        QTRY_VERIFY(actionOf(*menuOf("First"), "Client && work")->isChecked());
        actionOf(*menuOf("First"), "The Project's Default")->trigger();
        QTRY_COMPARE(session(*one).category.id, qint64(0));

        // Of the project, from its header: for all its sessions.
        {
            const auto menu = menuOf("example/shop");
            auto *choices = menu->findChild<QMenu *>("projectCategoryMenu");
            QVERIFY(choices);
            actionOf(*choices, "Client && work")->trigger();
        }
        QTRY_COMPARE(session(*two).category.id, work.id);
        QCOMPARE(session(*one).category.source, SessionCategory::Source::Project);
        QCOMPARE(session(*three).category.id, qint64(0));
    }

    void archiving()
    {
        start();
        list()->selectionModel()->select(indexOf(list(), "First"), QItemSelectionModel::Select);
        list()->selectionModel()->select(indexOf(list(), "Second"), QItemSelectionModel::Select);
        QMenu menu;
        sessions()->fillMenu(&menu, indexOf(list(), "First"));
        QVERIFY(!actionOf(menu, "Details...")); // of several
        menu.findChild<QAction *>("archive")->trigger();
        QTRY_COMPARE(titles(), (QStringList{"example/site", "laptop", "Third"}));

        // Shown with the switch, with the way back.
        QMenu panelMenu;
        panel->addMenuActions(&panelMenu);
        actionOf(panelMenu, "Archived Sessions")->trigger();
        QTRY_VERIFY(rowOf(list(), "First") >= 0);
        menuOf("First")->findChild<QAction *>("bringBack")->trigger();
        QTRY_VERIFY(!session(*one).archived);
    }

    // The list itself never moves or removes a row: the collector says where a session is.
    void dragging()
    {
        const Category work = live->board().addCategory("Work", {});
        live->board().setSessionCategory(three->key(), work.id);
        start({{"group", QJsonArray{"category"}}});
        QCOMPARE(titles(), (QStringList{"Work", "Third", "Uncategorized", "First", "Second"}));
        const std::unique_ptr<QMimeData> mime(
            list()->model()->mimeData({indexOf(list(), "First"), indexOf(list(), "Second")}));
        QVERIFY(mime);

        drop(*mime, "First"); // where they are already
        QCOMPARE(titles().size(), 5);
        QVERIFY(drop(*mime, "Work"));
        QCOMPARE(titles().size(), 5);
        QTRY_COMPARE(session(*one).category.id, work.id);
        QTRY_COMPARE(session(*two).category.id, work.id);
        QTRY_COMPARE(titles().size(), 4);
        // Onto a session: the group that it is in. Uncategorized has gone with its last session.
        live->board().setSessionCategory(three->key(), 0);
        QTRY_COMPARE(titles(), (QStringList{"Work", "First", "Second", "Uncategorized", "Third"}));
        const std::unique_ptr<QMimeData> other(
            list()->model()->mimeData({indexOf(list(), "First")}));
        QVERIFY(drop(*other, "Third"));
        QTRY_COMPARE(session(*one).category.id, qint64(0));

        // With other groups there is nowhere to drop.
        panel->setSettings({{"group", QJsonArray{"project"}}});
        QVERIFY(!drop(*other, "example/site"));
    }

    // What the user looks at stays in its place when sessions come above it.
    void keepsItsPlace()
    {
        QList<Event> events;
        std::vector<Script> scripts;
        for (int i = 0; i < 40; ++i)
            scripts.emplace_back(QStringLiteral("s%1").arg(i, 2, 10, QLatin1Char('0')));
        for (Script &script : scripts) {
            Event event = script.start(live->now() - std::chrono::hours(2));
            event.title = script.key();
            event.titleSource = TitleSource::Custom;
            events << event;
        }
        live->board().apply(events);
        start({{"group", QJsonArray()}, {"order", "title"}});
        list()->scrollTo(indexOf(list(), "claude:s30"), QAbstractItemView::PositionAtTop);
        QVERIFY(list()->verticalScrollBar()->value() > 0);
        list()->setCurrentIndex(indexOf(list(), "claude:s31"));
        const int top = list()->visualRect(indexOf(list(), "claude:s30")).top();

        Script early("new");
        Event event = early.start(live->now());
        event.title = "An early one";
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
        QTRY_VERIFY(rowOf(list(), "An early one") >= 0);
        QCOMPARE(list()->visualRect(indexOf(list(), "claude:s30")).top(), top);
        QCOMPARE(list()->currentIndex().data().toString(), QStringLiteral("claude:s31"));
        QCOMPARE(list()->selectionModel()->selectedIndexes().size(), 1);
    }

    void emptyAndFiltered()
    {
        start({{"filter", only("project", "nothing")}});
        QVERIFY(list()->isHidden());
        QWidget *message = panel->findChild<QWidget *>("emptyPanel");
        QVERIFY(message && message->isVisible());
        QCOMPARE(panel->counts(), QString());

        inDialog("panelSettingsDialog", [](QWidget *dialog) {
            dialog->findChild<QPushButton *>("clearFilter")->click();
            qobject_cast<QDialog *>(dialog)->accept();
        });
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        message->findChild<QPushButton *>()->click();
        QTRY_COMPARE(saved.size(), 1);
        QVERIFY(list()->isVisible());
        QVERIFY(!panel->settings().contains("filter") ||
                panel->settings().value("filter").toObject().isEmpty());

        // That lasts until the program ends, unless it is saved.
        QCOMPARE(panel->saved(), (QJsonObject{{"filter", only("project", "nothing")}}));

        // A category that the collector does not have is named, and not lost.
        panel->setSettings({{"filter", only("category", "Gone")}});
        auto *note = panel->findChild<QLabel *>("panelNote");
        QVERIFY(note->isVisible());
        QCOMPARE(note->text(), QStringLiteral("Home has no category \"Gone\"."));
        live->board().addCategory("gone", {});
        QTRY_VERIFY(!note->isVisible());
    }

    void savingAndReverting()
    {
        QVERIFY(live->connect());
        for (const char *type : {"sessions", "activity", "notifications", "hours"}) {
            panel = live->make(type, {{"filter", only("project", "example/shop")}});
            show();
            auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
            QVERIFY(button);
            const auto command = [&](const QString &name, bool isEnabled) {
                QMenu menu;
                panel->addMenuActions(&menu);
                auto *action = menu.findChild<QAction *>(name);
                QVERIFY(action);
                QCOMPARE(action->isEnabled(), isEnabled);
                action->trigger();
            };
            const auto project = [&](const QJsonObject &settings) {
                return SessionFilter::fromJson(settings.value("filter").toObject()).project.include;
            };
            // The form, with what is chosen in it and how it is left.
            const auto edit = [&](const QString &chip, const char *leaveBy) {
                bool isWarned = false;
                inDialog("panelSettingsDialog", [&](QWidget *dialog) {
                    dialog->findChild<QPushButton *>("clearFilter")->click();
                    chipOf(*dialog, "filterProject", chip)->click();
                    isWarned = dialog->findChild<QWidget *>("notSaved")->isVisible();
                    if (leaveBy)
                        dialog->findChild<QPushButton *>(leaveBy)->click();
                    else
                        qobject_cast<QDialog *>(dialog)->accept();
                });
                button->click();
                return isWarned;
            };
            QVERIFY(!button->toolTip().contains("not saved"));
            command("saveSettings", false);
            command("revertSettings", false);

            QVERIFY(edit("example/site", nullptr));
            QCOMPARE(project(panel->settings()), QStringList{"example/site"});
            QCOMPARE(project(panel->saved()), QStringList{"example/shop"});
            QVERIFY(button->toolTip().contains("not saved"));
            command("revertSettings", true);
            QCOMPARE(project(panel->settings()), QStringList{"example/shop"});
            QVERIFY(!button->toolTip().contains("not saved"));

            QVERIFY(edit("example/site", nullptr));
            command("saveSettings", true);
            QCOMPARE(project(panel->saved()), QStringList{"example/site"});
            QVERIFY(!button->toolTip().contains("not saved"));

            QVERIFY(edit("example/shop", "save"));
            QCOMPARE(project(panel->settings()), QStringList{"example/shop"});
            QCOMPARE(project(panel->saved()), QStringList{"example/shop"});
            QVERIFY(!edit("example/shop", nullptr)); // the same again
            panel.reset();
        }
    }

    // The closed groups are saved at once, and nothing that is not saved with them.
    void collapsingSavesNothingElse()
    {
        start();
        QMenu menu;
        panel->addMenuActions(&menu);
        actionOf(menu, "Summaries")->trigger();
        click("example/shop");
        const SessionListSettings saved = SessionListSettings::fromJson(panel->saved());
        QVERIFY(saved.summaries);
        QCOMPARE(saved.collapsed.size(), 1);
        QVERIFY(!panel->settings().value("summaries").toBool());

        menu.clear();
        panel->addMenuActions(&menu);
        actionOf(menu, "Revert to Saved")->trigger();
        QVERIFY(panel->settings().value("summaries").toBool());
        QCOMPARE(titles(), (QStringList{"example/shop", "example/site", "laptop", "Third"}));
    }

    void withoutTheCollector()
    {
        start();
        auto *note = panel->findChild<QLabel *>("panelNote");
        QVERIFY(!note->isVisible());
        live->panels.choice.known[0].address = "127.0.0.1:1";
        live->data().client().reconnect();
        QTRY_VERIFY(note->isVisible());
        QVERIFY(note->text().startsWith("Home does not answer. This is from "));
        QCOMPARE(list()->model()->rowCount(), 7); // still there
        const auto menu = menuOf("First");
        QVERIFY(!menu->findChild<QAction *>("archive")->isEnabled());
        QVERIFY(!menu->findChild<QMenu *>("categoryMenu")->isEnabled());
        QVERIFY(!(list()->model()->flags(indexOf(list(), "First")) & Qt::ItemIsDropEnabled));

        live->panels.choice.known[0].address = live->server.place();
        live->data().client().reconnect();
        QTRY_VERIFY(!note->isVisible());
    }

    void chips()
    {
        ValueChip chip("shop", "example/shop");
        QSignalSpy changed(&chip, &ValueChip::choiceChanged);
        using enum ValueChip::Choice;
        for (const ValueChip::Choice choice : {Only, Not, Any, Only}) {
            QTest::keyClick(&chip, Qt::Key_Space);
            QCOMPARE(chip.choice(), choice);
        }
        QCOMPARE(changed.size(), 4);
        // A change does not move the ones beside it.
        const QSize size = chip.sizeHint();
        chip.setChoice(Any);
        QCOMPARE(chip.sizeHint(), size);
    }

    void filterForm()
    {
        live->board().addCategory("Work", {});
        QVERIFY(live->connect());
        SessionFilter filter;
        filter.project.include = {"example/shop", "example/gone"};
        filter.category.exclude = {"work"}; // whatever its case
        filter.agent.include = {"other"};
        filter.maxAge = std::chrono::hours(5);
        FilterForm form(live->data(), filter);
        QCOMPARE(chipsOf(form, "filterProject"),
                 (QStringList{"+example/shop", "example/site", "+example/gone (gone)"}));
        QCOMPARE(chipsOf(form, "filterCategory"), (QStringList{"-Work", ""}));
        QCOMPARE(form.filter().project, filter.project);
        QCOMPARE(form.filter().agent, filter.agent);
        QCOMPARE(form.filter().maxAge, filter.maxAge);

        QSignalSpy changed(&form, &FilterForm::changed);
        chipOf(form, "filterState", "ended")->click();
        chipOf(form, "filterState", "ended")->click();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(form.filter().state.exclude, QStringList{"ended"});
        form.clear();
        QVERIFY(form.filter().isEmpty());
    }

    void groupEditor()
    {
        GroupEditor editor({GroupLevel::Project, GroupLevel::Machine});
        const auto box = [&](int level) {
            return editor.findChild<QComboBox *>(QStringLiteral("groupLevel%1").arg(level));
        };
        const auto choose = [&](int level, const QString &text) {
            const int at = box(level)->findText(text);
            QVERIFY2(at >= 0, qPrintable(text));
            box(level)->setCurrentIndex(at);
            emit box(level)->activated(at);
        };
        QVERIFY(!box(2)->isHidden() && box(3)->isHidden());
        choose(2, "then State");
        QCOMPARE(editor.group(),
                 (QList{GroupLevel::Project, GroupLevel::Machine, GroupLevel::State}));
        QVERIFY(!box(3)->isHidden());
        QCOMPARE(box(1)->findText("then Project"), -1); // it is outside already
        choose(0, "State");                             // comes out from the third
        QCOMPARE(editor.group(), (QList{GroupLevel::State, GroupLevel::Machine}));
        choose(1, "No subgroups");
        QCOMPARE(editor.group(), QList{GroupLevel::State});
        choose(0, "No groups");
        QVERIFY(editor.group().isEmpty());
    }

    void settingsDialog()
    {
        QVERIFY(live->connect());
        SessionListSettings settings;
        settings.collapsed = {"project=a"};
        settings.stored = {{"later", 1}};
        PanelSettingsDialog dialog(live->data(), settings, settings, nullptr);
        QVERIFY(dialog.findChild<QWidget *>("notSaved")->isHidden());
        QVERIFY(!dialog.findChild<QPushButton *>("save")->isEnabled());
        // High enough for the form, also without the notice, or as high as the screen lets it be.
        QVERIFY(dialog.height() >=
                std::min(560, dialog.screen()->availableGeometry().height() / 2));
        // A switch takes a click on its text too.
        auto *archived = dialog.findChild<QCheckBox *>("archived");
        QTest::mouseClick(archived, Qt::LeftButton, Qt::NoModifier, QPoint(4, 4));
        QVERIFY(archived->isChecked());
        dialog.findChild<QCheckBox *>("summaries")->click();
        auto *order = dialog.findChild<QComboBox *>("order");
        order->setCurrentIndex(order->findData(int(SessionOrder::Title)));
        const SessionListSettings chosen = dialog.settings();
        QVERIFY(chosen.archived && chosen.ended && !chosen.summaries);
        QCOMPARE(chosen.order, SessionOrder::Title);
        QCOMPARE(chosen.collapsed, settings.collapsed);
        QCOMPARE(chosen.toJson().value("later").toInt(), 1);
        // It says that this is not saved, and goes back, also to a value that is gone.
        QVERIFY(!dialog.findChild<QWidget *>("notSaved")->isHidden());
        QVERIFY(dialog.findChild<QPushButton *>("save")->isEnabled());
        SessionListSettings saved = settings;
        saved.filter.project.include = {"example/gone"};
        PanelSettingsDialog other(live->data(), chosen, saved, nullptr);
        QVERIFY(!other.findChild<QWidget *>("notSaved")->isHidden());
        other.findChild<QPushButton *>("revertToSaved")->click();
        QVERIFY(other.findChild<QWidget *>("notSaved")->isHidden());
        QCOMPARE(other.settings().filter, saved.filter);
        QCOMPARE(other.settings().order, saved.order);
        QVERIFY(!other.settings().archived && other.settings().summaries);
        QVERIFY(!other.isToSave());
        // The other panels have a filter and the columns of their lines.
        const FilterSettings stored = FilterSettings::fromJson({{"later", 1}});
        const PanelSettingsDialog lines(live->data(), stored, stored,
                                        {GroupLevel::Machine, GroupLevel::Account}, nullptr);
        QVERIFY(!lines.findChild<QComboBox *>("order"));
        QVERIFY(lines.findChild<QWidget *>("notSaved")->isHidden());
        auto *account = lines.findChild<QCheckBox *>("accountColumn");
        QVERIFY(account && !account->isChecked() && lines.findChild<QCheckBox *>("machineColumn"));
        account->click();
        QVERIFY(!lines.findChild<QWidget *>("notSaved")->isHidden());
        const QJsonObject kept = lines.filterSettings().toJson();
        QCOMPARE(kept, (QJsonObject{{"later", 1}, {"columns", QJsonArray{"account"}}}));
        QCOMPARE(FilterSettings::fromJson(kept).columns, QList{GroupLevel::Account});
        lines.findChild<QPushButton *>("revertToSaved")->click();
        QCOMPARE(lines.filterSettings().toJson(), stored.stored);
    }

    // The order and the case of the values change nothing in what a filter lets in.
    void sameFilters()
    {
        SessionFilter a;
        a.project.include = {"shop", "site"};
        a.category.exclude = {"work"};
        SessionFilter b;
        b.project.include = {"site", "shop"};
        b.category.exclude = {"Work"};
        QVERIFY(isSame(a, b));
        b.maxAge = std::chrono::hours(1);
        QVERIFY(!isSame(a, b));
        b = a;
        std::swap(b.project.include, b.project.exclude);
        QVERIFY(!isSame(a, b));
    }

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

    // What is only guessed looks otherwise, and what an agent cannot report has a dash.
    void guessesAndAgents()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto partsOf = [&](RowPart::Kind kind) {
            live->data().put(session);
            QCoreApplication::processEvents();
            std::vector<RowPart> parts;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), 1400, 1400, style).parts) {
                if (part.kind == kind)
                    parts.push_back(part);
            }
            return parts;
        };
        const auto dashes = [&] {
            QStringList why;
            for (const RowPart &part : partsOf(RowPart::Kind::Text)) {
                if (part.text == QStringLiteral(u"\u2013"))
                    why << part.toolTip;
            }
            return why;
        };

        session.state = SessionState::NeedsInput;
        session.tokens.reset();
        QVERIFY(!partsOf(RowPart::Kind::Badge).front().isGuess);
        QCOMPARE(partsOf(RowPart::Kind::Badge).front().text, QStringLiteral("Needs input"));
        QCOMPARE(partsOf(RowPart::Kind::Pill).front().icon, icons::Icon::AgentClaude);
        QVERIFY(partsOf(RowPart::Kind::Pill).front().toolTip.startsWith("Agent: Claude Code"));
        QCOMPARE(dashes(), QStringList());

        session.agent = "codex";
        session.stateConfidence = Confidence::Inferred;
        session.stateOrigin = EventOrigin::Process;
        session.stateEvent = "Asks";
        session.capabilities.emplace().tokens = Capabilities::TokenUse::None;
        const RowPart badge = partsOf(RowPart::Kind::Badge).front();
        QVERIFY(badge.isGuess);
        QCOMPARE(badge.text, QStringLiteral("May need you"));
        QVERIFY(badge.toolTip.contains("This is a guess: Known from the agent's process"));
        QCOMPARE(partsOf(RowPart::Kind::Pill).front().icon, icons::Icon::AgentCodex);
        QCOMPARE(partsOf(RowPart::Kind::Pill).front().text, QStringLiteral("Codex"));
        QCOMPARE(dashes(), QStringList{"No use of tokens from Codex"});

        session.tokens.emplace().context = 31000;
        session.capabilities->tokens = Capabilities::TokenUse::PerTurn;
        session.capabilities->contextWindow = false;
        QCOMPARE(dashes(), QStringList{"No context window from Codex"});

        session.state = SessionState::Ended;
        session.stateConfidence = Confidence::NotSaid;
        session.stateOrigin = EventOrigin::Liveness;
        session.stateEvent.clear();
        QVERIFY(partsOf(RowPart::Kind::Badge).front().toolTip.endsWith("Its process ended"));
        session.stateEventAt = session.lastEventAt;
        QVERIFY(partsOf(RowPart::Kind::Badge)
                    .front()
                    .toolTip.contains("Its process was gone by then. It was last heard of at "));

        session.agent = "another";
        session.state = SessionState::Unknown;
        session.stateConfidence = Confidence::NotSaid;
        QVERIFY(partsOf(RowPart::Kind::Badge).front().toolTip.contains("Nothing has said yet"));
        QCOMPARE(partsOf(RowPart::Kind::Pill).front().icon, icons::Icon::Agent);
        panel->setSettings({{"group", QJsonArray{"agent"}}});
        QCoreApplication::processEvents();
        for (const RowPart &pill : partsOf(RowPart::Kind::Pill))
            QVERIFY(!pill.toolTip.startsWith("Agent")); // the group names it
    }

    // What the groups do not name is in pills after the title. Where they do not fit, the long ones
    // are cut first, and then the last ones are left out.
    void fieldPills()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        session.project = "example/a-project-with-a-rather-long-name";
        session.machine = "laptop";
        session.account = "work";
        live->data().put(session);
        QCoreApplication::processEvents();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto pillsAt = [&](int width) {
            const RowDrawing drawing =
                delegate->arrange(indexOf(list(), "Second"), width, width, style);
            std::vector<RowPart> pills;
            for (const RowPart &part : drawing.parts) {
                if (part.kind == RowPart::Kind::Pill)
                    pills.push_back(part);
            }
            return pills;
        };

        const std::vector<RowPart> wide = pillsAt(1400);
        QCOMPARE(wide.size(), size_t(4));
        QCOMPARE(wide[0].text, QStringLiteral("Claude Code"));
        QVERIFY(wide[0].toolTip.startsWith("Agent: Claude Code"));
        QCOMPARE(wide[1].text, session.project);
        QCOMPARE(wide[1].toolTip, QStringLiteral("Project: ") + session.project);
        QCOMPARE(wide[2].toolTip, QStringLiteral("Machine: laptop"));
        QCOMPARE(wide[3].toolTip, QStringLiteral("Account: work"));

        const QStringList names{"Claude Code", session.project, session.machine, session.account};
        bool hasLeftOneOut = false;
        bool hasCutOne = false;
        bool hasOnlyIcon = false;
        for (int width = 120; width < 600; width += 10) { // on a line of their own
            const std::vector<RowPart> pills = pillsAt(width);
            hasLeftOneOut |= pills.size() < 4;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), width, width, style).parts) {
                if (part.kind == RowPart::Kind::Icon) {
                    hasOnlyIcon = true;
                    QVERIFY(pills.empty());
                    QCOMPARE(part.icon, icons::Icon::AgentClaude);
                    QVERIFY(part.toolTip.startsWith("Agent: Claude Code"));
                }
            }
            if (pills.size() == 4 && pills[1].rect.width() < wide[1].rect.width()) {
                hasCutOne = true;
                QVERIFY(pills[1].rect.width() >= pills[2].rect.width());
            }
            for (size_t i = 0; i < pills.size(); ++i) {
                QCOMPARE(pills[i].text, names.at(qsizetype(i)));
                QVERIFY(i == 0 || pills[i].rect.left() > pills[i - 1].rect.right());
            }
        }
        QVERIFY(hasLeftOneOut);
        QVERIFY(hasCutOne);
        QVERIFY(hasOnlyIcon);

        // Names shorter than what is left of a cut one.
        session.project = "a";
        session.machine = "b";
        session.account = "c";
        live->data().put(session);
        QCoreApplication::processEvents();
        QCOMPARE(pillsAt(1400).size(), size_t(4));
        QCOMPARE(pillsAt(590).size(), size_t(4));

        panel->setSettings({{"group", QJsonArray{"agent", "project", "machine", "account"}}});
        QCoreApplication::processEvents();
        QVERIFY(pillsAt(1400).empty());
    }

    // The list has the repositories that the session works in now, and the details window all.
    void activeRepositories()
    {
        using Repos = SessionParts::Repos;
        const Time prompt = timeFromText(u"2026-03-02T10:00:00Z");
        Session session;
        const auto add = [&](const QString &branch, Time touched) {
            Repo repo;
            repo.dir = branch;
            repo.repo = "github.com/example/shop";
            repo.branch = branch;
            repo.touchedAt = touched;
            session.repos.append(repo);
        };
        const auto lines = [&](Repos which) {
            const RowStyle style{QFont(), QPalette()};
            QStringList lines;
            for (int i = 0; i < SessionParts::repoLines(session, which); ++i) {
                RowDrawing drawing;
                RowLine line(drawing, style, 0, 600, 0, 20);
                SessionParts::addRepoLine(line, session, which, i, prompt);
                lines.append(drawing.parts.front().text.section(QStringLiteral(" · "), 1));
            }
            return lines;
        };
        QCOMPARE(lines(Repos::Active), QStringList());
        add("now", prompt + std::chrono::minutes(5));
        add("before", prompt - std::chrono::minutes(9)); // it can have been touched again since
        add("old", prompt - std::chrono::hours(1));
        const QStringList all{"now", "before", "old"};
        QCOMPARE(lines(Repos::All), all);
        QCOMPARE(lines(Repos::Active), QStringList{"now"}); // no prompt is known
        session.lastPromptAt = prompt;
        QCOMPARE(lines(Repos::Active), (QStringList{"now", "before"}));
        session.lastPromptAt = prompt + std::chrono::hours(2); // and nothing was touched since
        QCOMPARE(lines(Repos::Active), QStringList{"now"});

        PullStatus pull;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.number = 7;
        pull.state = "open";
        RepoStatus status;
        status.dir = "old";
        status.repo = "github.com/example/shop";
        status.pulls = {pull};
        session.forge = {status};
        QCOMPARE(lines(Repos::Active), (QStringList{"now", "old"}));
        session.forge[0].pulls[0].state = "merged";
        QCOMPARE(lines(Repos::Active), QStringList{"now"});
        QCOMPARE(lines(Repos::All), all);
    }

    // What it works on now is in the place of the summary, and only while it works.
    void currentSteps()
    {
        start();
        using Status = Task::Status;
        Session session = live->data().find(two->key())->session;
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Build", Status::InProgress, live->now() - std::chrono::minutes(43)},
                         {"Test", Status::Pending, {}}};
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto texts = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            QStringList texts;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                     .parts)
                texts << part.text;
            return texts;
        };
        QStringList shown = texts();
        QVERIFY2(shown.contains("1/3") && shown.contains("Build") && shown.contains("43 min"),
                 qPrintable(shown.join(" | ")));
        QVERIFY(!shown.contains("Something was done."));
        session.state = SessionState::Ready;
        shown = texts(); // it stopped on the way
        QVERIFY(shown.contains("1/3") && !shown.contains("Build"));
        QVERIFY(shown.contains("Something was done."));
        for (Task &task : session.tasks)
            task.status = Status::Completed;
        QVERIFY(!texts().contains("3/3"));
        session.tasks[1].status = Status::Failed; // not all of it worked out
        QVERIFY(texts().contains("2/3"));
        session.tasks[1].status = Status::Completed;

        session.state = SessionState::Working;
        session.tasks.last().status = Status::InProgress;
        QVERIFY(texts().contains("2/3"));
        QMenu menu;
        panel->addMenuActions(&menu);
        actionOf(menu, "Current Steps")->trigger();
        QCOMPARE(panel->settings().value("tasks"), QJsonValue(false));
        shown = texts();
        QVERIFY(!shown.contains("2/3") && shown.contains("Something was done."));
    }

    // Where the work starts from says nothing while it goes on in a worktree.
    void leavesOutTheMainCheckout()
    {
        using Repos = SessionParts::Repos;
        const Time prompt = timeFromText(u"2026-03-02T10:00:00Z");
        const auto repo = [](const QString &dir, const QString &name, Time touched, bool isTree) {
            Repo repo;
            repo.dir = dir;
            repo.repo = name;
            repo.branch = "b";
            repo.touchedAt = touched;
            repo.isWorktree = isTree;
            return repo;
        };
        const QString shop = "github.com/example/shop";
        const Time now = prompt + std::chrono::minutes(5);
        Session session;
        session.lastPromptAt = prompt;
        const auto active = [&] { return SessionParts::repoLines(session, Repos::Active); };

        session.repos = {repo(".", shop, now, true), repo("shop", shop, now, false)};
        QCOMPARE(active(), 1);
        QCOMPARE(SessionParts::repoLines(session, Repos::All), 2);
        std::swap(session.repos[0], session.repos[1]); // a look back at it changes nothing
        QCOMPARE(active(), 1);

        // Another repository, or one whose name is not known.
        session.repos = {repo(".", shop, now, true),
                         repo("api", "github.com/example/api", now, false),
                         repo("notes", {}, now, false)};
        QCOMPARE(active(), 3);
        // Only the session's subagents have worktrees.
        session.repos = {repo(".claude/worktrees/a", shop, now, true),
                         repo(".claude/worktrees/b", shop, now, true), repo(".", shop, now, false)};
        QCOMPARE(active(), 2);
        // It went back, and the worktree is of an earlier prompt.
        session.repos = {repo("shop", shop, now, false),
                         repo("tree", shop, prompt - std::chrono::hours(1), true)};
        QCOMPARE(active(), 1);

        // With an open pull request it stays.
        session.repos = {repo(".", shop, now, true), repo("shop", shop, now, false)};
        PullStatus pull;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.number = 7;
        pull.state = "open";
        RepoStatus status;
        status.dir = "shop";
        status.repo = shop;
        status.pulls = {pull};
        session.forge = {status};
        QCOMPARE(active(), 2);
        session.forge[0].pulls[0].state = "merged";
        QCOMPARE(active(), 1);
    }

    // The height of a row is told without arranging it, so the two have to agree.
    void heights()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        session.tasks = {{"Build all of it", Task::Status::InProgress, live->now()}};
        PullStatus pull;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.number = 7;
        pull.state = "open";
        pull.review = "approved";
        pull.polledAt = live->now();
        Checks checks;
        checks.running = checks.total = 3;
        checks.etaSeconds = 600;
        pull.checks = checks;
        RepoStatus status;
        status.repo = "github.com/example/shop";
        status.pulls = {pull};
        session.forge = {status, status};
        live->data().put(session);
        QCoreApplication::processEvents();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        bool hasTime = false;
        for (int width = 120; width < 900; width += 20) {
            for (int row = 0; row < list()->model()->rowCount(); ++row) {
                const QModelIndex index = list()->model()->index(row, 0);
                const RowDrawing drawing = delegate->arrange(index, width, width, style);
                QCOMPARE(drawing.height, delegate->heightOf(index, width, style));
                int bars = 0;
                for (const RowPart &part : drawing.parts) {
                    QVERIFY(part.rect.left() >= 0 && part.rect.right() < width);
                    QVERIFY(part.rect.bottom() < drawing.height);
                    bars += part.kind == RowPart::Kind::Segments ? 1 : 0;
                    // The time left is whole, and only after its bar.
                    if (part.text.startsWith(QLatin1Char('~'))) {
                        QVERIFY(bars > 0);
                        QVERIFY2(part.text.endsWith(" min"), qPrintable(part.text));
                        hasTime = true;
                    }
                }
            }
        }
        QVERIFY(hasTime); // in the wide ones
    }

    // Only the width changes, and with it the height of the rows. Nothing else makes this list lay
    // its rows out again, as the clock does in a panel.
    void newWidth()
    {
        FixedRows model;
        RowListView view(&model, new FoldingDelegate(&model));
        view.resize(500, 300);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        const auto tops = [&view, &model] {
            QList<int> all;
            for (int row = 0; row < model.rowCount(); ++row)
                all << view.visualRect(model.index(row)).top();
            return all;
        };
        QTRY_COMPARE(tops(), (QList{0, 20, 40}));
        view.resize(300, 300);
        QTRY_COMPARE_WITH_TIMEOUT(tops(), (QList{0, 40, 80}), 1000);
        view.resize(500, 300);
        QTRY_COMPARE_WITH_TIMEOUT(tops(), (QList{0, 20, 40}), 1000);
    }

private:
    void start(const QJsonObject &settings = {})
    {
        QVERIFY(live->connect());
        panel = live->make("sessions", settings);
        show();
    }
    void show()
    {
        panel->resize(700, 400);
        panel->show();
        QVERIFY(QTest::qWaitForWindowExposed(panel.get()));
    }
    RowListView *list() const { return panel->findChild<RowListView *>("sessionList"); }
    SessionListPanel *sessions() const { return qobject_cast<SessionListPanel *>(panel.get()); }
    QStringList titles() const
    {
        QStringList texts;
        for (int row = 0; row < list()->model()->rowCount(); ++row)
            texts << list()->model()->index(row, 0).data().toString();
        return texts;
    }
    Session session(const Script &script) const
    {
        const SessionPointer known = live->data().find(script.key());
        return known ? known->session : Session();
    }
    void click(const QString &text) const
    {
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier,
                          middleOf(list(), text));
    }
    // The menu of a row, which a right click selects first.
    std::unique_ptr<QMenu> menuOf(const QString &text) const
    {
        const QModelIndex index = indexOf(list(), text);
        list()->setCurrentIndex(index);
        auto menu = std::make_unique<QMenu>();
        sessions()->fillMenu(menu.get(), index);
        return menu;
    }
    // Drops where a drag from this list would, and says whether the list took it.
    bool drop(const QMimeData &mime, const QString &onto) const
    {
        const QPoint at = middleOf(list(), onto);
        QWidget *viewport = list()->viewport();
        QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &enter);
        QDragMoveEvent move(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
        if (!move.isAccepted()) {
            QDragLeaveEvent leave;
            QApplication::sendEvent(viewport, &leave);
            return false;
        }
        QDropEvent dropped(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &dropped);
        return dropped.isAccepted();
    }
    static QJsonObject only(const QString &field, const QString &value)
    {
        return {{field, QJsonObject{{"include", QJsonArray{value}}}}};
    }
    static ValueChip *chipOf(const QWidget &form, const QString &field, const QString &value)
    {
        for (ValueChip *chip : form.findChild<QWidget *>(field)->findChildren<ValueChip *>()) {
            if (chip->value() == value)
                return chip;
        }
        return nullptr;
    }
    static QStringList chipsOf(const FilterForm &form, const QString &field)
    {
        QStringList texts;
        for (const ValueChip *chip :
             form.findChild<QWidget *>(field)->findChildren<ValueChip *>()) {
            const char *mark = chip->choice() == ValueChip::Choice::Only  ? "+"
                               : chip->choice() == ValueChip::Choice::Not ? "-"
                                                                          : "";
            texts << mark + chip->value() + (chip->isGone() ? " (gone)" : "");
        }
        return texts;
    }

    std::unique_ptr<LivePanels> live;
    std::unique_ptr<Script> one;
    std::unique_ptr<Script> two;
    std::unique_ptr<Script> three;
    std::unique_ptr<PanelWidget> panel;
};

QTEST_MAIN(SessionPanelTest)
#include "tst_sessionpanel.moc"
