// How the rows of the session list are drawn: their parts, their texts and their heights.
#include "InMemorySessionPanelFixture.h"
#include "support/ShownText.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionDelegate.h"
#include "ui/rows/SessionLines.h"
#include "ui/rows/SessionParts.h"

#include <QApplication>
#include <QDebug>
#include <QHelpEvent>
#include <QJsonArray>
#include <QToolTip>

#include <algorithm>
#include <ranges>
#include <utility>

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

// As they stand: those in columns are placed from the right.
void sortFromLeft(std::vector<RowPart> &parts)
{
    std::ranges::sort(parts, {}, [](const RowPart &part) { return part.rect.left(); });
}

} // namespace

class SessionRowsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    // A title comes from another computer, and a tooltip looks for HTML.
    void aTitleIsNoMarkup()
    {
        const QString title = "Fix <img src=\"//server.invalid/x\">  a < b &amp; c";
        Event event = two->turn(live->now());
        event.title = title;
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
        start({{"group", QJsonArray()}});
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const QModelIndex index = indexOf(list(), title);
        QVERIFY(index.isValid());
        const QRect row = list()->visualRect(index);
        const RowDrawing drawing =
            delegate->arrange(index, row.width(), list()->width(), delegate->styleOf(*list()));
        const auto part = std::ranges::find(drawing.parts, title, &RowPart::toolTip);
        QVERIFY(part != drawing.parts.end());
        const QPoint at = part->rect.translated(row.topLeft()).center();
        QHelpEvent help(QEvent::ToolTip, at, list()->viewport()->mapToGlobal(at));
        QCoreApplication::sendEvent(list()->viewport(), &help);
        QVERIFY(QToolTip::isVisible());
        QCOMPARE(shownBy(QToolTip::text()), title);
        QToolTip::hideText();
    }

    // What is only guessed looks otherwise, and what an agent cannot report has a dash.
    void guessesAndAgents()
    {
        start({{"group", QJsonArray()}});
        useLook(live->data(), everyPart());
        Session session = live->data().find(two->key())->session;
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto partsOf = [&](RowPart::Kind kind) {
            session.status = statusOf(session);
            live->data().put(session);
            QCoreApplication::processEvents();
            std::vector<RowPart> parts;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), 1400, 1400, style).parts) {
                if (part.kind == kind)
                    parts.push_back(part);
            }
            sortFromLeft(parts);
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
        QCOMPARE(partsOf(RowPart::Kind::Badge).front().text, QStringLiteral("Needs you"));
        const auto agentPill = [&] {
            const std::vector<RowPart> pills = partsOf(RowPart::Kind::Pill);
            const auto found = std::ranges::find_if(
                pills, [](const RowPart &pill) { return pill.toolTip.startsWith("Agent: "); });
            return found == pills.end() ? RowPart{} : *found;
        };
        QCOMPARE(agentPill().icon, icons::Icon::AgentClaude);
        QVERIFY(agentPill().toolTip.startsWith("Agent: Claude Code"));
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
        QCOMPARE(agentPill().icon, icons::Icon::AgentCodex);
        QCOMPARE(agentPill().text, QStringLiteral("Codex"));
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
        QCOMPARE(agentPill().icon, icons::Icon::Agent);
        useLook(live->data(), {});
        panel->setSettings({{"group", QJsonArray{"agent"}}});
        QCoreApplication::processEvents();
        for (const RowPart &pill : partsOf(RowPart::Kind::Pill))
            QVERIFY(!pill.toolTip.startsWith("Agent")); // the group names it
    }

    // How its pull requests stand never is the status. Once the session stopped and left a trouble,
    // the edge is red and the tooltip says it.
    void howItsWorkStands()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto arranged = [&](SessionState state) {
            session.state = state;
            session.status = statusOf(session);
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), 1400, 1400, style);
        };
        const auto badge = [](const RowDrawing &drawing) {
            const auto found =
                std::ranges::find(drawing.parts, RowPart::Kind::Badge, &RowPart::kind);
            return found == drawing.parts.end() ? RowPart() : *found;
        };
        const auto hasText = [](const RowDrawing &drawing, const QString &text) {
            return std::ranges::any_of(drawing.parts,
                                       [&text](const RowPart &part) { return part.text == text; });
        };
        using Kind = WorkStatus::Kind;
        using Reason = WorkStatus::Reason;
        PullStatus pull;
        pull.number = 7;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.state = "open";
        pull.checks.emplace().failed = 1;
        session.forge = {{".", "github.com/example/shop", {}, {pull}, {}, {}}};
        session.work = WorkStatus{Kind::PullBlocked, Reason::ChecksFailed, pull.url, {}};
        const QString what = "A check of #7 failed.";

        // It may still see to it, and the chip of the pull request says it.
        for (const auto &[state, text] : std::vector<std::pair<SessionState, QString>>{
                 {SessionState::Working, "Working"}, {SessionState::Finished, "Finished"}}) {
            const RowDrawing drawing = arranged(state);
            QCOMPARE(badge(drawing).text, text);
            QVERIFY(!badge(drawing).toolTip.contains(what));
            QVERIFY(!drawing.edge.isValid());
            QVERIFY(!hasText(drawing, "checks failing"));
        }

        session.stateSince = live->data().asOf() - std::chrono::minutes(3);
        session.work->isLeft = true;
        RowDrawing drawing = arranged(SessionState::Finished);
        QCOMPARE(badge(drawing).text, QStringLiteral("Finished"));
        QCOMPARE(badge(drawing).color, colorOf(SessionStatus::Kind::Finished));
        QVERIFY(badge(drawing).toolTip.startsWith("Finished 3 min ago, at "));
        QVERIFY(badge(drawing).toolTip.contains(what));
        QCOMPARE(drawing.edge, rowcolors::bad);
        QVERIFY(hasText(drawing, "checks failing"));

        // Nothing is wrong with one that is ready or merged.
        session.forge.first().pulls.first().checks->failed = 0;
        for (const Kind kind : {Kind::ReadyToMerge, Kind::Merged}) {
            session.work = WorkStatus{kind, Reason::None, pull.url, {}, true};
            drawing = arranged(SessionState::Finished);
            QCOMPARE(badge(drawing).text, QStringLiteral("Finished"));
            QVERIFY(!drawing.edge.isValid());
            // Else it would look like one that finished only for now.
            QCOMPARE(hasText(drawing, "merged"), kind == Kind::Merged);
            QCOMPARE(hasText(drawing, "ready to merge"), kind == Kind::ReadyToMerge);
        }
        session.work = WorkStatus{Kind::TagPassed, Reason::None, {}, {}, true, "cli/v1.2.0"};
        QVERIFY(hasText(arranged(SessionState::Finished), "v1.2.0 passed"));
        session.work = WorkStatus{Kind::Pushed, Reason::None, {}, "main", true};
        QVERIFY(hasText(arranged(SessionState::Finished), "pushed to main"));
        // Right after its turn the session may still merge it.
        session.work = WorkStatus{Kind::ReadyToMerge, Reason::None, pull.url, {}, false};
        QVERIFY(!hasText(arranged(SessionState::Finished), "ready to merge"));
        session.work = WorkStatus{Kind::Merged, Reason::None, pull.url, {}, true};
        // Once it goes on, or is over, there is nothing to tell apart.
        for (const SessionState state : {SessionState::Working, SessionState::Ended})
            QVERIFY(!hasText(arranged(state), "merged"));
    }

    void whyItFailed()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto arranged = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), 1400, 1400, style);
        };
        const auto textOf = [](const RowDrawing &drawing) {
            for (std::size_t i = 0; i + 1 < drawing.parts.size(); ++i) {
                if (drawing.parts[i].kind == RowPart::Kind::Failure)
                    return drawing.parts[i + 1].text;
            }
            return QString();
        };
        session.state = SessionState::Error;
        const RowDrawing plain = arranged();
        QCOMPARE(textOf(plain), QString());

        const Time now = live->now();
        session.failure = Failure{.reason = "limit", .limit = "five_hours", .until = {}};
        const RowDrawing known = arranged();
        QCOMPARE(textOf(known), "5-hour limit");
        QVERIFY(known.height > plain.height);
        QCOMPARE(delegate->heightOf(indexOf(list(), "Second"), 1400, style), known.height);
        session.failure->until = now + std::chrono::hours(72);
        QVERIFY(textOf(arranged()).startsWith("5-hour limit, resets on "));
        session.failure->until = now - std::chrono::hours(72);
        QVERIFY(textOf(arranged()).startsWith("5-hour limit, over since "));

        // One that only a newer version knows leaves no empty line.
        session.failure = Failure{.reason = "sunspots", .limit = {}, .until = {}};
        QCOMPARE(arranged().height, plain.height);
    }

    // One that can wait is there to read, and does not stand out.
    void questions()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto arranged = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), 1400, 1400, style);
        };
        const auto partOf = [](const RowDrawing &drawing, const auto &isIt) {
            const auto part = std::ranges::find_if(drawing.parts, isIt);
            return part == drawing.parts.end() ? RowPart{} : *part;
        };
        const auto isMark = [](const RowPart &part) {
            return part.kind == RowPart::Kind::Question;
        };
        const auto isText = [](const RowPart &part) { return part.text == "Merge it?"; };

        session.needs.emplace().message = "Merge it?";
        session.state = SessionState::NeedsInput;
        const RowDrawing urgent = arranged();
        QCOMPARE(urgent.edge, rowcolors::attention);
        QCOMPARE(partOf(urgent, isMark).color, rowcolors::attention);
        // The settings can leave out the edge, and only that.
        useRows(live->data(), {.edges = false});
        const RowDrawing plain = arranged();
        QVERIFY(!plain.edge.isValid());
        QCOMPARE(partOf(plain, isMark).color, rowcolors::attention);
        QCOMPARE(plain.height, urgent.height);
        useRows(live->data(), {});
        QCOMPARE(arranged().edge, rowcolors::attention);
        QCOMPARE(partOf(urgent, isText).color, rowcolors::attention);

        session.state = SessionState::Background;
        const RowDrawing calm = arranged();
        QCOMPARE(calm.height, urgent.height);
        QCOMPARE(delegate->heightOf(indexOf(list(), "Second"), 1400, style), calm.height);
        QVERIFY(!calm.edge.isValid());
        QCOMPARE(partOf(calm, isMark).color, rowcolors::neutral);
        QVERIFY(!partOf(calm, isText).color.isValid());
        QVERIFY(partOf(calm, isText).toolTip.contains("This can wait"));

        // The answers follow it, and a plan has no question of its own.
        session.state = SessionState::NeedsInput;
        session.needs->options = {"Now", "Later"};
        session.needs->questions = 2;
        const RowDrawing choice = arranged();
        const auto hasText = [](const RowDrawing &drawing, const QString &text) {
            return std::ranges::any_of(drawing.parts,
                                       [&](const RowPart &part) { return part.text == text; });
        };
        QVERIFY(hasText(choice, "Merge it? (1 of 2)"));
        QVERIFY(hasText(choice, QStringLiteral("Now · Later")));
        QCOMPARE(choice.height, urgent.height);
        session.needs = Needs{};
        session.needs->reason = kReasonPlan;
        QVERIFY(hasText(arranged(), "Plan to approve"));

        session.needs.reset();
        QVERIFY(arranged().height < calm.height);
    }

    // What the groups do not name is in pills. In a line of their own, where they do not fit, the
    // long ones are cut first, and then the last ones are left out.
    void fieldPills()
    {
        start({{"group", QJsonArray()}});
        useTwoAccounts(live->data());
        useLook(live->data(), everyPart());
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
            sortFromLeft(pills);
            return pills;
        };

        const std::vector<RowPart> wide = pillsAt(1400);
        QCOMPARE(wide.size(), size_t(4));
        QCOMPARE(wide[0].text, QStringLiteral("a-project-with-a-rather-long-name"));
        QCOMPARE(wide[0].toolTip, QStringLiteral("Project: ") + session.project);
        QCOMPARE(wide[1].toolTip, QStringLiteral("Account: work"));
        QCOMPARE(wide[2].text, QStringLiteral("Claude Code"));
        QVERIFY(wide[2].toolTip.startsWith("Agent: Claude Code"));
        QCOMPARE(wide[3].toolTip, QStringLiteral("Machine: laptop"));

        const QStringList names{wide[0].text, session.account, "Claude Code", session.machine};
        bool hasLeftOneOut = false;
        bool hasCutOne = false;
        bool hasOnlyIcon = false;
        for (int width = 60; width < 600; width += 10) { // on a line of their own
            const std::vector<RowPart> pills = pillsAt(width);
            hasLeftOneOut |= pills.size() < 4;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), width, width, style).parts) {
                // The line of its repository has one of its own.
                if (part.kind == RowPart::Kind::Icon && part.icon != icons::Icon::Branch) {
                    hasOnlyIcon = true;
                    QVERIFY(pills.empty());
                    QCOMPARE(part.icon, icons::Icon::Project);
                    QCOMPARE(part.toolTip, QStringLiteral("Project: ") + session.project);
                }
            }
            if (pills.size() == 4 && pills[0].rect.width() < wide[0].rect.width()) {
                hasCutOne = true;
                QVERIFY(pills[0].rect.width() >= pills[1].rect.width());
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

    // In a wide list the pills are in columns, and the numbers are left out before they are cut.
    void fieldColumns()
    {
        constexpr int kWide = 3000; // the font of the tests is a wide one
        start({{"group", QJsonArray()}});
        useTwoAccounts(live->data());
        useLook(live->data(), everyPart());
        const auto change = [&](const QString &key, const QString &machine, const QString &account,
                                qint64 context) {
            Session session = live->data().find(key)->session;
            session.project = "example/shop";
            session.machine = machine;
            session.account = account;
            session.tokens = Tokens();
            session.tokens->context = context;
            session.tokens->window = 1000;
            live->data().put(session);
            QCoreApplication::processEvents();
        };
        change(one->key(), "pc", {}, 100);
        change(two->key(), "a-laptop-with-a-long-name", "work", 100);
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto arranged = [&](const QString &title, int width) {
            return delegate->arrange(indexOf(list(), title), width, width, style).parts;
        };
        const auto pillOf = [](const std::vector<RowPart> &parts, const QString &toolTip) {
            const auto found = std::ranges::find_if(parts, [&](const RowPart &part) {
                return part.kind == RowPart::Kind::Pill && part.toolTip.startsWith(toolTip);
            });
            return found == parts.end() ? std::optional<RowPart>() : std::optional(*found);
        };
        const auto hasMeter = [](const std::vector<RowPart> &parts) {
            return std::ranges::any_of(
                parts, [](const RowPart &part) { return part.kind == RowPart::Kind::Pie; });
        };
        const auto hasToolTip = [](const std::vector<RowPart> &parts, const QString &toolTip) {
            return std::ranges::any_of(parts, [&](const RowPart &part) {
                return part.kind == RowPart::Kind::Text && part.toolTip == toolTip;
            });
        };
        const auto contextToolTip = [&](const QString &key) {
            return SessionParts::tokensToolTip(live->data().find(key)->session,
                                               live->data().asOf());
        };
        const auto workedToolTip = [&](const QString &key) {
            return SessionParts::timesToolTip(
                timesAt(*live->data().find(key), live->data().asOf()));
        };

        // The same places in both rows, whatever the lengths, also with no account in one.
        std::vector<RowPart> first = arranged("First", kWide);
        std::vector<RowPart> second = arranged("Second", kWide);
        for (const QString field : {"Agent: ", "Project: ", "Machine: "}) {
            QVERIFY(pillOf(first, field) && pillOf(second, field));
            QCOMPARE(pillOf(first, field)->rect.left(), pillOf(second, field)->rect.left());
        }
        QVERIFY(!pillOf(first, "Account: "));
        QVERIFY(pillOf(second, "Account: "));
        QVERIFY(pillOf(first, "Machine: ")->rect.width() <
                pillOf(second, "Machine: ")->rect.width());
        const int whole = pillOf(second, "Machine: ")->rect.width();
        for (const RowPart &part : second) { // the numbers are after them, and the title before
            if (part.kind == RowPart::Kind::Pie)
                QVERIFY(part.rect.left() > pillOf(second, "Machine: ")->rect.right());
            if (part.text == "Second")
                QVERIFY(part.rect.right() < pillOf(second, "Project: ")->rect.left());
        }

        // From wide to less so: the meter goes, the context, the time, and only then the pills.
        const auto stepAt = [&](int width) {
            const std::vector<RowPart> parts = arranged("Second", width);
            const auto machine = pillOf(parts, "Machine: "); // the first pill to go
            const bool isWhole =
                pillOf(parts, "Account: ") && machine && machine->rect.width() == whole;
            const bool meter = hasMeter(parts);
            const bool context = hasToolTip(parts, contextToolTip(two->key()));
            const bool worked = hasToolTip(parts, workedToolTip(two->key()));
            // What is left out never comes back before what goes after it.
            if (meter)
                return context && worked && isWhole ? 0 : -1;
            if (context)
                return worked && isWhole ? 1 : -1;
            if (worked)
                return isWhole ? 2 : -1;
            return isWhole ? 3 : 4;
        };
        QCOMPARE(stepAt(kWide), 0);
        QList<int> steps{0};
        for (int width = kWide; width >= 600; width -= 4) {
            const int step = stepAt(width);
            QVERIFY2(step >= steps.last(),
                     qPrintable(QString("width %1: step %2 after %3")
                                    .arg(QString::number(width), QString::number(step),
                                         QString::number(steps.last()))));
            if (step != steps.last())
                steps.append(step);
            // The other row leaves out the same.
            const std::vector<RowPart> other = arranged("First", width);
            QCOMPARE(hasMeter(other), step == 0);
            QCOMPARE(hasToolTip(other, workedToolTip(one->key())), step <= 2);
        }
        QVERIFY(steps.contains(1) && steps.contains(2) && steps.contains(4));

        // A context that is nearly full keeps its number, in every row.
        change(one->key(), "pc", {}, 850);
        for (int width = 600; width < kWide; width += 40) {
            QVERIFY(hasToolTip(arranged("First", width), contextToolTip(one->key())));
            QVERIFY(hasToolTip(arranged("Second", width), contextToolTip(two->key())));
        }
        QVERIFY(!hasToolTip(arranged("First", 600), workedToolTip(one->key())));

        // On a line of their own too, but there each row is for itself.
        const auto isLeftOut = [&](const QString &title, const QString &toolTip) {
            for (int width = 590; width > 300; width -= 10) {
                if (!hasToolTip(arranged(title, width), toolTip))
                    return true;
            }
            return false;
        };
        QVERIFY(!isLeftOut("First", contextToolTip(one->key())));
        QVERIFY(isLeftOut("First", workedToolTip(one->key())));
        QVERIFY(isLeftOut("Second", contextToolTip(two->key())));

        // A longer name in one row moves the pills of the others.
        const int before = pillOf(arranged("Second", kWide), "Agent: ")->rect.left();
        change(one->key(), "a-computer-with-an-even-longer-name", {}, 100);
        QVERIFY(pillOf(arranged("Second", kWide), "Agent: ")->rect.left() < before);
    }

    // In a narrow list too, with the title at either place, whatever is cut or left out.
    void pillsAtTheRightOfANarrowList()
    {
        start({{"group", QJsonArray()}});
        useTwoAccounts(live->data());
        Session session = live->data().find(two->key())->session;
        session.project = "shop";
        session.machine = "a-laptop";
        session.account = "work";
        live->data().put(session);
        QCoreApplication::processEvents();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());

        for (const auto title : {SessionLook::Title::Beside, SessionLook::Title::Below}) {
            SessionLook look = everyPart();
            look.title = title;
            look.pills = SessionLook::Pills::Right;
            useLook(live->data(), look);
            for (int width = 200; width < SessionDelegate::kWideFrom; width += 10) {
                std::vector<RowPart> parts =
                    delegate->arrange(indexOf(list(), "Second"), width, width, style).parts;
                sortFromLeft(parts);
                const auto isPill = [](const RowPart &part) {
                    return part.kind == RowPart::Kind::Pill;
                };
                const auto last = std::ranges::find_if(parts.rbegin(), parts.rend(), isPill);
                if (last == parts.rend())
                    continue; // no room for one
                // What follows on the same line, or the end of the row.
                int end = width - 10;
                for (const RowPart &part : parts) {
                    if (!isPill(part) && part.rect.left() > last->rect.right() &&
                        part.rect.top() <= last->rect.bottom() &&
                        part.rect.bottom() >= last->rect.top())
                        end = std::min(end, part.rect.left() - RowLine::kGap);
                }
                const int hole = end - last->rect.right() - 1;
                // The room divided among pills that are cut leaves less than a pixel for each.
                QVERIFY2(hole >= 0 && hole < 4, qPrintable(QString("%1: %2").arg(width).arg(hole)));
            }
        }
    }

    // Left of the numbers, and right after the title or the status. With the title on a line of its
    // own they start at one place in all rows, which never goes back to the left.
    void pillsAtTheLeft()
    {
        constexpr int kWide = 3000; // the font of the tests is a wide one
        start({{"group", QJsonArray()}});
        const auto change = [&](const QString &key, SessionState state, const QString &machine,
                                const QString &account) {
            Session session = live->data().find(key)->session;
            session.project = "shop";
            session.machine = machine;
            session.account = account;
            session.state = state;
            session.status = statusOf(session);
            live->data().put(session);
            QCoreApplication::processEvents();
        };
        change(one->key(), SessionState::Idle, "pc", {});
        change(two->key(), SessionState::NeedsInput, "a-laptop", "work");
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto partOf = [&](const QString &title, int width, auto isIt) {
            const auto parts = delegate->arrange(indexOf(list(), title), width, width, style).parts;
            const auto found = std::ranges::find_if(parts, isIt);
            return found == parts.end() ? QRect() : found->rect;
        };
        const auto pill = [&](const QString &title, int width, const QString &toolTip) {
            return partOf(title, width, [&toolTip](const RowPart &part) {
                return part.kind == RowPart::Kind::Pill && part.toolTip.startsWith(toolTip);
            });
        };
        const auto text = [&](const QString &title, int width) {
            return partOf(title, width,
                          [&title](const RowPart &part) { return part.text == title; });
        };

        // Beside the title, each row by itself.
        SessionLook look = everyPart();
        useLook(live->data(), look);
        const int atTheRight = pill("Second", kWide, "Project: ").left();
        look.pills = SessionLook::Pills::Left;
        useLook(live->data(), look);
        for (const QString title : {"First", "Second"}) {
            const QRect project = pill(title, kWide, "Project: ");
            QVERIFY(project.isValid() && project.left() < atTheRight);
            QVERIFY(project.left() > text(title, kWide).right());
            QVERIFY(pill(title, kWide, "Machine: ").left() > project.right());
        }

        // A tag that finds no place leaves its room to the title.
        Session tagged = live->data().find(one->key())->session;
        const Session untagged = tagged;
        tagged.title = QStringLiteral("First of the titles that are so long that they are cut");
        tagged.category = {.id = 5, .name = "A category with a long name", .color = {}};
        live->data().put(tagged);
        QCoreApplication::processEvents();
        int seen = 0;
        for (int width = 2000; width < 4200; width += 100) {
            const auto parts =
                delegate->arrange(indexOf(list(), tagged.title), width, width, style).parts;
            int beforePills = 0;
            int start = width;
            for (const RowPart &part : parts) {
                if (part.kind == RowPart::Kind::Pill)
                    start = std::min(start, part.rect.left());
            }
            if (start == width)
                continue; // no room for one
            ++seen;
            for (const RowPart &part : parts) {
                if (part.rect.right() < start && part.rect.top() < style.lineHeight())
                    beforePills = std::max(beforePills, part.rect.right());
            }
            QVERIFY2(start - beforePills <= 2 * RowLine::kGap,
                     qPrintable(QString("%1: %2, %3").arg(width).arg(beforePills).arg(start)));
        }
        QVERIFY(seen > 5);
        live->data().put(untagged);
        QCoreApplication::processEvents();

        // Under it, all at one place, with a column for each.
        look.title = SessionLook::Title::Below;
        useLook(live->data(), look);
        const auto startOf = [&](const QString &title, int width) {
            return pill(title, width, "Project: ").left();
        };
        for (const int width : {kWide, 2000, 590, 480}) {
            const int start = startOf("First", width);
            QVERIFY(start > 0);
            QCOMPARE(startOf("Second", width), start);
            QVERIFY(start <= width / 2 + 40); // half of the line, which has an indent
            QVERIFY(pill("First", width, "Project: ").bottom() <= text("First", width).top());
        }
        for (const QString field : {"Agent: ", "Machine: "})
            QCOMPARE(pill("First", kWide, field).left(), pill("Second", kWide, field).left());
        QVERIFY(!pill("First", kWide, "Account: ").isValid());

        // A longer status moves all, and they stay there when it goes.
        const int before = startOf("First", kWide);
        Session session = live->data().find(two->key())->session;
        session.status.kind = SessionStatus::Kind::SetAside; // beside what it asks
        live->data().put(session);
        QCoreApplication::processEvents();
        const int moved = startOf("First", kWide);
        QVERIFY2(moved > before, qPrintable(QString("%1, %2").arg(moved).arg(before)));
        QCOMPARE(startOf("Second", kWide), moved);
        change(two->key(), SessionState::Idle, "a-laptop", "work");
        QCOMPARE(startOf("First", kWide), moved);
        QCOMPARE(startOf("Second", kWide), moved);
        // Another layout starts anew.
        look.status = SessionLook::Status::Symbol;
        useLook(live->data(), look);
        QVERIFY(startOf("First", kWide) < before);
        QCOMPARE(startOf("Second", kWide), startOf("First", kWide));
    }

    // A release: the tag, colored by its checks, which take the place of its commit's.
    void showsATag()
    {
        using Repos = SessionParts::Repos;
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        Session session;
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "main";
        repo.touchedAt = now;
        session.repos = {repo};
        Checks running;
        running.state = "running";
        running.total = running.running = 2;
        CommitStatus commit;
        commit.sha = QString(40, u'a');
        commit.isOnDefaultBranch = true;
        commit.checks = running;
        TagStatus tag;
        tag.name = "v1.7.0";
        tag.url = "https://github.com/example/shop/releases/tag/v1.7.0";
        tag.sha = commit.sha;
        tag.checks = running;
        RepoStatus status;
        status.dir = ".";
        status.repo = repo.repo;
        status.commit = commit;
        status.tags = {tag};
        session.forge = {status};
        const auto draw = [&](Repos which) {
            RowDrawing drawing;
            const RowStyle style{QFont(), QPalette()};
            RowLine line(drawing, style, 0, 600, 0, 20);
            SessionParts::addRepoLine(line, session, which, 0, now);
            return drawing.parts;
        };
        const auto of = [](const std::vector<RowPart> &parts, RowPart::Kind kind) {
            std::vector<RowPart> found;
            std::ranges::copy_if(parts, std::back_inserter(found),
                                 [kind](const RowPart &part) { return part.kind == kind; });
            return found;
        };
        std::vector<RowPart> parts = draw(Repos::All);
        QCOMPARE(of(parts, RowPart::Kind::Badge).size(), size_t(1));
        const RowPart chip = of(parts, RowPart::Kind::Badge).front();
        QCOMPARE(chip.text, QStringLiteral("v1.7.0"));
        QCOMPARE(chip.color, rowcolors::busy);
        QCOMPARE(chip.link, QUrl(tag.url));
        QVERIFY(chip.toolTip.contains("checks running"));
        QCOMPARE(of(parts, RowPart::Kind::Segments).size(), size_t(1)); // not the commit's too

        session.forge[0].tags[0].checks->running = 0;
        session.forge[0].tags[0].checks->failed = 2;
        QCOMPARE(of(draw(Repos::All), RowPart::Kind::Badge).front().color, rowcolors::bad);
        QVERIFY(hasFailingChecks(session.forge));
        QCOMPARE(SessionParts::failingToolTip(session), QStringLiteral("A check failed"));
        session.forge[0].tags[0].url = "javascript:alert(1)";
        QCOMPARE(of(draw(Repos::All), RowPart::Kind::Badge).front().link, QUrl());

        // Only a release that goes on keeps a repository the session left in the list.
        session.repos.clear();
        session.forge[0].dir.clear();
        session.forge[0].commit.reset();
        QCOMPARE(SessionParts::repoLines(session, Repos::Active, now), 0);
        session.forge[0].tags[0].checks->running = 1;
        QCOMPARE(SessionParts::repoLines(session, Repos::Active, now), 1);
        QCOMPARE(SessionParts::repoLines(session, Repos::All, now), 1);
    }

    // Green says that CI is done: what passed is blue while others run or wait.
    void colorsTheChecks()
    {
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        Session session;
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "main";
        repo.touchedAt = now;
        session.repos = {repo};
        CommitStatus commit;
        commit.sha = QString(40, u'a');
        RepoStatus status;
        status.dir = ".";
        status.repo = repo.repo;
        const auto colors = [&](int passed, int failed, int running, int queued) {
            Checks checks;
            checks.passed = passed;
            checks.failed = failed;
            checks.running = running;
            checks.queued = queued;
            checks.total = passed + failed + running + queued;
            commit.checks = checks;
            status.commit = commit;
            session.forge = {status};
            RowDrawing drawing;
            const RowStyle style{QFont(), QPalette()};
            RowLine line(drawing, style, 0, 600, 0, 20);
            SessionParts::addRepoLine(line, session, SessionParts::Repos::All, 0, now);
            QList<QColor> shown;
            for (const RowPart &part : drawing.parts) {
                for (const auto &[color, count] : part.segments)
                    shown << color;
            }
            return shown;
        };
        using namespace rowcolors;
        QCOMPARE(colors(8, 0, 1, 1), QList<QColor>({busy, attention, neutral}));
        QCOMPARE(colors(8, 0, 0, 1), QList<QColor>({busy, neutral}));
        QCOMPARE(colors(8, 1, 1, 0), QList<QColor>({busy, bad, attention}));
        QCOMPARE(colors(8, 0, 0, 0), QList<QColor>({good}));
        QCOMPARE(colors(8, 1, 0, 0), QList<QColor>({good, bad}));
    }

    // What runs now is what one looks for: it is before the pull requests that are done, and so it
    // is not what a narrow row leaves out.
    void showsRunningChecksFirst()
    {
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        const auto pull = [](int number, const QString &state) {
            PullStatus pull;
            pull.number = number;
            pull.url = QStringLiteral("https://github.com/example/shop/pull/%1").arg(number);
            pull.state = state;
            return pull;
        };
        Checks passed;
        passed.total = passed.passed = 2;
        Checks running;
        running.total = 2;
        running.passed = running.running = 1;
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "main";
        repo.touchedAt = now;
        TagStatus tag;
        tag.name = "v1.9.0";
        tag.sha = "a1";
        tag.checks = running;
        RepoStatus status;
        status.dir = ".";
        status.repo = repo.repo;
        status.pulls = {pull(432, "open"), pull(433, "merged"), pull(431, "merged")};
        status.pulls[0].checks = passed;
        status.tags = {tag};
        Session session;
        session.repos = {repo};
        session.forge = {status};
        const auto draw = [&](int width, const SessionParts::RepoLook &look = {}) {
            RowDrawing drawing;
            const RowStyle style{QFont(), QPalette()};
            RowLine line(drawing, style, 0, width, 0, 20);
            SessionParts::addRepoLine(line, session, look, 0, now);
            QStringList shown;
            for (const RowPart &part : drawing.parts | std::views::drop(1)) // the name
                shown << (part.kind == RowPart::Kind::Segments ? QStringLiteral("bar") : part.text);
            return shown;
        };
        QCOMPARE(draw(2000), (QStringList{"v1.9.0", "bar", "#432", "bar", "#433", "#431"}));
        // The pull requests that find no place are counted once, after it.
        bool wasCut = false;
        for (int width = 300; width < 700; width += 20) {
            const QStringList shown = draw(width);
            QCOMPARE(shown.value(0), QStringLiteral("v1.9.0"));
            const QStringList counts = shown.filter(QStringLiteral("+"));
            const qsizetype chips = shown.filter(QStringLiteral("#")).size();
            QVERIFY(counts.size() <= 1);
            const int counted = counts.isEmpty() ? 0 : counts.front().toInt();
            QCOMPARE(chips + counted, 3);
            wasCut = wasCut || counted > 0;
        }
        QVERIFY(wasCut);

        // Several keep their order, and the branch's own checks are among them.
        session.forge[0].pulls[0].checks = running;
        QCOMPARE(draw(2000), (QStringList{"#432", "bar", "v1.9.0", "bar", "#433", "#431"}));
        session.forge[0].pulls[0].checks = passed;
        session.forge[0].tags[0].checks = passed;
        CommitStatus commit;
        commit.sha = "b2";
        commit.checks = running;
        session.forge[0].commit = commit;
        QCOMPARE(draw(2000), (QStringList{"bar", "#432", "bar", "#433", "#431", "v1.9.0", "bar"}));

        // Those of a merged one do not show, so they do not move it.
        session.forge[0].commit.reset();
        session.forge[0].pulls[2].checks = running;
        QCOMPARE(draw(2000), (QStringList{"#432", "bar", "#433", "#431", "v1.9.0", "bar"}));

        // Where problems are first, they stay there.
        session.forge[0].tags[0].checks = running;
        session.forge[0].pulls[0].mergeable = "conflicting";
        SessionParts::RepoLook look;
        QCOMPARE(draw(2000, look).value(0), QStringLiteral("v1.9.0"));
        look.problemsFirst = true;
        QCOMPARE(draw(2000, look).mid(0, 4), (QStringList{"#432", "conflict", "bar", "v1.9.0"}));
    }

    // Many that say the same share a chip in a list, and the details have a line for each.
    void groupsPullRequests()
    {
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "main";
        repo.touchedAt = now;
        RepoStatus status;
        status.dir = ".";
        status.repo = repo.repo;
        const auto add = [&status](int number, const QString &state) -> PullStatus & {
            PullStatus pull;
            pull.number = number;
            pull.url = QStringLiteral("https://github.com/example/shop/pull/%1").arg(number);
            pull.title = QStringLiteral("Change %1").arg(number);
            pull.state = state;
            status.pulls.append(pull);
            return status.pulls.last();
        };
        Checks passed;
        passed.total = passed.passed = 2;
        add(20, "open").checks = passed;
        for (int number = 19; number > 10; --number)
            add(number, "merged");
        add(10, "closed");
        add(9, "closed");
        Session session;
        session.repos = {repo};
        const RowStyle style{QFont(), QPalette()};
        SessionParts::RepoLook look;
        look.groupsPulls = true;
        const auto parts = [&](int width) {
            session.forge = {status};
            RowDrawing drawing;
            RowLine line(drawing, style, 0, width, 0, 20);
            SessionParts::addRepoLine(line, session, look, 0, now);
            return drawing.parts;
        };
        const auto draw = [&](int width) {
            QStringList shown;
            for (const RowPart &part : parts(width) | std::views::drop(1)) // the name
                shown << (part.kind == RowPart::Kind::Segments ? QStringLiteral("bar") : part.text);
            return shown;
        };
        QCOMPARE(draw(2000), (QStringList{"#20", "bar", "9 merged", "#10", "#9"}));
        const std::vector<RowPart> all = parts(2000);
        const auto group = std::ranges::find(all, QStringLiteral("9 merged"), &RowPart::text);
        QCOMPARE(group->color, rowcolors::merged);
        QVERIFY(group->link.isEmpty());
        QCOMPARE(group->toolTip.count("/pull/"), 9);
        QVERIFY(group->toolTip.contains("#11 Change 11"));

        // What finds no place is counted by the pull request.
        bool wasCut = false;
        for (int width = 150; width < 600; width += 10) {
            const QStringList shown = draw(width);
            int count = int(shown.filter(QStringLiteral("#")).size());
            if (shown.contains("9 merged"))
                count += 9;
            for (const QString &more : shown.filter(QStringLiteral("+"))) {
                count += more.toInt();
                wasCut = true;
            }
            QCOMPARE(count, 12);
        }
        QVERIFY(wasCut);

        // One with something of its own to say is not among them, and those with checks have a bar.
        for (const int number : {8, 7, 6, 5})
            add(number, "open").checks = passed;
        status.pulls.last().mergeable = "conflicting";
        QCOMPARE(draw(2000),
                 (QStringList{"4 open", "bar", "9 merged", "#10", "#9", "#5", "conflict", "bar"}));
        look.groupsPulls = false;
        QCOMPARE(draw(2000).filter(QStringLiteral("#")).size(), 16);

        // In the details: those that are not open are cut to the newest five, until I ask.
        const auto titles = [&](int width, bool showsOlder) {
            RowDrawing drawing;
            SessionParts::addReposInFull(drawing, style, width, session, showsOlder, now);
            QStringList shown;
            for (const RowPart &part : drawing.parts) {
                if (part.rect.right() >= width || part.rect.bottom() >= drawing.height)
                    shown << "outside: " + part.text;
                if (!part.text.startsWith("Change "))
                    continue;
                shown << part.text;
                if (part.link.path() != "/example/shop/pull/" + part.text.section(' ', 1))
                    shown << "wrong link: " + part.link.toString();
            }
            return shown;
        };
        QCOMPARE(SessionParts::olderPulls(session, now), 6);
        for (const int width : {260, 500, 900}) {
            QCOMPARE(titles(width, false),
                     (QStringList{"Change 20", "Change 19", "Change 18", "Change 17", "Change 16",
                                  "Change 15", "Change 8", "Change 7", "Change 6", "Change 5"}));
            QCOMPARE(titles(width, true).size(), 16);
        }
        status.pulls.resize(6);
        session.forge = {status};
        QCOMPARE(SessionParts::olderPulls(session, now), 0);
    }

    // The bar moves only while a check runs, and somebody heard of it lately.
    void barsOfRunningChecksMove()
    {
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        PullStatus pull;
        pull.number = 7;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.state = "open";
        pull.polledAt = now;
        const RowStyle style{QFont(), QPalette()};
        const auto moves = [&](int running, int queued) {
            Checks checks;
            checks.passed = 2;
            checks.running = running;
            checks.queued = queued;
            checks.total = 2 + running + queued;
            pull.checks = checks;
            Session session;
            session.forge = {{".", "github.com/example/shop", {}, {pull}, {}, {}}};
            RowDrawing inFull;
            SessionParts::addReposInFull(inFull, style, 900, session, false, now);
            RowDrawing summary;
            RowLine line(summary, style, 0, 900, 0, 20);
            SessionParts::addPullsSummary(line, session, now);
            const auto isMoving = [](const RowDrawing &drawing) {
                const auto bar =
                    std::ranges::find(drawing.parts, RowPart::Kind::Segments, &RowPart::kind);
                return bar != drawing.parts.end() && bar->isBusy;
            };
            const bool inDetails = isMoving(inFull);
            if (inDetails != isMoving(summary))
                qFatal("the list and the details do not agree");
            SessionParts::stopChecks(inFull);
            if (isMoving(inFull))
                qFatal("it moves without a collector");
            return inDetails;
        };
        QVERIFY(moves(1, 0));
        QVERIFY(moves(1, 5));
        QVERIFY(!moves(0, 5));
        QVERIFY(!moves(0, 0));
        pull.polledAt = now - std::chrono::minutes(11);
        QVERIFY(!moves(1, 0));
    }

    // Commits that are not pushed: the details say so, and a list only in the tooltip.
    void unpushedCommits()
    {
        const Time now = timeFromText(u"2026-03-02T10:00:00Z");
        PullStatus pull;
        pull.number = 7;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.title = "Search";
        pull.state = "open";
        Session session;
        const RowStyle style{QFont(), QPalette()};
        const QString said = "unpushed commits";
        const auto show = [&](bool isInFull) {
            session.forge = {{".", "github.com/example/shop", {}, {pull}, {}, {}}};
            RowDrawing drawing;
            if (isInFull) {
                SessionParts::addReposInFull(drawing, style, 900, session, false, now);
            } else {
                RowLine line(drawing, style, 0, 900, 0, 20);
                SessionParts::addRepoLine(line, session, {}, 0, now);
            }
            return drawing.parts;
        };
        const auto says = [&](const std::vector<RowPart> &parts) {
            return std::ranges::count(parts, said, &RowPart::text);
        };
        const auto toolTip = [](const std::vector<RowPart> &parts) {
            return std::ranges::find(parts, QStringLiteral("#7"), &RowPart::text)->toolTip;
        };
        QCOMPARE(says(show(true)), 0);
        pull.isUnpushed = true;
        QCOMPARE(says(show(true)), 1);
        QCOMPARE(says(show(false)), 0);
        QVERIFY(toolTip(show(true)).contains(said));
        QVERIFY(toolTip(show(false)).contains(said));
        // One that is over is not waited for.
        pull.state = "merged";
        QCOMPARE(says(show(true)), 0);
        QVERIFY(!toolTip(show(true)).contains(said));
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
            for (int i = 0; i < SessionParts::repoLines(session, which, prompt); ++i) {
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

        // The details window has them in the order of importance too: the one that the session
        // works in, one with an open pull request, and the rest by when they were last changed.
        session.forge[0].pulls[0].state = "open";
        add("changed", prompt - std::chrono::hours(2));
        session.repos.last().changedAt = prompt - std::chrono::hours(2);
        QCOMPARE(lines(Repos::All), (QStringList{"now", "old", "changed", "before"}));
        // Its name is faint, and says why. The pull request beside it is as clear as ever.
        const auto parts = [&](int index) {
            const RowStyle style{QFont(), QPalette()};
            RowDrawing drawing;
            RowLine line(drawing, style, 0, 600, 0, 20);
            SessionParts::addRepoLine(line, session, Repos::All, index, prompt);
            return drawing.parts;
        };
        QCOMPARE(parts(0).front().look, Look::SmallDim);
        QCOMPARE(parts(1).front().look, Look::SmallFaint);
        QVERIFY(parts(1).front().toolTip.contains("Not worked in since the last prompt"));
        QCOMPARE(parts(1).at(1).kind, RowPart::Kind::Badge);
        QCOMPARE(parts(1).at(1).color, rowcolors::good);
        QVERIFY(parts(2).front().toolTip.contains("Last changed: "));

        // One only looked at leaves the list once another is changed, with and without the forges.
        session.lastPromptAt = prompt;
        QCOMPARE(lines(Repos::Active), (QStringList{"now", "before", "old"}));
        session.repos[1].changedAt = prompt + std::chrono::minutes(5);
        QCOMPARE(lines(Repos::Active), (QStringList{"before", "old"}));
        session.forge.clear();
        QCOMPARE(lines(Repos::Active), QStringList{"before"});
        QCOMPARE(lines(Repos::All), (QStringList{"before", "now", "changed", "old"}));
    }

    // A session that goes on for weeks would fill its row with pull requests: the list leaves out
    // the old ones that are not open, and the details window has them all.
    void leavesOutOldPullRequests()
    {
        using Repos = SessionParts::Repos;
        const Time linked = timeFromText(u"2026-03-02T10:00:00Z");
        const QString shop = "github.com/example/shop";
        Session session;
        Repo repo;
        repo.dir = ".";
        repo.repo = shop;
        repo.branch = "search";
        session.repos = {repo};
        RepoStatus status;
        status.dir = ".";
        status.repo = shop;
        const auto link = [&](int number, Time at) {
            const QString url = QStringLiteral("https://%1/pull/%2").arg(shop).arg(number);
            session.pulls.append({url, shop, number, at});
            return url;
        };
        const auto tell = [&](int number, const QString &state) {
            PullStatus pull;
            pull.url = link(number, linked);
            pull.number = number;
            pull.state = state;
            status.pulls.append(pull);
        };
        tell(1, "open");
        tell(2, "merged");
        tell(3, "closed");
        link(4, linked); // no forge has told of it
        link(5, kNoTime);
        session.forge = {status};

        const auto chips = [&](Repos which, std::chrono::hours after) {
            RowDrawing drawing;
            const RowStyle style{QFont(), QPalette()};
            RowLine line(drawing, style, 0, 2000, 0, 20);
            SessionParts::addRepoLine(line, session, which, 0, linked + after);
            QStringList chips;
            for (const RowPart &part : drawing.parts) {
                if (part.kind == RowPart::Kind::Badge)
                    chips.append(part.text);
            }
            return chips;
        };
        using std::chrono::hours;
        const QStringList all{"#1", "#2", "#3", "#4", "#5"};
        QCOMPARE(chips(Repos::Active, hours(23)), all);
        QCOMPARE(chips(Repos::Active, hours(24)), (QStringList{"#1", "#4", "#5"}));
        QCOMPARE(chips(Repos::Active, hours(71)), (QStringList{"#1", "#4", "#5"}));
        QCOMPARE(chips(Repos::Active, hours(72)), (QStringList{"#1", "#5"}));
        QCOMPARE(chips(Repos::All, hours(72)), all);

        // Beside the title too, and an old one keeps no line for a repository that was left.
        const RowStyle style{QFont(), QPalette()};
        session.repos.clear();
        session.forge.clear();
        session.pulls.clear();
        link(4, linked);
        QCOMPARE(SessionParts::repoLines(session, Repos::Active, linked + hours(71)), 1);
        QVERIFY(SessionParts::pullsWidth(session, Repos::Active, linked + hours(71), style) > 0);
        QCOMPARE(SessionParts::repoLines(session, Repos::Active, linked + hours(72)), 0);
        QCOMPARE(SessionParts::pullsWidth(session, Repos::Active, linked + hours(72), style), 0);
        QCOMPARE(SessionParts::repoLines(session, Repos::All, linked + hours(72)), 1);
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
        const auto toolTipOf = [&](const QString &text) {
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                     .parts) {
                if (part.text == text)
                    return part.toolTip;
            }
            return QString();
        };
        session.tasksAt = live->now() - std::chrono::hours(3);
        texts();
        QVERIFY2(toolTipOf("1/3").endsWith("\n\nUpdated 3 h ago."), qPrintable(toolTipOf("1/3")));
        // The agent sent it again since, as it was. That is no news when both ages read the same.
        for (const auto &[ago, words] :
             {std::pair(std::chrono::minutes(200), "\n\nUpdated 3 h ago."),
              std::pair(std::chrono::minutes(20), "\n\nUpdated 3 h ago, confirmed 20 min ago."),
              std::pair(std::chrono::minutes(0), "\n\nUpdated 3 h ago, confirmed just now.")}) {
            session.tasksConfirmedAt = live->now() - ago;
            texts();
            QVERIFY2(toolTipOf("1/3").endsWith(words), qPrintable(toolTipOf("1/3")));
        }
        session.tasksConfirmedAt = kNoTime;

        // The agent may have lost its list with its context.
        session.compactedAt = live->now() - std::chrono::hours(2);
        shown = texts();
        QVERIFY2(shown.contains("1/3") && shown.contains("Build") &&
                     shown.contains("out of date?") && !shown.contains("43 min"),
                 qPrintable(shown.join(" | ")));
        QVERIFY(
            toolTipOf("out of date?")
                .contains("Out of date? It was not updated after the context was compacted at"));
        session.state = SessionState::Finished; // also beside the title
        texts();
        QVERIFY(toolTipOf("1/3").contains("Out of date?"));
        session.state = SessionState::Working;
        session.tasksAt = live->now() - std::chrono::hours(1); // it went on with its list
        shown = texts();
        QVERIFY(shown.contains("43 min") && !shown.contains("out of date?"));
        QVERIFY(toolTipOf("1/3").endsWith("\n\nUpdated 1 h ago."));
        session.compactedAt = kNoTime;

        // What it reported goes into the same line: its time left, and what it works on when that
        // is newer, and its own figure of the share.
        Progress &progress = session.progress.emplace();
        progress.percent = 65;
        progress.isGuess = true;
        progress.done = 13;
        progress.total = 20;
        progress.etaSeconds = 45 * 60;
        progress.now = "Accounts page";
        session.progressAt = live->now();
        shown = texts();
        QVERIFY2(shown.contains("1/3") && shown.contains("~45 min") &&
                     shown.contains("Accounts page") && !shown.contains("Build") &&
                     shown.contains("~65%") && !shown.contains("13/20") &&
                     !shown.contains("Something was done."),
                 qPrintable(shown.join(" | ")));
        QVERIFY2(toolTipOf("1/3").contains("Build") &&
                     toolTipOf("1/3").contains("Progress: ~65%") &&
                     toolTipOf("1/3").contains("It counted 13 of 20 done."),
                 qPrintable(toolTipOf("1/3")));
        progress.isGuess = false; // counted, so the pieces tell it
        QVERIFY(!texts().contains("65%"));
        progress.isGuess = true;
        session.tasksAt = live->now() + std::chrono::seconds(1);
        shown = texts();
        QVERIFY(shown.contains("Build") && shown.contains("43 min") && shown.contains("~45 min"));

        // A prompt of mine hides no report while the next one is about to come.
        session.myPromptAt = session.tasksAt;
        shown = texts();
        QVERIFY2(shown.contains("1/3") && !shown.contains("~65%"), qPrintable(shown.join(" | ")));
        progress.everySeconds = 10 * 60;
        shown = texts();
        QVERIFY2(shown.contains("1/3") && shown.contains("~65%") && shown.contains("~45 min"),
                 qPrintable(shown.join(" | ")));
        // Nor does a compaction hide the list.
        session.compactedAt = session.tasksAt + std::chrono::seconds(1);
        shown = texts();
        QVERIFY2(shown.contains("1/3") && shown.contains("~65%") && shown.contains("~45 min") &&
                     shown.contains("Accounts page") && !shown.contains("13/20") &&
                     !shown.contains("out of date?"),
                 qPrintable(shown.join(" | ")));
        QVERIFY(toolTipOf("1/3").contains("Out of date?"));
        session.compactedAt = kNoTime;
        session.progress.reset();

        session.state = SessionState::Finished;
        shown = texts(); // it stopped on the way
        QVERIFY(shown.contains("1/3") && !shown.contains("Build"));
        QVERIFY(shown.contains("Something was done."));

        // A list that changed after the report counts too, but one count shows only once.
        const Time tasksAt = std::exchange(session.tasksAt, live->now());
        session.progress = Progress{.percent = 97, .isGuess = true, .done = 1, .total = 3};
        session.progressAt = live->now() - std::chrono::minutes(10);
        for (const auto shownAs : {SessionLook::Progress::Line, SessionLook::Progress::Numbers}) {
            useLook(live->data(), {.progress = shownAs});
            session.progress->done = 1;
            shown = texts();
            QVERIFY2(shown.contains("~97%") && shown.count("1/3") == 1,
                     qPrintable(shown.join(" | ")));
        }
        useLook(live->data(), {});
        session.progress->done = 2;
        shown = texts();
        QVERIFY2(shown.count("1/3") == 1 && shown.count("2/3") == 1, qPrintable(shown.join(" | ")));
        session.progress.reset();
        session.tasksAt = tasksAt;

        for (Task &task : session.tasks)
            task.status = Status::Completed;
        QVERIFY(!texts().contains("3/3"));
        session.tasks[1].status = Status::Failed; // not all of it worked out
        QVERIFY(texts().contains("2/3"));
        session.tasks[1].status = Status::Completed;

        session.state = SessionState::Working;
        session.tasks.last().status = Status::InProgress;
        QVERIFY(texts().contains("2/3"));
        useLook(live->data(), {.progress = SessionLook::Progress::Hidden});
        shown = texts();
        QVERIFY(!shown.contains("2/3") && shown.contains("Something was done."));
    }

    // One piece for each step, in its place, unless there are too many.
    void piecesOfTheProgress()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        using Status = Task::Status;
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Ask", Status::Failed, {}},
                         {"Build", Status::InProgress, live->now()},
                         {"Test", Status::Pending, {}}};
        session.tasksAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto bar = [&](RowPart::Kind kind) -> std::optional<RowPart> {
            live->data().put(session);
            QCoreApplication::processEvents();
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                     .parts) {
                if (part.kind == kind && part.toolTip.contains("Look"))
                    return part;
            }
            return std::nullopt;
        };
        const auto pieces = bar(RowPart::Kind::Steps);
        QVERIFY(pieces && pieces->isBusy);
        QCOMPARE(pieces->segments.size(), size_t(4));
        QCOMPARE(pieces->segments[0].first, rowcolors::busy);
        QCOMPARE(pieces->segments[1].first, rowcolors::bad);
        QCOMPARE(pieces->segments[2].first.rgb(), rowcolors::busy.rgb());
        QVERIFY(pieces->segments[2].first.alphaF() < 1);
        QCOMPARE(pieces->segments[3].first.rgb(), rowcolors::neutral.rgb());
        QVERIFY(!bar(RowPart::Kind::Meter));
        QCOMPARE(pieces->stepsHeight, 0);

        // Its own figure has a whole bar, with the pieces under it, in a row as high as before.
        const auto height = [&] {
            return delegate
                ->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                .height;
        };
        const int before = height();
        Progress &progress = session.progress.emplace();
        progress.percent = 70;
        progress.isGuess = true;
        session.progressAt = live->now();
        const auto both = bar(RowPart::Kind::Steps);
        QVERIFY(both && both->stepsHeight > 0 && both->rect.height() > pieces->rect.height());
        QCOMPARE(both->share, 0.7);
        QCOMPARE(both->segments.size(), size_t(4));
        QCOMPARE(height(), before);
        progress.isGuess = false; // counted
        QCOMPARE(bar(RowPart::Kind::Steps)->stepsHeight, 0);
        session.progress.reset();

        // One that may be out of date is gray, and does not move.
        session.compactedAt = live->now() + std::chrono::seconds(1);
        const auto old = bar(RowPart::Kind::Steps);
        QVERIFY(old && !old->isBusy);
        for (const auto &[color, size] : old->segments)
            QCOMPARE(color.rgb(), rowcolors::neutral.rgb());

        // A report beside it is still true, also one that was counted.
        session.progress.emplace().percent = 70;
        session.progressAt = live->now();
        const auto beside = bar(RowPart::Kind::Steps);
        QVERIFY(beside && beside->isBusy && beside->stepsHeight > 0);
        QCOMPARE(beside->share, 0.7);
        QCOMPARE(beside->color, rowcolors::busy);
        for (const auto &[color, size] : beside->segments)
            QCOMPARE(color.rgb(), rowcolors::neutral.rgb());
        session.progress.reset();
        session.compactedAt = kNoTime;

        while (session.tasks.size() <= kMostDrawnSteps)
            session.tasks.append({"More", Status::Pending, {}});
        QVERIFY(!bar(RowPart::Kind::Steps) && bar(RowPart::Kind::Meter));
    }

    // What a session reported stands beside its summary, also when it does not work.
    void reportedProgress()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.lastPromptAt = live->now() - std::chrono::hours(1);
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        Progress &progress = session.progress.emplace();
        progress.percent = 65;
        progress.done = 13;
        progress.total = 20;
        progress.goal = "Move the pages";
        progress.now = "Accounts page";
        progress.steps = {{"General page", Task::Status::Completed, {}}};
        session.progressAt = live->now() - std::chrono::minutes(5);
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto parts = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate
                ->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                .parts;
        };
        const auto find = [&](const QString &text) -> std::optional<RowPart> {
            for (const RowPart &part : parts()) {
                if (text.isEmpty() ? part.kind == RowPart::Kind::Meter && !part.toolTip.isEmpty() &&
                                         part.toolTip.contains("Reported")
                                   : part.text == text)
                    return part;
            }
            return std::nullopt;
        };
        for (const char *text : {"65%", "13/20", "Accounts page", "5 min", "Something was done."})
            QVERIFY2(find(text), text);
        const auto bar = find({});
        QVERIFY(bar);
        QCOMPARE(bar->share, 0.65);
        QVERIFY2(bar->toolTip.contains("Goal: Move the pages") &&
                     bar->toolTip.contains("General page") &&
                     bar->toolTip.endsWith("Reported 5 min ago."),
                 qPrintable(bar->toolTip));
        QVERIFY(find({})->rect.bottom() < find("Something was done.")->rect.top());

        progress.isGuess = true;
        progress.done = progress.total = 0;
        QVERIFY(find("~65%") && !find("13/20"));

        // It need not know a percentage.
        progress.percent.reset();
        QVERIFY(!find({}) && !find("~65%") && find("Accounts page") && find("5 min"));
        progress.percent = 65;

        // The time left, which stands still while the session is stopped, and the next report.
        progress.etaSeconds = 45 * 60;
        progress.everySeconds = 10 * 60;
        session.stateSince = session.progressAt;
        QVERIFY(find("~45 min"));
        QVERIFY2(find({})->toolTip.contains("Time left: ~45 min") &&
                     find({})->toolTip.contains("The next report is due in ~5 min."),
                 qPrintable(find({})->toolTip));
        session.state = SessionState::Working;
        QVERIFY(find("~40 min") && !find("~45 min"));
        // It is only of the work that follows a wait, so it has not begun.
        progress.after = "!123 merges";
        QVERIFY(find("∞ + 45 min") && find("after !123 merges") && find("Accounts page"));
        QVERIFY2(find({})->toolTip.contains("Time left: ∞ + 45 min") &&
                     find({})->toolTip.contains("The time left starts after !123 merges."),
                 qPrintable(find({})->toolTip));
        progress.after.clear();
        QVERIFY(!find("after !123 merges"));
        QCOMPARE(find("~40 min")->look, Look::SmallStrong);
        session.progressAt = live->now() - std::chrono::minutes(12);
        QVERIFY(find({})->toolTip.endsWith("The next report is due."));

        // I asked something else since, and the next report comes soon.
        session.lastPromptAt = session.myPromptAt = live->now();
        QVERIFY(find("~33 min") && find("~65%")->look == Look::SmallStrong);
        QVERIFY(find({})->toolTip.contains("It was asked something else since."));
        progress.everySeconds = 0;
        QVERIFY(!find("~33 min"));
        QCOMPARE(find("~65%")->look, Look::SmallFaint);
        QVERIFY(find({})->toolTip.endsWith("It was asked something else since."));

        // After an hour it says nothing any more, and its line goes away.
        const Time reported =
            std::exchange(session.progressAt, live->now() - std::chrono::minutes(61));
        QVERIFY(!find({}) && !find("~65%") && !find("Accounts page"));
        QVERIFY(find("Something was done."));
        session.progressAt = reported;
        QVERIFY(find("~65%"));

        // Its own list goes on, and is newer.
        session.state = SessionState::Working;
        session.tasks = {{"Look", Task::Status::Completed, {}},
                         {"Build", Task::Status::InProgress, live->now()}};
        session.tasksAt = live->now();
        QVERIFY(find("1/2") && find("Build") && !find("50%") && !find("~65%"));

        // Earlier lists say how long the rest may take. A bit more and less, as the clock goes on.
        session.tasksEstimates = {{0, 20 * 60 + 30, 60 * 60 - 30}};
        QCOMPARE(find("~20–60 min")->look, Look::SmallStrong);
        QVERIFY(!find("~20–60 min")->color.isValid());
        session.tasksEstimates.clear();

        // Without a time of its own, the checks that run say the least that it takes.
        PullStatus pull;
        pull.url = "https://github.com/owner/project/pull/7";
        pull.number = 7;
        pull.state = "open";
        Checks &checks = pull.checks.emplace();
        checks.state = "running";
        checks.total = 2;
        checks.passed = checks.running = 1;
        // Half a minute more, as the time left is rounded down and the window's clock goes on.
        checks.etaSeconds = 30 * 60 + 30;
        pull.polledAt = live->now() - std::chrono::minutes(2);
        RepoStatus &repo = session.forge.emplaceBack();
        repo.repo = "github.com/owner/project";
        repo.pulls = {pull};
        const auto least = find(">28 min");
        QVERIFY(least);
        QVERIFY2(least->toolTip.endsWith("At least 28 min left: its checks still run."),
                 qPrintable(least->toolTip));
        // It stays in the last minute, and says when they take longer than usual.
        Checks &shownChecks = *session.forge.first().pulls.first().checks;
        shownChecks.etaSeconds = 2 * 60 + 30;
        // The pill of the pull request has the same words with another tooltip.
        const auto says = [&](const QString &text, const QString &why) {
            return std::ranges::any_of(parts(), [&](const RowPart &part) {
                return part.text == text && part.toolTip.endsWith(why);
            });
        };
        QVERIFY(says("<1 min", "Less than a minute left for its checks."));
        shownChecks.etaSeconds.reset();
        shownChecks.isOverdue = true;
        const QString late = "Overdue: its checks take longer than usual.";
        QVERIFY(says("overdue", late));
        // By how much, when the collector says it, and in a color of its own.
        shownChecks.overdueSeconds = 2 * 60 + 30;
        QVERIFY(says("+5 min", "Overdue by 5 min: its checks take longer than usual."));
        QCOMPARE(find("+5 min")->color, rowcolors::late);
        shownChecks.overdueSeconds = 0;
        useLook(live->data(), {.progress = SessionLook::Progress::Hidden});
        QVERIFY(!find("50%") && !find("~65%") && !says("overdue", late));
    }

    // The line of the progress without its text, and bars that use the whole line, each alone or
    // together.
    void progressWithoutText()
    {
        using Status = Task::Status;
        using Look = SessionLook::Progress;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.lastPromptAt = live->now() - std::chrono::hours(1);
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Build", Status::InProgress, live->now() - std::chrono::minutes(12)},
                         {"Try", Status::Pending, {}}};
        session.tasksAt = live->now();
        Session other = live->data().find(one->key())->session;
        other.state = SessionState::Finished;
        other.lastPromptAt = live->now() - std::chrono::hours(1);
        other.progress.emplace().percent = 65;
        other.progress->now = "Accounts page";
        other.progressAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        int width = 800;
        const auto parts = [&](const QString &title) {
            live->data().put(session);
            live->data().put(other);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), title), width, width, style).parts;
        };
        const auto shows = [&](const QString &title, const QString &text) {
            return std::ranges::any_of(parts(title),
                                       [&](const RowPart &part) { return part.text == text; });
        };
        const auto bar = [&](const QString &title) {
            for (const RowPart &part : parts(title)) {
                if (part.kind == RowPart::Kind::Steps || part.kind == RowPart::Kind::Meter)
                    return part;
            }
            return RowPart();
        };
        const auto look = [&](Look progress, bool isWide) {
            useLook(live->data(), {.progress = progress,
                                   .progressWithoutText = progress != Look::Line,
                                   .wideBars = isWide,
                                   .branches = SessionLook::Branches::Hidden,
                                   .context = SessionLook::Context::Hidden});
        };

        look(Look::Line, false);
        QVERIFY(shows("Second", "1/3") && shows("Second", "Build") && shows("Second", "12 min"));
        QVERIFY(!shows("Second", "Something was done."));
        const int usual = bar("Second").rect.width();
        QCOMPARE(bar("First").rect.width(), usual);

        // The rest is in the tooltip, and the summary is back. In a narrow list it is on a line.
        width = 500;
        look(Look::Numbers, false);
        QVERIFY(shows("Second", "1/3") && !shows("Second", "Build") && !shows("Second", "12 min"));
        QVERIFY(shows("Second", "Something was done."));
        QCOMPARE(bar("Second").rect.width(), usual);
        QVERIFY2(bar("Second").toolTip.contains("Build") &&
                     bar("Second").toolTip.contains("At this step for 12 min"),
                 qPrintable(bar("Second").toolTip));
        QVERIFY(shows("First", "65%") && !shows("First", "Accounts page"));

        // Half of the line, whatever stands after it.
        width = 800;
        look(Look::Line, true);
        const QRect half = bar("Second").rect;
        QVERIFY(half.width() > 350 && half.width() < 400);
        QCOMPARE(bar("First").rect.width(), half.width());
        QCOMPARE(bar("First").rect.left(), half.left());
        QVERIFY(shows("Second", "Build") && shows("Second", "12 min"));

        // A wide list does not make them longer than this.
        width = 1600;
        QCOMPARE(bar("Second").rect.width(), 400);

        // All that the widest numbers leave, for every row.
        width = 400;
        look(Look::Numbers, true);
        const int all = bar("Second").rect.width();
        QVERIFY(all > 250 && all < 400);
        QCOMPARE(bar("First").rect.width(), all);
        other.progress->etaSeconds = 45 * 60;
        QVERIFY(shows("First", "~45 min"));
        const int less = bar("First").rect.width();
        QVERIFY(less < all);
        QCOMPARE(bar("Second").rect.width(), less);
        // It does not jump back.
        other.progress->etaSeconds = 0;
        QVERIFY(!shows("First", "~45 min"));
        QCOMPARE(bar("Second").rect.width(), less);
        for (const RowPart &part : parts("First"))
            QVERIFY(part.rect.right() < width);

        // With only a text there is nothing to show without it.
        other.progress->percent.reset();
        QCOMPARE(bar("First").rect, QRect());
        QVERIFY(!shows("First", "Accounts page"));
        look(Look::Line, true);
        QVERIFY(shows("First", "Accounts page"));
    }

    // Whether the progress has its text is a choice of its own: on its line, and with the bar and
    // the numbers in the first line, where the text has the line under the title.
    void textOfTheProgress()
    {
        using Status = Task::Status;
        using Look = SessionLook::Progress;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.lastPromptAt = live->now() - std::chrono::hours(1);
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Build", Status::InProgress, live->now() - std::chrono::minutes(12)},
                         {"Try", Status::Pending, {}}};
        session.tasksAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        int width = 1000;
        const auto drawn = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), width, width, style);
        };
        // Where a text is, or the bar for an empty one.
        const auto place = [&](const QString &text) {
            for (const RowPart &part : drawn().parts) {
                if (text.isEmpty() ? part.kind == RowPart::Kind::Steps : part.text == text)
                    return part.rect;
            }
            return QRect();
        };
        const auto look = [&](Look progress, bool isWithoutText, bool isWide = false) {
            useLook(live->data(), {.progress = progress,
                                   .progressWithoutText = isWithoutText,
                                   .wideBars = isWide,
                                   .branches = SessionLook::Branches::Hidden,
                                   .context = SessionLook::Context::Hidden});
        };
        const int firstLine = style.lineHeight();

        // On a line of its own, without the text, also in a wide list. The summary is back.
        look(Look::Line, false);
        const int withText = drawn().height;
        QVERIFY(place("Build").isValid() && place("12 min").isValid());
        QVERIFY(place("").top() > firstLine && !place("Something was done.").isValid());
        look(Look::Line, true);
        QVERIFY(place("").top() > firstLine && place("1/3").top() > firstLine);
        QVERIFY(!place("Build").isValid() && !place("12 min").isValid());
        QVERIFY(place("Something was done.").isValid());
        const int usual = place("").width();
        look(Look::Line, true, true);
        QVERIFY(place("").width() > usual);
        QCOMPARE(place("").width(), 400);

        // In the first line, with the text on a line under the title in place of the summary.
        look(Look::Numbers, false);
        QVERIFY(place("").isValid() && place("").top() < firstLine);
        QVERIFY(place("1/3").top() < firstLine);
        QVERIFY(place("Build").top() > firstLine);
        QCOMPARE(place("12 min").center().y(), place("Build").center().y());
        QVERIFY(!place("Something was done.").isValid());
        QCOMPARE(drawn().height, withText);
        look(Look::Numbers, true);
        QVERIFY(place("").top() < firstLine && !place("Build").isValid());
        QVERIFY(place("Something was done.").isValid());

        // A narrow list has all of it on one line.
        look(Look::Numbers, false);
        width = 500;
        QVERIFY(place("").top() > firstLine);
        QCOMPARE(place("Build").center().y(), place("1/3").center().y());

        // A report with a text alone has nothing in the column, and what the time waits for is by
        // the text.
        width = 1000;
        session.tasks.clear();
        session.progress.emplace().now = "Accounts page";
        session.progressAt = live->now();
        QVERIFY(place("Accounts page").top() > firstLine);
        session.progress->percent = 40;
        session.progress->etaSeconds = 45 * 60;
        session.progress->after = "the review";
        QVERIFY(place("40%").isValid() && place("40%").top() < firstLine);
        QCOMPARE(place("after the review").center().y(), place("Accounts page").center().y());
        QVERIFY(place("after the review").right() < place("Accounts page").left());
        look(Look::Numbers, true);
        QVERIFY(!place("Accounts page").isValid() && !place("after the review").isValid());
    }

    // Without its text the progress is in a column of the first line, for all rows at one place.
    void progressInAColumn()
    {
        using Status = Task::Status;
        using Look = SessionLook::Progress;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.tasks = {{"Look", Status::Completed, {}},
                         {"Build", Status::InProgress, live->now() - std::chrono::minutes(12)},
                         {"Try", Status::Pending, {}}};
        session.tasksAt = live->now();
        Session other = live->data().find(one->key())->session;
        other.state = SessionState::Idle;
        other.needs.reset();
        other.tasks = {{"Look", Status::Completed, {}}, {"Build", Status::Pending, {}}};
        other.tasksAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        int width = 1000;
        const auto drawn = [&](const QString &title) {
            live->data().put(session);
            live->data().put(other);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), title), width, width, style);
        };
        const auto partOf = [&](const QString &title, const auto &is) {
            for (const RowPart &part : drawn(title).parts) {
                if (is(part))
                    return part;
            }
            return RowPart();
        };
        const auto bar = [&](const QString &title) {
            return partOf(title,
                          [](const RowPart &part) { return part.kind == RowPart::Kind::Steps; });
        };
        const auto text = [&](const QString &title, const QString &of) {
            return partOf(title, [&](const RowPart &part) { return part.text == of; });
        };
        for (const auto pills : {SessionLook::Pills::Right, SessionLook::Pills::Left}) {
            for (const auto title : {SessionLook::Title::Beside, SessionLook::Title::Below}) {
                const auto look = [&](bool isWide) {
                    useLook(live->data(), {.title = title,
                                           .pills = pills,
                                           .progress = Look::Numbers,
                                           .progressWithoutText = true,
                                           .wideBars = isWide,
                                           .branches = SessionLook::Branches::Hidden,
                                           .summary = false});
                };
                width = 1000;
                look(false);
                const QRect usual = bar("Second").rect;
                QCOMPARE(usual.width(), 100);
                QCOMPARE(usual.center().y(), text("Second", "1/3").rect.center().y());
                QVERIFY(usual.top() < style.lineHeight());
                QVERIFY(text("Second", "1/3").rect.left() > usual.right());
                // One that stopped has its bar there too, and no count beside its title.
                QCOMPARE(bar("First").rect, usual);
                QCOMPARE(text("First", "1/2").rect.left(), text("Second", "1/3").rect.left());
                QCOMPARE(text("First", "1/2").kind, RowPart::Kind::Text);
                QVERIFY2(bar("First").toolTip.contains("It stopped before its list was done"),
                         qPrintable(bar("First").toolTip));
                QVERIFY(!bar("First").isBusy);

                look(true);
                width = 1400;
                QCOMPARE(bar("Second").rect.width(), 200);
                QCOMPARE(bar("First").rect, bar("Second").rect);
                // Where room is short, they give way, but not to nothing. Beside a title there is a
                // column only in a list that leaves it some room.
                const bool isBeside = title == SessionLook::Title::Beside;
                if (isBeside) {
                    width = 900;
                    QVERIFY(bar("Second").rect.top() > style.lineHeight());
                    QCOMPARE(text("First", "1/2").kind, RowPart::Kind::Badge);
                }
                width = isBeside ? 970 : 600;
                QVERIFY(bar("Second").rect.width() >= 56);
                QCOMPARE(bar("First").rect, bar("Second").rect);
                for (const char *row : {"First", "Second"}) {
                    const std::vector<RowPart> parts = drawn(row).parts;
                    for (size_t i = 0; i < parts.size(); ++i) {
                        QVERIFY(parts[i].rect.right() < width);
                        for (size_t k = i + 1; k < parts.size(); ++k)
                            QVERIFY(!parts[i].rect.intersects(parts[k].rect));
                    }
                }

                // A narrow list has them on a line, and the count of the other by its title.
                width = 500;
                QVERIFY(bar("Second").rect.top() > style.lineHeight());
                QCOMPARE(bar("First").rect, QRect());
                QCOMPARE(text("First", "1/2").kind, RowPart::Kind::Badge);
            }
        }

        // A title that is too long for any bar is cut for a ring, and never moves the progress.
        width = 970;
        useLook(live->data(),
                {.title = SessionLook::Title::Beside, .progress = Look::Numbers, .summary = false});
        session.title = QString(200, u'x');
        const auto titleWidth = [&] { return text(session.title, session.title).rect.width(); };
        const int beside = titleWidth();
        QVERIFY(beside > 0);
        QVERIFY(std::ranges::any_of(drawn(session.title).parts, [&](const RowPart &part) {
            return part.kind == RowPart::Kind::Ring && part.rect.top() < style.lineHeight();
        }));
        session.tasks.clear();
        other.tasks.clear();
        QVERIFY(titleWidth() > beside);
        QCOMPARE(bar("First").rect, QRect());
    }

    // The checks of a pull request or a tag go on whatever the session does, so the gray bar of one
    // that stopped has their time where nothing better is known.
    void checksLeftInTheColumn()
    {
        using Status = Task::Status;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Background;
        session.background = true;
        session.tasks = {{"Follow", Status::InProgress, live->now()},
                         {"Confirm", Status::Pending, {}}};
        session.tasksAt = live->now();
        PullStatus pull;
        pull.url = "https://github.com/owner/project/pull/7";
        pull.number = 7;
        pull.state = "open";
        Checks &checks = pull.checks.emplace();
        checks.state = "running";
        checks.total = checks.running = 1;
        // Half a minute more, as the time left is rounded down and the window's clock goes on.
        checks.etaSeconds = 30 * 60 + 30;
        pull.polledAt = live->now() - std::chrono::minutes(2);
        RepoStatus &repo = session.forge.emplaceBack();
        repo.repo = "github.com/owner/project";
        repo.pulls = {pull};
        useLook(live->data(), {.progress = SessionLook::Progress::Numbers,
                               .progressWithoutText = true,
                               .branches = SessionLook::Branches::Hidden,
                               .summary = false});
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto text = [&](const QString &of) -> std::optional<RowPart> {
            live->data().put(session);
            QCoreApplication::processEvents();
            constexpr int width = 1200;
            for (const RowPart &part :
                 delegate->arrange(indexOf(list(), "Second"), width, width, style).parts) {
                if (part.text == of)
                    return part;
            }
            return std::nullopt;
        };
        const QString why = "At least 28 min left: its checks still run.";

        // Only the bar and the count are gray, as they say where the session stopped.
        const auto beside = text(">28 min");
        QVERIFY(beside);
        QCOMPARE(beside->look, Look::SmallStrong);
        QVERIFY2(beside->toolTip.startsWith("It stopped before its list was done:") &&
                     beside->toolTip.endsWith(why),
                 qPrintable(beside->toolTip));
        QCOMPARE(text("0/2")->look, Look::SmallFaint);

        // Without a list the checks themselves are what goes on.
        const QList<Task> tasks = std::exchange(session.tasks, {});
        const auto alone = text(">28 min");
        QVERIFY(alone);
        QCOMPARE(alone->look, Look::SmallStrong);
        QVERIFY2(alone->toolTip.startsWith("CI: 0 of 1 jobs done"), qPrintable(alone->toolTip));
        QCOMPARE(text("0/1")->look, Look::SmallDim);
        session.state = SessionState::Ended;
        QVERIFY(!text(">28 min"));
        session.state = SessionState::Background;
        session.tasks = tasks;

        // The session's own word is better.
        session.progress = Progress{.percent = 40, .etaSeconds = 45 * 60};
        session.progressAt = live->now();
        QVERIFY(text("~45 min") && !text(">28 min"));
        session.progress.reset();

        // Nothing follows once it ended, or once no check runs.
        session.state = SessionState::Ended;
        QVERIFY(!text(">28 min"));
        session.state = SessionState::Background;
        QVERIFY(text(">28 min"));
        Checks &done = *session.forge.first().pulls.first().checks;
        done.running = 0;
        done.passed = 1;
        QVERIFY(text("0/2") && !text(">28 min"));

        // Those of a tag count as well, as in a release after its pull request was merged.
        TagStatus tag;
        tag.name = "v1.0.0";
        tag.sha = QString(40, u'a');
        tag.checks = pull.checks;
        tag.polledAt = pull.polledAt;
        session.forge.first().pulls.first().state = "merged";
        session.forge.first().tags = {tag};
        const auto ofTag = text(">28 min");
        QVERIFY(ofTag);
        QVERIFY2(ofTag->toolTip.endsWith(why), qPrintable(ofTag->toolTip));
    }

    // A session with neither a list nor a report has the jobs of its checks there, one piece each.
    void barOfJobsInTheColumn()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Finished;
        session.tasks.clear();
        session.progress.reset();
        TagStatus tag;
        tag.name = "v1.0.0";
        tag.sha = QString(40, u'a');
        tag.polledAt = live->now();
        Checks &checks = tag.checks.emplace();
        checks.state = "running";
        checks.total = 5;
        checks.passed = checks.failed = checks.queued = 1;
        checks.running = 2;
        // Far from the next percent, as the window's clock goes on.
        const Time began = live->now() - std::chrono::minutes(505);
        checks.jobs = {{.name = "lint", .state = "passed"},
                       {.name = "docs", .state = "failed"},
                       {.name = "windows",
                        .state = "running",
                        .startedAt = began,
                        .tookSeconds = 1000 * 60,
                        .stepsDone = 2,
                        .steps = 20,
                        .step = "Build"},
                       {.name = "linux", .state = "running", .stepsDone = 5, .steps = 20},
                       {.name = "package", .state = "queued"}};
        RepoStatus &repo = session.forge.emplaceBack();
        repo.repo = "github.com/owner/project";
        repo.tags = {tag};
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const auto arranged = [&](int width) {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), width, width, style);
        };
        const auto barIn = [](const RowDrawing &drawing, RowPart::Kind kind) {
            const auto bar = std::ranges::find(drawing.parts, kind, &RowPart::kind);
            return bar == drawing.parts.end() ? std::nullopt : std::optional(*bar);
        };
        const auto hasText = [](const RowDrawing &drawing, const QString &text) {
            return std::ranges::find(drawing.parts, text, &RowPart::text) != drawing.parts.end();
        };
        for (const bool withoutText : {true, false}) {
            useLook(live->data(), {.progress = withoutText ? SessionLook::Progress::Numbers
                                                           : SessionLook::Progress::Line,
                                   .progressWithoutText = withoutText,
                                   .branches = SessionLook::Branches::Hidden,
                                   .pulls = SessionLook::Pulls::Hidden,
                                   .summary = false});
            const RowDrawing drawing = arranged(1200);
            const auto bar = barIn(drawing, RowPart::Kind::Steps);
            QVERIFY(bar);
            QCOMPARE(bar->segments.size(), size_t(5));
            QCOMPARE(bar->segments[0].first, rowcolors::busy);
            QCOMPARE(bar->segments[1].first, rowcolors::bad);
            QCOMPARE(bar->segments[2].first.rgb(), rowcolors::attention.rgb());
            QVERIFY(bar->segments[2].first.alphaF() < 1);
            QCOMPARE(bar->fill, rowcolors::attention);
            QCOMPARE(bar->fills, (std::vector<qreal>{0, 0, 0.5, 0.25, 0}));
            // It moves though the session rests, as the checks go on.
            QVERIFY(bar->isBusy);
            QVERIFY(hasText(drawing, "2/5"));
            QVERIFY2(bar->toolTip.contains("Build, step 3 of 20") &&
                         bar->toolTip.contains("linux: step 6 of 20"),
                     qPrintable(bar->toolTip));
        }

        // Many are one bar, or have a piece for each stage.
        Checks &many = *session.forge.first().tags.first().checks;
        many.jobs.clear();
        many.passed = 10;
        many.total = 14;
        QVERIFY(!barIn(arranged(1200), RowPart::Kind::Steps));
        QCOMPARE(barIn(arranged(1200), RowPart::Kind::Meter)->share, 0.78);
        many.stages = {{.name = "build", .state = "passed"},
                       {.name = "test", .state = "running", .stepsDone = 2, .steps = 4}};
        const auto stages = barIn(arranged(1200), RowPart::Kind::Steps);
        QVERIFY(stages);
        QCOMPARE(stages->fills, (std::vector<qreal>{0, 0.5}));
        QVERIFY2(stages->toolTip.contains("test: 2 of 4 jobs done"), qPrintable(stages->toolTip));

        // Once all are done there is none.
        many.running = many.queued = 0;
        QVERIFY(!barIn(arranged(1200), RowPart::Kind::Steps));
    }

    // The bars of that column get shorter before a title is cut, and then only the row with the
    // long title has a ring in place of its bar.
    void titlesBeforeBars()
    {
        using Status = Task::Status;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.tasks = {{"Look", Status::Completed, {}}, {"Build", Status::InProgress, {}}};
        session.tasksAt = live->now();
        Session other = live->data().find(one->key())->session;
        other.state = SessionState::Working;
        other.needs.reset();
        other.tasks = session.tasks;
        other.tasksAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        constexpr int width = 1200;
        const auto drawn = [&](const QString &title) {
            live->data().put(session);
            live->data().put(other);
            QCoreApplication::processEvents();
            const QModelIndex index = indexOf(list(), title);
            const RowDrawing drawing = delegate->arrange(index, width, width, style);
            // The view asks for the height by itself.
            [&] { QCOMPARE(delegate->heightOf(index, width, style), drawing.height); }();
            return drawing;
        };
        const auto bar = [&](const QString &title) {
            for (const RowPart &part : drawn(title).parts) {
                if (part.kind == RowPart::Kind::Steps)
                    return part.rect;
            }
            return QRect();
        };
        const auto ring = [&](const QString &title) -> std::optional<RowPart> {
            for (const RowPart &part : drawn(title).parts) {
                if (part.kind == RowPart::Kind::Ring)
                    return part;
            }
            return std::nullopt;
        };
        const auto widthOf = [&](const QString &title) {
            for (const RowPart &part : drawn(title).parts) {
                if (part.text == title)
                    return part.rect.width();
            }
            return 0;
        };
        const auto isCut = [&](const QString &title) {
            return widthOf(title) < style.width(title, Look::Bold);
        };

        for (const auto pills : {SessionLook::Pills::Right, SessionLook::Pills::Left}) {
            SessionLook look{.title = SessionLook::Title::Beside,
                             .pills = pills,
                             .progress = SessionLook::Progress::Numbers,
                             .progressWithoutText = true,
                             .wideBars = true,
                             .branches = SessionLook::Branches::Hidden,
                             .context = SessionLook::Context::Hidden,
                             .summary = false};
            useLook(live->data(), look);
            session.title = "Second";
            const int longest = bar("Second").width();
            QVERIFY(longest > 100);

            // One letter more each time.
            const int height = drawn("First").height;
            int shortest = longest;
            while (!ring(session.title)) {
                QVERIFY(!isCut(session.title));
                const QRect own = bar(session.title);
                QVERIFY(own.width() >= 56 && own.width() <= shortest);
                QCOMPARE(bar("First"), own);
                shortest = own.width();
                session.title += u'x';
                QVERIFY(session.title.size() < 300);
            }
            QVERIFY(shortest < 70);
            // Only that one has a ring, right before its numbers, and the others have the room.
            QCOMPARE(bar(session.title), QRect());
            QVERIFY(!isCut(session.title));
            QCOMPARE(ring(session.title)->share, 0.5);
            QCOMPARE(bar("First").width(), longest);
            QVERIFY(!ring("First"));
            QCOMPARE(ring(session.title)->rect.right(), bar("First").right());
            // A title that is longer still is cut, and never makes the row higher.
            for (int i = 0; i < 120; ++i) {
                session.title += u'x';
                QCOMPARE(drawn(session.title).height, height);
            }
            QVERIFY(isCut(session.title));
            QVERIFY(ring(session.title)->rect.top() < style.lineHeight());
            QCOMPARE(bar("First").width(), longest);
            // Where every title is as long, all have rings.
            const QString first = std::exchange(other.title, session.title + u'y');
            QVERIFY(ring(session.title) && ring(other.title));
            other.title = first;

            // A row with nothing in the column has its room for the title.
            const int cutTo = widthOf(session.title);
            const QList<Task> tasks = std::exchange(session.tasks, {});
            QCOMPARE(bar("First").width(), longest);
            QVERIFY(!ring(session.title));
            QVERIFY(widthOf(session.title) > cutTo);
            session.tasks = tasks;
        }
    }

    // The percentage, the count and the time left are each at one place in all rows, also where a
    // row lacks one of them, until a title needs the room.
    void numbersOfTheProgressLineUp()
    {
        using Status = Task::Status;
        start();
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::Working;
        session.lastPromptAt = live->now() - std::chrono::hours(1);
        session.tasks = {{"Look", Status::Completed, {}}, {"Build", Status::InProgress, {}}};
        session.tasksAt = live->now();
        session.progress.emplace().percent = 97;
        session.progress->isGuess = true;
        session.progress->etaSeconds = 52 * 60;
        session.progressAt = live->now();
        Session other = live->data().find(one->key())->session;
        other.state = SessionState::Working;
        other.needs.reset();
        other.lastPromptAt = session.lastPromptAt;
        other.tasks = {{"Look", Status::InProgress, {}},
                       {"Build", Status::Pending, {}},
                       {"Try", Status::Pending, {}}};
        other.tasksAt = live->now();
        // Longer than that of the other row, so that the places need more room than the numbers of
        // either row, also with a font whose digits are all as wide.
        other.progress.emplace().etaSeconds = 85 * 60;
        other.progressAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        int width = 1200;
        const auto drawn = [&](const QString &title) {
            live->data().put(session);
            live->data().put(other);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), title), width, width, style);
        };
        const auto place = [&](const QString &title, const QString &text) {
            for (const RowPart &part : drawn(title).parts) {
                if (part.text == text)
                    return part.rect;
            }
            return QRect();
        };
        const auto hasRing = [&](const QString &title) {
            return std::ranges::any_of(drawn(title).parts, [](const RowPart &part) {
                return part.kind == RowPart::Kind::Ring;
            });
        };
        const auto areApart = [&] {
            return place("First", "0/3").left() == place(session.title, "1/2").left() &&
                   place("First", "~1 h 25 min").left() == place(session.title, "~52 min").left();
        };
        useLook(live->data(), {.title = SessionLook::Title::Beside,
                               .progress = SessionLook::Progress::Numbers,
                               .progressWithoutText = true,
                               .branches = SessionLook::Branches::Hidden,
                               .context = SessionLook::Context::Hidden,
                               .summary = false});

        QVERIFY(place("Second", "~97%").isValid() && place("First", "0/3").isValid());
        QVERIFY(place("First", "~1 h 25 min").isValid());
        QVERIFY(areApart());
        QVERIFY(place("First", "0/3").left() > place("Second", "~97%").right());
        const int height = drawn("First").height;

        // They give up their places before a row has a ring for its bar or a cut title.
        while (areApart()) {
            QVERIFY(!hasRing(session.title));
            QCOMPARE(place(session.title, session.title).width(),
                     style.width(session.title, Look::Bold));
            session.title += u'x';
            QVERIFY(session.title.size() < 300);
        }
        QVERIFY(!hasRing(session.title));
        QCOMPARE(drawn(session.title).height, height);
        QCOMPARE(drawn("First").height, height);
        QVERIFY(place("First", "0/3").isValid() && place("First", "~1 h 25 min").isValid());

        // The same on a line of their own, until the list is too narrow.
        session.title = "Second";
        width = 500;
        QVERIFY(place("First", "0/3").top() > style.lineHeight());
        QVERIFY(areApart());
        const int narrow = drawn("First").height;
        while (areApart()) {
            QVERIFY(place("Second", "~52 min").right() < width);
            --width;
            QVERIFY(width > 100);
        }
        QVERIFY(place("Second", "~52 min").isValid() && place("First", "~1 h 25 min").isValid());
        QCOMPARE(drawn("First").height, narrow);
    }

    // A list can leave out the repositories and branches, so that a session can be one line.
    void hidingRepositories()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.lastPromptAt = live->now() - std::chrono::minutes(5);
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "feature-branch";
        repo.touchedAt = live->now();
        session.repos = {repo};
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto arranged = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), 800, 800,
                                     delegate->styleOf(*list()));
        };
        const auto shows = [](const RowDrawing &drawing, const QString &text) {
            return std::ranges::any_of(
                drawing.parts, [&](const RowPart &part) { return part.text.contains(text); });
        };
        const RowDrawing with = arranged();
        QVERIFY(shows(with, "feature-branch"));

        useLook(live->data(),
                {.branches = SessionLook::Branches::Hidden, .pulls = SessionLook::Pulls::Hidden});
        const RowDrawing without = arranged();
        QVERIFY(!shows(without, "feature-branch"));
        QVERIFY(without.height < with.height);
        QCOMPARE(delegate->heightOf(indexOf(list(), "Second"), 800, delegate->styleOf(*list())),
                 without.height);

        // Folded for every list, on top of the layout, which stays.
        useLook(live->data(), {});
        QCOMPARE(arranged().height, with.height);
        const QJsonObject settings = panel->settings();
        live->data().setFoldsBranches(true);
        const RowDrawing folded = arranged();
        QVERIFY(!shows(folded, "feature-branch"));
        QCOMPARE(folded.height, without.height);
        QCOMPARE(live->data().layouts().set().standard().look, SessionLook());
        QCOMPARE(panel->settings(), settings);
        live->data().setFoldsBranches(false);
        QVERIFY(shows(arranged(), "feature-branch"));
    }

    // The summaries are folded in every list, on top of the layout, which stays.
    void foldingSummaries()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto arranged = [&] {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), 800, 800,
                                     delegate->styleOf(*list()));
        };
        const auto shows = [](const RowDrawing &drawing, const QString &text) {
            return std::ranges::any_of(
                drawing.parts, [&](const RowPart &part) { return part.text.contains(text); });
        };
        const RowDrawing with = arranged();
        QVERIFY(shows(with, "Something was done."));

        const QJsonObject settings = panel->settings();
        live->data().setFoldsSummaries(true);
        const RowDrawing folded = arranged();
        QVERIFY(!shows(folded, "Something was done."));
        QVERIFY(folded.height < with.height);
        QCOMPARE(delegate->heightOf(indexOf(list(), "Second"), 800, delegate->styleOf(*list())),
                 folded.height);
        QCOMPARE(live->data().layouts().set().standard().look, SessionLook());
        QCOMPARE(panel->settings(), settings);

        live->data().setFoldsSummaries(false);
        QCOMPARE(arranged().height, with.height);
    }

    // What each line below the title is about can be told from its icon, and the icons are in one
    // column.
    void iconsOfLines()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.lastPromptAt = live->now() - std::chrono::minutes(5);
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        session.tasks = {{"Build", Task::Status::InProgress, live->now()}};
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "feature-branch";
        repo.touchedAt = live->now();
        session.repos = {repo};
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto iconsAt = [&](int width) {
            live->data().put(session);
            QCoreApplication::processEvents();
            std::vector<RowPart> icons;
            for (const RowPart &part :
                 delegate
                     ->arrange(indexOf(list(), "Second"), width, width, delegate->styleOf(*list()))
                     .parts) {
                if (part.kind == RowPart::Kind::Icon)
                    icons.push_back(part);
            }
            return icons;
        };
        for (const int width : {800, 400}) {
            session.state = SessionState::Working;
            const std::vector<RowPart> atWork = iconsAt(width);
            QCOMPARE(atWork.size(), size_t(2));
            QCOMPARE(atWork[0].icon, icons::Icon::Tasks); // the state's dot is the only one
            QCOMPARE(atWork[1].icon, icons::Icon::Branch);
            QCOMPARE(atWork[1].rect.left(), atWork[0].rect.left());

            session.state = SessionState::Finished;
            const std::vector<RowPart> after = iconsAt(width);
            QCOMPARE(after.size(), size_t(2));
            QCOMPARE(after[0].icon, icons::Icon::Summary);
            QCOMPARE(after[1].icon, icons::Icon::Branch);
            QCOMPARE(after[1].rect.left(), after[0].rect.left());
        }
        // Each stands before its text.
        const std::vector<RowPart> parts =
            delegate->arrange(indexOf(list(), "Second"), 800, 800, delegate->styleOf(*list()))
                .parts;
        const auto name = std::ranges::find_if(
            parts, [](const RowPart &part) { return part.text.contains("feature-branch"); });
        QVERIFY(name != parts.end() && name != parts.begin());
        QCOMPARE(std::prev(name)->icon, icons::Icon::Branch);
        QVERIFY(name->rect.left() > std::prev(name)->rect.right());
    }

    // Without the repositories, the pull requests and checks are in the lines that are there
    // anyway.
    void pullsWithoutRepositories()
    {
        start();
        Session session = live->data().find(two->key())->session;
        session.lastPromptAt = live->now() - std::chrono::minutes(5);
        Repo repo;
        repo.dir = ".";
        repo.repo = "github.com/example/shop";
        repo.branch = "feature-branch";
        repo.touchedAt = live->now();
        session.repos = {repo};
        session.pulls.clear();
        const auto pull = [](int number, const QString &state) {
            PullStatus pull;
            pull.number = number;
            pull.url = QStringLiteral("https://github.com/example/shop/pull/%1").arg(number);
            pull.state = state;
            return pull;
        };
        Checks running;
        running.total = 2;
        running.passed = 1;
        running.running = 1;
        RepoStatus status;
        status.dir = ".";
        status.repo = repo.repo;
        status.pulls = {pull(6, "merged"), pull(7, "open"), pull(8, "merged")};
        status.pulls[1].checks = running;
        session.forge = {status};

        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto arranged = [&](int width) {
            live->data().put(session);
            QCoreApplication::processEvents();
            return delegate->arrange(indexOf(list(), "Second"), width, width,
                                     delegate->styleOf(*list()));
        };
        const auto partOf = [](const RowDrawing &drawing, const QString &text) {
            const auto found = std::ranges::find_if(
                drawing.parts, [&](const RowPart &part) { return part.text.contains(text); });
            return found == drawing.parts.end() ? RowPart() : *found;
        };
        const auto bars = [](const RowDrawing &drawing) {
            return std::ranges::count(drawing.parts, RowPart::Kind::Segments, &RowPart::kind);
        };
        const RowDrawing with = arranged(1000);
        QVERIFY(partOf(with, "#7").rect.top() > partOf(with, "Second").rect.bottom());

        useLook(live->data(), onOneLine({.branches = SessionLook::Branches::Hidden}));
        for (const int width : {1000, 500}) {
            const RowDrawing beside = arranged(width);
            QVERIFY(partOf(beside, "feature-branch").text.isEmpty());
            const RowPart chip = partOf(beside, "#7");
            QCOMPARE(chip.link, QUrl(status.pulls[1].url));
            QCOMPARE(bars(beside), 1);
            // Those that are over are only counted.
            QVERIFY(partOf(beside, "#6").text.isEmpty());
            QVERIFY(partOf(beside, "+2").toolTip.contains("#8"));
            QCOMPARE(partOf(beside, "Second").text, QStringLiteral("Second"));
            QCOMPARE(chip.rect.top() > partOf(beside, "Second").rect.bottom(), width < 600);
        }
        QVERIFY(arranged(1000).height < with.height);

        // One that is over shows when there is nothing else.
        session.forge[0].pulls = {pull(6, "merged")};
        QCOMPARE(partOf(arranged(1000), "#6").color, rowcolors::merged);

        // That chip says that the work is merged. A badge says it where there is none.
        session.state = SessionState::Finished;
        session.status = {SessionStatus::Kind::Finished};
        session.work =
            WorkStatus{WorkStatus::Kind::Merged, {}, session.forge[0].pulls[0].url, {}, true};
        const auto mergedBadges = [&arranged](int width) {
            return std::ranges::count(arranged(width).parts, QStringLiteral("merged"),
                                      &RowPart::text);
        };
        for (const int width : {1000, 500})
            QCOMPARE(mergedBadges(width), 0);
        // None says that one is ready, so the badge does there too.
        const Session merged = session;
        session.forge[0].pulls = {pull(7, "open")};
        session.work->kind = WorkStatus::Kind::ReadyToMerge;
        for (const int width : {1000, 500})
            QVERIFY(!partOf(arranged(width), "ready to merge").text.isEmpty());
        session = merged;
        useLook(live->data(),
                {.branches = SessionLook::Branches::Hidden, .pulls = SessionLook::Pulls::Hidden});
        for (const int width : {1000, 500})
            QCOMPARE(mergedBadges(width), 1);
        session.work.reset();
        QCOMPARE(mergedBadges(1000), 0);
        useLook(live->data(), {.branches = SessionLook::Branches::Hidden});

        // A branch without one has its checks while they run, and when they failed.
        session.forge[0].pulls.clear();
        CommitStatus commit;
        commit.sha = QString(40, u'a');
        commit.checks = running;
        session.forge[0].commit = commit;
        QCOMPARE(bars(arranged(1000)), 1);
        session.forge[0].commit->checks->running = 0;
        session.forge[0].commit->checks->passed = 2;
        QCOMPARE(bars(arranged(1000)), 0);

        // And the other way round: the repositories alone.
        session.forge[0].pulls = {pull(7, "open")};
        useLook(live->data(),
                {.branches = SessionLook::Branches::Hidden, .pulls = SessionLook::Pulls::Hidden});
        QVERIFY(partOf(arranged(1000), "#7").text.isEmpty());
        useLook(live->data(), {.pulls = SessionLook::Pulls::Hidden});
        const RowDrawing places = arranged(1000);
        QVERIFY(partOf(places, "#7").text.isEmpty());
        QVERIFY(!partOf(places, "feature-branch").text.isEmpty());
        QCOMPARE(delegate->heightOf(indexOf(list(), "Second"), 1000, delegate->styleOf(*list())),
                 places.height);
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
        const auto active = [&] { return SessionParts::repoLines(session, Repos::Active, now); };

        session.repos = {repo(".", shop, now, true), repo("shop", shop, now, false)};
        QCOMPARE(active(), 1);
        QCOMPARE(SessionParts::repoLines(session, Repos::All, now), 2);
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
        for (int at = 120; at < 1680; at += 20) {
            const bool isBelow = at >= 900; // the same widths again, with the titles below
            const int width = isBelow ? at - 780 : at;
            useLook(live->data(),
                    {.title = isBelow ? SessionLook::Title::Below : SessionLook::Title::Beside});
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

    // The height of a row is that of its lines, and each of them has something in it, for every
    // choice of a layout.
    void heightsOfTheLines()
    {
        start({{"group", QJsonArray()}});
        Session session = live->data().find(two->key())->session;
        session.state = SessionState::NeedsInput;
        session.needs.emplace().message = "Which of the two?";
        session.summary = "Something was done.";
        session.summarySource = SummarySource::Manual;
        session.summaryAt = live->now();
        session.progress.emplace().percent = 40;
        session.progress->now = "Accounts page";
        session.progressAt = live->now();
        session.tokens = Tokens{};
        session.tokens->context = 180000;
        session.tokens->window = 200000;
        session.times.worked = 25 * 60;
        session.category = {1, "Errands", "#3366cc", SessionCategory::Source::Manual};
        PullStatus pull;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.number = 7;
        pull.state = "open";
        pull.polledAt = live->now();
        RepoStatus status;
        status.repo = "github.com/example/shop";
        status.pulls = {pull};
        session.forge = {status, status};
        live->data().put(session);
        QCoreApplication::processEvents();

        using Status = SessionLook::Status;
        using Field = SessionLook::Field;
        const SessionLook hidden{.status = Status::Symbol,
                                 .title = SessionLook::Title::Below,
                                 .project = Field::Hidden,
                                 .account = Field::Hidden,
                                 .agent = Field::Hidden,
                                 .machine = Field::Hidden,
                                 .progress = SessionLook::Progress::Hidden,
                                 .branches = SessionLook::Branches::Hidden,
                                 .pulls = SessionLook::Pulls::Hidden,
                                 .context = SessionLook::Context::Hidden,
                                 .summary = false,
                                 .lastActivity = false,
                                 .workingTime = false};
        std::vector<SessionLook> looks{{}, hidden};
        // Each choice apart, on both.
        const auto change = [&looks, &hidden](auto choice, auto... others) {
            for (const auto value : {SessionLook().*choice, hidden.*choice, others...}) {
                for (SessionLook look : {SessionLook(), hidden}) {
                    look.*choice = value;
                    looks.push_back(look);
                }
            }
        };
        change(&SessionLook::status, Status::Label);
        change(&SessionLook::title, SessionLook::Title::Beside);
        for (const auto field : {&SessionLook::project, &SessionLook::account, &SessionLook::agent,
                                 &SessionLook::machine})
            change(field, Field::Icon);
        change(&SessionLook::pills, SessionLook::Pills::Right);
        change(&SessionLook::progress, SessionLook::Progress::Numbers,
               SessionLook::Progress::Count);
        change(&SessionLook::progressWithoutText, true);
        for (const auto progress : {SessionLook::Progress::Numbers, SessionLook::Progress::Line})
            looks.push_back({.progress = progress, .progressWithoutText = true});
        change(&SessionLook::branches, SessionLook::Branches::UpTo1);
        change(&SessionLook::pulls, SessionLook::Pulls::ChecksUnlessPassed,
               SessionLook::Pulls::Problems, SessionLook::Pulls::Summary);
        change(&SessionLook::context, SessionLook::Context::From80);
        change(&SessionLook::summary);
        change(&SessionLook::lastActivity);
        change(&SessionLook::workingTime);
        const SessionLayoutSet builtIn;
        for (const SessionLayout &layout : builtIn.layouts())
            looks.push_back(layout.look);

        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const RowStyle &style = delegate->styleOf(*list());
        const QModelIndex index = indexOf(list(), "Second");
        const auto *model = qobject_cast<SessionListModel *>(list()->model());
        size_t least = 100;
        size_t most = 0;
        using Spacing = RowsLook::Spacing;
        const std::vector<Spacing> spaces{Spacing::Tight, Spacing::Medium, Spacing::Wide};
        for (size_t i = 0; i < looks.size(); ++i) {
            const SessionLook &look = looks[i];
            const RowsLook rows{.spacing = spaces[i % spaces.size()]};
            useLook(live->data(), look, rows);
            for (const int width : {1400, 700, 500, 300}) {
                const auto lines =
                    sessionlines::linesOf(*model->at(index), look,
                                          sessionlines::formOf(look, width), live->data().asOf());
                least = std::min(least, lines.size());
                most = std::max(most, lines.size());
                const RowDrawing drawing = delegate->arrange(index, width, width, style);
                QCOMPARE(delegate->heightOf(index, width, style), drawing.height);
                QCOMPARE(drawing.height, sessionlines::heightOf(lines, rows, style));
                int top = sessionlines::paddingOf(rows);
                size_t inLines = 0;
                for (const SessionLine &line : lines) {
                    const int bottom = top + sessionlines::heightOf(line, style);
                    const auto count = std::ranges::count_if(drawing.parts, [&](const auto &part) {
                        const int middle = part.rect.center().y();
                        return middle >= top && middle < bottom;
                    });
                    QVERIFY(count > 0);
                    inLines += size_t(count);
                    top = bottom;
                }
                QCOMPARE(inLines, drawing.parts.size());
            }
        }
        QCOMPARE(least, size_t(2)); // the question stays
        QCOMPARE(most, size_t(7));
        useLook(live->data(), {});
    }

    // All are as high as the highest one, whatever changes in it. Its branches and its question do
    // not count, and only the session that has them is higher.
    void equalHeights()
    {
        start({{"group", QJsonArray{"project"}}});
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        const auto heightOf = [&](const char *title) {
            QCoreApplication::processEvents();
            const int height = list()->visualRect(indexOf(list(), title)).height();
            const int drawn = delegate
                                  ->arrange(indexOf(list(), title), list()->viewport()->width(),
                                            list()->width(), delegate->styleOf(*list()))
                                  .height;
            return drawn == height ? height : -1;
        };
        const auto change = [&](const Script &of, const auto &how) {
            Session session = live->data().find(of.key())->session;
            how(session);
            live->data().put(session);
        };
        for (const Script *each : {&*one, &*two, &*three}) {
            change(*each, [](Session &session) {
                session.summary.clear();
                session.needs.reset();
                session.state = SessionState::Idle;
                session.repos.clear();
                session.pulls.clear();
                session.forge.clear();
            });
        }
        const int single = heightOf("First");
        const int heading = heightOf("shop");
        QVERIFY(single > 0);
        QCOMPARE(heightOf("Third"), single);

        change(*two, [](Session &session) { session.summary = "Moved the cart"; });
        const int high = heightOf("Second");
        QVERIFY(high > single);
        QCOMPARE(heightOf("First"), single);
        useLook(live->data(), {.equalHeights = true});
        for (const char *title : {"First", "Second", "Third"})
            QCOMPARE(heightOf(title), high);
        QCOMPARE(heightOf("shop"), heading);

        // They follow the highest one, also when it is another session that changes.
        change(*two, [](Session &session) { session.summary.clear(); });
        for (const char *title : {"First", "Second", "Third"})
            QCOMPARE(heightOf(title), single);
        change(*two, [](Session &session) { session.summary = "Moved the cart"; });
        QCOMPARE(heightOf("First"), high);
        QCOMPARE(heightOf("Third"), high);

        const auto addBranches = [](Session &session, int count) {
            for (int i = 0; i < count; ++i) {
                Repo repo;
                repo.dir = QString::number(i);
                repo.repo = QStringLiteral("github.com/example/shop%1").arg(i);
                repo.branch = QStringLiteral("feature-%1").arg(i);
                repo.touchedAt = currentTime();
                session.repos.append(repo);
            }
        };
        change(*one, [&](Session &session) { addBranches(session, 3); });
        QVERIFY(heightOf("First") > high);
        QCOMPARE(heightOf("Second"), high);
        QCOMPARE(heightOf("Third"), high);
        // One that has room for its branch is no higher than the others.
        change(*one, [&](Session &session) {
            session.repos.clear();
            addBranches(session, 1);
        });
        QCOMPARE(heightOf("First"), high);
        // A question makes only its own row higher, and only where it has no room.
        const auto ask = [](Session &session) {
            session.needs = Needs{};
            session.needs->reason = "question";
            session.needs->message = "Which one?";
            session.state = SessionState::NeedsInput;
        };
        change(*three, ask);
        QCOMPARE(heightOf("Third"), high);
        change(*two, [](Session &session) { session.summary.clear(); });
        QCOMPARE(heightOf("Third"), high);
        QCOMPARE(heightOf("Second"), single);
        change(*three, [](Session &session) {
            session.needs.reset();
            session.state = SessionState::Idle;
        });
        QCOMPARE(heightOf("Third"), single);
        change(*two, [](Session &session) { session.summary = "Moved the cart"; });
        // Only the lists whose layout says so have it.
        const QJsonObject settings = panel->settings();
        QJsonObject withFull = settings;
        withFull.insert("layout", "full");
        panel->setSettings(withFull);
        QCOMPARE(heightOf("Third"), single);
        panel->setSettings(settings);
        QCOMPARE(heightOf("Third"), high);
        useLook(live->data(), {});
        QCOMPARE(heightOf("Third"), single);
    }

    // Only the width changes, and with it the height of the rows. Nothing else makes this list lay
    // its rows out again, as the clock does in a panel.
    void newWidth()
    {
        FixedRows model;
        RowListView view(&model, new FoldingDelegate(&model));
        view.resize(500, 300);
        view.show();
        QVERIFY(waitForWindowExposed(&view));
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
};

QTEST_MAIN(SessionRowsTest)
#include "tst_sessionrows.moc"
