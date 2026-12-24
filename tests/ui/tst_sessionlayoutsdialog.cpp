// The window "Session Layouts": the choices of a layout, its commands, and the preview. Nothing
// here has a collector.
#include "dialogs/AppStyle.h"
#include "support/Wait.h"
#include "ui/data/SessionListModel.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/sessions/SessionLayoutsDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTimer>
#include <QWindow>

#include <memory>

using namespace highraven;

class SessionLayoutsDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }
    void cleanup() { dialog.reset(); }

    // Every field, and the commands.
    void theLayouts()
    {
        SessionLayoutSet before;
        const QString work = before.add("Work", {});
        open(before, "full");
        QCOMPARE(layouts()->currentItem()->text(), "Full (default)");
        layouts()->setCurrentRow(layouts()->count() - 1); // after those that are built in
        QCOMPARE(dialog->selected(), work);
        QVERIFY(choices()->isEnabled());
        SessionLook expected;
        const auto is = [&] { return dialog->set().find(dialog->selected())->look == expected; };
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
        QVERIFY(choose("context", &SessionLook::context, Context::Bar, Context::Number,
                       Context::From80, Context::Hidden));
        using Spacing = SessionLook::Spacing;
        QVERIFY(choose("spacing", &SessionLook::spacing, Spacing::Tight, Spacing::Medium,
                       Spacing::Wide));
        for (const auto &[name, choice] :
             {std::pair{"summaries", &SessionLook::summary},
              std::pair{"workingTime", &SessionLook::workingTime},
              std::pair{"lastActivity", &SessionLook::lastActivity},
              std::pair{"highlightsLatest", &SessionLook::highlightsLatest},
              std::pair{"stripes", &SessionLook::stripes}}) {
            find<QCheckBox>(name)->click();
            expected.*choice = !(expected.*choice);
            QVERIFY2(is(), name);
        }

        button("duplicateLayout")->click();
        QCOMPARE(find<QLineEdit>("layoutName")->text(), "Work 2");
        QVERIFY(is());
        QVERIFY(find<QCheckBox>("stripes")->isChecked());
        QCOMPARE(most->value(), 7);
        const int count = layouts()->count();
        auto *name = find<QLineEdit>("layoutName");
        name->selectAll();
        QTest::keyClicks(name, "Quiet");
        QCOMPARE(dialog->set().find(dialog->selected())->name, "Quiet");
        QCOMPARE(layouts()->currentItem()->text(), "Quiet");
        button("makeDefaultLayout")->click();
        QCOMPARE(layouts()->currentItem()->text(), "Quiet (default)");
        QCOMPARE(dialog->set().standard().id, dialog->selected());
        button("addLayout")->click();
        expected = {};
        QVERIFY(is());
        QCOMPARE(layouts()->count(), count + 1);
        button("deleteLayout")->click();
        QCOMPARE(layouts()->count(), count);
        QCOMPARE(dialog->selected(), dialog->set().standard().id);
    }

    // They show, and can only be duplicated.
    void builtInOnesStay()
    {
        const SessionLayoutSet before;
        open(before, "full");
        QStringList seen;
        for (int row = 0; row < layouts()->count(); ++row) {
            layouts()->setCurrentRow(row);
            QVERIFY(find<QWidget>("builtInNote")->isVisible());
            QVERIFY(find<QLabel>("builtInText")
                        ->text()
                        .startsWith(before.layouts()[size_t(row)].name + " is built in"));
            QVERIFY(!choices()->isEnabled() && !button("deleteLayout")->isEnabled());
            QCOMPARE(button("makeDefaultLayout")->isEnabled(), row != 0);
            seen << drawn();
        }
        QCOMPARE(seen.removeDuplicates(), 0); // each looks another way
        layouts()->setCurrentRow(1);
        const QString compact = drawn();
        button("duplicateBuiltIn")->click();
        QVERIFY(!find<QWidget>("builtInNote")->isVisible());
        QVERIFY(choices()->isEnabled() && button("deleteLayout")->isEnabled());
        QCOMPARE(find<QLineEdit>("layoutName")->text(), "Compact 2");
        QCOMPARE(drawn(), compact);
        find<QCheckBox>("summaries")->click();
        QVERIFY(drawn() != compact);
        for (const SessionLayout &layout : before.layouts())
            QCOMPARE(*dialog->set().find(layout.id), layout);
        QVERIFY(dialog->set().find(dialog->selected())->look.summary);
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
        SessionLayoutSet set;
        open(set, set.add("Mine", {}));
        dialog->resize(1800, 1000); // room for every number
        find<QRadioButton>(isWide ? "previewWide" : "previewNarrow")->click();
        const auto boxes = choices()->findChildren<QComboBox *>();
        QCOMPARE(boxes.size(), 13);
        for (QComboBox *box : boxes) {
            QStringList seen;
            for (int i = 0; i < box->count(); ++i) {
                box->setCurrentIndex(i);
                seen << drawn();
            }
            // "When the sessions differ" is as "Always" where they do, and else as "Hidden".
            if (box->objectName().endsWith("Field")) {
                const bool differ =
                    box->objectName() == "projectField" || box->objectName() == "machineField";
                QCOMPARE(seen[1], seen[differ ? 0 : 3]);
                seen.removeAt(1);
            }
            QVERIFY2(seen.removeDuplicates() == 0, qPrintable(box->objectName()));
            box->setCurrentIndex(0);
        }
        const auto switches = choices()->findChildren<QCheckBox *>();
        QCOMPARE(switches.size(), 5);
        for (QCheckBox *box : switches) {
            const QString before = drawn();
            box->click();
            QVERIFY2(drawn() != before, qPrintable(box->objectName()));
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
        open({}, "full");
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
        layouts()->setCurrentRow(1);
        QVERIFY(find<QComboBox>("repositories")->currentText() == "At most");
        QString compact;
        for (const RowPart &part : drawingOf(2).parts)
            compact += part.text + '\n';
        QVERIFY2(compact.contains("+5 more, 2 with a problem"), qPrintable(compact));
    }

    // As the user configured them.
    void pillsHaveTheirLooks()
    {
        PillLooks looks;
        looks.set("agent", "claude", {{}, PillLook::Shows::Text, "CC"});
        open({}, "full", {}, looks);
        const auto parts = drawingOf(0).parts;
        QVERIFY(std::ranges::any_of(parts, [](const RowPart &part) { return part.text == "CC"; }));
    }

    void whatHasNoEffectIsDisabled()
    {
        SessionLayoutSet set;
        open(set, set.add("Mine", {}));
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
        // Also of another layout.
        layouts()->setCurrentRow(1);
        button("duplicateLayout")->click();
        QVERIFY(most->isEnabled());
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
            layouts()->setCurrentItem(layouts()->findItems(name, Qt::MatchStartsWith).first());
        };
        QVERIFY(use().startsWith("2 panels"));
        select("Full");
        QVERIFY(use().startsWith("2 panels"));
        select("Calm");
        QVERIFY(use().startsWith("1 panel "));
        select("Compact");
        QVERIFY(use().startsWith("No panel"));
        select("Mine");
        button("makeDefaultLayout")->click();
        QVERIFY(use().startsWith("4 panels"));
        button("deleteLayout")->click();
        select("Full");
        QVERIFY(use().startsWith("4 panels"));
    }

    // Scrolling the choices with the wheel changes none that is under the mouse.
    void theWheelScrolls()
    {
        SessionLayoutSet set;
        open(set, set.add("Mine", {}));
        find<QListWidget>("layoutList")->setFocus();
        // Through the window, as only such an event goes on to what is behind the field.
        auto *field = find<QWidget>("stateLook");
        QTest::wheelEvent(dialog->windowHandle(),
                          field->mapTo(dialog.get(), QPointF(field->rect().center())), {0, -120});
        QCoreApplication::processEvents();
        QCOMPARE(dialog->set().find(dialog->selected())->look, SessionLook());
        const QScrollBar *bar = find<QScrollArea>("layoutChoicesArea")->verticalScrollBar();
        QVERIFY(bar->value() > 0);
    }

    // A small laptop has room for it, and the choices scroll.
    void fitsASmallScreen()
    {
        open({}, "full");
        const QSize least = dialog->minimumSizeHint();
        QVERIFY2(least.width() <= 1000 && least.height() <= 600,
                 qPrintable(QStringLiteral("%1x%2").arg(least.width()).arg(least.height())));
        dialog->resize(1000, 600);
        QCoreApplication::processEvents();
        QVERIFY(find<QScrollArea>("layoutChoicesArea")->verticalScrollBar()->maximum() > 0);
        QVERIFY(find<QScrollArea>("layoutChoicesArea")->height() >= 200);
        QVERIFY(choices()->width() <= find<QScrollArea>("layoutChoicesArea")->viewport()->width());
    }

    // Each field says what it is to a screen reader, by its label or by itself.
    void fieldsHaveNames()
    {
        open({}, "full");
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

    // OK takes the changes, and Cancel drops them. It never opens twice.
    void okAndCancel()
    {
        SessionLayouts kept;
        SessionLayoutSet set;
        const QString mine = set.add("Mine", {});
        kept.change(set);
        kept.setLists([mine] { return QStringList{mine}; });
        const auto edit = [&](QDialogButtonBox::StandardButton answer, bool duplicates) {
            bool isRight = false;
            QTimer::singleShot(0, [&, answer, duplicates] {
                auto *shown =
                    qobject_cast<SessionLayoutsDialog *>(QApplication::activeModalWidget());
                isRight = shown && shown->selected() == mine &&
                          shown->findChild<QLabel *>("layoutUse")->text().startsWith("1 panel ") &&
                          SessionLayoutsDialog::edit(kept, {}, "full", nullptr).isEmpty() &&
                          QApplication::activeModalWidget() == shown && shown->selected() == mine;
                if (duplicates)
                    shown->findChild<QPushButton *>("duplicateLayout")->click();
                shown->findChild<QCheckBox *>("stripes")->click();
                shown->findChild<QDialogButtonBox *>()->button(answer)->click();
            });
            const QString made = SessionLayoutsDialog::edit(kept, {}, mine, nullptr);
            return std::pair{isRight, made};
        };
        QCOMPARE(edit(QDialogButtonBox::Cancel, true), std::pair(true, QString()));
        QVERIFY(kept.set() == set);
        QCOMPARE(edit(QDialogButtonBox::Ok, false), std::pair(true, QString()));
        QCOMPARE(kept.set().find(mine)->look, SessionLook{.stripes = true});
        const auto [isRight, made] = edit(QDialogButtonBox::Ok, true);
        QVERIFY(isRight);
        QCOMPARE(kept.set().find(made)->name, "Mine 2");
        QVERIFY(!kept.set().find(made)->look.stripes);
    }

private:
    void open(const SessionLayoutSet &set, const QString &selected, const QStringList &lists = {},
              const PillLooks &looks = {})
    {
        dialog = std::make_unique<SessionLayoutsDialog>(set, selected, looks, lists, nullptr);
        dialog->show();
        QVERIFY(QTest::qWaitForWindowExposed(dialog.get()));
    }
    template <typename Widget>
    Widget *find(const char *name) const
    {
        return dialog->findChild<Widget *>(name);
    }
    QPushButton *button(const char *name) const { return find<QPushButton>(name); }
    QListWidget *layouts() const { return find<QListWidget>("layoutList"); }
    QWidget *choices() const { return find<QWidget>("layoutChoices"); }
    RowListView *preview() const { return find<RowListView>("previewList"); }

    RowDrawing drawingOf(int row) const
    {
        const RowListView *list = preview();
        const auto *delegate = qobject_cast<RowDelegate *>(list->itemDelegate());
        return delegate->arrange(list->model()->index(row, 0), list->viewport()->width(),
                                 list->width(), delegate->styleOf(*list));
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
                to << int(part.kind) << part.rect << part.text << part.colour << part.toolTip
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

    std::unique_ptr<SessionLayoutsDialog> dialog;
};

QTEST_MAIN(SessionLayoutsDialogTest)
#include "tst_sessionlayoutsdialog.moc"
