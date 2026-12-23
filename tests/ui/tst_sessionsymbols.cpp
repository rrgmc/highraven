// What a list shows of each session: the state and the status as labels or as symbols alone, which
// the settings of the program say, and the context and the times, which those of the list say.
#include "../platform_gui/FakeHotkey.h"
#include "../tray/FakeTrayPlace.h"
#include "SessionPanelFixture.h"
#include "platform/core/AppPaths.h"
#include "platform/core/Autostart.h"
#include "ui/MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionParts.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/ValueChip.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QJsonArray>
#include <QPushButton>
#include <QTemporaryDir>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;

class SessionSymbolsTest : public SessionPanelFixture
{
    Q_OBJECT

    using Kind = SessionStatus::Kind;
    using Reason = SessionStatus::Reason;

private slots:
    void labelsOrSymbols()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.status = {Kind::Working, Reason::None, {}, {}};
        session.statusAfterWork = SessionStatus{
            Kind::PullBlocked, Reason::Conflict, "https://github.com/example/shop/pull/7", {}};

        QCOMPARE(labels(), (QStringList{"Working", "PR blocked"}));
        QVERIFY(symbols().empty());

        live->data().setSymbolLook({.state = true});
        QCOMPARE(labels(), QStringList{"PR blocked"});
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[0].colour, colourOf(SessionState::Working));
        QVERIFY(symbols()[0].toolTip.startsWith("Working"));

        live->data().setSymbolLook({.status = true});
        QCOMPARE(labels(), QStringList{"Working"});
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Square);
        QVERIFY(symbols()[0].isOutline); // it waits beside the work
        QVERIFY(symbols()[0].toolTip.startsWith("PR blocked\n#7 has a conflict."));

        // Once it is the status, both show, and the state is the round one.
        session.state = SessionState::Ready;
        session.status = *session.statusAfterWork;
        session.statusAfterWork.reset();
        QCOMPARE(labels(), QStringList{"Idle"});
        QVERIFY(!symbols()[0].isOutline);
        live->data().setSymbolLook({.state = true, .status = true});
        QCOMPARE(labels(), QStringList());
        QCOMPARE(symbols().size(), size_t(2));
        QCOMPARE(symbols()[0].symbol, Symbol::Square);
        QCOMPARE(symbols()[0].colour, colourOf(Kind::PullBlocked));
        QVERIFY(symbols()[0].toolTip.startsWith("PR blocked"));
        QCOMPARE(symbols()[1].symbol, Symbol::Circle);
        QCOMPARE(symbols()[1].colour, colourOf(SessionState::Ready));

        // A status that says the same as the state is the state.
        session.status = {Kind::Idle, Reason::None, {}, {}};
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QVERIFY(symbols()[0].toolTip.startsWith("Idle"));
    }

    // A list can have its own, whatever the settings of the app say.
    void ofOneList()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Ready;
        session.status = {Kind::PullBlocked, Reason::Conflict, {}, {}};
        const auto have = [this](const QJsonObject &own) {
            QJsonObject settings = own;
            settings.insert("group", QJsonArray());
            sessions()->setSettings(settings);
        };
        have({{"status_as_square", true}});
        QCOMPARE(labels(), QStringList{"Idle"});
        QCOMPARE(symbols()[0].symbol, Symbol::Square);
        have({{"state_as_circle", true}});
        QCOMPARE(labels(), QStringList{"PR blocked"});
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);

        live->data().setSymbolLook({.state = true, .status = true});
        have({{"status_as_square", false}});
        QCOMPARE(labels(), QStringList{"PR blocked"});
        have({{"state_as_circle", false}, {"status_as_square", false}});
        QCOMPARE(labels(), (QStringList{"PR blocked", "Idle"}));
        have({});
        QCOMPARE(labels(), QStringList());
    }

    // A guess has a broken outline, as its label has.
    void aGuess()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::NeedsInput;
        session.status = {Kind::NeedsYou, Reason::None, {}, {}};
        session.stateConfidence = Confidence::Inferred;
        live->data().setSymbolLook({.state = true});
        QCOMPARE(labels(), QStringList());
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QVERIFY(symbols()[0].isGuess && symbols()[0].isOutline);
        QVERIFY(symbols()[0].toolTip.startsWith("May need you"));
    }

    // In a narrow list they are symbols anyway, and keep their shapes.
    void narrow()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Ready;
        session.status = {Kind::Merged, Reason::None, {}, {}};
        QCOMPARE(labels(500), QStringList{"Merged"});
        QCOMPARE(symbols(500)[0].symbol, Symbol::Circle);
        QCOMPARE(symbols(200)[0].symbol, Symbol::Square);
        QVERIFY(symbols(200)[0].toolTip.startsWith("Merged"));
        session.status = {Kind::Idle, Reason::None, {}, {}};
        QCOMPARE(symbols(200)[0].symbol, Symbol::Circle);
    }

    void chipsOfTheFilter()
    {
        QVERIFY(live->connect());
        const FilterForm form(live->data(), {});
        const auto are = [&form](const QString &field, Symbol symbol) {
            const auto chips = form.findChild<QWidget *>(field)->findChildren<ValueChip *>();
            return !chips.isEmpty() && std::ranges::all_of(chips, [symbol](const ValueChip *chip) {
                return chip->symbol() == symbol;
            });
        };
        QVERIFY(are("filterState", Symbol::Circle));
        QVERIFY(are("filterStatus", Symbol::Square));
        QVERIFY(are("filterCategory", Symbol::Circle));
    }

    void contextAndTimes()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.tokens.emplace();
        session.tokens->context = 31000;
        session.tokens->window = 200000;
        session.times.worked = 25 * 60;
        // Its pills would come first, and leave no room for the numbers where the text is wide.
        for (QString *field :
             {&session.agent, &session.project, &session.machine, &session.account})
            field->clear();
        const QString age = texts::age(session.lastEventAt, live->data().asOf());
        for (const int width : {2800, 500}) {
            const auto shows = [&](bool context, bool times) {
                const QStringList shown = textsAt(width);
                // A narrow list may have no room for the meter.
                const bool hasMeter = !partsAt(width, RowPart::Kind::Meter).empty();
                return shown.contains("31k") == context &&
                       (hasMeter == context || (context && width < 600)) &&
                       shown.contains("25 min") == times && shown.contains(age) == times;
            };
            sessions()->setSettings({{"group", QJsonArray()}});
            QVERIFY(shows(true, true));
            sessions()->setSettings({{"group", QJsonArray()}, {"context", false}});
            QVERIFY(shows(false, true));
            sessions()->setSettings({{"group", QJsonArray()}, {"times", false}});
            QVERIFY(shows(true, false));
            sessions()->setSettings(
                {{"group", QJsonArray()}, {"context", false}, {"times", false}});
            QVERIFY(shows(false, false));
        }
    }

    // Saved, and used at once in the lists of every dashboard.
    void theSettings()
    {
        const QTemporaryDir folder;
        const AppPaths paths(folder.path());
        FakeTrayPlace place;
        FakeHotkeys keys;
        const auto open = [&] {
            auto window = std::make_unique<MainWindow>(paths, live->panels.registry, &live->data());
            window->useTray(place.place(), keys.hotkey());
            window->start();
            return window;
        };
        auto window = open();
        QCOMPARE(live->data().symbolLook(), SymbolLook());
        inDialog("settingsDialog", [](QWidget *dialog) {
            dialog->findChild<QCheckBox *>("stateAsCircle")->click();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
        QCOMPARE(live->data().symbolLook(), (SymbolLook{.state = true}));
        window.reset();

        live->data().setSymbolLook({});
        window = open();
        QCOMPARE(live->data().symbolLook(), (SymbolLook{.state = true}));
        bool isRead = false;
        inDialog("settingsDialog", [&isRead](QWidget *dialog) {
            isRead = dialog->findChild<QCheckBox *>("stateAsCircle")->isChecked() &&
                     !dialog->findChild<QCheckBox *>("statusAsSquare")->isChecked();
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel)->click();
        });
        window->showSettings();
        QVERIFY(isRead);
        window.reset();
    }

private:
    std::vector<RowPart> partsAt(int width, RowPart::Kind kind)
    {
        live->data().put(session);
        QCoreApplication::processEvents();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        std::vector<RowPart> parts;
        for (const RowPart &part :
             delegate->arrange(indexOf(list(), "Second"), width, width, delegate->styleOf(*list()))
                 .parts) {
            if (part.kind == kind)
                parts.push_back(part);
        }
        return parts;
    }
    QStringList textsAt(int width)
    {
        QStringList shown;
        for (const RowPart &part : partsAt(width, RowPart::Kind::Text))
            shown << part.text;
        return shown;
    }
    // Of the state and the statuses, not of a pull request or a category.
    QStringList labels(int width = 1400)
    {
        static const QStringList known{"Working", "Idle", "PR blocked", "Merged", "May need you"};
        QStringList shown;
        for (const RowPart &part : partsAt(width, RowPart::Kind::Badge)) {
            if (known.contains(part.text))
                shown << part.text;
        }
        return shown;
    }
    std::vector<RowPart> symbols(int width = 1400) { return partsAt(width, RowPart::Kind::Dot); }

    Session session;
};

QTEST_MAIN(SessionSymbolsTest)
#include "tst_sessionsymbols.moc"
