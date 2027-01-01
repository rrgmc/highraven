// What each choice of a session layout shows and hides in the rows of a list.
#include "InMemorySessionPanelFixture.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionParts.h"

#include <QJsonArray>

#include <algorithm>
#include <optional>
#include <utility>

using namespace highraven;
using namespace highraven::testing;

using Field = SessionLook::Field;
using Title = SessionLook::Title;
using ProjectPlace = SessionLook::ProjectPlace;
using ProgressShown = SessionLook::Progress;
using Branches = SessionLook::Branches;
using Pulls = SessionLook::Pulls;
using Context = SessionLook::Context;
using Spacing = RowsLook::Spacing;

namespace
{

constexpr int kWide = 1400;
constexpr int kNarrow = 500;

struct Trouble {
    QString review = {};
    QString mergeable = QStringLiteral("mergeable");
    int failed = 0;
    QString state = QStringLiteral("open");
};

} // namespace

class SessionChoicesTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private:
    void look(const SessionLook &look) { useLook(live->data(), look); }
    void put(const Session &session)
    {
        live->data().put(session);
        QCoreApplication::processEvents();
    }
    const RowDelegate *delegate() const
    {
        return qobject_cast<const RowDelegate *>(list()->itemDelegate());
    }
    const RowStyle &style() const { return delegate()->styleOf(*list()); }
    // The parts of a row, from the top and the left.
    std::vector<RowPart> parts(int width, const QString &title = QStringLiteral("Second")) const
    {
        const QModelIndex index = indexOf(list(), title);
        RowDrawing drawing = delegate()->arrange(index, width, width, style());
        if (drawing.height != delegate()->heightOf(index, width, style()))
            qFatal("the height is not that of the row");
        std::ranges::sort(drawing.parts, {}, [](const RowPart &part) {
            return std::pair(part.rect.center().y() / 8, part.rect.left());
        });
        return drawing.parts;
    }
    int heightAt(int width) const
    {
        return delegate()->heightOf(indexOf(list(), "Second"), width, style());
    }
    // The height of a row with a line for the title and so many under it.
    int heightOf(int others) const
    {
        return 8 + style().lineHeight() + others * style().smallLineHeight();
    }
    static std::optional<RowPart> partOf(const std::vector<RowPart> &parts, const QString &text)
    {
        const auto part = std::ranges::find(parts, text, &RowPart::text);
        return part == parts.end() ? std::nullopt : std::optional(*part);
    }
    static QStringList textsOf(const std::vector<RowPart> &parts)
    {
        QStringList texts;
        for (const RowPart &part : parts)
            texts << part.text;
        return texts;
    }
    static qsizetype countOf(const std::vector<RowPart> &parts, RowPart::Kind kind)
    {
        return std::ranges::count(parts, kind, &RowPart::kind);
    }
    // The names of its repositories, in the order of the lines.
    static QStringList namesOf(const std::vector<RowPart> &parts)
    {
        QStringList names;
        for (const RowPart &part : parts) {
            if (part.text.contains(QStringLiteral(" · ")))
                names << part.text.section(QStringLiteral(" · "), 0, 0);
        }
        return names;
    }
    // Those of the fields, with a star for one without its name.
    static QStringList pillsOf(const std::vector<RowPart> &parts)
    {
        QStringList pills;
        for (const RowPart &part : parts) {
            if (part.kind == RowPart::Kind::Pill)
                pills << part.toolTip.section(u':', 0, 0) + (part.text.isEmpty() ? "*" : "");
        }
        pills.sort();
        return pills;
    }

    // That worked in one repository for each, r1 and on, each with a pull request.
    Session withRepositories(const std::vector<Trouble> &troubles) const
    {
        Session session = this->session(*two);
        session.repos.clear();
        session.forge.clear();
        session.pulls.clear();
        session.state = SessionState::Working;
        session.lastPromptAt = live->now() - std::chrono::hours(1);
        for (size_t i = 0; i < troubles.size(); ++i) {
            const Trouble &trouble = troubles[i];
            const QString name = QStringLiteral("r%1").arg(i + 1);
            Repo repo;
            repo.dir = name;
            repo.repo = "github.com/example/" + name;
            repo.branch = "b";
            repo.touchedAt = live->now() - std::chrono::minutes(i + 1);
            session.repos.append(repo);
            PullStatus pull;
            pull.number = int(i) + 1;
            pull.url = QStringLiteral("https://github.com/example/%1/pull/%2").arg(name).arg(i + 1);
            pull.state = trouble.state;
            pull.review = trouble.review;
            pull.mergeable = trouble.mergeable;
            pull.polledAt = live->now();
            Checks checks;
            checks.passed = 4;
            checks.failed = trouble.failed;
            checks.total = 4 + trouble.failed;
            pull.checks = checks;
            RepoStatus status;
            status.repo = repo.repo;
            status.dir = name;
            status.pulls = {pull};
            session.forge.append(status);
        }
        return session;
    }

