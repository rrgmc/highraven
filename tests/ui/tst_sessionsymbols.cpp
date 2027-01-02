// What a list shows of each session, and where: the state and the status as labels or as symbols
// alone, the title beside them or below, the context and the times: what its layout says.
#include "InMemorySessionPanelFixture.h"
#include "mirante/dashboard/DashboardStore.h"
#include "platform/core/AppPaths.h"
#include "ui/MainWindow.h"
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
#include <utility>
#include <vector>

using namespace highraven;
using namespace highraven::testing;

class SessionSymbolsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

    using Kind = SessionStatus::Kind;
    using Status = SessionLook::Status;

private slots:
    void labelsOrSymbols()
    {
        start({{"group", QJsonArray()}});
        useLook(live->data(), onOneLine());
        session = live->data().find(two->key())->session;
        become(SessionState::Working);
        QCOMPARE(labels(), QStringList{"Working"});
        QVERIFY(symbols().empty());

        useLook(live->data(), onOneLine({.status = Status::SymbolAndLabel}));
        QCOMPARE(labels(), QStringList{"Working"});
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[0].color, colorOf(Kind::Working));
        QVERIFY(symbols()[0].toolTip.startsWith("Working"));

        // One that is set aside shows what it asks too, and the state is the round one.
        setAside();
        useLook(live->data(), onOneLine({.status = Status::Symbol}));
        QCOMPARE(labels(), QStringList());
        QCOMPARE(symbols().size(), size_t(2));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[1].symbol, Symbol::Square);
        QCOMPARE(symbols()[1].color, colorOf(Kind::SetAside));
        QVERIFY(symbols()[1].toolTip.startsWith("Set aside"));

        // Of two symbols, a status that says the same as the state is the state.
        become(SessionState::Finished);
        QCOMPARE(symbols().size(), size_t(1));
        QCOMPARE(symbols()[0].symbol, Symbol::Circle);
        QCOMPARE(symbols()[0].color, colorOf(Kind::Finished));
        QVERIFY(symbols()[0].toolTip.startsWith("Finished"));
    }

    // Beside a circle, the status is in words also when it says the same as the state.
    void sameInWords()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        useLook(live->data(), onOneLine({.status = Status::SymbolAndLabel}));
        const std::vector<std::pair<SessionState, QString>> same{
            {SessionState::NeedsInput, "Needs you"}, {SessionState::Error, "Failed"},
            {SessionState::Working, "Working"},      {SessionState::Background, "Background"},
            {SessionState::Finished, "Finished"},    {SessionState::Idle, "Idle"},
            {SessionState::Ended, "Ended"}};
        for (const auto &[state, text] : same) {
            become(state);
            for (const int width : {1400, 500})
                QCOMPARE(order(width), (QStringList{"circle", text}));
            QCOMPARE(order(200), QStringList{"circle"}); // no room for words
            QCOMPARE(symbols()[0].color, colorOf(session.status.kind));
        }
        // A wait on CI alone is not the session's own work.
        session.state = SessionState::Background;
        session.waitPr = "https://github.com/example/shop/pull/7";
        session.status = statusOf(session);
        QCOMPARE(order(), (QStringList{"circle", "Waiting"}));
        QCOMPARE(symbols()[0].color, colorOf(Kind::Waiting));

        // Not where the status is a symbol, nor twice where the state is in words.
        become(SessionState::NeedsInput);
        useLook(live->data(), onOneLine({.status = Status::Symbol}));
        QCOMPARE(order(), QStringList{"circle"});
        useLook(live->data(), onOneLine());
        QCOMPARE(order(), QStringList{"Needs you"});
    }

    // An approval has words and a symbol of its own, and is told apart from a question by both.
    void approvals()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        become(SessionState::NeedsInput);
        session.needs = Needs{QString::fromLatin1(kReasonApproval), "Run git push?", "Bash", {}};
        const auto badge = [this] { return part(1400, "Needs approval"); };

        useLook(live->data(), onOneLine());
        QCOMPARE(order(), QStringList{"Needs approval"});
        QCOMPARE(badge().symbol, Symbol::Lock);
        QCOMPARE(badge().color, rowcolors::urgent);
        QVERIFY(badge().toolTip.startsWith("Needs approval"));
        useLook(live->data(), onOneLine({.status = Status::Symbol}));
        QCOMPARE(order(), QStringList{"lock"});
        useLook(live->data(), onOneLine({.status = Status::SymbolAndLabel}));
        QCOMPARE(order(), (QStringList{"lock", "Needs approval"}));
        QCOMPARE(badge().symbol, Symbol::Circle); // one lock is enough
        QCOMPARE(order(200), QStringList{"lock"});

        // Set aside, the symbol says what it asks.
        session.status.kind = Kind::SetAside;
        QCOMPARE(order(), (QStringList{"lock", "Set aside"}));

        // Neither a guess, nor a plan or a question, is one.
        session.status = statusOf(session);
        session.stateConfidence = Confidence::Inferred;
        QCOMPARE(order(), (QStringList{"circle", "May need you"}));
        session.stateConfidence = Confidence::Announced;
        for (const char *reason : {kReasonPlan, "question"}) {
            session.needs->reason = reason;
            QCOMPARE(order(), (QStringList{"circle", "Needs you"}));
        }
    }

    // Symbols go before labels, and the state's before all.
    void symbolsFirst()
    {
        start({{"group", QJsonArray()}});
        useLook(live->data(), onOneLine());
        session = live->data().find(two->key())->session;
        setAside();
        QCOMPARE(order(), (QStringList{"Set aside", "Needs you"}));
        useLook(live->data(), onOneLine({.status = Status::SymbolAndLabel}));
        QCOMPARE(order(), (QStringList{"circle", "Set aside"}));
        useLook(live->data(), onOneLine({.status = Status::Symbol}));
        QCOMPARE(order(), (QStringList{"circle", "square"}));
        useLook(live->data(), onOneLine());
        QCOMPARE(order(500), (QStringList{"circle", "Set aside"})); // narrow
    }

    // Each list has its own layout, and a change of one shows in every list that has it.
    void ofEachList()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        setAside();
        SessionLayoutSet set;
        const QString calm = set.add("Calm", onOneLine({.status = Status::Symbol}));
        live->data().layouts().change(set);
        const auto second = live->make("sessions", {{"layout", calm}, {"group", QJsonArray()}});
        const auto third = live->make("sessions", {{"group", QJsonArray()}});
        const auto heightIn = [&](const mirante::PanelWidget &other) {
            const auto *view = other.findChild<RowListView *>("sessionList");
            const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
            return delegate->heightOf(indexOf(view, "Second"), 1400, delegate->styleOf(*view));
        };
        for (mirante::PanelWidget *other : {second.get(), third.get()}) {
            other->resize(1400, 400);
            other->show();
            QVERIFY(waitForWindowExposed(other));
        }
        QCOMPARE(labels(), QStringList{"Set aside"}); // the default is Full
        const int full = heightAt(1400);
        sessions()->setSettings({{"layout", calm}, {"group", QJsonArray()}});
        QCOMPARE(labels(), QStringList());
        QCOMPARE(symbols()[1].symbol, Symbol::Square);
        const int height = heightAt(1400);
        QVERIFY(height < full);
        QCOMPARE(heightIn(*second), height);
        QCOMPARE(heightIn(*third), full);

        set.setLook(calm, {.status = Status::Label, .title = SessionLook::Title::Below});
        live->data().layouts().change(set);
        QCOMPARE(labels(), (QStringList{"Set aside", "Needs you"}));
        QVERIFY(heightAt(1400) > height);
        QCOMPARE(heightIn(*second), heightAt(1400));
        QCOMPARE(heightIn(*third), full);

        // Without it, the default.
        set.remove(calm);
        live->data().layouts().change(set);
        QCOMPARE(labels(), QStringList{"Set aside"});
        QCOMPARE(heightIn(*second), full);
        QCOMPARE(panel->settings().value("layout").toString(), calm);
    }

    // A guess has a broken outline, as its label has.
    void aGuess()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        become(SessionState::NeedsInput);
        session.stateConfidence = Confidence::Inferred;
        useLook(live->data(), onOneLine({.status = Status::SymbolAndLabel}));
        const auto checkCircle = [this] {
            QCOMPARE(symbols()[0].symbol, Symbol::Circle);
            QVERIFY(symbols()[0].isGuess && symbols()[0].isOutline);
            QVERIFY(symbols()[0].toolTip.startsWith("May need you"));
        };
        QCOMPARE(labels(), QStringList{"May need you"});
        checkCircle();
    }

    // In a narrow list they are symbols anyway, and keep their shapes.
    void narrow()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        setAside();
        QCOMPARE(labels(500), QStringList{"Set aside"});
        QCOMPARE(symbols(500)[0].symbol, Symbol::Circle);
        QCOMPARE(symbols(200)[0].symbol, Symbol::Square);
        QVERIFY(symbols(200)[0].toolTip.startsWith("Set aside"));
        become(SessionState::Finished);
        QCOMPARE(symbols(200)[0].symbol, Symbol::Circle);
    }

    // On a line of its own, all titles start in the same place, whatever stands before them.
    void titleBelow()
    {
        start({{"group", QJsonArray()}});
        useLook(live->data(), onOneLine());
        session = live->data().find(two->key())->session;
        become(SessionState::Working);
        session.category = {1, "Errands", "#3366cc", SessionCategory::Source::Manual};
        for (const int width : {1400, 500, 200}) {
            const RowPart beside = part(width, "Second");
            QVERIFY(beside.rect.left() > part(width, {}).rect.left());
            const int height = heightAt(width);

            useLook(live->data(), {.status = Status::Label,
                                   .title = SessionLook::Title::Below,
                                   .pills = SessionLook::Pills::Right});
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

            useLook(live->data(), onOneLine());
            QCOMPARE(part(width, "Second").rect, beside.rect);
        }
    }

    // With the title on a line of its own, the circle is before it when the label is above. The
    // first line always has something of the status, so that it is never empty at the left.
    void statusAboveTitle()
    {
        start({{"group", QJsonArray()}});
        session = live->data().find(two->key())->session;
        SessionLook look{.status = Status::Label};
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
        setAside();
        QCOMPARE(lines(1400), (Lines{{"Set aside", "Needs you"}, {}}));
        QCOMPARE(lines(500), (Lines{{"circle", "Set aside"}, {}}));
        QCOMPARE(lines(200), (Lines{{"square"}, {}}));
        look.status = Status::SymbolAndLabel;
        for (const int width : {1400, 500})
            QCOMPARE(lines(width), (Lines{{"Set aside"}, {"circle"}}));
        QCOMPARE(lines(200), (Lines{{"square"}, {}})); // no room for a label
        const int height = heightAt(1400);

        // The status says the same: in words above, but not as a second symbol.
        become(SessionState::Finished);
        for (const int width : {1400, 500})
            QCOMPARE(lines(width), (Lines{{"Finished"}, {"circle"}}));
        QCOMPARE(lines(200), (Lines{{"circle"}, {}}));
        look.status = Status::Label;
        QCOMPARE(lines(1400), (Lines{{"Finished"}, {}}));
        look.status = Status::Symbol;
        for (const int width : {1400, 500, 200})
            QCOMPARE(lines(width), (Lines{{"circle"}, {}}));
        QCOMPARE(heightAt(1400), height);

        // Beside the title there is one line.
        look.status = Status::SymbolAndLabel;
        look.title = SessionLook::Title::Beside;
        QCOMPARE(lines(1400), (Lines{{}, {"circle", "Finished"}}));
    }

    // The rows get their new places at once, when the layout changes and when the list gets
    // another.
    void placesOfTheRows()
    {
        start({{"group", QJsonArray()}});
        useLook(live->data(), onOneLine());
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
        useLook(live->data(), {.status = Status::Label,
                               .title = SessionLook::Title::Below,
                               .pills = SessionLook::Pills::Right});
        QCOMPARE(second(), first());
        QVERIFY(second() > beside);
        SessionLayoutSet set = live->data().layouts().set();
        const QString own = set.add("Own", onOneLine());
        live->data().layouts().change(set);
        sessions()->setSettings({{"group", QJsonArray()}, {"layout", own}});
        QCOMPARE(second(), beside);
        sessions()->setSettings({{"group", QJsonArray()}});
        QCOMPARE(second(), first());
        QVERIFY(second() > beside);
        useLook(live->data(), onOneLine());
        QCOMPARE(second(), beside);
    }

    void chipsOfTheFilter()
    {
        QVERIFY(live->connect());
        const FilterForm form(live->data(), {});
        const auto valuesWith = [&form](const QString &field, Symbol symbol) {
            QStringList values;
            for (const ValueChip *chip :
                 form.findChild<QWidget *>(field)->findChildren<ValueChip *>()) {
                if (chip->symbol() == symbol)
                    values << chip->value();
            }
            return values;
        };
        // As in the rows.
        QCOMPARE(valuesWith("filterStatus", Symbol::Square), QStringList{"set_aside"});
        QCOMPARE(valuesWith("filterStatus", Symbol::Lock), QStringList{"needs_approval"});
        QCOMPARE(valuesWith("filterCategory", Symbol::Square), QStringList());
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
            useLook(live->data(), {.lastActivity = false});
            QVERIFY(shows(true, false));
            useLook(live->data(), {.context = SessionLook::Context::Hidden, .lastActivity = false});
            QVERIFY(shows(false, false));
        }
    }

private:
    void become(SessionState state)
    {
        session.state = state;
        session.status = statusOf(session);
    }
    // A question that I put off: the one status that says less than the state.
    void setAside()
    {
        session.state = SessionState::NeedsInput;
        session.status = {Kind::SetAside};
    }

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
        static const QStringList known{"Needs you", "Needs approval", "May need you", "Failed",
                                       "Working",   "Background",     "Waiting",      "Finished",
                                       "Idle",      "Set aside",      "Ended"};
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
                shown << (part.symbol == Symbol::Circle ? "circle"
                          : part.symbol == Symbol::Lock ? "lock"
                                                        : "square");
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
