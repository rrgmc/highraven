// The window "Session Layouts" with its commands, the dialog that changes one layout, and the
// preview of both. Nothing here has a collector.
#include "dialogs/AppStyle.h"
#include "support/Wait.h"
#include "ui/data/SessionLayouts.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/SessionLayoutDialog.h"
#include "ui/sessions/SessionLayoutsDialog.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QWindow>

#include <memory>

using namespace highraven;

class SessionLayoutsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }
    void cleanup()
    {
        dialog.reset();
        layouts.reset();
    }

    // Every field.
    void theChoices()
    {
        edit({});
        SessionLook expected;
        const auto is = [&] { return editor()->look() == expected; };
        // Each box has the values of its choice, and shows them again.
        const auto choose = [&](const char *name, auto SessionLook::*choice, auto... values) {
            auto *box = find<QComboBox>(name);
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
        QVERIFY(choose("stateLook", &SessionLook::state, Mark::Label, Mark::Symbol, Mark::Hidden));
        QVERIFY(
            choose("statusLook", &SessionLook::status, Mark::Label, Mark::Symbol, Mark::Hidden));
        using Title = SessionLook::Title;
        QVERIFY(choose("titlePlace", &SessionLook::title, Title::Beside, Title::Below));
        using StatePlace = SessionLook::StatePlace;
        QVERIFY(
            choose("statePlace", &SessionLook::statePlace, StatePlace::Status, StatePlace::Title));
        using Field = SessionLook::Field;
        for (const auto &[name, field] : {std::pair{"projectField", &SessionLook::project},
                                          std::pair{"accountField", &SessionLook::account},
                                          std::pair{"agentField", &SessionLook::agent},
                                          std::pair{"machineField", &SessionLook::machine}})
            QVERIFY(choose(name, field, Field::Always, Field::UnlessGrouped, Field::Icon,
                           Field::Hidden));
        using Pills = SessionLook::Pills;
        QVERIFY(choose("pillsPlace", &SessionLook::pills, Pills::Right, Pills::Left));
        using Progress = SessionLook::Progress;
        QVERIFY(choose("progress", &SessionLook::progress, Progress::Segments, Progress::Bar,
                       Progress::Count, Progress::Hidden));
        using Repositories = SessionLook::Repositories;
        QVERIFY(choose("repositories", &SessionLook::repositories, Repositories::All,
                       Repositories::AtMost, Repositories::Hidden));
        auto *most = find<QSpinBox>("mostRepositories");
        most->setValue(7);
        expected.mostRepositories = 7;
        QVERIFY(is());
        using Pulls = SessionLook::Pulls;
        QVERIFY(choose("pulls", &SessionLook::pulls, Pulls::All, Pulls::Problems, Pulls::Hidden));
        using Checks = SessionLook::Checks;
        QVERIFY(choose("checks", &SessionLook::checks, Checks::Always, Checks::UnlessPassed,
                       Checks::Hidden));
        using Context = SessionLook::Context;
        QVERIFY(choose("context", &SessionLook::context, Context::Pie, Context::Bar,
                       Context::Number, Context::From80, Context::Hidden));
        using Spacing = SessionLook::Spacing;
        QVERIFY(choose("spacing", &SessionLook::spacing, Spacing::Tight, Spacing::Medium,
                       Spacing::Wide));
        for (const auto &[name, choice] :
             {std::pair{"summaries", &SessionLook::summary},
              std::pair{"workingTime", &SessionLook::workingTime},
              std::pair{"lastActivity", &SessionLook::lastActivity},
              std::pair{"highlightFades", &SessionLook::highlightFades}, // before what it needs
              std::pair{"highlightsLatest", &SessionLook::highlightsLatest},
              std::pair{"stripes", &SessionLook::stripes}}) {
            find<QCheckBox>(name)->click();
            expected.*choice = !(expected.*choice);
            QVERIFY2(is(), name);
        }

        // It shows them again.
        const SessionLook all = editor()->look();
        edit(all);
        QCOMPARE(editor()->look(), all);
        for (const auto &[name, value] :
             {std::pair{"stateLook", "Colored circle"},
              std::pair{"machineField", "Unless grouped by it"}, std::pair{"spacing", "Medium"}})
            QCOMPARE(find<QComboBox>(name)->currentText(), value);
        QCOMPARE(find<QSpinBox>("mostRepositories")->value(), 7);
        QCOMPARE(find<QCheckBox>("stripes")->isChecked(), all.stripes);
    }

    void theName()
    {
        edit({});
        auto *name = find<QLineEdit>("layoutName");
        QCOMPARE(name->text(), "Mine");
        QVERIFY(name->hasFocus() && name->selectedText() == "Mine"); // to type another
        const auto *ok = dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        QTest::keyClicks(name, "  ");
        QVERIFY(!ok->isEnabled());
        QTest::keyClicks(name, "Quiet ");
        QVERIFY(ok->isEnabled());
        QCOMPARE(editor()->layoutName(), "Quiet");
    }

    // Each command counts at once, for every list.
    void theCommands()
    {
        SessionLayoutSet set;
        const QString work = set.add("Work", {.summary = false});
        open(set, "full");
        const auto now = [this] { return layouts->set(); };
        QCOMPARE(list()->currentItem()->text(), "Full (default)");
        list()->setCurrentRow(list()->count() - 1); // after those that are built in
        QCOMPARE(window()->selected(), work);

        // Changing one, with OK alone.
        QVERIFY(inEditor("editLayout", QDialogButtonBox::Cancel, "Quiet"));
        QVERIFY(now() == set);
        QVERIFY(inEditor("editLayout", QDialogButtonBox::Ok, "Quiet"));
        QCOMPARE(now().find(work)->name, "Quiet");
        QCOMPARE(now().find(work)->look, (SessionLook{.summary = false, .stripes = false}));
        QCOMPARE(list()->currentItem()->text(), "Quiet");
        // As it is, but for its name.
        QVERIFY(inEditor("duplicateLayout", QDialogButtonBox::Cancel));
        QCOMPARE(now().layouts().size(), set.layouts().size());
        QVERIFY(inEditor("duplicateLayout", QDialogButtonBox::Ok));
        const QString copy = window()->selected();
        QCOMPARE(now().find(copy)->name, "Quiet 2");
        QCOMPARE(now().find(copy)->look, (SessionLook{.summary = false})); // stripes again
        QVERIFY(inEditor("addLayout", QDialogButtonBox::Cancel));
        QCOMPARE(window()->selected(), copy);
        QVERIFY(inEditor("addLayout", QDialogButtonBox::Ok, "Quiet"));
        QCOMPARE(now().find(window()->selected())->name, "Quiet 3"); // the name is taken
        QCOMPARE(now().find(window()->selected())->look, (SessionLook{.stripes = false}));

        command("makeDefaultLayout")->trigger();
        QCOMPARE(list()->currentItem()->text(), "Quiet 3 (default)");
        QCOMPARE(now().standard().id, window()->selected());
        QVERIFY(!command("makeDefaultLayout")->isEnabled());

        // Deleting asks first.
        QStringList asked;
        bool answer = false;
        window()->setConfirm([&](const QString &name) {
            asked << name;
            return answer;
        });
        const int count = list()->count();
        command("deleteLayout")->trigger();
        QCOMPARE(list()->count(), count);
        answer = true;
        command("deleteLayout")->trigger();
        QCOMPARE(asked, (QStringList{"Quiet 3", "Quiet 3"}));
        QCOMPARE(list()->count(), count - 1);
        QCOMPARE(window()->selected(), copy);
        QCOMPARE(now().standard().id, "full");
    }

    // They can be changed and reset, but keep their names, and cannot be deleted.
    void builtInOnesStay()
    {
        const SessionLayoutSet before;
        open(before, "full");
        QStringList seen;
        for (int row = 0; row < list()->count(); ++row) {
            list()->setCurrentRow(row);
            QVERIFY(find<QLabel>("layoutUse")->text().contains("built in"));
            QVERIFY(command("editLayout")->isEnabled() && !command("deleteLayout")->isEnabled());
            QVERIFY(!command("resetLayout")->isEnabled()); // there is nothing to reset
            QCOMPARE(command("makeDefaultLayout")->isEnabled(), row != 0);
            seen << drawn();
        }
        QCOMPARE(seen.removeDuplicates(), 0); // each looks another way
        list()->setCurrentRow(1);
        const QString compact = drawn();
        QVERIFY(inEditor("duplicateLayout", QDialogButtonBox::Ok));
        QVERIFY(!find<QLabel>("layoutUse")->text().contains("built in"));
        QVERIFY(command("editLayout")->isEnabled() && command("deleteLayout")->isEnabled());
        QCOMPARE(list()->currentItem()->text(), "Compact 2");
        QVERIFY(drawn() != compact);
        for (const SessionLayout &layout : before.layouts())
            QCOMPARE(*layouts->set().find(layout.id), layout);
        QVERIFY(!command("resetLayout")->isEnabled()); // of one's own there is no original

        // Changing one, which keeps its name whatever is typed.
        list()->setCurrentRow(1);
        QVERIFY(inEditor("editLayout", QDialogButtonBox::Ok, "Other"));
        QCOMPARE(window()->selected(), "compact");
        QCOMPARE(list()->currentItem()->text(), "Compact");
        QVERIFY(layouts->set().find("compact")->isChanged());
        QVERIFY(drawn() != compact);
        QVERIFY(find<QLabel>("layoutUse")->text().contains("you changed it"));

        // Resetting it asks first.
        QStringList asked;
        bool answer = false;
        window()->setConfirm([&](const QString &name) {
            asked << name;
            return answer;
        });
        QVERIFY(command("resetLayout")->isEnabled());
        command("resetLayout")->trigger();
        QVERIFY(layouts->set().find("compact")->isChanged());
        answer = true;
        command("resetLayout")->trigger();
        QCOMPARE(asked, (QStringList{"Compact", "Compact"}));
        QCOMPARE(*layouts->set().find("compact"), *before.find("compact"));
        QCOMPARE(drawn(), compact);
        QVERIFY(!command("resetLayout")->isEnabled());
    }

    void aBuiltInNameIsNotForTyping()
    {
        const SessionLayoutSet set;
        show(std::make_unique<SessionLayoutDialog>(*set.find("calm"), looks, 1, nullptr));
        QVERIFY(!find<QLineEdit>("layoutName")->isEnabled());
        QCOMPARE(editor()->layoutName(), "Calm");
        QVERIFY(dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
    }

    // Each value of each choice shows at once, before OK: so the sessions have every part.
    void previewFollowsEachChoice_data()
    {
        QTest::addColumn<bool>("isWide");
        QTest::newRow("wide") << true;
        QTest::newRow("narrow") << false;
    }
    void previewFollowsEachChoice()
    {
        QFETCH(const bool, isWide);
        edit({});
        dialog->resize(1800, 1400); // room for every number
        find<QRadioButton>(isWide ? "previewWide" : "previewNarrow")->click();
        const auto boxes = choices()->findChildren<QComboBox *>();
        QCOMPARE(boxes.size(), 15);
        for (QComboBox *box : boxes) {
            // The state has two places only where the title has its own line.
            const bool isStatePlace = box->objectName() == "statePlace";
            if (isStatePlace)
                find<QComboBox>("titlePlace")->setCurrentIndex(1);
            QStringList seen;
            for (int i = 0; i < box->count(); ++i) {
                box->setCurrentIndex(i);
                seen << drawn();
            }
            // The preview has no groups, and one account.
            if (box->objectName().endsWith("Field")) {
                QCOMPARE(seen[1], seen[box->objectName() == "accountField" ? 3 : 0]);
                seen.removeAt(1);
            }
            // A narrow list has them at the left anyway.
            const int same = !isWide && box->objectName() == "pillsPlace" ? 1 : 0;
            QVERIFY2(seen.removeDuplicates() == same, qPrintable(box->objectName()));
            box->setCurrentIndex(0);
            if (isStatePlace)
                find<QComboBox>("titlePlace")->setCurrentIndex(0);
        }
        const auto switches = choices()->findChildren<QCheckBox *>();
        QCOMPARE(switches.size(), 6);
        for (QCheckBox *box : switches) {
            const QString before = drawn();
            box->click();
            // The preview keeps the highlight, so that it can be seen.
            const bool isShown = box->objectName() != "highlightFades";
            QVERIFY2((drawn() != before) == isShown, qPrintable(box->objectName()));
            box->click();
            QCOMPARE(drawn(), before);
        }
        find<QComboBox>("repositories")->setCurrentIndex(1);
        const QString three = drawn();
        find<QSpinBox>("mostRepositories")->setValue(2);
        QVERIFY(drawn() != three);
    }

    // The two forms of a real list, whatever the size of the window.
    void wideAndNarrow()
    {
        edit({});
        for (const QSize &size : {QSize(1240, 740), QSize(900, 600), QSize(1800, 1000)}) {
            dialog->resize(size);
            find<QRadioButton>("previewWide")->click();
            QCoreApplication::processEvents();
            QVERIFY(preview()->width() >= SessionDelegate::kWideFrom);
            const QString wide = drawn();
            const int height = heightOfAll();
            find<QRadioButton>("previewNarrow")->click();
            QCoreApplication::processEvents();
            QVERIFY(preview()->width() < SessionDelegate::kWideFrom);
            QVERIFY(drawn() != wide);
            QVERIFY(heightOfAll() > height); // the pills have a line of their own
        }
    }

    void previewIsOnlyToLookAt()
    {
        open({}, "full");
        QCOMPARE(preview()->model()->rowCount(), 4);
        QCOMPARE(preview()->selectionMode(), QAbstractItemView::NoSelection);
        int pulls = 0;
        QString all;
        for (int row = 0; row < 4; ++row) {
            for (const RowPart &part : drawingOf(row).parts) {
                QVERIFY(part.link.isEmpty());
                pulls += part.text.startsWith('#') ? 1 : 0;
                all += part.text + '\n';
            }
        }
        QCOMPARE(pulls, 9);
        for (const char *text : {"Needs input", "Working", "PR blocked", "Error", "3/6", "conflict",
                                 "changes requested"})
            QVERIFY2(all.contains(text), text);
        // Neither key does what it does in a real list.
        QTest::keyClick(preview(), Qt::Key_Down);
        QTest::keyClick(preview(), Qt::Key_Return);
        QVERIFY(dialog->isVisible());
        // With a limit, one of the problems is not in sight, and the last line says so.
        list()->setCurrentRow(1);
        QString compact;
        for (const RowPart &part : drawingOf(2).parts)
            compact += part.text + '\n';
        QVERIFY2(compact.contains("+5 more, 2 with a problem"), qPrintable(compact));
    }

    // As the user configured them.
    void pillsHaveTheirLooks()
    {
        PillLooks chosen;
        chosen.set("agent", "claude", {{}, PillLook::Shows::Text, "CC"});
        SessionLayoutSet set;
        const QString all = set.add("All", {.agent = SessionLook::Field::Always});
        open(set, all, {}, chosen);
        const auto parts = drawingOf(0).parts;
        QVERIFY(std::ranges::any_of(parts, [](const RowPart &part) { return part.text == "CC"; }));
    }

    void whatHasNoEffectIsDisabled()
    {
        edit({});
        auto *most = find<QSpinBox>("mostRepositories");
        auto *checks = find<QComboBox>("checks");
        auto *repositories = find<QComboBox>("repositories");
        auto *pulls = find<QComboBox>("pulls");
        QVERIFY(!most->isEnabled() && checks->isEnabled());
        repositories->setCurrentIndex(repositories->findText("At most"));
        QVERIFY(most->isEnabled());
        repositories->setCurrentIndex(repositories->findText("Hidden"));
        QVERIFY(!most->isEnabled() && checks->isEnabled()); // they are beside the title
        pulls->setCurrentIndex(pulls->findText("Hidden"));
        QVERIFY(!checks->isEnabled());
        pulls->setCurrentIndex(pulls->findText("Only with a problem"));
        QVERIFY(checks->isEnabled());
        // The state can go to a title that has a line of its own, and leaves the status there.
        auto *title = find<QComboBox>("titlePlace");
        auto *statePlace = find<QComboBox>("statePlace");
        QVERIFY(!statePlace->isEnabled());
        title->setCurrentIndex(1);
        for (const char *name : {"stateLook", "statusLook"}) {
            QVERIFY(statePlace->isEnabled());
            find<QComboBox>(name)->setCurrentIndex(2);
            QVERIFY(!statePlace->isEnabled());
            find<QComboBox>(name)->setCurrentIndex(0);
        }
        // Without the state and the status the title is alone.
        for (const char *name : {"stateLook", "statusLook"}) {
            QVERIFY(title->isEnabled());
            find<QComboBox>(name)->setCurrentIndex(2);
        }
        QVERIFY(!title->isEnabled());
        // Also at first.
        edit({.repositories = SessionLook::Repositories::AtMost,
              .pulls = SessionLook::Pulls::Hidden});
        QVERIFY(find<QSpinBox>("mostRepositories")->isEnabled());
        QVERIFY(!find<QComboBox>("checks")->isEnabled());
    }

    // Of the lists that name it, and for the default also of those that name none or one that is
    // gone, with what was changed in the window.
    void howManyPanelsUseIt()
    {
        SessionLayoutSet set;
        const QString mine = set.add("Mine", {});
        open(set, mine, {{}, mine, mine, "gone", "calm"});
        const auto use = [this] { return find<QLabel>("layoutUse")->text(); };
        const auto select = [this](const QString &name) {
            list()->setCurrentItem(list()->findItems(name, Qt::MatchStartsWith).first());
        };
        QVERIFY(use().startsWith("2 panels"));
        select("Full");
        QVERIFY(use().startsWith("2 panels"));
        select("Calm");
        QVERIFY(use().startsWith("1 panel "));
        select("Compact");
        QVERIFY(use().startsWith("No panel"));
        select("Mine");
        command("makeDefaultLayout")->trigger();
        QVERIFY(use().startsWith("4 panels"));
        window()->setConfirm([](const QString &) { return true; });
        command("deleteLayout")->trigger();
        select("Full");
        QVERIFY(use().startsWith("4 panels"));
    }

    // The wheel changes no field that is only under the mouse.
    void theWheelChangesNothing()
    {
        edit({});
        find<QLineEdit>("layoutName")->setFocus();
        for (const char *name : {"stateLook", "context"}) {
            auto *field = find<QWidget>(name);
            auto *pages = find<QTabWidget>("layoutChoices");
            for (int page = 0; page < pages->count(); ++page) {
                if (pages->widget(page)->isAncestorOf(field))
                    pages->setCurrentIndex(page);
            }
            QVERIFY(field->isVisible());
            QTest::wheelEvent(dialog->windowHandle(),
                              field->mapTo(dialog.get(), QPointF(field->rect().center())),
                              {0, -120});
        }
        QCoreApplication::processEvents();
        QCOMPARE(editor()->look(), SessionLook());
    }

    // Every choice is in sight, also on a small laptop, with room for the preview.
    void allIsInSight()
    {
        open({}, "full");
        QVERIFY2(fits(1000, 560), qPrintable(leastSize()));
        edit({});
        QVERIFY2(fits(1000, 600), qPrintable(leastSize()));
        dialog->resize(1000, 600);
        QCoreApplication::processEvents();
        auto *pages = find<QTabWidget>("layoutChoices");
        QCOMPARE(pages->count(), 3);
        for (int page = 0; page < pages->count(); ++page) {
            pages->setCurrentIndex(page);
            QCoreApplication::processEvents();
            const auto fields = pages->findChildren<QWidget *>();
            for (const QWidget *field : fields) {
                if (!field->isVisible() || field->objectName().isEmpty() ||
                    !field->objectName().front().isLower() || field->window() != dialog.get())
                    continue;
                const QRect place(field->mapTo(dialog.get(), QPoint()), field->size());
                QVERIFY2(dialog->rect().contains(place) &&
                             field->visibleRegion().boundingRect() == field->rect(),
                         qPrintable(field->objectName()));
            }
        }
        QVERIFY(preview()->height() >= 120);
    }

    // Each field says what it is to a screen reader, by its label or by itself.
    void fieldsHaveNames()
    {
        edit({});
        const auto fields = dialog->findChildren<QWidget *>();
        for (const QWidget *field : fields) {
            if (!qobject_cast<const QComboBox *>(field) && field->objectName() != "layoutName" &&
                !qobject_cast<const QSpinBox *>(field) && !qobject_cast<const QListView *>(field))
                continue;
            if (field->objectName().isEmpty()) // of the list that a box opens
                continue;
            const auto labels = dialog->findChildren<QLabel *>();
            const bool hasLabel = std::ranges::any_of(labels, [field](const QLabel *label) {
                const QWidget *named = label->buddy();
                return named && (named == field || named->focusProxy() == field);
            });
            QVERIFY2(hasLabel || !field->accessibleName().isEmpty(),
                     qPrintable(field->objectName()));
        }
    }

    // It gives the layout that was made there, and never opens twice.
    void whatItGives()
    {
        SessionLayouts kept;
        SessionLayoutSet set;
        const QString mine = set.add("Mine", {});
        kept.change(set);
        kept.setLists([mine] { return QStringList{mine}; });
        const auto run = [&](bool duplicates) {
            bool isRight = false;
            testing::onDialogShown(
                [](QWidget *widget) {
                    return qobject_cast<SessionLayoutsDialog *>(widget) != nullptr;
                },
                [&, duplicates](QWidget *widget) {
                    auto *shown = qobject_cast<SessionLayoutsDialog *>(widget);
                    isRight =
                        shown && shown->selected() == mine &&
                        shown->findChild<QLabel *>("layoutUse")->text().startsWith("1 panel ") &&
                        SessionLayoutsDialog::edit(kept, {}, "full", nullptr).isEmpty() &&
                        QApplication::activeModalWidget() == shown && shown->selected() == mine;
                    if (duplicates)
                        isRight &= inEditorOf(*shown, "duplicateLayout", QDialogButtonBox::Ok, {});
                    shown->close();
                });
            const QString made = SessionLayoutsDialog::edit(kept, {}, mine, nullptr);
            return std::pair{isRight, made};
        };
        QCOMPARE(run(false), std::pair(true, QString()));
        const auto [isRight, made] = run(true);
        QVERIFY(isRight);
        QCOMPARE(kept.set().find(made)->name, "Mine 2");
        QCOMPARE(kept.set().find(mine)->look, SessionLook());
    }

private:
    // The window with the layouts.
    void open(const SessionLayoutSet &set, const QString &selected, const QStringList &lists = {},
              const PillLooks &pills = {})
    {
        dialog.reset();
        looks = pills;
        layouts = std::make_unique<SessionLayouts>();
        layouts->change(set);
        layouts->setLists([lists] { return lists; });
        show(std::make_unique<SessionLayoutsDialog>(*layouts, selected, looks, nullptr));
    }
    // The dialog that changes one.
    void edit(const SessionLook &look)
    {
        show(std::make_unique<SessionLayoutDialog>(SessionLayout{.name = "Mine", .look = look},
                                                   looks, 0, nullptr));
    }
    void show(std::unique_ptr<QDialog> next)
    {
        dialog = std::move(next);
        dialog->show();
        QVERIFY(testing::waitForWindowExposed(dialog.get()));
    }
    // Runs the command, and in the dialog that it opens clicks the stripes, types the name if there
    // is one, and answers.
    static bool inEditorOf(QDialog &in, const char *name, QDialogButtonBox::StandardButton answer,
                           const QString &typed)
    {
        bool isDone = false;
        testing::onDialogShown(
            [](QWidget *widget) { return qobject_cast<SessionLayoutDialog *>(widget) != nullptr; },
            [&, answer](QWidget *widget) {
                auto *shown = qobject_cast<SessionLayoutDialog *>(widget);
                if (!shown)
                    return;
                if (!typed.isEmpty())
                    shown->findChild<QLineEdit *>("layoutName")->setText(typed);
                shown->findChild<QCheckBox *>("stripes")->click();
                shown->findChild<QDialogButtonBox *>()->button(answer)->click();
                isDone = true;
            });
        in.findChild<QAction *>(name)->trigger();
        return isDone;
    }
    bool inEditor(const char *name, QDialogButtonBox::StandardButton answer,
                  const QString &typed = {})
    {
        return inEditorOf(*dialog, name, answer, typed);
    }
    bool fits(int width, int height) const
    {
        const QSize least = dialog->minimumSizeHint();
        return least.width() <= width && least.height() <= height;
    }
    QString leastSize() const
    {
        const QSize least = dialog->minimumSizeHint();
        return QStringLiteral("%1x%2").arg(least.width()).arg(least.height());
    }
    template <typename Widget>
    Widget *find(const char *name) const
    {
        return dialog->findChild<Widget *>(name);
    }
    QAction *command(const char *name) const { return dialog->findChild<QAction *>(name); }
    SessionLayoutsDialog *window() const
    {
        return qobject_cast<SessionLayoutsDialog *>(dialog.get());
    }
    SessionLayoutDialog *editor() const
    {
        return qobject_cast<SessionLayoutDialog *>(dialog.get());
    }
    QListWidget *list() const { return find<QListWidget>("layoutList"); }
    QWidget *choices() const { return find<QWidget>("layoutChoices"); }
    RowListView *preview() const { return find<RowListView>("previewList"); }

    RowDrawing drawingOf(int row) const
    {
        const RowListView *view = preview();
        const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
        return delegate->arrange(view->model()->index(row, 0), view->viewport()->width(),
                                 view->width(), delegate->styleOf(*view));
    }
    // All that is drawn, as a text to compare.
    QString drawn() const
    {
        QCoreApplication::processEvents(); // the size of the list
        QString all;
        QDebug to(&all);
        for (int row = 0; row < preview()->model()->rowCount(); ++row) {
            const RowDrawing drawing = drawingOf(row);
            to << '\n' << drawing.height << drawing.fill << drawing.edge;
            for (const RowPart &part : drawing.parts)
                to << int(part.kind) << part.rect << part.text << part.color << part.toolTip
                   << part.segments.size();
        }
        return all;
    }
    int heightOfAll() const
    {
        int height = 0;
        for (int row = 0; row < preview()->model()->rowCount(); ++row)
            height += drawingOf(row).height;
        return height;
    }

    std::unique_ptr<SessionLayouts> layouts;
    PillLooks looks;
    std::unique_ptr<QDialog> dialog;
};

QTEST_MAIN(SessionLayoutsDialogTest)
#include "tst_sessionlayoutsdialog.moc"
