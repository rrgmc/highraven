// What a list shows of each session, and where: the state and the status as labels or as symbols
// alone, the title beside them or below, the context and the times: what its layout says.
#include "InMemorySessionPanelFixture.h"
#include "platform/core/AppPaths.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionParts.h"
#include "ui/sessions/FilterForm.h"
#include "ui/sessions/ValueChip.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

using namespace highraven;
using namespace highraven::testing;

class SessionSymbolsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

    using Kind = SessionStatus::Kind;
    using Reason = SessionStatus::Reason;
    using Mark = SessionLook::Mark;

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

        useLook(live->data(), {.state = Mark::Symbol});
        QCOMPARE(labels(), (QStringList{"Working", "PR blocked"}));
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[0].color, colorOf(SessionState::Working));
        QVERIFY(symbols()[0].toolTip.startsWith("Working"));

        useLook(live->data(), {.status = Mark::Symbol});
        QCOMPARE(labels(), QStringList{"Working"});
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Square);
        QVERIFY(symbols()[0].isOutline); // it waits beside the work
        QVERIFY(symbols()[0].toolTip.startsWith("PR blocked\n#7 has a conflict."));

        // Once it is the status, both show, and the state is the round one.
        session.state = SessionState::Finished;
        session.status = *session.statusAfterWork;
        session.statusAfterWork.reset();
        QCOMPARE(labels(), QStringList{"Idle"});
        QVERIFY(!symbols()[0].isOutline);
        useLook(live->data(), {.state = Mark::Symbol, .status = Mark::Symbol});
        QCOMPARE(labels(), QStringList());
        QCOMPARE(symbols().size(), size_t(2));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[0].color, colorOf(SessionState::Finished));
        QCOMPARE(symbols()[1].symbol, Symbol::Square);
        QCOMPARE(symbols()[1].color, colorOf(Kind::PullBlocked));
        QVERIFY(symbols()[1].toolTip.startsWith("PR blocked"));

        // Of two symbols, a status that says the same as the state is the state.
        session.status = {Kind::Idle, Reason::None, {}, {}};
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QVERIFY(symbols()[0].toolTip.startsWith("Idle"));
    }

    // Beside a circle, the status is in words also when it says the same as the state.
    void sameInWords()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        useLook(live->data(), {.state = Mark::Symbol});
        const std::vector<std::tuple<SessionState, Kind, QString>> same{
            {SessionState::Finished, Kind::Idle, "Idle"},
            {SessionState::Working, Kind::Working, "Working"},
            {SessionState::Background, Kind::Working, "Background"},
            {SessionState::Ended, Kind::Ended, "Ended"}};
        for (const auto &[state, kind, text] : same) {
            session.state = state;
            session.status = {kind, Reason::None, {}, {}};
            for (const int width : {1400, 500})
                QCOMPARE(order(width), (QStringList{"circle", text}));
            QCOMPARE(order(200), QStringList{"circle"}); // no room for words
        }

        session.state = SessionState::NeedsInput;
        session.status = {Kind::NeedsYou, Reason::None, {}, {}};
        QCOMPARE(order(), (QStringList{"circle", "Needs input"}));
        session.statusAfterWork = SessionStatus{
            Kind::PullBlocked, Reason::Conflict, "https://github.com/example/shop/pull/7", {}};
        QCOMPARE(order(), (QStringList{"circle", "Needs input", "PR blocked"}));
        // Narrow: no trouble in words.
        QCOMPARE(order(500), (QStringList{"circle", "square", "Needs input"}));
        QCOMPARE(symbols()[0].color, colorOf(SessionState::NeedsInput));
        session.state = SessionState::Error;
        QCOMPARE(order(), (QStringList{"circle", "Error", "PR blocked"}));

        // Not where the status is a symbol or hidden, nor twice where the state is in words.
        session.state = SessionState::NeedsInput;
        useLook(live->data(), {.state = Mark::Symbol, .status = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"circle", "square"}));
        useLook(live->data(), {.state = Mark::Symbol, .status = Mark::Hidden});
        QCOMPARE(order(), QStringList{"circle"});
        useLook(live->data(), {});
        QCOMPARE(order(), (QStringList{"Needs input", "PR blocked"}));
    }

    // Either can be hidden. The status is then in the place of a state that says the same.
    void hidden()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.status = {Kind::PullBlocked, Reason::Conflict, {}, {}};
        useLook(live->data(), {.state = Mark::Hidden});
        QCOMPARE(order(), QStringList{"PR blocked"});
        QCOMPARE(order(500), QStringList{"PR blocked"}); // narrow
        useLook(live->data(), {.status = Mark::Hidden});
        QCOMPARE(order(), QStringList{"Idle"});
        useLook(live->data(), {.state = Mark::Hidden, .status = Mark::Symbol});
        QCOMPARE(order(), QStringList{"square"});
        useLook(live->data(), {.state = Mark::Hidden, .status = Mark::Hidden});
        for (const int width : {1000, 500, 90})
            QCOMPARE(order(width), QStringList());

        // The same as the state, and one that waits beside the work.
        session.state = SessionState::Working;
        session.statusAfterWork = session.status;
        session.status = {Kind::Working, Reason::None, {}, {}};
        useLook(live->data(), {.state = Mark::Hidden});
        QCOMPARE(order(), (QStringList{"Working", "PR blocked"}));
        useLook(live->data(), {.status = Mark::Hidden});
        QCOMPARE(order(), QStringList{"Working"});
        useLook(live->data(), {.state = Mark::Hidden, .status = Mark::Hidden});
        QCOMPARE(order(), QStringList());

        // Then a title has no line over it.
        useLook(
            live->data(),
            {.state = Mark::Hidden, .status = Mark::Hidden, .title = SessionLook::Title::Below});
        QCOMPARE(order(), QStringList());
    }

    // Symbols go before labels, and the state's before all.
    void symbolsFirst()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.status = {Kind::PullBlocked, Reason::Conflict, {}, {}};
        QCOMPARE(order(), (QStringList{"PR blocked", "Idle"}));
        useLook(live->data(), {.state = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"circle", "PR blocked"}));
        useLook(live->data(), {.status = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"square", "Idle"}));
        useLook(live->data(), {.state = Mark::Symbol, .status = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"circle", "square"}));
        useLook(live->data(), {});
        QCOMPARE(order(500), (QStringList{"circle", "PR blocked"})); // narrow

        // What waits beside the work, too.
        session.state = SessionState::Working;
        session.statusAfterWork = session.status;
        session.status = {Kind::Working, Reason::None, {}, {}};
        QCOMPARE(order(), (QStringList{"Working", "PR blocked"}));
        useLook(live->data(), {.state = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"circle", "Working", "PR blocked"}));
        useLook(live->data(), {.status = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"square", "Working"}));
        useLook(live->data(), {.state = Mark::Symbol, .status = Mark::Symbol});
        QCOMPARE(order(), (QStringList{"circle", "square"}));
    }

    // Each list has its own layout, and a change of one shows in every list that has it.
    void ofEachList()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.status = {Kind::PullBlocked, Reason::Conflict, {}, {}};
        SessionLayoutSet set;
        const QString calm = set.add("Calm", {.status = Mark::Symbol});
        live->data().layouts().change(set);
        const auto second = live->make("sessions", {{"layout", calm}, {"group", QJsonArray()}});
        const auto third = live->make("sessions", {{"group", QJsonArray()}});
        const auto heightIn = [&](const PanelWidget &other) {
            const auto *view = other.findChild<RowListView *>("sessionList");
            const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
            return delegate->heightOf(indexOf(view, "Second"), 1400, delegate->styleOf(*view));
        };
        for (PanelWidget *other : {second.get(), third.get()}) {
            other->resize(1400, 400);
            other->show();
            QVERIFY(waitForWindowExposed(other));
        }
        QCOMPARE(labels(), (QStringList{"PR blocked", "Idle"})); // the default is Full
        sessions()->setSettings({{"layout", calm}, {"group", QJsonArray()}});
        QCOMPARE(labels(), QStringList{"Idle"});
        QCOMPARE(symbols()[0].symbol, Symbol::Square);
        const int height = heightAt(1400);
        QCOMPARE(heightIn(*second), height);
        QCOMPARE(heightIn(*third), height);

        set.setLook(calm, {.state = Mark::Symbol, .title = SessionLook::Title::Below});
        live->data().layouts().change(set);
        QCOMPARE(labels(), QStringList{"PR blocked"});
        QVERIFY(heightAt(1400) > height);
        QCOMPARE(heightIn(*second), heightAt(1400));
        QCOMPARE(heightIn(*third), height);

        // Without it, the default.
        set.remove(calm);
        live->data().layouts().change(set);
        QCOMPARE(labels(), (QStringList{"PR blocked", "Idle"}));
        QCOMPARE(heightIn(*second), height);
        QCOMPARE(panel->settings().value("layout").toString(), calm);
    }

    // A guess has a broken outline, as its label has.
    void aGuess()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::NeedsInput;
        session.status = {Kind::NeedsYou, Reason::None, {}, {}};
        session.stateConfidence = Confidence::Inferred;
        useLook(live->data(), {.state = Mark::Symbol});
        const auto checkCircle = [this] {
            QCOMPARE(symbols()[0].symbol, Symbol::Circle);
            QVERIFY(symbols()[0].isGuess && symbols()[0].isOutline);
            QVERIFY(symbols()[0].toolTip.startsWith("May need you"));
        };
        QCOMPARE(labels(), QStringList{"May need you"});
        checkCircle();
        session.statusAfterWork = SessionStatus{
            Kind::PullBlocked, Reason::Conflict, "https://github.com/example/shop/pull/7", {}};
        QCOMPARE(labels(), (QStringList{"May need you", "PR blocked"}));
        checkCircle();
    }

    // In a narrow list they are symbols anyway, and keep their shapes.
    void narrow()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.status = {Kind::Merged, Reason::None, {}, {}};
        QCOMPARE(labels(500), QStringList{"Merged"});
        QCOMPARE(symbols(500)[0].symbol, Symbol::Circle);
        QCOMPARE(symbols(200)[0].symbol, Symbol::Square);
        QVERIFY(symbols(200)[0].toolTip.startsWith("Merged"));
        session.status = {Kind::Idle, Reason::None, {}, {}};
        QCOMPARE(symbols(200)[0].symbol, Symbol::Circle);
    }

    // On a line of its own, all titles start in the same place, whatever stands before them.
    void titleBelow()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.status = {Kind::Working, Reason::None, {}, {}};
        session.category = {1, "Errands", "#3366cc", SessionCategory::Source::Manual};
        for (const int width : {1400, 500, 200}) {
            const RowPart beside = part(width, "Second");
            QVERIFY(beside.rect.left() > part(width, {}).rect.left());
            const int height = heightAt(width);

            useLook(live->data(), {.title = SessionLook::Title::Below});
            session.statusAfterWork = SessionStatus{
                Kind::PullBlocked, Reason::Conflict, "https://github.com/example/shop/pull/7", {}};
            const RowPart status = part(width, {}); // the first of all
            const RowPart title = part(width, "Second");
            QCOMPARE(title.rect.left(), status.rect.left());
            QVERIFY(title.rect.top() > status.rect.bottom());
            // The pills stay on the first line, also in a narrow list, whose rows get no higher.
            for (const RowPart &pill : partsAt(width, RowPart::Kind::Pill))
                QVERIFY(pill.rect.bottom() < title.rect.top());
            if (width < 600)
                QCOMPARE(heightAt(width), height);
            else
                QVERIFY(heightAt(width) > height);

            session.statusAfterWork.reset();
            useLook(live->data(), {});
            QCOMPARE(part(width, "Second").rect, beside.rect);
        }
    }

    // With the title on a line of its own, the state can be before it.
    void stateByTitle()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        SessionLook look{.title = SessionLook::Title::Below,
                         .statePlace = SessionLook::StatePlace::Title};
        // What is on the line of the title, and what is above it.
        const auto lines = [&](int width) {
            useLook(live->data(), look);
            const int top = part(width, "Second").rect.top();
            std::vector<RowPart> marks = symbols(width);
            for (const RowPart &label : partsAt(width, RowPart::Kind::Badge))
                marks.push_back(label);
            std::ranges::sort(marks, {}, [](const RowPart &part) { return part.rect.left(); });
            const QStringList known = labels(width);
            std::pair<QStringList, QStringList> shown;
            for (const RowPart &mark : marks) {
                const bool isBadge = mark.kind == RowPart::Kind::Badge;
                if (isBadge && !known.contains(mark.text))
                    continue;
                (mark.rect.bottom() < top ? shown.first : shown.second)
                    << (isBadge                         ? mark.text
                        : mark.symbol == Symbol::Circle ? "circle"
                                                        : "square");
            }
            return shown;
        };
        using Lines = std::pair<QStringList, QStringList>;
        session.state = SessionState::Finished;
        session.status = {Kind::PullBlocked, Reason::Conflict, {}, {}};
        QCOMPARE(lines(1400), (Lines{{"PR blocked"}, {"Idle"}}));
        QCOMPARE(lines(500), (Lines{{"PR blocked"}, {"circle"}}));
        QCOMPARE(lines(200), (Lines{{"square"}, {"circle"}}));
        QVERIFY(part(1400, "Idle").rect.right() < part(1400, "Second").rect.left());
        look.state = Mark::Symbol;
        for (const int width : {1400, 500})
            QCOMPARE(lines(width), (Lines{{"PR blocked"}, {"circle"}}));
        const int height = heightAt(1400);

        // The status says the same: in words above, but not as a second symbol.
        session.status = {Kind::Idle, Reason::None, {}, {}};
        for (const int width : {1400, 500})
            QCOMPARE(lines(width), (Lines{{"Idle"}, {"circle"}}));
        look.status = Mark::Symbol;
        for (const int width : {1400, 500, 200})
            QCOMPARE(lines(width), (Lines{{}, {"circle"}}));
        QCOMPARE(heightAt(1400), height);

        // What waits beside the work stays with the status.
        session.state = SessionState::Working;
        session.status = {Kind::Working, Reason::None, {}, {}};
        session.statusAfterWork = SessionStatus{
            Kind::PullBlocked, Reason::Conflict, "https://github.com/example/shop/pull/7", {}};
        for (const int width : {1400, 500, 200})
            QCOMPARE(lines(width), (Lines{{"square"}, {"circle"}}));
        look.status = Mark::Label;
        QCOMPARE(lines(1400), (Lines{{"Working", "PR blocked"}, {"circle"}}));

        // Without a status, the line above is the state's. Beside the title there is one line.
        look.status = Mark::Hidden;
        QCOMPARE(lines(1400), (Lines{{"circle"}, {}}));
        look.status = Mark::Label;
        look.title = SessionLook::Title::Beside;
        QCOMPARE(lines(1400), (Lines{{}, {"circle", "Working", "PR blocked"}}));
    }

    // The rows get their new places at once, when the layout changes and when the list gets
    // another.
    void placesOfTheRows()
    {
        start({{"group", QJsonArray()}});
        panel->resize(1000, 400);
        const auto second = [this] {
            return list()->visualRect(list()->model()->index(1, 0)).top();
        };
        const auto first = [this] {
            const QModelIndex index = list()->model()->index(0, 0);
            const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
            return delegate->heightOf(index, list()->width(), delegate->styleOf(*list()));
        };
        QTRY_COMPARE(second(), first());
        const int beside = second();
        useLook(live->data(), {.title = SessionLook::Title::Below});
        QCOMPARE(second(), first());
        QVERIFY(second() > beside);
        SessionLayoutSet set = live->data().layouts().set();
        const QString own = set.add("Own", {});
        live->data().layouts().change(set);
        sessions()->setSettings({{"group", QJsonArray()}, {"layout", own}});
        QCOMPARE(second(), beside);
        sessions()->setSettings({{"group", QJsonArray()}});
        QCOMPARE(second(), first());
        QVERIFY(second() > beside);
        useLook(live->data(), {});
        QCOMPARE(second(), beside);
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
                // A narrow list may have no room for the pie.
                const std::vector<RowPart> pies = partsAt(width, RowPart::Kind::Pie);
                const bool hasPie = !pies.empty();
                if (hasPie &&
                    (pies.front().share != 0.155 || pies.front().color != rowcolors::neutral))
                    return false;
                return shown.contains("15%") == context && !shown.contains("31k") &&
                       (hasPie == context || (context && width < 600)) &&
                       shown.contains("25 min") == times && shown.contains(age) == times;
            };
            useLook(live->data(), {.workingTime = true});
            QVERIFY(shows(true, true));
            useLook(live->data(), {.context = SessionLook::Context::Hidden, .workingTime = true});
            QVERIFY(shows(false, true));
            useLook(live->data(), {.workingTime = false, .lastActivity = false});
            QVERIFY(shows(true, false));
            useLook(live->data(), {.context = SessionLook::Context::Hidden,
                                   .workingTime = false,
                                   .lastActivity = false});
            QVERIFY(shows(false, false));
        }
    }

