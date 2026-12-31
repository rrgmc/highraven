#include "ui/sessions/PreviewSessions.h"

#include <QCoreApplication>

#include <algorithm>
#include <chrono>
#include <memory>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("PreviewSessions", text);
}

Session base(const QString &id, const QString &project, const QString &machine,
             const QString &title, Time started, Time last)
{
    Session session;
    session.id = u"preview:"_s + id;
    session.agent = u"claude"_s;
    session.account = tr("work");
    session.project = project;
    session.machine = machine;
    session.title = title;
    session.titleSource = TitleSource::Custom;
    session.startedAt = started;
    session.lastPromptAt = started;
    session.lastEventAt = session.stateSince = last;
    return session;
}

Tokens tokens(qint64 context)
{
    Tokens tokens;
    tokens.context = context;
    tokens.window = 200000;
    return tokens;
}

Checks checks(int passed, int failed = 0, int running = 0)
{
    Checks checks;
    checks.state = failed > 0 ? u"failed"_s : running > 0 ? u"running"_s : u"passed"_s;
    checks.passed = passed;
    checks.failed = failed;
    checks.running = running;
    checks.total = passed + failed + running;
    if (running > 0)
        checks.etaSeconds = 180;
    return checks;
}

// A branch that the session works in, with its pull request.
PullStatus &addBranch(Session &session, const QString &name, const QString &branch, int number,
                      const Checks &its, Time now)
{
    Repo repo;
    repo.dir = name;
    repo.repo = u"github.com/example/"_s + name;
    repo.branch = branch;
    repo.touchedAt = session.lastEventAt - std::chrono::minutes(session.repos.size());
    session.repos.append(repo);

    PullStatus pull;
    pull.number = number;
    pull.url = u"https://github.com/example/%1/pull/%2"_s.arg(name).arg(number);
    pull.title = session.title;
    pull.state = u"open"_s;
    pull.mergeable = u"mergeable"_s;
    pull.checks = its;
    pull.polledAt = now;
    RepoStatus status;
    status.dir = repo.dir;
    status.repo = repo.repo;
    status.pulls = {pull};
    session.forge.append(status);
    return session.forge.last().pulls.last();
}

// One of a subagent, with nothing to say of it yet.
void addQuietBranch(Session &session, const QString &name, const QString &branch)
{
    Repo repo;
    repo.dir = name + u'-' + branch;
    repo.repo = u"github.com/example/"_s + name;
    repo.branch = branch;
    repo.isWorktree = true;
    repo.touchedAt = session.lastEventAt - std::chrono::minutes(session.repos.size());
    session.repos.append(repo);

    RepoStatus status;
    status.dir = repo.dir;
    status.repo = repo.repo;
    status.status = u"not_pushed"_s;
    session.forge.append(status);
}

void addTasks(Session &session, const QStringList &texts, int done, Time since)
{
    for (const QString &text : texts) {
        Task task;
        task.text = text;
        if (session.tasks.size() < done) {
            task.status = Task::Status::Completed;
        } else if (session.tasks.size() == done) {
            task.status = Task::Status::InProgress;
            task.startedAt = since;
        }
        session.tasks.append(task);
    }
    session.tasksSince = session.startedAt;
    session.tasksAt = since;
}

void addSummary(Session &session, const QString &text, Time at)
{
    session.summary = text;
    session.summaryAt = at;
    session.summarySource = SummarySource::Auto;
}

Session asking(Time now)
{
    Session session = base(u"question"_s, u"shop"_s, tr("air"),
                           tr("Fix the login button on phones"), now - 3h, now - 4min);
    session.state = SessionState::NeedsInput;
    session.unseenSince = session.stateSince; // the others have no badge "New"
    Needs needs;
    needs.reason = u"question"_s;
    needs.message = tr("The print view has the old button too. Should I change it?");
    needs.options = {tr("Change it too"), tr("Leave it")};
    session.needs = needs;
    session.tokens = tokens(148000);
    session.times = {.worked = 65 * 60, .waiting = 4 * 60};
    addSummary(session, tr("The button is in its own row now, and all tests pass."), now - 5min);
    // None of its checks run: their jobs would show as its progress, whose numbers take the room of
    // the column from the others.
    addBranch(session, u"shop"_s, u"fix-login"_s, 123, checks(17), now).review = u"approved"_s;
    return session;
}

Session atWork(Time now)
{
    Session session = base(u"tasks"_s, u"site"_s, tr("mini"), tr("Dark theme for the blog"),
                           now - 4h, now - 1min);
    session.state = SessionState::Working;
    session.tokens = tokens(43000);
    session.times = {.worked = 134 * 60};
    addTasks(session,
             {tr("Find every fixed color"), tr("Choose the dark colors"), tr("Use them in pages"),
              tr("Use them in the code examples"), tr("Compare both themes"),
              tr("Write down how to add a color")},
             3, now - 12min);
    addSummary(session, tr("The pages have both themes. The code examples come next."),
               now - 13min);
    addBranch(session, u"site"_s, u"dark-theme"_s, 18, checks(8), now).draft = true;
    session.repos.last().isWorktree = true;
    for (const QString &branch : {u"dark-code"_s, u"dark-images"_s, u"dark-print"_s})
        addQuietBranch(session, u"site"_s, branch);
    return session;
}

