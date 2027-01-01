// The window "Session Layouts" with its commands, the dialog that changes one layout, and the
// preview of both. Nothing here has a collector.
#include "PanelTestHelpers.h"
#include "mirante/look/AppStyle.h"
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
#include <QRegularExpression>
#include <QScrollArea>
#include <QWindow>

#include <memory>

using namespace highraven;

class SessionLayoutsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new mirante::AppStyle); }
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
        using Status = SessionLook::Status;
        QVERIFY(choose("statusLook", &SessionLook::status, Status::Label, Status::Symbol,
                       Status::SymbolAndLabel));
        using Title = SessionLook::Title;
        QVERIFY(choose("titlePlace", &SessionLook::title, Title::Beside, Title::Below));
        using Pills = SessionLook::Pills;
        QVERIFY(choose("pillsPlace", &SessionLook::pills, Pills::Right, Pills::Left));
        using ProjectPlace = SessionLook::ProjectPlace;
        QVERIFY(choose("projectPlace", &SessionLook::projectPlace, ProjectPlace::Pills,
                       ProjectPlace::Picture, ProjectPlace::AfterTitle));
        using Progress = SessionLook::Progress;
        QVERIFY(choose("progress", &SessionLook::progress, Progress::Line, Progress::Numbers,
                       Progress::Count, Progress::Hidden));
        using Branches = SessionLook::Branches;
        QVERIFY(choose("branches", &SessionLook::branches, Branches::All, Branches::UpTo1,
                       Branches::UpTo2, Branches::UpTo3, Branches::UpTo5, Branches::Hidden));
        using Pulls = SessionLook::Pulls;
        QVERIFY(choose("pulls", &SessionLook::pulls, Pulls::All, Pulls::ChecksUnlessPassed,
                       Pulls::Problems, Pulls::Summary, Pulls::Hidden));
        using Context = SessionLook::Context;
        QVERIFY(choose("context", &SessionLook::context, Context::Pie, Context::From80,
                       Context::Hidden));
        using Field = SessionLook::Field;
        for (const auto &[pill, choice] : pillChoices) {
            for (const auto &[value, field] :
                 {std::pair{"Hidden", Field::Hidden}, std::pair{"Name", Field::Name},
                  std::pair{"Icon", Field::Icon}}) {
                find<QRadioButton>(qPrintable(QString(pill) + value))->click();
                expected.*choice = field;
                QVERIFY2(is(), pill);
            }
        }
        for (const auto &[name, choice] :
             {std::pair{"summaries", &SessionLook::summary},
              std::pair{"workingTime", &SessionLook::workingTime},
              std::pair{"progressWithoutText", &SessionLook::progressWithoutText},
              std::pair{"wideBars", &SessionLook::wideBars},
              std::pair{"equalHeights", &SessionLook::equalHeights},
              std::pair{"lastActivity", &SessionLook::lastActivity}}) {
            find<QCheckBox>(name)->click();
            expected.*choice = !(expected.*choice);
            QVERIFY2(is(), name);
        }

        // It shows them again.
        const SessionLook all = editor()->look();
        edit(all);
        QCOMPARE(editor()->look(), all);
        for (const auto &[name, value] :
             {std::pair{"statusLook", "Colored circle"}, std::pair{"branches", "Up to 1"},
              std::pair{"pulls", "With checks unless all passed"}})
            QCOMPARE(find<QComboBox>(name)->currentText(), value);
        QVERIFY(find<QRadioButton>("machineIcon")->isChecked());
        QCOMPARE(find<QCheckBox>("lastActivity")->isChecked(), all.lastActivity);
    }

    // Without a bar, none can be wide or go without its text.
    void whatNeedsABar()
    {
        edit({.progress = SessionLook::Progress::Count,
              .progressWithoutText = true,
              .wideBars = true});
        auto *wide = find<QCheckBox>("wideBars");
        auto *withoutText = find<QCheckBox>("progressWithoutText");
        auto *progress = find<QComboBox>("progress");
        QVERIFY(!wide->isEnabled() && wide->isChecked());
        QVERIFY(!withoutText->isEnabled() && withoutText->isChecked());
        for (const auto &[value, isOn] : {std::pair{SessionLook::Progress::Line, true},
                                          std::pair{SessionLook::Progress::Hidden, false},
                                          std::pair{SessionLook::Progress::Numbers, true}}) {
            progress->setCurrentIndex(progress->findData(int(value)));
            QCOMPARE(wide->isEnabled(), isOn);
            QCOMPARE(withoutText->isEnabled(), isOn);
            QVERIFY(editor()->look().wideBars && editor()->look().progressWithoutText);
        }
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
        QCOMPARE(now().find(work)->look, (SessionLook{.summary = false, .lastActivity = false}));
        QCOMPARE(list()->currentItem()->text(), "Quiet");
        // As it is, but for its name.
        QVERIFY(inEditor("duplicateLayout", QDialogButtonBox::Cancel));
        QCOMPARE(now().layouts().size(), set.layouts().size());
        QVERIFY(inEditor("duplicateLayout", QDialogButtonBox::Ok));
        const QString copy = window()->selected();
        QCOMPARE(now().find(copy)->name, "Quiet 2");
        QCOMPARE(now().find(copy)->look, (SessionLook{.summary = false})); // it shows again
        QVERIFY(inEditor("addLayout", QDialogButtonBox::Cancel));
        QCOMPARE(window()->selected(), copy);
        QVERIFY(inEditor("addLayout", QDialogButtonBox::Ok, "Quiet"));
        QCOMPARE(now().find(window()->selected())->name, "Quiet 3"); // the name is taken
        QCOMPARE(now().find(window()->selected())->look, (SessionLook{.lastActivity = false}));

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
        show(std::make_unique<SessionLayoutDialog>(*set.find("calm"), looks, RowsLook(), 1,
                                                   nullptr));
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
        QCOMPARE(boxes.size(), 8);
        for (QComboBox *box : boxes) {
            QStringList seen;
            for (int i = 0; i < box->count(); ++i) {
                box->setCurrentIndex(i);
                seen << drawn();
            }
            // A narrow list has no first line with room for the bar, so that is on its line too.
            const int alike = !isWide && box->objectName() == "progress" ? 1 : 0;
            QVERIFY2(seen.removeDuplicates() == alike, qPrintable(box->objectName()));
            box->setCurrentIndex(0);
        }
        for (const auto &[pill, choice] : pillChoices) {
            QStringList seen;
            for (const char *value : {"Icon", "Hidden", "Name"}) {
                find<QRadioButton>(qPrintable(QString(pill) + value))->click();
                seen << drawn();
            }
            QVERIFY2(seen.removeDuplicates() == 0, pill);
        }
        const auto switches = choices()->findChildren<QCheckBox *>();
        QCOMPARE(switches.size(), 6);
        for (QCheckBox *box : switches) {
            const QString before = drawn();
            box->click();
            QVERIFY2(drawn() != before, qPrintable(box->objectName()));
            box->click();
            QCOMPARE(drawn(), before);
        }
    }

    // It has the rows of the real lists, and its highlight stays, so that it can be seen.
    void previewHasTheRowsOfAllLists()
    {
        edit({});
        const QString usual = drawn();
        edit({}, {.highlight = RowsLook::Highlight::Stays});
        QCOMPARE(drawn(), usual);
        for (const RowsLook &rows : {RowsLook{.highlight = RowsLook::Highlight::Off},
                                     RowsLook{.spacing = RowsLook::Spacing::Wide},
                                     RowsLook{.stripes = false}, RowsLook{.edges = false}}) {
            edit({}, rows);
            QVERIFY(drawn() != usual);
        }
        SessionLayoutSet set;
        open(set, "full");
        const QString inWindow = drawn();
        set.setRows({.spacing = RowsLook::Spacing::Wide});
        open(set, "full");
        QVERIFY(drawn() != inWindow);
    }

    // The two forms of a real list, whatever the size of the window.
    void wideAndNarrow()
    {
        edit(testing::onOneLine());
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

    // The wide form is wide enough for the column of the progress, whatever the look has beside it.
    void previewHasTheProgressColumn()
    {
        using Field = SessionLook::Field;
        for (const auto field : {Field::Name, Field::Icon, Field::Hidden}) {
            for (const auto title : {SessionLook::Title::Beside, SessionLook::Title::Below}) {
                for (const bool hasMore : {true, false}) {
                    edit({.title = title,
                          .project = field,
                          .account = field,
                          .agent = field,
                          .machine = field,
                          .pills = SessionLook::Pills::Right,
                          .progress = SessionLook::Progress::Numbers,
                          .branches = SessionLook::Branches::Hidden,
                          .context =
                              hasMore ? SessionLook::Context::Pie : SessionLook::Context::Hidden,
                          .workingTime = hasMore});
                    dialog->resize(700, 500);
                    const auto lineOfBar = [this] {
                        const auto *delegate =
                            qobject_cast<RowDelegate *>(preview()->itemDelegate());
                        const RowStyle &style = delegate->styleOf(*preview());
                        for (int row = 0; row < preview()->model()->rowCount(); ++row) {
                            const QModelIndex index = preview()->model()->index(row, 0);
                            for (const RowPart &part :
                                 delegate
                                     ->arrange(index, preview()->viewport()->width(),
                                               preview()->width(), style)
                                     .parts) {
                                if (part.kind == RowPart::Kind::Steps && part.isBusy)
                                    return part.rect.top() / style.lineHeight();
                            }
                        }
                        return -1;
                    };
                    find<QRadioButton>("previewWide")->click();
                    QCoreApplication::processEvents();
                    QCOMPARE(lineOfBar(), 0);
                    find<QRadioButton>("previewNarrow")->click();
                    QCoreApplication::processEvents();
                    QVERIFY(lineOfBar() > 0);
                }
            }
        }
    }

    void previewIsOnlyToLookAt()
    {
        SessionLayoutSet set;
        SessionLook two = set.find("compact")->look;
        two.branches = SessionLook::Branches::UpTo2;
        two.pulls = SessionLook::Pulls::ChecksUnlessPassed;
        set.add("Two", two);
        open(set, "full");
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
        for (const char *text :
             {"Needs you", "Working", "Finished", "Failed", "3/6", "conflict", "changes requested"})
            QVERIFY2(all.contains(text), text);
        // Neither key does what it does in a real list.
        QTest::keyClick(preview(), Qt::Key_Down);
        QTest::keyClick(preview(), Qt::Key_Return);
        QVERIFY(dialog->isVisible());
        const auto textsIn = [this](const QString &layout) {
            list()->setCurrentItem(list()->findItems(layout, Qt::MatchStartsWith).first());
            QStringList texts;
            for (const RowPart &part : drawingOf(2).parts)
                texts << part.text;
            return texts;
        };
        // With a limit, one of the problems is not in sight, and the last line says so.
        const QStringList limited = textsIn("Two");
        QVERIFY2(limited.contains("+5 more, 2 with a problem"), qPrintable(limited.join(u'\n')));
        // In one line, all of them are.
        const QStringList summedUp = textsIn("Compact");
        for (const char *text : {"7 open", "1 in conflict", "2 failing"})
            QVERIFY2(summedUp.contains(text), qPrintable(summedUp.join(u'\n')));
    }

    // As the user configured them.
    void pillsHaveTheirLooks()
    {
        PillLooks chosen;
        chosen.set("agent", "claude", {{}, PillLook::Shows::Text, "CC"});
        SessionLayoutSet set;
        const QString all = set.add("All", {.workingTime = true});
        open(set, all, {}, chosen);
        const auto parts = drawingOf(0).parts;
        QVERIFY(std::ranges::any_of(parts, [](const RowPart &part) { return part.text == "CC"; }));
    }

    // No choice depends on another one, but for those of the bars, which need one.
    void everyChoiceIsEnabled()
    {
        const SessionLayoutSet set;
        for (const SessionLayout &layout : set.layouts()) {
            edit(layout.look);
            const auto fields = choices()->findChildren<QWidget *>();
            QVERIFY(std::ranges::all_of(fields, [&](const QWidget *field) {
                return field->isEnabled() || ((field->objectName() == "wideBars" ||
                                               field->objectName() == "progressWithoutText") &&
                                              !layout.look.hasProgressLine());
            }));
        }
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
        for (const char *name : {"statusLook", "context"}) {
            auto *field = find<QWidget>(name);
            find<QScrollArea>("layoutChoices")->ensureWidgetVisible(field);
            QVERIFY(field->isVisible());
            QTest::wheelEvent(dialog->windowHandle(),
                              field->mapTo(dialog.get(), QPointF(field->rect().center())),
                              {0, -120});
        }
        QCoreApplication::processEvents();
        QCOMPARE(editor()->look(), SessionLook());
    }

    // Every choice is in sight at once. On a small laptop they scroll, beside the preview.
    void allIsInSight()
    {
        open({}, "full");
        QVERIFY2(fits(1000, 560), qPrintable(leastSize()));
        edit({});
        QVERIFY2(fits(1000, 600), qPrintable(leastSize()));
        auto *page = find<QScrollArea>("layoutChoices");
        const auto hidden = [&] { // the first one that is not whole
            const auto fields = page->widget()->findChildren<QWidget *>();
            for (const QWidget *field : fields) {
                if (field->isVisible() && field->window() == dialog.get() &&
                    field->visibleRegion().boundingRect() != field->rect())
                    return field->objectName() + u' ' + field->metaObject()->className();
            }
            return QString();
        };
        dialog->resize(1060, 772);
        QCoreApplication::processEvents();
        QCOMPARE(hidden(), QString());
        QVERIFY(preview()->width() >= SessionDelegate::kWideFrom);
        QCOMPARE(preview()->parentWidget()->width(), preview()->width()); // none of it is cut off

        dialog->resize(1000, 600);
        QCoreApplication::processEvents();
        auto *last = find<QCheckBox>("equalHeights");
        page->ensureWidgetVisible(last);
        QCOMPARE(last->visibleRegion().boundingRect(), last->rect());
        QVERIFY(preview()->height() >= 300);
    }

    // Each field says what it is to a screen reader, by its label or by itself.
    void fieldsHaveNames()
    {
        edit({});
        const auto fields = dialog->findChildren<QWidget *>();
        for (const QWidget *field : fields) {
            if (!qobject_cast<const QComboBox *>(field) && field->objectName() != "layoutName" &&
                !qobject_cast<const QRadioButton *>(field) &&
                !qobject_cast<const QListView *>(field))
                continue;
            if (field->objectName().isEmpty()) // of the list that a box opens
                continue;
            const auto labels = dialog->findChildren<QLabel *>();
            const bool hasLabel = std::ranges::any_of(labels, [field](const QLabel *label) {
                const QWidget *named = label->buddy();
                return named && (named == field || named->focusProxy() == field);
            });
            const auto *button = qobject_cast<const QRadioButton *>(field);
            const bool hasText = button && !button->text().isEmpty();
            QVERIFY2(hasLabel || hasText || !field->accessibleName().isEmpty(),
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
    void edit(const SessionLook &look, const RowsLook &rows = {})
    {
        show(std::make_unique<SessionLayoutDialog>(SessionLayout{.name = "Mine", .look = look},
                                                   looks, rows, 0, nullptr));
    }
    void show(std::unique_ptr<QDialog> next)
    {
        dialog = std::move(next);
        dialog->show();
        QVERIFY(testing::waitForWindowExposed(dialog.get()));
    }
    // Runs the command, and in the dialog that it opens hides the last activity, types the name
    // if there is one, and answers.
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
                shown->findChild<QCheckBox *>("lastActivity")->click();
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
    // All that is drawn, as a text to compare. Without the times of day in the tooltips: each
    // dialog has those of its own making, which can be a second later.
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
        static const QRegularExpression timeOfDay("\\d{1,2}:\\d{2}(:\\d{2})?");
        return all.remove(timeOfDay);
    }
    int heightOfAll() const
    {
        int height = 0;
        for (int row = 0; row < preview()->model()->rowCount(); ++row)
            height += drawingOf(row).height;
        return height;
    }

    // The start of the names of their buttons.
    static constexpr std::pair<const char *, SessionLook::Field SessionLook::*> pillChoices[] = {
        {"project", &SessionLook::project},
        {"account", &SessionLook::account},
        {"agent", &SessionLook::agent},
        {"machine", &SessionLook::machine}};

    std::unique_ptr<SessionLayouts> layouts;
    PillLooks looks;
    std::unique_ptr<QDialog> dialog;
};

QTEST_MAIN(SessionLayoutsDialogTest)
#include "tst_sessionlayoutsdialog.moc"