private:
    RowDrawing drawn(int width)
    {
        live->data().put(session);
        QCoreApplication::processEvents();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        return delegate->arrange(indexOf(list(), "Second"), width, width,
                                 delegate->styleOf(*list()));
    }
    int heightAt(int width) { return drawn(width).height; }
    // The one with this text, or with none the first from the left.
    RowPart part(int width, const QString &text)
    {
        std::vector<RowPart> parts = drawn(width).parts;
        const auto found =
            text.isEmpty() ? std::ranges::min_element(
                                 parts, {}, [](const RowPart &part) { return part.rect.left(); })
                           : std::ranges::find(parts, text, &RowPart::text);
        return found == parts.end() ? RowPart() : *found;
    }
    std::vector<RowPart> partsAt(int width, RowPart::Kind kind)
    {
        std::vector<RowPart> parts;
        for (const RowPart &part : drawn(width).parts) {
            // At work, the dot fades.
            if (part.kind == kind ||
                (kind == RowPart::Kind::Dot && part.kind == RowPart::Kind::Busy))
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
        static const QStringList known{"Working",      "Idle",        "PR blocked",
                                       "Merged",       "Background",  "Ended",
                                       "May need you", "Needs input", "Error"};
        QStringList shown;
        for (const RowPart &part : partsAt(width, RowPart::Kind::Badge)) {
            if (known.contains(part.text))
                shown << part.text;
        }
        return shown;
    }
    // The symbols and the labels, from the left.
    QStringList order(int width = 1400)
    {
        std::vector<RowPart> parts = symbols(width);
        for (const RowPart &part : partsAt(width, RowPart::Kind::Badge))
            parts.push_back(part);
        std::ranges::sort(parts, {}, [](const RowPart &part) { return part.rect.left(); });
        const QStringList known = labels(width);
        QStringList shown;
        for (const RowPart &part : parts) {
            if (part.kind != RowPart::Kind::Badge)
                shown << (part.symbol == Symbol::Circle ? "circle" : "square");
            else if (known.contains(part.text))
                shown << part.text;
        }
        return shown;
    }
    std::vector<RowPart> symbols(int width = 1400) { return partsAt(width, RowPart::Kind::Dot); }

    Session session;
};

QTEST_MAIN(SessionSymbolsTest)
#include "tst_sessionsymbols.moc"