private slots:
    // With a limit, those with a problem come first, then the usual order. The last line counts
    // the others.
    void limitsTheRepositories()
    {
        start({{"group", QJsonArray()}});
        const Trouble well;
        put(withRepositories({well,
                              well,
                              {.mergeable = "conflicting"},
                              well,
                              {.failed = 1, .state = "merged"},
                              well,
                              {.failed = 1},
                              well,
                              {.review = "changes_requested"}}));
        look({});
        QCOMPARE(namesOf(parts(kWide)),
                 (QStringList{"r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8", "r9"}));
        for (const int width : {kWide, kNarrow}) {
            look({.branches = Branches::UpTo5});
            // One that is merged is no problem.
            QCOMPARE(namesOf(parts(width)), (QStringList{"r3", "r7", "r9", "r1", "r2"}));
            const auto others = partOf(parts(width), "+4 more");
            QVERIFY(others);
            QVERIFY(!others->color.isValid());
            QCOMPARE(others->toolTip.split(u'\n'),
                     (QStringList{"r4 · b", "r5 · b", "r6 · b", "r8 · b"}));

            // A problem that is not shown is said.
            look({.branches = Branches::UpTo1});
            const std::vector<RowPart> alone = parts(width);
            QCOMPARE(namesOf(alone), QStringList{"r3"});
            const auto more = std::ranges::find_if(
                alone, [](const RowPart &part) { return part.text.startsWith("+8"); });
            QVERIFY(more != alone.end());
            QCOMPARE(more->color, rowcolors::bad);
            if (width == kWide)
                QCOMPARE(more->text, "+8 more, 2 with a problem");
            QCOMPARE(more->toolTip.split(u'\n').first(3),
                     (QStringList{"r7 · b: #7 checks failing", "r9 · b: #9 changes requested",
                                  "r1 · b"}));

            for (const auto &[branches, count] :
                 {std::pair{Branches::UpTo2, 2}, std::pair{Branches::UpTo3, 3}}) {
                look({.branches = branches});
                QCOMPARE(namesOf(parts(width)).size(), count);
            }
            look({.branches = Branches::Hidden});
            QVERIFY(namesOf(parts(width)).isEmpty());
        }
        // No more than there are.
        put(withRepositories({well, well}));
        for (const Branches branches : {Branches::UpTo2, Branches::UpTo5}) {
            look({.branches = branches});
            QCOMPARE(namesOf(parts(kWide)).size(), 2);
            QVERIFY(textsOf(parts(kWide)).filter("more").isEmpty());
        }
    }

    // A session with many subagents has a branch for each. Those with nothing to say share a line
    // for their repository, and one with something to say keeps its own.
    void foldsQuietBranches()
    {
        start({{"group", QJsonArray()}});
        Session session = withRepositories({});
        const auto add = [&](const QString &name, const QString &branch, const QString &state) {
            Repo repo;
            repo.dir = name + u'-' + branch;
            repo.repo = "github.com/example/" + name;
            repo.branch = branch;
            repo.isWorktree = true;
            repo.touchedAt = live->now() - std::chrono::minutes(session.repos.size() + 1);
            session.repos.append(repo);
            RepoStatus status;
            status.dir = repo.dir;
            status.repo = repo.repo;
            status.status = state;
            session.forge.append(status);
        };
        const auto linesAt = [this](int width) {
            return textsOf(parts(width)).filter(QStringLiteral(" · "));
        };
        // One alone is as ever.
        add("shop", "a", "not_pushed");
        add("docs", "guide", "not_pushed");
        put(session);
        look(onOneLine());
        QCOMPARE(linesAt(kWide), (QStringList{"shop · a", "docs · guide"}));

        add("shop", "b", "not_pushed");
        add("shop", "c", "not_pushed");
        put(session);
        for (const int width : {kWide, kNarrow}) {
            QCOMPARE(linesAt(width), (QStringList{"shop · 3 branches", "docs · guide"}));
            const std::vector<RowPart> all = parts(width);
            QCOMPARE(textsOf(all).filter("not pushed"), (QStringList{"not pushed", "not pushed"}));
            const QStringList about = partOf(all, "shop · 3 branches")->toolTip.split(u'\n');
            QCOMPARE(about.first(4), (QStringList{"github.com/example/shop", "a: not pushed",
                                                  "b: not pushed", "c: not pushed"}));
        }
        QCOMPARE(heightAt(kWide), heightOf(2));

        // Not all are in the same state.
        session.forge.last().status.clear();
        put(session);
        QVERIFY(partOf(parts(kWide), "2 not pushed"));

        // Without what the forges say too, where the height is counted another way.
        const QList<RepoStatus> forge = std::exchange(session.forge, {});
        put(session);
        QCOMPARE(linesAt(kWide), (QStringList{"shop · 3 branches", "docs · guide"}));
        QCOMPARE(heightAt(kWide), heightOf(2));
        session.forge = forge;

        // The limit counts lines, and the rest is counted in branches.
        look({.branches = Branches::UpTo1});
        put(session);
        QCOMPARE(linesAt(kWide), QStringList{"shop · 3 branches"});
        QVERIFY(partOf(parts(kWide), "+1 more"));
        session.repos.move(1, 0);
        session.repos[0].changedAt = live->now();
        for (Repo &repo : session.repos)
            repo.changedAt =
                repo.repo.endsWith("docs") ? live->now() : live->now() - std::chrono::minutes(1);
        put(session);
        QCOMPARE(linesAt(kWide), QStringList{"docs · guide"});
        QCOMPARE(partOf(parts(kWide), "+3 more")->toolTip.split(u'\n'),
                 (QStringList{"shop · a", "shop · b", "shop · c"}));

        // One with a pull request has its own line, unless the look hides those.
        for (Repo &repo : session.repos)
            repo.changedAt = {};
        session.repos.move(1, 0);
        PullStatus pull;
        pull.number = 7;
        pull.url = "https://github.com/example/shop/pull/7";
        pull.state = "open";
        session.forge.first().status.clear();
        session.forge.first().pulls = {pull};
        put(session);
        look(onOneLine());
        QCOMPARE(linesAt(kWide),
                 (QStringList{"shop · a", "docs · guide", "shop · 2 more branches"}));
        QVERIFY(partOf(parts(kWide), "#7"));
        look({.pulls = Pulls::Hidden});
        QCOMPARE(linesAt(kWide), (QStringList{"shop · 3 branches", "docs · guide"}));

        // So has one whose checks show.
        session.forge.first().pulls.clear();
        CommitStatus commit;
        commit.sha = "a1";
        commit.checks = Checks{};
        commit.checks->total = commit.checks->passed = 2;
        session.forge.first().commit = commit;
        put(session);
        look(onOneLine());
        QCOMPARE(linesAt(kWide),
                 (QStringList{"shop · a", "docs · guide", "shop · 2 more branches"}));
        look({.pulls = Pulls::ChecksUnlessPassed});
        QCOMPARE(linesAt(kWide), (QStringList{"shop · 3 branches", "docs · guide"}));
    }

    // However narrow the list is, that line has its place, and hides nothing.
    void theCountHasAPlace()
    {
        start({{"group", QJsonArray()}});
        const Trouble bad{.review = "changes_requested", .mergeable = "conflicting", .failed = 1};
        put(withRepositories({bad, bad, bad}));
        look({.branches = Branches::UpTo1});
        for (int width = 200; width < kWide; width += 25) {
            int count = 0;
            const std::vector<RowPart> all = parts(width);
            for (const RowPart &part : all) {
                QVERIFY(part.rect.left() >= 0 && part.rect.right() < width);
                count += part.text.startsWith("+2") ? 1 : 0;
                for (const RowPart &other : all)
                    QVERIFY(&part == &other || !part.rect.intersects(other.rect));
            }
            QVERIFY2(count == 1, qPrintable(QString::number(width)));
        }
        const std::vector<RowPart> wide = parts(kWide);
        const auto more = partOf(wide, "+2 more, 2 with a problem");
        QVERIFY(more);
        QCOMPARE(more->toolTip.section(u'\n', 0, 0),
                 "r2 · b: #2 changes requested, conflict, checks failing");
    }

    // The user's complaint: such a session took eleven lines.
    void nineBranchesInTwoLines()
    {
        start({{"group", QJsonArray()}});
        const Trouble well;
        Session session = withRepositories(
            {well, well, well, well, well, well, well, well, {.mergeable = "conflicting"}});
        session.tasks = {{"Build all of it", Task::Status::InProgress, live->now()}};
        put(session);
        look(onOneLine());
        QCOMPARE(heightAt(kWide), heightOf(10));
        look(SessionLayoutSet().find("compact")->look);
        QCOMPARE(heightAt(kWide), heightOf(1));
        QVERIFY(partOf(parts(kWide), "9 open") && partOf(parts(kWide), "1 in conflict"));
        QVERIFY(partOf(parts(kWide), "0/1")); // how far it is
        QVERIFY(heightAt(kNarrow) <= heightOf(2));
        look(SessionLayoutSet().find("calm")->look);
        QVERIFY(heightAt(kWide) <= heightOf(1) + 6);
    }

    void pullRequestsWithAProblem()
    {
        start({{"group", QJsonArray()}});
        put(withRepositories({{}, {.mergeable = "conflicting"}, {.state = "merged"}}));
        for (const int width : {kWide, kNarrow}) {
            look({.pulls = Pulls::Problems});
            std::vector<RowPart> shown = parts(width);
            QCOMPARE(namesOf(shown), (QStringList{"r1", "r2", "r3"})); // it works in all of them
            QVERIFY(!partOf(shown, "#1") && partOf(shown, "#2") && !partOf(shown, "#3"));
            QVERIFY(partOf(shown, "conflict"));

            // Beside the title, when the repositories are hidden.
            look({.branches = Branches::Hidden, .pulls = Pulls::Problems});
            shown = parts(width);
            QVERIFY(!partOf(shown, "#1") && partOf(shown, "#2") && !partOf(shown, "#3"));

            look({.pulls = Pulls::Hidden});
            shown = parts(width);
            QCOMPARE(namesOf(shown), (QStringList{"r1", "r2", "r3"}));
            QVERIFY(textsOf(shown).filter("#").isEmpty());
        }

        // One in a repository that the session left keeps its line only while that shows.
        Session session = session_();
        session.repos.clear();
        for (RepoStatus &status : session.forge)
            status.dir.clear();
        put(session);
        look({.pulls = Pulls::Problems});
        QCOMPARE(countOf(parts(kWide), RowPart::Kind::Icon), 1);
        look({.pulls = Pulls::Hidden});
        QCOMPARE(countOf(parts(kWide), RowPart::Kind::Icon), 0);
    }

    // All of them in one line, with one bar for the checks of the open ones.
    void pullRequestsInOneLine()
    {
        start({{"group", QJsonArray()}});
        const Trouble well;
        Session session = withRepositories({well,
                                            {.mergeable = "conflicting"},
                                            {.review = "changes_requested", .failed = 1},
                                            {.review = "approved", .mergeable = "conflicting"},
                                            {.failed = 3, .state = "merged"},
                                            {.state = "merged"},
                                            {.state = "closed"}});
        const auto checksOf = [&session](int index) -> Checks & {
            return *session.forge[index].pulls[0].checks;
        };
        checksOf(0).running = 2;
        checksOf(0).etaSeconds = 200;
        checksOf(1).running = 1;
        checksOf(1).etaSeconds = 500;
        put(session);
        // Without the progress, where checks that go on have a line too.
        look({.progress = SessionLook::Progress::Hidden,
              .branches = Branches::Hidden,
              .pulls = Pulls::Summary});
        QCOMPARE(heightAt(kWide), heightOf(2)); // the status, and all of them
        const std::vector<RowPart> all = parts(kWide);
        for (const char *text : {"4 open", "2 in conflict", "1 failing", "1 with changes requested",
                                 "1 approved", "2 merged", "#7"})
            QVERIFY2(partOf(all, text), text);
        QVERIFY(!partOf(all, "#7")->link.isEmpty());
        QCOMPARE(partOf(all, "4 open")->toolTip.count("/pull/"), 4);
        QCOMPARE(partOf(all, "2 in conflict")->toolTip.count("/pull/"), 2);
        QCOMPARE(countOf(all, RowPart::Kind::Segments), 1);
        const QStringList order = textsOf(all);
        QCOMPARE(order.mid(order.indexOf("85%"), 3), (QStringList{"85%", "~9 min", "4 open"}));
        const auto bar = std::ranges::find(all, RowPart::Kind::Segments, &RowPart::kind);
        // Those of the merged ones have no part in it.
        QVERIFY2(bar->toolTip.startsWith("Checks: 16 passed, 1 failed, 3 running"),
                 qPrintable(bar->toolTip));
        QVERIFY(partOf(all, "85%"));    // 17 of 20
        QVERIFY(partOf(all, "~9 min")); // of the one that takes longest

        // With the branches, each keeps its line, without its pull request.
        look({.progress = SessionLook::Progress::Hidden, .pulls = Pulls::Summary});
        QCOMPARE(heightAt(kWide), heightOf(9));
        // An icon of its own tells it from them.
        const std::vector<RowPart> withBranches = parts(kWide);
        const auto hasIcon = [](icons::Icon icon) {
            return [icon](const RowPart &part) {
                return part.kind == RowPart::Kind::Icon && part.icon == icon;
            };
        };
        QCOMPARE(std::ranges::count_if(withBranches, hasIcon(icons::Icon::Pulls)), 1);
        QCOMPARE(std::ranges::count_if(withBranches, hasIcon(icons::Icon::Branch)), 7);
        QCOMPARE(countOf(parts(kWide), RowPart::Kind::Segments), 1);
        QVERIFY(partOf(parts(kWide), "4 open"));

        // The bar stays however narrow the list is, and nothing covers anything.
        for (int width = 200; width < kWide; width += 25) {
            const std::vector<RowPart> some = parts(width);
            QVERIFY2(partOf(some, "85%"), qPrintable(QString::number(width)));
            // Good news never stands without the trouble that had no room.
            QVERIFY(!partOf(some, "1 approved") || partOf(some, "1 with changes requested"));
            for (const RowPart &part : some) {
                QVERIFY(part.rect.left() >= 0 && part.rect.right() < width);
                for (const RowPart &other : some)
                    QVERIFY(&part == &other || !part.rect.intersects(other.rect));
            }
        }

        // Nearly all is not all.
        checksOf(0) = {};
        checksOf(0).passed = 999;
        checksOf(0).running = 1;
        checksOf(1).running = 0;
        put(session);
        QVERIFY(partOf(parts(kWide), "99%"));
        checksOf(0).running = 0;
        put(session);
        QVERIFY(partOf(parts(kWide), "100%"));
    }

    void aSummaryOfOneOrNone()
    {
        start({{"group", QJsonArray()}});
        // Without the progress, where checks that go on have a line too.
        look({.progress = SessionLook::Progress::Hidden,
              .branches = Branches::Hidden,
              .pulls = Pulls::Summary});
        put(withRepositories({{.mergeable = "conflicting"}}));
        QCOMPARE(heightAt(kWide), heightOf(2));
        const std::vector<RowPart> all = parts(kWide);
        QVERIFY(partOf(all, "#1") && partOf(all, "conflict") && partOf(all, "100%"));

        Session session = withRepositories({{}});
        session.forge.clear();
        put(session);
        QCOMPARE(heightAt(kWide), heightOf(1));

        // The checks of a branch without a pull request, while they run or when they failed.
        RepoStatus status;
        status.repo = session.repos[0].repo;
        status.dir = session.repos[0].dir;
        CommitStatus commit;
        commit.sha = "a1";
        commit.checks = Checks{};
        commit.checks->passed = commit.checks->running = 1;
        status.commit = commit;
        session.forge = {status};
        put(session);
        QCOMPARE(heightAt(kWide), heightOf(2));
        QVERIFY(partOf(parts(kWide), "50%"));
        session.forge[0].commit->checks->running = 0;
        put(session);
        QCOMPARE(heightAt(kWide), heightOf(1));
    }

    void checks()
    {
        start({{"group", QJsonArray()}});
        put(withRepositories({{}, {.failed = 2}}));
        const auto bars = [this](int width) {
            return countOf(parts(width), RowPart::Kind::Segments);
        };
        for (const int width : {kWide, kNarrow}) {
            look({});
            QCOMPARE(bars(width), 2);
            QVERIFY(!partOf(parts(width), "#2")->toolTip.contains("2 failed"));
            look({.pulls = Pulls::ChecksUnlessPassed});
            QCOMPARE(bars(width), 1);
            // Of those with a problem, too.
            look({.pulls = Pulls::Problems});
            QCOMPARE(bars(width), 1);
        }
        // Those that still run show too.
        Session session = session_();
        session.forge[0].pulls[0].checks->running = 1;
        session.forge[0].pulls[0].checks->total += 1;
        put(session);
        look({.pulls = Pulls::ChecksUnlessPassed});
        QCOMPARE(bars(kWide), 2);
    }

    void fields()
    {
        start({{"group", QJsonArray()}});
        putAccount();
        useTwoAccounts(live->data());
        const QStringList all{"Account", "Agent", "Machine", "Project"};
        struct One {
            Field SessionLook::*field;
            QString name;
        };
        for (const int width : {kWide, 590}) {
            look(everyPart());
            QCOMPARE(pillsOf(parts(width)), all);
            for (const One &each :
                 {One{&SessionLook::project, "Project"}, One{&SessionLook::account, "Account"},
                  One{&SessionLook::agent, "Agent"}, One{&SessionLook::machine, "Machine"}}) {
                SessionLook choice = everyPart();
                choice.*each.field = Field::Hidden;
                look(choice);
                QStringList others = all;
                others.removeOne(each.name);
                QCOMPARE(pillsOf(parts(width)), others);
                // Its tooltip still says it.
                choice.*each.field = Field::Icon;
                look(choice);
                others << each.name + "*";
                others.sort();
                QCOMPARE(pillsOf(parts(width)), others);
            }
        }
    }

    // One square at one place in all rows, which makes none of them higher.
    void projectAsAPicture()
    {
        start({{"group", QJsonArray()}});
        Session without = session(*three);
        without.project.clear();
        put(without);
        const auto picture = [](const std::vector<RowPart> &parts) {
            const auto part = std::ranges::find(parts, RowPart::Kind::Project, &RowPart::kind);
            return part == parts.end() ? std::nullopt : std::optional(*part);
        };
        for (const Title title : {Title::Beside, Title::Below}) {
            SessionLook choice = everyPart();
            choice.title = title;
            for (const int width : {kWide, kNarrow}) {
                look(choice);
                QVERIFY(!picture(parts(width)));
                const int height = heightAt(width);
                const QStringList pills = pillsOf(parts(width));
                SessionLook other = choice;
                other.projectPlace = ProjectPlace::Picture;
                look(other);
                QCOMPARE(heightAt(width), height);
                const std::vector<RowPart> second = parts(width);
                const auto its = picture(second);
                QVERIFY(its);
                QVERIFY(its->toolTip.startsWith("Project: "));
                QCOMPARE(its->rect.width(), its->rect.height());
                QCOMPARE(picture(parts(width, "First"))->rect, its->rect);
                if (width == kWide)
                    QCOMPARE(pillsOf(second), pills);
                // What is beside it is after it, also in a row that has none. In a narrow list the
                // lines below it have the whole width, as without a picture.
                QVERIFY(!picture(parts(width, "Third")));
                const int bottom = width == kNarrow ? its->rect.bottom() : height;
                for (const char *name : {"Second", "Third"}) {
                    for (const RowPart &part : parts(width, name)) {
                        if (part.kind != RowPart::Kind::Project && part.rect.center().y() <= bottom)
                            QVERIFY(part.rect.left() > its->rect.right());
                    }
                }
                const auto below = [&] {
                    std::vector<QRect> rects;
                    for (const RowPart &part : parts(width)) {
                        if (part.rect.center().y() > bottom)
                            rects.push_back(part.rect);
                    }
                    return rects;
                };
                const std::vector<QRect> under = below();
                QCOMPARE(!under.empty(), width == kNarrow);
                look(choice);
                QCOMPARE(under, below());
                other.project = Field::Hidden;
                look(other);
                QVERIFY(picture(parts(width)));
                QVERIFY(!pillsOf(parts(width)).contains("Project"));
            }
        }
        // Where the groups say it, it takes no room.
        SessionLook choice = everyPart();
        choice.projectPlace = ProjectPlace::Picture;
        look(choice);
        panel->setSettings({{"group", QJsonArray{"project"}}});
        const int left = partOf(parts(kWide), "Second")->rect.left();
        look(everyPart());
        QCOMPARE(partOf(parts(kWide), "Second")->rect.left(), left);
    }

    void projectAfterTheTitle()
    {
        start({{"group", QJsonArray()}});
        for (const Title title : {Title::Beside, Title::Below}) {
            for (const int width : {kWide, kNarrow}) {
                SessionLook choice = everyPart();
                choice.title = title;
                look(choice);
                const int height = heightAt(width);
                choice.projectPlace = ProjectPlace::AfterTitle;
                look(choice);
                QCOMPARE(heightAt(width), height);
                const std::vector<RowPart> all = parts(width);
                const RowPart name = *partOf(all, "Second");
                std::vector<RowPart> projects;
                std::ranges::copy_if(all, std::back_inserter(projects), [](const RowPart &part) {
                    return part.toolTip.startsWith("Project: ");
                });
                QCOMPARE(projects.size(), size_t(1)); // no pill as well
                QVERIFY(projects[0].isPlain);
                QVERIFY(!projects[0].text.isEmpty());
                QCOMPARE(projects[0].rect.left(), name.rect.right() + 1 + RowLine::kGap);
                QCOMPARE(projects[0].rect.center().y() / 4, name.rect.center().y() / 4);

                choice.project = Field::Icon;
                look(choice);
                QVERIFY(pillsOf(parts(width)).contains("Project*"));
                choice.project = Field::Hidden;
                look(choice);
                QVERIFY(!pillsOf(parts(width)).join(u' ').contains("Project"));
            }
        }
    }

    // A long title leaves it its room, and a long name leaves the title most of it.
    void projectAfterALongTitle()
    {
        start({{"group", QJsonArray()}});
        Session session = this->session(*two);
        session.title = QString(200, u'x');
        session.project = "example/" + QString(80, u'y');
        put(session);
        SessionLook choice = everyPart();
        choice.projectPlace = ProjectPlace::AfterTitle;
        look(choice);
        for (const int width : {kWide, kNarrow}) {
            const std::vector<RowPart> all = parts(width, session.title);
            const auto name = partOf(all, session.title);
            const auto project = partOf(all, QString(80, u'y'));
            QVERIFY(name && project);
            QVERIFY(project->rect.left() > name->rect.right());
            QVERIFY(project->rect.right() < width);
            QVERIFY(project->rect.width() < name->rect.width());
        }
    }

    // By the accounts of the collector: those of the list are all alike.
    void accountOfSeveral()
    {
        look({});
        start({{"group", QJsonArray()}});
        putAccount();
        const auto shows = [this] { return pillsOf(parts(kWide)).contains("Account"); };
        const Account work{.id = "1", .agent = "claude", .name = "work", .places = {}};
        live->data().setAccounts({work});
        QVERIFY(!shows());
        useTwoAccounts(live->data());
        QVERIFY(shows());
        live->data().setAccounts({work});
        QVERIFY(!shows());
    }

    void context()
    {
        start({{"group", QJsonArray()}});
        const auto with = [this](const Script &script, int percent) {
            Session session = this->session(script);
            session.tokens.emplace();
            session.tokens->context = percent * 2000;
            session.tokens->window = 200000;
            session.times.worked = 25 * 60;
            // Its pills would leave no room for the numbers where the text is wide.
            for (QString *field :
                 {&session.agent, &session.project, &session.machine, &session.account})
                field->clear();
            put(session);
        };
        with(*one, 20);
        with(*two, 79);
        with(*three, 30);
        for (const int width : {kWide, kNarrow}) {
            look({.workingTime = true});
            QVERIFY(partOf(parts(width), "79%"));
            QCOMPARE(countOf(parts(width), RowPart::Kind::Pie), 1);
            look({.context = Context::From80, .workingTime = true});
            QVERIFY(!partOf(parts(width), "79%"));
            QCOMPARE(countOf(parts(width), RowPart::Kind::Pie), 0);
        }
        // With none, there is no column.
        const int without = partOf(parts(kWide), "25 min")->rect.left();
        look({.context = Context::Hidden, .workingTime = true});
        QCOMPARE(partOf(parts(kWide), "25 min")->rect.left(), without);

        look({.context = Context::From80, .workingTime = true});
        with(*two, 80);
        for (const int width : {kWide, kNarrow}) {
            QVERIFY(partOf(parts(width), "80%"));
            QCOMPARE(countOf(parts(width), RowPart::Kind::Pie), 1);
        }
        QVERIFY(!partOf(parts(kWide, "First"), "20%"));
        QCOMPARE(countOf(parts(kWide, "First"), RowPart::Kind::Pie), 0);
        // Its place is that of every row.
        const auto worked = [this](const QString &title) {
            return partOf(parts(kWide, title), "25 min")->rect;
        };
        QCOMPARE(worked("First"), worked("Second"));
        QVERIFY(partOf(parts(kWide), "80%")->rect.right() < worked("Second").left());
    }

    // What is hidden leaves its room to the others.
    void hiddenColumnsTakeNoRoom()
    {
        start({{"group", QJsonArray()}});
        const auto with = [](const auto &change) {
            SessionLook look = everyPart();
            change(look);
            return look;
        };
        const auto lastPill = [&](const auto &change) {
            look(with(change));
            int right = 0;
            for (const RowPart &part : parts(kWide)) {
                if (part.kind == RowPart::Kind::Pill)
                    right = std::max(right, part.rect.right());
            }
            return right;
        };
        const int full = lastPill([](SessionLook &) {});
        QVERIFY(lastPill([](SessionLook &look) { look.context = Context::Hidden; }) > full);
        QVERIFY(lastPill([](SessionLook &look) { look.workingTime = false; }) > full);
        QVERIFY(lastPill([](SessionLook &look) { look.lastActivity = false; }) > full);
        QVERIFY(lastPill([](SessionLook &look) { look.machine = Field::Hidden; }) > 0);
        const auto firstPill = [&](Field machine) {
            look(with([machine](SessionLook &look) { look.machine = machine; }));
            int left = kWide;
            for (const RowPart &part : parts(kWide)) {
                if (part.kind == RowPart::Kind::Pill)
                    left = std::min(left, part.rect.left());
            }
            return left;
        };
        QVERIFY(firstPill(Field::Icon) > firstPill(Field::Name));
        QVERIFY(firstPill(Field::Hidden) > firstPill(Field::Icon));
    }

    void progress()
    {
        start({{"group", QJsonArray()}});
        Session session = this->session(*two);
        session.pulls.clear();
        session.tasks = {{"Write it", Task::Status::Completed, live->now()},
                         {"Test it", Task::Status::InProgress, live->now()}};
        put(session);
        look({});
        const int whole = heightAt(kWide);
        QVERIFY(partOf(parts(kWide), "Test it"));
        for (const int width : {kWide, kNarrow}) {
            look({.progress = ProgressShown::Count});
            const auto count = partOf(parts(width), "1/2");
            QVERIFY(count);
            QVERIFY(count->toolTip.contains("Test it"));
            QCOMPARE(count->rect.center().y() / 8,
                     partOf(parts(width), "Second")->rect.center().y() / 8);
            QVERIFY(!partOf(parts(width), "Test it"));
            look({.progress = ProgressShown::Hidden});
            QVERIFY(!partOf(parts(width), "1/2") && !partOf(parts(width), "Test it"));
        }
        QCOMPARE(heightAt(kWide), whole - style().smallLineHeight());

        // What it had done comes back in place of the line.
        session.summary = "Something was done.";
        session.summaryAt = live->now();
        put(session);
        QVERIFY(partOf(parts(kWide), "Something was done."));

        // Without a number there is only the line.
        session.tasks.clear();
        put(session);
        look({.progress = ProgressShown::Count});
        QVERIFY(textsOf(parts(kWide)).filter("/2").isEmpty());
    }

    void spacing()
    {
        start({{"group", QJsonArray()}});
        look({});
        const int tight = heightAt(kWide);
        const int top = partOf(parts(kWide), "Second")->rect.top();
        useRows(live->data(), {.spacing = Spacing::Medium});
        const int medium = heightAt(kWide);
        useRows(live->data(), {.spacing = Spacing::Wide});
        const int wide = heightAt(kWide);
        QVERIFY(tight < medium && medium < wide);
        // As much above as below.
        QCOMPARE(partOf(parts(kWide), "Second")->rect.top() - top, (wide - tight) / 2);
        // The view follows.
        QTRY_COMPARE(list()->visualRect(indexOf(list(), "Second")).height(),
                     heightAt(list()->viewport()->width()));
    }

    // A narrow row has a second line only for what it shows there.
    void noEmptyLine()
    {
        start({{"group", QJsonArray()}});
        SessionLook choice = onOneLine({.project = Field::Hidden,
                                        .account = Field::Hidden,
                                        .agent = Field::Hidden,
                                        .machine = Field::Hidden,
                                        .branches = Branches::Hidden,
                                        .pulls = Pulls::Hidden,
                                        .context = Context::From80,
                                        .workingTime = false});
        Session session = this->session(*two);
        session.category = {1, "Errands", "#3366cc", SessionCategory::Source::Manual};
        session.tokens.emplace();
        session.tokens->context = 180000;
        session.tokens->window = 200000;
        put(session);
        look(choice);
        QCOMPARE(heightAt(kNarrow), heightOf(0));
        // These two are beside the title.
        QVERIFY(partOf(parts(kNarrow), "Errands") && partOf(parts(kNarrow), "90%"));
        choice.workingTime = true;
        look(choice);
        QCOMPARE(heightAt(kNarrow), heightOf(1));
        QVERIFY(partOf(parts(kNarrow), "Errands") && partOf(parts(kNarrow), "90%"));
        choice.workingTime = false;
        choice.pulls = Pulls::All;
        look(choice);
        QCOMPARE(heightAt(kNarrow), heightOf(1));
        QVERIFY(partOf(parts(kNarrow), "#7"));
        choice.pulls = Pulls::Problems; // it has none
        look(choice);
        QCOMPARE(heightAt(kNarrow), heightOf(0));
    }

    // Whatever a layout hides, a row says that the session waits, why it failed, and that a pull
    // request has a problem.
    void whatIsAlwaysThere()
    {
        start({{"group", QJsonArray()}});
        SessionLook least{.status = SessionLook::Status::Symbol,
                          .project = Field::Hidden,
                          .account = Field::Hidden,
                          .agent = Field::Hidden,
                          .machine = Field::Hidden,
                          .progress = ProgressShown::Hidden,
                          .branches = Branches::Hidden,
                          .pulls = Pulls::Hidden,
                          .context = Context::Hidden,
                          .summary = false,
                          .lastActivity = false,
                          .workingTime = false};
        std::vector<SessionLook> looks{least};
        const SessionLayoutSet builtIn;
        for (const SessionLayout &layout : builtIn.layouts())
            looks.push_back(layout.look);

        Session asks = withRepositories({{.mergeable = "conflicting"}});
        asks.category = {1, "Errands", "#3366cc", SessionCategory::Source::Manual};
        asks.state = SessionState::NeedsInput;
        asks.status = {.kind = SessionStatus::Kind::NeedsYou};
        asks.needs.emplace().message = "Which of the two?";
        Session fails = asks;
        fails.state = SessionState::Error;
        fails.status = {.kind = SessionStatus::Kind::NeedsYou};
        fails.needs.reset();
        Checks &checks = *fails.forge[0].pulls[0].checks;
        checks.failed = 1;
        checks.total += 1;
        fails.failure.emplace().reason = "sign_in";
        const QString why = SessionParts::failureLine(fails, live->now());
        QVERIFY(!why.isEmpty());
        Session stopped = fails;
        stopped.state = SessionState::Finished;
        QVERIFY(!SessionParts::statusToolTip(stopped, live->now()).contains("You stopped it"));
        const QString unsaid = "still runs";
        QVERIFY(!SessionParts::statusToolTip(stopped, live->now()).contains(unsaid));
        stopped.capabilities.emplace().background = false;
        QVERIFY(SessionParts::statusToolTip(stopped, live->now()).contains(unsaid));
        stopped.stopReason = "cancelled";
        QVERIFY(SessionParts::statusToolTip(stopped, live->now()).contains("You stopped it"));
        const QString offer = "offers to archive itself in Claude";
        QVERIFY(!SessionParts::statusToolTip(stopped, live->now()).contains(offer));
        stopped.offersArchive = true;
        QVERIFY(SessionParts::statusToolTip(stopped, live->now()).contains(offer));
        for (const SessionLook &asked : looks) {
            look(asked);
            for (const int width : {kWide, kNarrow}) {
                put(asks);
                const QModelIndex index = indexOf(list(), "Second");
                QVERIFY(partOf(parts(width), "Second"));
                QVERIFY(partOf(parts(width), "Which of the two?"));
                QVERIFY(partOf(parts(width), "Errands"));
                QCOMPARE(delegate()->arrange(index, width, width, style()).edge,
                         rowcolors::attention);
                put(fails);
                QVERIFY(partOf(parts(width), why));
                QVERIFY(partOf(parts(width), "checks failing"));
                QCOMPARE(delegate()->arrange(index, width, width, style()).edge, rowcolors::bad);
            }
        }
    }

private:
    Session session_() const { return this->session(*two); }
    void putAccount()
    {
        Session session = session_();
        session.accountId = "1";
        session.account = "work";
        put(session);
    }
    const SessionListModel *model() const
    {
        return qobject_cast<const SessionListModel *>(list()->model());
    }
    // The titles of the sessions in it.
    QStringList textsOfGroup(const SessionRow &group) const
    {
        QStringList titles;
        bool isIn = false;
        for (const SessionRow &row : model()->rows()) {
            if (row.isGroup)
                isIn = row.key == group.key;
            else if (isIn)
                titles << row.session->session.title;
        }
        return titles;
    }
};

QTEST_MAIN(SessionChoicesTest)
#include "tst_sessionchoices.moc"