Session withBranches(Time now)
{
    Session session = base(u"branches"_s, u"shop"_s, tr("mini"), tr("Read the new tax rates"),
                           now - 5h, now - 26min);
    session.state = SessionState::Finished;
    session.tokens = tokens(112000);
    session.times = {.worked = 202 * 60};
    addSummary(session, tr("All seven repositories have the new rates now."), now - 26min);
    // Higher than the others also without its branches, for the look that has all as high. It names
    // no numbers, which would take the room of the column from the titles.
    Progress progress;
    progress.now = tr("Waits for the checks");
    session.progress = progress;
    session.progressAt = now - 26min;
    const auto add = [&](const QString &name, int number, const Checks &its) -> PullStatus & {
        return addBranch(session, name, u"tax-rates"_s, number, its, now);
    };
    add(u"shop"_s, 150, checks(16)).review = u"approved"_s;
    add(u"shop-api"_s, 88, checks(9, 0, 2));
    add(u"shop-cart"_s, 41, checks(7)).mergeable = u"conflicting"_s;
    add(u"shop-mail"_s, 12, checks(4, 1));
    add(u"shop-admin"_s, 35, checks(8)).review = u"changes_requested"_s;
    add(u"shop-reports"_s, 27, checks(5, 2));
    add(u"shop-docs"_s, 9, checks(3));
    return session;
}

Session failed(Time now)
{
    Session session = base(u"failure"_s, u"site"_s, tr("air"),
                           tr("Make the search find older posts"), now - 6h, now - 47min);
    session.state = SessionState::Error;
    session.failure = Failure{.reason = u"limit"_s, .limit = u"five_hours"_s, .until = now + 95min};
    session.tokens = tokens(189000);
    session.times = {.worked = 88 * 60};
    addTasks(session,
             {tr("Read how the index is made"), tr("Add the older posts"), tr("Measure its size"),
              tr("Compare the results")},
             2, now - 50min);
    return session;
}

SessionPointer known(Session session, Time now)
{
    session.status = statusOf(session);
    session.work = workOf(session, now, 1min);
    return std::make_shared<const KnownSession>(KnownSession{std::move(session), now});
}

} // namespace

std::vector<SessionPointer> previewSessions(Time now)
{
    std::vector<SessionPointer> sessions;
    for (const Session &session : {asking(now), atWork(now), withBranches(now), failed(now)})
        sessions.push_back(known(session, now));
    return sessions;
}

std::vector<SessionPointer> previewCountedSessions(Time now, const AttentionChoices &attention)
{
    const SessionCategory clients{.id = 1, .name = tr("Client work"), .color = u"#3b82f6"_s};
    const SessionCategory own{.id = 2, .name = tr("Side projects"), .color = u"#22c55e"_s};
    const auto other =
        std::ranges::find(attention.levels, false, &AttentionChoice::isDefault); // than the default
    struct Kind {
        int count;
        QString project;
        SessionState state;
        QString machine;
        QString agent;
        bool hasPull = false;
    };
    const Kind kinds[]{
        {1, u"shop"_s, SessionState::NeedsInput, tr("air"), u"claude"_s},
        {3, u"shop"_s, SessionState::Working, tr("mini"), u"claude"_s},
        {2, u"shop"_s, SessionState::Finished, tr("mini"), u"codex"_s, true},
        {2, u"site"_s, SessionState::Working, tr("air"), u"codex"_s},
        {1, u"site"_s, SessionState::Finished, tr("air"), u"claude"_s},
    };
    std::vector<SessionPointer> sessions;
    for (const Kind &kind : kinds) {
        for (int i = 0; i < kind.count; ++i) {
            const int number = int(sessions.size()) + 1;
            Session session = base(u"counted-%1"_s.arg(number), kind.project, kind.machine, {},
                                   now - 3h, now - 4min);
            const bool isShop = kind.project == "shop"_L1;
            session.state = kind.state;
            session.agent = kind.agent;
            session.account = isShop ? tr("work") : tr("home");
            session.category = isShop ? clients : own;
            if (kind.hasPull)
                addBranch(session, kind.project, u"branch-%1"_s.arg(number), number, checks(8), now)
                    .review = u"approved"_s;
            if (!isShop && other != attention.levels.end())
                session.attention = SessionAttention{.level = other->id, .counts = true};
            sessions.push_back(known(std::move(session), now));
        }
    }
    return sessions;
}

} // namespace highraven
