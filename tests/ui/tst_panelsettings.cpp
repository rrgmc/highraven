// The settings of a panel: its filter, groups and order, the dialog that changes them, and what is
// saved.
#include "SessionPanelFixture.h"
#include "dialogs/ColourChooser.h"
#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/ValueChip.h"
#include "ui/style/Card.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabWidget>
#include <QToolButton>

using namespace highraven;
using namespace highraven::testing;

class PanelSettingsTest : public SessionPanelFixture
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
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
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
        QTRY_VERIFY(!note->isVisible());
    }

    // OK takes what is chosen in the form, and Cancel nothing.
    void editing()
    {
        QVERIFY(live->connect());
        for (const char *type : {"sessions", "activity", "notifications", "hours"}) {
            panel = live->make(type, {{"filter", only("project", "example/shop")}});
            show();
            auto *button = qobject_cast<QToolButton *>(panel->headerWidget());
            QVERIFY(button);
            QSignalSpy changed(panel.get(), &PanelWidget::settingsChanged);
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

    // The title and the colour are in the same dialog. A panel on no dashboard has neither.
    void titleAndColour()
    {
        QVERIFY(live->connect());
        for (const char *type : {"sessions", "activity", "notifications", "hours"}) {
            panel = live->make(type, {});
            show();
            QSignalSpy changed(panel.get(), &PanelWidget::lookChanged);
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
                dialog->findChild<ColourChooser *>("panelColour")->setColour("#EC4899");
                qobject_cast<QDialog *>(dialog)->accept();
            });
            panel->edit();
            QCOMPARE(before, QStringLiteral("Mine"));
            QCOMPARE(placeholder, QString());
            QCOMPARE(changed.size(), 1);
            QCOMPARE(changed.first().first().value<PanelLook>(), (PanelLook{"Yours", "#ec4899"}));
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
        PanelSettingsDialog dialog(live->data(), settings, nullptr);
        // High enough for each tab.
        dialog.show();
        for (const char *page : {"statePage", "placePage", "viewPage", "coloursPage"}) {
            auto *scroll = dialog.findChild<QScrollArea *>(page);
            QVERIFY(scroll);
            dialog.findChild<QTabWidget *>("pages")->setCurrentWidget(scroll);
            QCoreApplication::processEvents();
            QCOMPARE(scroll->verticalScrollBar()->maximum(), 0);
        }
        QVERIFY(!dialog.findChild<QWidget *>("ended")); // the filter says it
        QVERIFY(dialog.findChild<QWidget *>("statePage")->findChild<QCheckBox *>("archived"));
        // A switch takes a click on its text too.
        auto *archived = dialog.findChild<QCheckBox *>("archived");
        QTest::mouseClick(archived, Qt::LeftButton, Qt::NoModifier, QPoint(4, 4));
        QVERIFY(archived->isChecked());
        auto *order = dialog.findChild<QComboBox *>("order");
        QCOMPARE(order->currentText(), "Last activity");
        QCOMPARE(order->findText("Needs input first"), -1); // a switch, beside any order
        auto *needsInputFirst = dialog.findChild<QCheckBox *>("needsInputFirst");
        QVERIFY(needsInputFirst && needsInputFirst->isChecked());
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

        // One that was made in the window for them is the list's then, with OK alone.
        auto *edit = dialog.findChild<QPushButton *>("editLayouts");
        const auto duplicate = [&](QDialogButtonBox::StandardButton answer) {
            bool isCalm = false;
            inDialog("sessionLayoutsDialog", [&, answer](QWidget *layouts) {
                isCalm = layouts->findChild<QLineEdit *>("layoutName")->text() == "Calm & quiet";
                layouts->findChild<QPushButton *>("duplicateLayout")->click();
                layouts->findChild<QCheckBox *>("stripes")->click();
                layouts->findChild<QDialogButtonBox *>()->button(answer)->click();
            });
            edit->click();
            return isCalm;
        };
        QVERIFY(duplicate(QDialogButtonBox::Cancel));
        QCOMPARE(live->data().layouts().set(), set);
        QCOMPARE(dialog.settings().layout, calm);
        QVERIFY(duplicate(QDialogButtonBox::Ok));
        QCOMPARE(layout->currentText(), "Calm & quiet 2");
        QCOMPARE(live->data().layouts().set().find(dialog.settings().layout)->look,
                 (SessionLook{.summary = false, .stripes = true}));
    }

    // Every field of the window for the layouts, and its commands.
    void theLayouts()
    {
        SessionLayoutSet before;
        const QString work = before.add("Work", {});
        const SessionLayoutsDialog dialog(before, "full", nullptr);
        const auto *form = dialog.findChild<CardForm *>();
        const auto *list = dialog.findChild<QListWidget *>("layoutList");
        const auto button = [&dialog](const char *name) {
            return dialog.findChild<QPushButton *>(name);
        };
        QCOMPARE(list->currentItem()->text(), "Full (default)");
        QVERIFY(!form->isEnabled() && !button("deleteLayout")->isEnabled() &&
                !button("makeDefaultLayout")->isEnabled());

        // The last one, after those that are built in.
        dialog.findChild<QListWidget *>("layoutList")->setCurrentRow(list->count() - 1);
        QCOMPARE(dialog.selected(), work);
        QVERIFY(form->isEnabled());
        SessionLook expected;
        const auto is = [&] { return dialog.set().find(dialog.selected())->look == expected; };
        // Each box has the values of its choice, and shows them again.
        const auto choose = [&](const char *name, auto SessionLook::*choice, auto... values) {
            auto *box = dialog.findChild<QComboBox *>(name);
            const std::vector all{values...};
            if (!box || box->count() != int(all.size()) || !box->isEnabled())
                return false;
            for (int i = box->count() - 1; i >= 0; --i) {
                box->setCurrentIndex(i);
                expected.*choice = all[size_t(i)];
                if (!is())
                    return false;
            }
            box->setCurrentIndex(1);
            expected.*choice = all[1];
            return is();
        };
        using Mark = SessionLook::Mark;
        QVERIFY(choose("stateLook", &SessionLook::state, Mark::Label, Mark::Symbol));
        QVERIFY(choose("statusLook", &SessionLook::status, Mark::Label, Mark::Symbol));
        using Title = SessionLook::Title;
        QVERIFY(choose("titlePlace", &SessionLook::title, Title::Beside, Title::Below));
        using Field = SessionLook::Field;
        for (const auto &[name, field] : {std::pair{"projectField", &SessionLook::project},
                                          std::pair{"accountField", &SessionLook::account},
                                          std::pair{"agentField", &SessionLook::agent},
                                          std::pair{"machineField", &SessionLook::machine}})
            QVERIFY(choose(name, field, Field::Always, Field::WhenDifferent, Field::Icon,
                           Field::Hidden));
        using Progress = SessionLook::Progress;
        QVERIFY(choose("progress", &SessionLook::progress, Progress::Bar, Progress::Count,
                       Progress::Hidden));
        auto *most = dialog.findChild<QSpinBox *>("mostRepositories");
        QVERIFY(!most->isEnabled()); // while there is no limit
        using Repositories = SessionLook::Repositories;
        QVERIFY(choose("repositories", &SessionLook::repositories, Repositories::All,
                       Repositories::AtMost, Repositories::Hidden));
        QVERIFY(most->isEnabled());
        most->setValue(7);
        expected.mostRepositories = 7;
        QVERIFY(is());
        using Pulls = SessionLook::Pulls;
        QVERIFY(choose("pulls", &SessionLook::pulls, Pulls::All, Pulls::Problems, Pulls::Hidden));
        using Checks = SessionLook::Checks;
        QVERIFY(choose("checks", &SessionLook::checks, Checks::Always, Checks::UnlessPassed,
                       Checks::Hidden));
        using Context = SessionLook::Context;
        QVERIFY(choose("context", &SessionLook::context, Context::Bar, Context::Number,
                       Context::From80, Context::Hidden));
        using Spacing = SessionLook::Spacing;
        QVERIFY(choose("spacing", &SessionLook::spacing, Spacing::Tight, Spacing::Medium,
                       Spacing::Wide));
        const auto click = [&dialog](const char *name) {
            dialog.findChild<QCheckBox *>(name)->click();
        };
        click("summaries");
        expected.summary = false;
        QVERIFY(is());
        click("workingTime");
        expected.workingTime = false;
        QVERIFY(is());
        click("lastActivity");
        expected.lastActivity = false;
        QVERIFY(is());
        click("highlightsLatest");
        expected.highlightsLatest = false;
        QVERIFY(is());
        click("stripes");
        expected.stripes = true;
        QVERIFY(is());

        button("duplicateLayout")->click();
        QCOMPARE(dialog.findChild<QLineEdit *>("layoutName")->text(), "Work 2");
        QVERIFY(is());
        QVERIFY(dialog.findChild<QCheckBox *>("stripes")->isChecked());
        QCOMPARE(most->value(), 7);
        const int count = list->count();
        auto *name = dialog.findChild<QLineEdit *>("layoutName");
        name->selectAll();
        QTest::keyClicks(name, "Quiet");
        QCOMPARE(dialog.set().find(dialog.selected())->name, "Quiet");
        QCOMPARE(list->currentItem()->text(), "Quiet");
        button("makeDefaultLayout")->click();
        QCOMPARE(list->currentItem()->text(), "Quiet (default)");
        QCOMPARE(dialog.set().standard().id, dialog.selected());
        button("addLayout")->click();
        expected = {};
        QVERIFY(is());
        QCOMPARE(list->count(), count + 1);
        button("deleteLayout")->click();
        QCOMPARE(list->count(), count);
        QCOMPARE(dialog.selected(), dialog.set().standard().id);
    }

    // The same choice in the menu of the panel.
    void layoutsInTheMenu()
    {
        start();
        SessionLayoutSet set;
        const QString calm = set.add("Calm & quiet", {.summary = false});
        live->data().layouts().change(set);
        const QSignalSpy changed(panel.get(), &PanelWidget::settingsChanged);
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
            dialog->findChild<QPushButton *>("addLayout")->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        again.findChild<QAction *>("editLayouts")->trigger();
        QTRY_COMPARE(changed.count(), 2);
        QCOMPARE(
            live->data().layouts().set().find(panel->settings().value("layout").toString())->name,
            "New layout");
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
        QCOMPARE(names(pages),
                 (QStringList{"State", "Project and machine", "View", "Colours and details"}));
        QCOMPARE(pages->currentIndex(), 0);
        QCOMPARE(marks(), (QList<bool>{false, true, false, false}));
        chipOf(dialog, "filterState", "ended")->click();
        chipOf(dialog, "filterState", "ended")->click();
        QCOMPARE(marks(), (QList<bool>{true, true, false, false}));
        QCOMPARE(dialog.filter().state.exclude, QStringList{"ended"});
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
                 (QStringList{"State", "Project and machine", "View", "Time"}));
        const PanelSettingsDialog bare(live->data(), FilterSettings(), {}, nullptr);
        QCOMPARE(names(bare.findChild<QTabWidget *>("pages")),
                 (QStringList{"State", "Project and machine"}));
    }

    // An Hours panel of a dashboard saved before M19 has no count: it takes the new default, and
    // told so in its settings.
    void hoursSavedBeforeM19()
    {
        QVERIFY(live->connect());
        const QJsonObject older{{"filter", only("project", "example/shop")},
                                {"columns", QJsonArray{"machine"}}};
        panel = live->make("hours", older);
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
        QTRY_VERIFY(model->count().waiting);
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
