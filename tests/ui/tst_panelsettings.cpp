// The settings of a panel: its filter, groups and order, the dialog that changes them, and what is
// saved.
#include "SessionPanelFixture.h"
#include "ui/data/HoursModel.h"
#include "ui/data/PanelSettings.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/ValueChip.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QJsonArray>
#include <QLabel>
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
        QCOMPARE(titles(), (QStringList{"example/shop", "example/site", "Third"}));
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
        // High enough for each tab, also without the notice.
        dialog.show();
        for (const char *page : {"statePage", "placePage", "viewPage"}) {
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
        dialog.findChild<QCheckBox *>("summaries")->click();
        dialog.findChild<QCheckBox *>("repositories")->click();
        QVERIFY(dialog.settings().pulls); // a switch of its own
        dialog.findChild<QCheckBox *>("pulls")->click();
        dialog.findChild<QCheckBox *>("context")->click();
        dialog.findChild<QCheckBox *>("times")->click();
        auto *order = dialog.findChild<QComboBox *>("order");
        order->setCurrentIndex(order->findData(int(SessionOrder::Title)));
        const SessionListSettings chosen = dialog.settings();
        QVERIFY(chosen.archived && !chosen.summaries && !chosen.repositories && !chosen.pulls &&
                !chosen.context && !chosen.times);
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

    // The filter is in two tabs, and each one that has something chosen is marked.
    void tabs()
    {
        QVERIFY(live->connect());
        SessionListSettings settings;
        settings.filter.project.include = {"example/shop"};
        PanelSettingsDialog dialog(live->data(), settings, settings, nullptr);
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
        QCOMPARE(names(pages), (QStringList{"State", "Project and machine", "View"}));
        QCOMPARE(pages->currentIndex(), 0);
        QCOMPARE(marks(), (QList<bool>{false, true, false}));
        chipOf(dialog, "filterState", "ended")->click();
        chipOf(dialog, "filterState", "ended")->click();
        QCOMPARE(marks(), (QList<bool>{true, true, false}));
        QCOMPARE(dialog.filter().state.exclude, QStringList{"ended"});
        QCOMPARE(dialog.filter().project.include, QStringList{"example/shop"});

        // Going back keeps the tab that is in front, and the button clears both.
        pages->setCurrentIndex(1);
        dialog.findChild<QPushButton *>("revertToSaved")->click();
        QCOMPARE(pages->currentIndex(), 1);
        QCOMPARE(marks(), (QList<bool>{false, true, false}));
        chipOf(dialog, "filterStatus", "merged")->click();
        dialog.findChild<QPushButton *>("clearFilter")->click();
        QVERIFY(dialog.filter().isEmpty());
        QCOMPARE(marks(), (QList<bool>{false, false, false}));

        // The others have the tabs of what they have.
        FilterSettings counted;
        counted.count.emplace();
        const PanelSettingsDialog hours(live->data(), counted, counted, {GroupLevel::Machine},
                                        nullptr);
        QCOMPARE(names(hours.findChild<QTabWidget *>("pages")),
                 (QStringList{"State", "Project and machine", "View", "Time"}));
        const PanelSettingsDialog bare(live->data(), FilterSettings(), FilterSettings(), {},
                                       nullptr);
        QCOMPARE(names(bare.findChild<QTabWidget *>("pages")),
                 (QStringList{"State", "Project and machine"}));
    }

    // An Hours panel of a dashboard saved before M19 has no count: it takes the new default, and is
    // as it was saved, until one of its settings of time changes.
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
        QVERIFY(!button->toolTip().contains("not saved"));
        QVERIFY(panel->settings().value("count").isObject());

        bool isWarned = true;
        inDialog("panelSettingsDialog", [&](QWidget *dialog) {
            isWarned = dialog->findChild<QWidget *>("notSaved")->isVisible();
            dialog->findChild<QComboBox *>("countedTime")->setCurrentIndex(1);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        button->click();
        QVERIFY(!isWarned);
        QTRY_VERIFY(model->count().waiting);
        QVERIFY(button->toolTip().contains("not saved"));
        QCOMPARE(FilterSettings::fromJson(panel->settings()).filter.project.include,
                 QStringList{"example/shop"});
        QVERIFY(!panel->saved().contains("count"));
    }

    // The tab Time, which only the hours have.
    void timeCard()
    {
        QVERIFY(live->connect());
        FilterSettings settings;
        settings.count.emplace();
        PanelSettingsDialog dialog(live->data(), settings, settings, {GroupLevel::Machine},
                                   nullptr);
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
        QVERIFY(dialog.findChild<QWidget *>("notSaved")->isHidden());

        counts->setCurrentIndex(1);
        QVERIFY(longest->isEnabled());
        longest->setValue(0);
        background->click();
        listed->setCurrentIndex(1);
        least->setValue(5);
        QVERIFY(!dialog.findChild<QWidget *>("notSaved")->isHidden());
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
        const PanelSettingsDialog lines(live->data(), FilterSettings(), FilterSettings(),
                                        {GroupLevel::Machine}, nullptr);
        QVERIFY(!lines.findChild<QComboBox *>("countedTime"));
        QVERIFY(!lines.filterSettings().count);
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
