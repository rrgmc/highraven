// The settings of a panel: its filter, groups and order, the dialog that changes them, and what is
// saved.
#include "InMemorySessionPanelFixture.h"
#include "dialogs/ChoiceBar.h"
#include "mirante/look/ColorChooser.h"
#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/CountsBoard.h"
#include "ui/rows/FilterIcons.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/CountsPreview.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/LayoutPreview.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/ValueChip.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>

#include <algorithm>
#include <tuple>

using namespace highraven;
using namespace highraven::testing;

// Hides the last activity in the dialog of one layout, once it opens, and answers.
static void inLayoutDialog(QDialogButtonBox::StandardButton answer)
{
    inDialog("sessionLayoutDialog", [answer](QWidget *dialog) {
        dialog->findChild<QCheckBox *>("lastActivity")->click();
        dialog->findChild<QDialogButtonBox *>()->button(answer)->click();
    });
}

class PanelSettingsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    void emptyAndFiltered()
    {
        // A filter that matches nothing is normal: the empty list shows, with no message.
        start({{"filter", only("project", "nothing")}});
        QVERIFY(list()->isVisible());
        QCOMPARE(list()->model()->rowCount(), 0);
        const QWidget *message = panel->findChild<QWidget *>("emptyPanel");
        QVERIFY(!message || !message->isVisible());
        QCOMPARE(panel->counts(), QString());

        inDialog("panelSettingsDialog", [](QWidget *dialog) {
            dialog->findChild<QPushButton *>("clearFilter")->click();
            qobject_cast<QDialog *>(dialog)->accept();
        });
        QSignalSpy saved(panel.get(), &mirante::PanelWidget::settingsChanged);
        panel->findChild<QToolButton *>("filterButton")->click();
        QTRY_COMPARE(saved.size(), 1);
        QVERIFY(list()->isVisible());
        QVERIFY(!panel->settings().contains("filter") ||
                panel->settings().value("filter").toObject().isEmpty());

        // A category that the collector does not have is named, and not lost.
        panel->setSettings({{"filter", only("category", "Gone")}});
        auto *note = panel->findChild<QLabel *>("panelNote");
        QVERIFY(note->isVisible());
        QCOMPARE(note->text(), QStringLiteral("Home has no category \"Gone\"."));
        live->board().addCategory("gone", {});
        QVERIFY(!note->isVisible());
    }

    // OK takes what is chosen in the form, and Cancel nothing.
    void editing()
    {
        QVERIFY(live->connect());
        for (const char *type : {"sessions", "counts", "activity", "notifications", "hours"}) {
            panel = live->make(type, {{"filter", only("project", "example/shop")}});
            show();
            auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
            QVERIFY(button);
            QSignalSpy changed(panel.get(), &mirante::PanelWidget::settingsChanged);
            const auto project = [&] {
                return SessionFilter::fromJson(panel->settings().value("filter").toObject())
                    .project.include;
            };
            const auto choose = [&](const QString &chip, bool isAccepted) {
                inDialog("panelSettingsDialog", [=](QWidget *dialog) {
                    dialog->findChild<QPushButton *>("clearFilter")->click();
                    chipOf(*dialog, "filterProject", chip)->click();
                    qobject_cast<QDialog *>(dialog)->done(isAccepted ? QDialog::Accepted
                                                                     : QDialog::Rejected);
                });
                button->click();
            };
            QVERIFY(button->toolTip().contains("example/shop"));
            choose("example/site", false);
            QCOMPARE(project(), QStringList{"example/shop"});
            QCOMPARE(changed.size(), 0);
            choose("example/site", true);
            QCOMPARE(project(), QStringList{"example/site"});
            QCOMPARE(changed.size(), 1);
            QVERIFY(button->toolTip().contains("example/site"));
            panel.reset();
        }
    }

    // The title and the color are in the same dialog. A panel on no dashboard has neither.
    void titleAndColor()
    {
        QVERIFY(live->connect());
        for (const char *type : {"sessions", "counts", "activity", "notifications", "hours"}) {
            panel = live->make(type, {});
            show();
            QSignalSpy changed(panel.get(), &mirante::PanelWidget::lookChanged);
            bool hasTitle = true;
            inDialog("panelSettingsDialog", [&](QWidget *dialog) {
                hasTitle = dialog->findChild<QLineEdit *>("panelTitle");
                qobject_cast<QDialog *>(dialog)->accept();
            });
            panel->edit();
            QVERIFY(!hasTitle);

            panel->setLook({"Mine", {}});
            QString before;
            QString placeholder;
            inDialog("panelSettingsDialog", [&](QWidget *dialog) {
                auto *title = dialog->findChild<QLineEdit *>("panelTitle");
                before = title->text();
                placeholder = title->placeholderText();
                title->setText(" Yours ");
                dialog->findChild<mirante::ColorChooser *>("panelColor")->setColor("#EC4899");
                qobject_cast<QDialog *>(dialog)->accept();
            });
            panel->edit();
            QCOMPARE(before, QStringLiteral("Mine"));
            QCOMPARE(placeholder, QString());
            QCOMPARE(changed.size(), 1);
            QCOMPARE(changed.first().first().value<mirante::PanelLook>(),
                     (mirante::PanelLook{"Yours", "#ec4899"}));
            panel.reset();
        }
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

    // docs/pills.md, "In filters".
    void filterIcons()
    {
        ChosenLook chosen;
        chosen.field = "project";
        chosen.value = "example/shop";
        chosen.look.icon = "rocket";
        live->board().setLook(chosen);
        QVERIFY(live->connect());
        const FilterForm form(live->data(), {});
        const auto iconOf = [&form](const QString &field, const QString &value) {
            return chipOf(form, field, value)->pillIcon();
        };
        QCOMPARE(iconOf("filterProject", "example/shop").chosenIcon, QStringLiteral("rocket"));
        QCOMPARE(iconOf("filterProject", "example/site").chosenIcon, QString());
        QCOMPARE(iconOf("filterProject", "example/site").icon, icons::Icon::Project);
        QCOMPARE(iconOf("filterMachine", "laptop").icon, icons::Icon::Machine);
        QCOMPARE(iconOf("filterActive", "now").icon, icons::Icon::ActiveNow);
        const AttentionChoice &first = live->data().attention().switches.first();
        QCOMPARE(iconOf("filterSwitches", first.id).chosenIcon, first.icon);
        // They have a color.
        QVERIFY(!filtericons::hasIcon(iconOf("filterStatus", "ended")));
        QVERIFY(!filtericons::hasIcon(iconOf("filterCategory", "")));

        // It has room of its own, and a click moves nothing.
        ValueChip chip("shop", "shop");
        const int without = chip.sizeHint().width();
        chip.setPillIcon(iconOf("filterProject", "example/shop"));
        const QSize size = chip.sizeHint();
        QVERIFY(size.width() > without);
        chip.click();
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
        const ValueChip *shop = chipOf(form, "filterProject", "example/shop");
        QCOMPARE(shop->text(), QStringLiteral("shop"));
        QVERIFY(shop->toolTip().contains("example/shop"));
        QCOMPARE(chipsOf(form, "filterCategory"), (QStringList{"-Work", ""}));
        QCOMPARE(form.filter().project, filter.project);
        QCOMPARE(form.filter().agent, filter.agent);
        QCOMPARE(form.filter().maxAge, filter.maxAge);

        QSignalSpy changed(&form, &FilterForm::changed);
        chipOf(form, "filterStatus", "ended")->click();
        chipOf(form, "filterStatus", "ended")->click();
        QCOMPARE(changed.size(), 2);
        QCOMPARE(form.filter().status.exclude, QStringList{"ended"});
        chipOf(form, "filterActive", "now")->click();
        QCOMPARE(form.filter().active.include, QStringList{"now"});
        form.clear();
        QVERIFY(form.filter().isEmpty());
    }

    // docs/design.md, "Old projects".
    void filterFormLeavesOutOldProjects()
    {
        addOldProject();
        const auto archived = live->data().needArchived();
        QVERIFY(live->connect());
        QCOMPARE(chipsOf(FilterForm(live->data(), {}), "filterProject"),
                 (QStringList{"example/shop", "example/site"}));
        SessionFilter filter;
        filter.project.exclude = {"example/try"};
        QCOMPARE(chipsOf(FilterForm(live->data(), filter), "filterProject"),
                 (QStringList{"example/shop", "example/site", "-example/try"}));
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
        choose(2, "then Status");
        QCOMPARE(editor.group(),
                 (QList{GroupLevel::Project, GroupLevel::Machine, GroupLevel::Status}));
        QVERIFY(!box(3)->isHidden());
        QCOMPARE(box(1)->findText("then Project"), -1); // it is outside already
        choose(0, "Status");                            // comes out from the third
        QCOMPARE(editor.group(), (QList{GroupLevel::Status, GroupLevel::Machine}));
        choose(1, "No subgroups");
        QCOMPARE(editor.group(), QList{GroupLevel::Status});
        choose(0, "No groups");
        QVERIFY(editor.group().isEmpty());
    }

    // On a low window the choices scroll, and the preview with its layout stays where it is.
    void previewStaysInSight()
    {
        QVERIFY(live->connect());
        PanelSettingsDialog ofList(live->data(), SessionListSettings(), nullptr);
        PanelSettingsDialog ofCounts(live->data(), SessionCountsSettings(), nullptr);
        for (PanelSettingsDialog *dialog : {&ofList, &ofCounts}) {
            dialog->show();
            auto *page = dialog->findChild<QWidget *>("viewPage");
            dialog->findChild<QTabWidget *>("pages")->setCurrentWidget(page);
            const bool isList = dialog == &ofList;
            QWidget *preview = isList ? static_cast<QWidget *>(page->findChild<LayoutPreview *>())
                                      : page->findChild<CountsPreview *>();
            QVERIFY(preview);
            const auto *choices = page->findChild<QScrollArea *>("viewChoices");
            dialog->resize(dialog->width(), isList ? 480 : 360);
            QCoreApplication::processEvents();
            QVERIFY(choices->verticalScrollBar()->maximum() > 0);
            const QRect at(preview->mapTo(page, QPoint()), preview->size());
            QVERIFY(page->rect().contains(at));
            QVERIFY(at.height() >= 100);
            if (isList) {
                QWidget *layout = dialog->findChild<QWidget *>("layout");
                QVERIFY(page->rect().contains(layout->mapTo(page, layout->rect().center())));
                QVERIFY(!choices->isAncestorOf(layout));
            }
        }
    }

    void settingsDialog()
    {
        QVERIFY(live->connect());
        SessionListSettings settings;
        settings.collapsed = {"project=a"};
        settings.stored = {{"later", 1}};
        PanelSettingsDialog dialog(live->data(), settings, nullptr);
        // High enough for each tab.
        dialog.show();
        for (const char *page : {"statusPage", "placePage", "viewPage", "colorsPage"}) {
            auto *shown = dialog.findChild<QWidget *>(page);
            QVERIFY(shown);
            dialog.findChild<QTabWidget *>("pages")->setCurrentWidget(shown);
            QCoreApplication::processEvents();
            const auto *scroll = qobject_cast<QScrollArea *>(shown);
            if (!scroll)
                scroll = shown->findChild<QScrollArea *>("viewChoices");
            QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
        }
        QVERIFY(!dialog.findChild<QWidget *>("ended")); // the filter says it
        // Hidden is among the statuses, and left out at first.
        ValueChip *archived = nullptr;
        const auto states =
            dialog.findChild<QWidget *>("filterStatus")->findChildren<ValueChip *>();
        for (ValueChip *chip : states) {
            if (chip->value() == "archived")
                archived = chip;
        }
        QVERIFY(archived);
        QCOMPARE(archived->choice(), ValueChip::Choice::Not);
        QVERIFY(!dialog.settings().archived);
        auto *clear = dialog.findChild<QPushButton *>("clearFilter");
        QVERIFY(!clear->isEnabled()); // that is no filter
        archived->click();
        QVERIFY(dialog.settings().archived && !dialog.settings().onlyArchived);
        QVERIFY(!clear->isEnabled());
        archived->click();
        QVERIFY(dialog.settings().archived && dialog.settings().onlyArchived);
        QVERIFY(dialog.settings().filter.isEmpty()); // it is none of the filter's own statuses
        clear->click();
        QVERIFY(!dialog.settings().archived);
        archived->click();
        // A switch takes a click on its text too.
        auto *icons = dialog.findChild<QCheckBox *>("groupIcons");
        const bool hadIcons = icons->isChecked();
        QTest::mouseClick(icons, Qt::LeftButton, Qt::NoModifier, QPoint(4, 4));
        QCOMPARE(icons->isChecked(), !hadIcons);
        icons->setChecked(hadIcons);
        auto *order = dialog.findChild<QComboBox *>("order");
        QCOMPARE(order->currentText(), "Last activity");
        QCOMPARE(order->findText("Needs input first"), -1); // a switch, beside any order
        auto *needsInputFirst = dialog.findChild<QCheckBox *>("needsInputFirst");
        QVERIFY(needsInputFirst && needsInputFirst->isChecked());
        auto *favoritesFirst = dialog.findChild<QCheckBox *>("favoritesFirst");
        QVERIFY(favoritesFirst && !favoritesFirst->isChecked());
        QVERIFY(!dialog.settings().toJson().contains("favorites_first"));
        favoritesFirst->click();
        QVERIFY(SessionListSettings::fromJson(dialog.settings().toJson()).favoritesFirst);
        auto *heldLast = dialog.findChild<QCheckBox *>("heldLast");
        QVERIFY(heldLast && !heldLast->isChecked());
        QVERIFY(!dialog.settings().toJson().contains("held_last"));
        heldLast->click();
        QVERIFY(SessionListSettings::fromJson(dialog.settings().toJson()).heldLast);
        auto *groupIcons = dialog.findChild<QCheckBox *>("groupIcons");
        QVERIFY(groupIcons && !groupIcons->isChecked());
        QVERIFY(!dialog.settings().toJson().contains("group_icons"));
        groupIcons->click();
        QVERIFY(SessionListSettings::fromJson(dialog.settings().toJson()).groupIcons);
        const auto *groupView = dialog.findChild<ChoiceBar *>("groupView");
        QVERIFY(groupView);
        const auto views = groupView->findChildren<QRadioButton *>();
        QCOMPARE(views.size(), 3); // all of them show
        QCOMPARE(views.at(0)->text(), "One under the other");
        QVERIFY(views.at(0)->isChecked());
        QVERIFY(!dialog.settings().toJson().contains("group_view"));
        for (const auto &[at, name, view] : {std::tuple{1, "Side by side", GroupView::Columns},
                                             std::tuple{2, "Each in a tab", GroupView::Tabs}}) {
            QCOMPARE(views.at(at)->text(), name);
            views.at(at)->click();
            QCOMPARE(SessionListSettings::fromJson(dialog.settings().toJson()).shownView(), view);
        }
        // Without groups it has nothing to do, and is kept.
        auto *firstLevel = dialog.findChild<QComboBox *>("groupLevel0");
        const int level = firstLevel->currentIndex();
        firstLevel->setCurrentIndex(firstLevel->findText("No groups"));
        emit firstLevel->activated(firstLevel->currentIndex());
        QVERIFY(dialog.settings().group.isEmpty());
        QVERIFY(!groupView->isEnabled());
        QCOMPARE(dialog.settings().groupView, GroupView::Tabs);
        QCOMPARE(dialog.settings().shownView(), GroupView::List);
        firstLevel->setCurrentIndex(level);
        emit firstLevel->activated(level);
        QVERIFY(groupView->isEnabled());
        order->setCurrentIndex(order->findData(int(SessionOrder::Title)));
        QVERIFY(dialog.settings().needsInputFirst);
        needsInputFirst->click();
        const SessionListSettings chosen = dialog.settings();
        QVERIFY(chosen.archived);
        QCOMPARE(chosen.order, SessionOrder::Title);
        QVERIFY(!chosen.needsInputFirst);
        QCOMPARE(chosen.collapsed, settings.collapsed);
        QCOMPARE(chosen.toJson().value("later").toInt(), 1);
        // The other panels have a filter and the columns of their lines.
        const FilterSettings stored = FilterSettings::fromJson({{"later", 1}});
        const PanelSettingsDialog lines(live->data(), stored,
                                        {GroupLevel::Machine, GroupLevel::Account}, nullptr);
        QVERIFY(!lines.findChild<QComboBox *>("order"));
        auto *account = lines.findChild<QCheckBox *>("accountColumn");
        QVERIFY(account && !account->isChecked() && lines.findChild<QCheckBox *>("machineColumn"));
        account->click();
        const QJsonObject kept = lines.filterSettings().toJson();
        QCOMPARE(kept, (QJsonObject{{"later", 1}, {"columns", QJsonArray{"account"}}}));
        QCOMPARE(FilterSettings::fromJson(kept).columns, QList{GroupLevel::Account});
        account->click();
        QCOMPARE(lines.filterSettings().toJson(), stored.stored);
    }

    void orderOfAList()
    {
        QVERIFY(live->connect());
        const PanelSettingsDialog dialog(live->data(), {}, nullptr);
        const auto box = [&dialog](const char *name) {
            return dialog.findChild<QComboBox *>(QString::fromLatin1(name));
        };
        auto *order = box("order");
        const QComboBox *direction = box("direction");
        auto *thenBy = box("thenBy");
        auto *thenDirection = box("thenDirection");
        auto *finished = box("finished");
        QVERIFY(order && direction && thenBy && thenDirection && finished);
        // An order that goes both ways has its direction, and needs no second one.
        QVERIFY(!direction->isHidden() && thenBy->isHidden());
        QVERIFY(thenDirection->isHidden() && finished->isHidden());

        order->setCurrentIndex(order->findText("Status"));
        QVERIFY(direction->isHidden() && !thenBy->isHidden());
        QVERIFY(!thenDirection->isHidden() && !finished->isHidden());
        QCOMPARE(thenBy->currentText(), "then Last activity");
        QCOMPARE(thenDirection->currentText(), "Newest first");
        QCOMPARE(finished->currentText(), "Finished by status");
        for (const char *key : {"then_by", "then_reversed", "finished"})
            QVERIFY2(!dialog.settings().toJson().contains(QLatin1StringView(key)), key);

        thenBy->setCurrentIndex(thenBy->findText("then Title"));
        QCOMPARE(thenDirection->currentText(), "A to Z");
        thenBy->setCurrentIndex(thenBy->findText("then Start"));
        thenDirection->setCurrentIndex(thenDirection->findText("Oldest first"));
        finished->setCurrentIndex(finished->findText("Finished last"));
        const QJsonObject json = dialog.settings().toJson();
        QCOMPARE(json.value("then_by"), QJsonValue("start"));
        QCOMPARE(json.value("then_reversed"), QJsonValue(true));
        QCOMPARE(json.value("finished"), QJsonValue("last"));
        QVERIFY(!json.contains("reversed"));

        // Another dialog shows them, and they are kept with an order that they do not count with.
        const PanelSettingsDialog again(live->data(), SessionListSettings::fromJson(json), nullptr);
        QCOMPARE(again.settings().toJson(), json);
        order->setCurrentIndex(order->findText("Finishes soonest"));
        QVERIFY(!thenBy->isHidden() && finished->isHidden());
        order->setCurrentIndex(order->findText("Title"));
        QVERIFY(thenBy->isHidden());
        QCOMPARE(dialog.settings().thenBy, SessionOrder::Start);
        QCOMPARE(dialog.settings().finished, FinishedPlace::Last);
    }

    // The preview of the counts follows the groups, the view and the switch, and has its own
    // sessions.
    void previewOfTheCounts()
    {
        using Shape = CountsBoard::Placed::Shape;
        QVERIFY(live->connect());
        SessionCountsSettings settings;
        settings.group = {GroupLevel::Project, GroupLevel::Status};
        settings.view = CountsView::Table;
        const GroupColors before = live->data().groupColors();
        const PanelSettingsDialog dialog(live->data(), settings, nullptr);
        const auto *board = dialog.findChild<CountsBoard *>("previewBoard");
        QVERIFY(board);
        const auto countOf = [board](Shape shape) {
            return std::ranges::count(board->arranged().items, shape, &CountsBoard::Placed::shape);
        };
        QCOMPARE(board->view(), CountsView::Table);
        QCOMPARE(countOf(Shape::Name), 2);
        QCOMPARE(countOf(Shape::Column), 3);
        QVERIFY(!board->isCentered());

        auto *view = dialog.findChild<QComboBox *>("countsView");
        view->setCurrentIndex(view->findData(int(CountsView::Cards)));
        QCOMPARE(board->view(), CountsView::Cards);
        QCOMPARE(board->arranged().cards.size(), std::size_t(2));
        dialog.findChild<QCheckBox *>("centered")->click();
        QVERIFY(board->isCentered());
        const auto iconCount = [board] {
            return std::ranges::count_if(board->arranged().items,
                                         [](const auto &item) { return item.icon.has_value(); });
        };
        QCOMPARE(iconCount(), 0);
        dialog.findChild<QCheckBox *>("groupIcons")->click();
        QCOMPARE(iconCount(), 1); // one project has an icon, and the other none

        // Every level has more than one group.
        for (const GroupLevel level : kGroupLevels) {
            settings.group = {level};
            const PanelSettingsDialog other(live->data(), settings, nullptr);
            const auto *boxes = other.findChild<CountsBoard *>("previewBoard");
            QVERIFY2(boxes->arranged().items.size() > 1, qPrintable(toText(level)));
        }
        settings.group.clear();
        const PanelSettingsDialog none(live->data(), settings, nullptr);
        QCOMPARE(none.findChild<CountsBoard *>("previewBoard")->arranged().items.size(),
                 std::size_t(1));
        // What is invented gets no color among the real ones.
        QCOMPARE(live->data().groupColors(), before);
    }

    void layoutOfAList()
    {
        QVERIFY(live->connect());
        SessionLayoutSet set;
        const QString calm = set.add("Calm & quiet", {.summary = false});
        live->data().layouts().change(set);
        const PanelSettingsDialog dialog(live->data(), {}, nullptr);
        auto *layout = dialog.findChild<QComboBox *>("layout");
        QVERIFY(layout);
        QCOMPARE(layout->currentText(), "Default (Full)");
        QCOMPARE(layout->count(), qsizetype(set.layouts().size()) + 1);
        QVERIFY(dialog.settings().layout.isEmpty());
        layout->setCurrentIndex(layout->findText("Calm & quiet"));
        QCOMPARE(dialog.settings().toJson().value("layout").toString(), calm);

        // The preview follows the choice.
        const auto *preview = dialog.findChild<RowListView *>("previewList");
        const auto lookOfPreview = [preview] {
            return qobject_cast<SessionRowModel *>(preview->model())->look();
        };
        QCOMPARE(lookOfPreview(), set.find(calm)->look);
        layout->setCurrentIndex(0);
        QCOMPARE(lookOfPreview(), set.standard().look);
        layout->setCurrentIndex(layout->findText("Calm & quiet"));

        // Its button opens the dialog of the one that is chosen, and of no other.
        auto *edit = dialog.findChild<QPushButton *>("editLayout");
        const auto change = [&](const QString &name, QDialogButtonBox::StandardButton answer) {
            QString before;
            inDialog("sessionLayoutDialog", [&, answer](QWidget *shown) {
                auto *field = shown->findChild<QLineEdit *>("layoutName");
                before = field->text();
                if (field->isEnabled())
                    field->setText(name);
                shown->findChild<QCheckBox *>("lastActivity")->click();
                shown->findChild<QDialogButtonBox *>()->button(answer)->click();
            });
            edit->click();
            return before;
        };
        QCOMPARE(change("Quiet", QDialogButtonBox::Cancel), "Calm & quiet");
        QCOMPARE(live->data().layouts().set(), set);
        QCOMPARE(dialog.settings().layout, calm);
        QCOMPARE(change("Quiet", QDialogButtonBox::Ok), "Calm & quiet");
        QCOMPARE(layout->currentText(), "Quiet");
        QCOMPARE(dialog.settings().layout, calm);
        QCOMPARE(lookOfPreview(), (SessionLook{.summary = false, .lastActivity = false}));

        // With the default chosen, that is the one that it opens, and the list still follows it.
        layout->setCurrentIndex(0);
        QCOMPARE(change({}, QDialogButtonBox::Ok), "Full");
        QVERIFY(dialog.settings().layout.isEmpty());
        QCOMPARE(layout->currentText(), "Default (Full)");
        QCOMPARE(lookOfPreview(), (SessionLook{.lastActivity = false}));
    }

    // The same choice in the menu of the panel.
    void layoutsInTheMenu()
    {
        start();
        SessionLayoutSet set;
        const QString calm = set.add("Calm & quiet", {.summary = false});
        live->data().layouts().change(set);
        const QSignalSpy changed(panel.get(), &mirante::PanelWidget::settingsChanged);
        QMenu menu;
        panel->fillCellMenu(&menu);
        const auto *layouts = menu.findChild<QMenu *>("layouts");
        QVERIFY(layouts);
        const QList<QAction *> actions = layouts->actions();
        QCOMPARE(actions[0]->text(), "Default (Full)");
        QVERIFY(actions[0]->isChecked() && !actions[1]->isChecked());
        const qsizetype last = qsizetype(set.layouts().size()); // after the default
        QCOMPARE(actions[last]->text(), "Calm && quiet");
        actions[last]->trigger();
        QCOMPARE(changed.count(), 1);
        QCOMPARE(panel->settings().value("layout").toString(), calm);

        QMenu again;
        panel->fillCellMenu(&again);
        QVERIFY(again.findChild<QMenu *>("layouts")->actions()[last]->isChecked());
        inDialog("sessionLayoutsDialog", [](QWidget *dialog) {
            inLayoutDialog(QDialogButtonBox::Ok);
            dialog->findChild<QAction *>("addLayout")->trigger();
            dialog->close();
        });
        again.findChild<QAction *>("editLayouts")->trigger();
        QTRY_COMPARE(changed.count(), 2);
        QCOMPARE(
            live->data().layouts().set().find(panel->settings().value("layout").toString())->name,
            "New layout");
    }

    // Changing a layout changes every list that uses it, with OK alone.
    void aChangeShowsInEveryList()
    {
        start();
        SessionLayoutSet set;
        const QString mine = set.add("Mine", {});
        set.setDefault(mine);
        live->data().layouts().change(set);
        const auto named = live->make("sessions", {{"layout", mine}});
        const auto other = live->make("sessions", {{"layout", "full"}});
        const auto modelOf = [](const mirante::PanelWidget &sessionPanel) {
            return sessionPanel.findChild<SessionListModel *>();
        };
        const auto change = [&](QDialogButtonBox::StandardButton answer) {
            QMenu menu;
            panel->fillCellMenu(&menu);
            bool isDone = false;
            inDialog("sessionLayoutsDialog", [&, answer](QWidget *dialog) {
                inLayoutDialog(answer);
                dialog->findChild<QAction *>("editLayout")->trigger();
                dialog->close();
                isDone = true;
            });
            menu.findChild<QAction *>("editLayouts")->trigger();
            return waitUntil([&] { return isDone && !windowNamed("sessionLayoutsDialog"); });
        };
        QVERIFY(change(QDialogButtonBox::Cancel));
        QVERIFY(live->data().layouts().set() == set);
        QVERIFY(modelOf(*panel)->look().lastActivity);
        QVERIFY(change(QDialogButtonBox::Ok));
        QVERIFY(!modelOf(*panel)->look().lastActivity); // it follows the default
        QVERIFY(!modelOf(*named)->look().lastActivity);
        QVERIFY(modelOf(*other)->look().lastActivity);
    }

    // The filter is in two tabs, and each one that has something chosen is marked.
    void tabs()
    {
        QVERIFY(live->connect());
        SessionListSettings settings;
        settings.filter.project.include = {"example/shop"};
        PanelSettingsDialog dialog(live->data(), settings, nullptr);
        auto *pages = dialog.findChild<QTabWidget *>("pages");
        const auto names = [](const QTabWidget *tabs) {
            QStringList texts;
            for (int i = 0; i < tabs->count(); ++i)
                texts << tabs->tabText(i);
            return texts;
        };
        const auto marks = [pages] {
            QList<bool> marked;
            for (int i = 0; i < pages->count(); ++i)
                marked << !pages->tabIcon(i).isNull();
            return marked;
        };
        QCOMPARE(names(pages), (QStringList{"Status", "Project and machine", "View", "Colors"}));
        QCOMPARE(pages->currentIndex(), 0);
        QCOMPARE(marks(), (QList<bool>{false, true, false, false}));
        chipOf(dialog, "filterStatus", "ended")->click();
        chipOf(dialog, "filterStatus", "ended")->click();
        QCOMPARE(marks(), (QList<bool>{true, true, false, false}));
        QCOMPARE(dialog.filter().status.exclude, QStringList{"ended"});
        QCOMPARE(dialog.filter().project.include, QStringList{"example/shop"});

        // The button clears both.
        dialog.findChild<QPushButton *>("clearFilter")->click();
        QVERIFY(dialog.filter().isEmpty());
        QCOMPARE(marks(), (QList<bool>{false, false, false, false}));

        // The others have the tabs of what they have.
        FilterSettings counted;
        counted.count.emplace();
        const PanelSettingsDialog hours(live->data(), counted, {GroupLevel::Machine}, nullptr);
        QCOMPARE(names(hours.findChild<QTabWidget *>("pages")),
                 (QStringList{"Status", "Project and machine", "View", "Time"}));
        const PanelSettingsDialog bare(live->data(), FilterSettings(), {}, nullptr);
        QCOMPARE(names(bare.findChild<QTabWidget *>("pages")),
                 (QStringList{"Status", "Project and machine"}));
    }

    // A new Hours panel counts by the default, and says so in its settings, by which the dialog
    // knows that it has the tab Time.
    void newHoursPanel()
    {
        QVERIFY(live->connect());
        panel = live->make("hours", {{"filter", only("project", "example/shop")}});
        show();
        const auto *model =
            qobject_cast<HoursModel *>(panel->findChild<RowListView *>("hoursList")->model());
        QVERIFY(model->count() == HoursCount());
        auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
        QVERIFY(panel->settings().value("count").isObject());

        inDialog("panelSettingsDialog", [&](QWidget *dialog) {
            dialog->findChild<QComboBox *>("countedTime")->setCurrentIndex(1);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        button->click();
        QVERIFY(model->count().waiting);
        QCOMPARE(FilterSettings::fromJson(panel->settings()).filter.project.include,
                 QStringList{"example/shop"});
    }

    // The tab Time, which only the hours have.
    void timeCard()
    {
        QVERIFY(live->connect());
        FilterSettings settings;
        settings.count.emplace();
        PanelSettingsDialog dialog(live->data(), settings, {GroupLevel::Machine}, nullptr);
        auto *counts = dialog.findChild<QComboBox *>("countedTime");
        auto *longest = dialog.findChild<QSpinBox *>("longestWait");
        auto *background = dialog.findChild<QCheckBox *>("countBackground");
        auto *listed = dialog.findChild<QComboBox *>("listedSessions");
        auto *least = dialog.findChild<QSpinBox *>("leastTime");
        QVERIFY(counts && longest && background && listed && least);
        QCOMPARE(counts->currentText(), QStringLiteral("Working"));
        QVERIFY(!longest->isEnabled()); // only a wait has a limit
        QCOMPARE(longest->value(), 30);
        QVERIFY(background->isChecked());
        QCOMPARE(listed->currentText(), QStringLiteral("Those that worked in it"));
        QCOMPARE(least->value(), 1);

        counts->setCurrentIndex(1);
        QVERIFY(longest->isEnabled());
        longest->setValue(0);
        background->click();
        listed->setCurrentIndex(1);
        least->setValue(5);
        HoursCount chosen;
        chosen.waiting = true;
        chosen.longestWait = std::chrono::seconds(0);
        chosen.background = false;
        chosen.list = HoursCount::List::SummaryOrWorked;
        chosen.least = std::chrono::minutes(5);
        QVERIFY(dialog.filterSettings().count == chosen);
        QCOMPARE(longest->text(), QStringLiteral("No limit"));
        QCOMPARE(dialog.filterSettings().toJson().value("count").toObject(), chosen.toJson());

        // The others have none.
        const PanelSettingsDialog lines(live->data(), FilterSettings(), {GroupLevel::Machine},
                                        nullptr);
        QVERIFY(!lines.findChild<QComboBox *>("countedTime"));
        QVERIFY(!lines.filterSettings().count);
    }

private:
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
};

QTEST_MAIN(PanelSettingsTest)
#include "tst_panelsettings.moc"
