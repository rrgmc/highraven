#include "SampleSessions.h"

#include <chrono>

namespace highraven::samples
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// Makes one session's events, in the order of their time.
class Maker
{
public:
    Maker(QList<Event> &events, const QString &id, const QString &project, const QString &machine,
          const QString &account, const QString &title, const QString &agent = u"claude"_s)
        : m_events(events)
    {
        m_base.agent = agent;
        m_base.agentVersion = u"2.1.0"_s;
        m_base.sessionId = id;
        m_base.project = project;
        m_base.machine = machine;
        m_base.accountId = account;
        m_base.accountPlace = u"~/.claude-"_s + account;
        m_base.cwd = u"/projects/"_s + project.section(u'/', -1);
        m_base.title = title;
        m_base.titleSource = TitleSource::Custom;
    }

    Event &add(EventType type, Time time)
    {
        Event event = m_base;
        event.id = u"%1-%2"_s.arg(event.sessionId).arg(++m_count);
        event.type = type;
        event.time = time;
        event.nativeEvent = u"Sample"_s;
        m_events.append(event);
        return m_events.last();
    }
    void start(Time time) { add(EventType::SessionStart, time).source = u"startup"_s; }
    // A turn that works until `end`, without going possibly stuck.
    void work(Time start, Time end)
    {
        add(EventType::TurnStart, start);
        for (Time time = start + 10min; time < end; time += 10min)
            add(EventType::ToolEnd, time).tool = u"Bash"_s;
    }
    void turn(Time start, Time end)
    {
        work(start, end);
        add(EventType::TurnEnd, end).stopReason = u"end_turn"_s;
    }
    void summary(Time time, const QString &text, SummarySource source = SummarySource::Auto)
    {
        Event &event = add(EventType::Summary, time);
        event.summary = text;
        event.summarySource = source;
    }
    void progress(Time time, const Progress &progress)
    {
        add(EventType::ProgressReport, time).progress = progress;
    }
    void tokens(qint64 context, qint64 window = 200000)
    {
        Tokens tokens;
        tokens.model = u"claude-opus-5-5"_s;
        tokens.effort = u"high"_s;
        tokens.context = context;
        tokens.window = window;
        tokens.input = context / 7;
        tokens.cacheWrite = context * 3;
        tokens.cacheRead = context * 61;
        tokens.output = context / 3;
        m_events.last().tokens = tokens;
    }
    // The first `done` of them are done, and the next one is in progress since `time`.
    void tasks(const QStringList &texts, int done, Time time)
    {
        QList<Task> tasks;
        for (const QString &text : texts) {
            Task task;
            task.text = text;
            if (tasks.size() < done) {
                task.status = Task::Status::Completed;
            } else if (tasks.size() == done) {
                task.status = Task::Status::InProgress;
                task.startedAt = time;
            }
            tasks.append(task);
        }
        m_events.last().tasks = tasks;
    }
    void repos(const QList<Repo> &repos) { m_events.last().repos = repos; }
    void pull(Time time, const QString &url)
    {
        add(EventType::PullRequestLink, time).prUrls = QStringList{url};
    }

private:
    QList<Event> &m_events;
    Event m_base;
    int m_count = 0;
};

Repo repo(const QString &name, const QString &branch, Time touched, const QString &dir = u"."_s)
{
    Repo repo;
    repo.dir = dir;
    repo.repo = u"github.com/"_s + name;
    repo.branch = branch;
    repo.headSha = u"0123456789abcdef0123456789abcdef01234567"_s;
    repo.touchedAt = touched;
    return repo;
}

QString pullUrl(const QString &repo, int number)
{
    return u"https://github.com/%1/pull/%2"_s.arg(repo).arg(number);
}

Checks checks(int passed, int failed, int running, int queued, int skipped = 0)
{
    Checks checks;
    checks.state = failed > 0 ? u"failed"_s : running + queued > 0 ? u"running"_s : u"passed"_s;
    checks.passed = passed;
    checks.failed = failed;
    checks.running = running;
    checks.queued = queued;
    checks.skipped = skipped;
    checks.total = passed + failed + running + queued + skipped;
    if (running > 0)
        checks.etaSeconds = 170;
    if (failed > 0)
        checks.failing = {{u"linux / unit tests"_s, u"https://github.com/example/shop/actions"_s}};
    return checks;
}

} // namespace

QList<Event> events(Time now)
{
    QList<Event> events;
    {
        Maker made(events, u"checkout"_s, u"example/shop"_s, u"laptop"_s, u"work"_s,
                   u"Fix the login button on narrow phones"_s);
        made.start(now - 27h);
        made.turn(now - 27h, now - 25h);
        made.summary(now - 25h, u"The button wraps below 360 px; a test reproduces it."_s);
        made.turn(now - 3h, now - 100min);
        made.tokens(148000);
        made.repos({repo(u"example/shop"_s, u"fix-login"_s, now - 8min),
                    repo(u"example/shop-docs"_s, u"main"_s, now - 2h, u"docs"_s)});
        made.summary(now - 100min,
                     u"Moved the button into the form's own row and added the missing label. All "
                     u"unit tests pass; the snapshot tests of the old layout were updated. Next: "
                     u"the same on the registration page, which uses its own copy."_s);
        made.pull(now - 99min, pullUrl(u"example/shop"_s, 123));
        made.work(now - 30min, now - 8min);
        made.tasks({u"Find every use of the old layout"_s, u"Move the button on the login page"_s,
                    u"The same on the registration page"_s, u"Run the tests"_s},
                   2, now - 12min);
        Event &asks = made.add(EventType::InputRequired, now - 8min);
        asks.needs = Needs{u"question"_s,
                           u"The old layout is still used by the print view. Should I change that "
                           u"too, or leave it as it is and open an issue for it, so that this "
                           u"pull request stays small?"_s,
                           {},
                           {}};
        asks.needs->options = {u"Change it too"_s, u"Leave it, open an issue"_s};
    }
    {
        Maker made(
            events, u"prices"_s, u"example/shop"_s, u"desktop"_s, u"work"_s,
            u"Round prices the same way in the cart, the invoice and the monthly report, and "
            u"write down why the three differed"_s);
        made.start(now - 2h);
        made.work(now - 2h, now - 1min);
        made.tokens(186000);
        made.tasks({u"Read the three rounding functions"_s, u"Write a test for each of them"_s,
                    u"Merge them into one"_s, u"Use it in the cart and the invoice"_s,
                    u"Run all tests, and compare the monthly report with last month's"_s,
                    u"Write down why they differed"_s},
                   4, now - 43min);
        made.repos({repo(u"example/shop"_s, u"round-prices"_s, now - 2min)});
        made.summary(now - 70min, u"Found three rounding functions; merging them into one."_s,
                     SummarySource::Manual);
        made.pull(now - 60min, pullUrl(u"example/shop"_s, 131));
    }
    {
        // One change in many repositories, whose branches fill a row.
        Maker made(events, u"taxes"_s, u"example/shop"_s, u"desktop"_s, u"work"_s,
                   u"Charge the new tax rates everywhere"_s);
        made.start(now - 7h);
        made.work(now - 7h, now - 3min);
        made.tokens(112000);
        made.tasks({u"Find what knows the old rates"_s, u"Read the rates from one place"_s,
                    u"Open a pull request for each repository"_s,
                    u"Get their checks green, one after the other"_s, u"Merge them in order"_s},
                   3, now - 26min);
        QList<Repo> repos;
        for (const QString &name :
             {u"shop"_s, u"shop-api"_s, u"shop-cart"_s, u"shop-invoices"_s, u"shop-reports"_s,
              u"shop-admin"_s, u"shop-mail"_s, u"shop-search"_s, u"shop-docs"_s}) {
            repos.append(repo(u"example/"_s + name, u"new-tax-rates"_s,
                              now - 4min - std::chrono::minutes(repos.size()), name));
        }
        made.repos(repos);
        made.summary(now - 40min, u"Eight of nine repositories read the rates from one place."_s);
    }
    {
        Maker made(events, u"search"_s, u"example/shop"_s, u"laptop"_s, u"work"_s,
                   u"Try the new search index"_s);
        made.start(now - 5h);
        made.turn(now - 5h, now - 290min);
        made.work(now - 70min, now - 45min);
        made.tokens(96000, 0);
        events.last().unreadable = QStringList{u"task_list"_s};
        made.repos({repo(u"example/shop"_s, u"search-index"_s, now - 45min)});
    }
    {
        Maker made(events, u"release"_s, u"example/shop"_s, u"desktop"_s, u"work"_s,
                   u"Prepare release 4.2"_s);
        made.start(now - 4h);
        made.work(now - 4h, now - 20min);
        made.tokens(61000);
        made.repos({repo(u"example/shop"_s, u"release-4.2"_s, now - 20min)});
        made.pull(now - 25min, pullUrl(u"example/shop"_s, 140));
        Event &end = made.add(EventType::TurnEnd, now - 12min);
        end.waitPr = pullUrl(u"example/shop"_s, 140);
        made.summary(now - 12min, u"The release branch is ready and waits on its checks."_s);
        Progress report;
        report.percent = 65;
        report.done = 13;
        report.total = 20;
        report.etaSeconds = 45 * 60;
        report.everySeconds = 15 * 60;
        report.goal = u"Release 4.2 is out"_s;
        report.now = u"The checks of the release branch"_s;
        report.next = u"Tag it, then write the notes"_s;
        report.steps = {{u"Close what 4.2 still needs"_s, Task::Status::Completed, {}},
                        {u"Get the checks of its branch green"_s, Task::Status::InProgress, {}},
                        {u"Tag it and write the notes"_s, Task::Status::Pending, {}}};
        made.progress(now - 11min, report);
    }
    {
        Maker made(events, u"site"_s, u"example/site"_s, u"laptop"_s, u"home"_s,
                   u"Dark theme for the blog"_s);
        made.start(now - 26h);
        made.turn(now - 26h, now - 24h);
        made.turn(now - 150min, now - 34min);
        made.tokens(43000);
        Progress guess;
        guess.percent = 80;
        guess.isGuess = true;
        guess.now = u"The colors of the code blocks"_s;
        made.progress(now - 33min, guess);
        made.repos({repo(u"example/site"_s, u"dark-theme"_s, now - 40min)});
        made.summary(now - 34min, u"Both themes work. The code blocks still use fixed colors."_s);
        made.pull(now - 33min, pullUrl(u"example/site"_s, 18));
    }
    {
        Maker made(events, u"feeds"_s, u"example/site"_s, u"server"_s, u"home"_s,
                   u"Why does the feed miss posts?"_s);
        made.start(now - 80min);
        made.work(now - 80min, now - 6min);
        made.tokens(12000);
        for (const QString &id : {u"a"_s, u"b"_s}) {
            Event &subagent = made.add(EventType::SubagentStart, now - 6min);
            subagent.subagentId = id;
            subagent.subagentType = u"Explore"_s;
        }
        // What the mod tells: the first one started another, which has ended.
        const auto details = [&made](Time time, const QString &id, const QString &task,
                                     const QString &parent = {}) {
            Event &event = made.add(EventType::Details, time);
            event.subagentId = id;
            event.subagentTask = task;
            event.subagentParent = parent;
        };
        details(now - 6min + 1s, u"a"_s, u"Read how the feed is written"_s);
        details(now - 6min + 1s, u"b"_s, u"Compare the feed with the list of posts"_s);
        Event &inner = made.add(EventType::SubagentStart, now - 5min - 30s);
        inner.subagentId = u"c"_s;
        inner.subagentType = u"Explore"_s;
        details(now - 5min - 29s, u"c"_s, u"Find the posts without a date"_s, u"a"_s);
        made.add(EventType::TurnEnd, now - 5min);
        made.add(EventType::Details, now - 5min + 1s).cache =
            ContextCache{.until = now + 55min, .tokens = 12000};
        Event &end = made.add(EventType::SubagentEnd, now - 2min);
        end.subagentId = u"c"_s;
        end.subagentEffort = u"low"_s;
    }
    {
        Maker made(events, u"backup"_s, u"example/tools"_s, u"server"_s, u"home"_s,
                   u"Nightly backups"_s);
        made.start(now - 6h);
        made.turn(now - 6h, now - 350min);
        made.work(now - 25min, now - 20min);
        made.add(EventType::TurnError, now - 19min).failure =
            Failure{.reason = u"limit"_s, .limit = u"five_hours"_s, .until = now + 95min};
        made.tokens(189000);
    }
    {
        Maker made(events, u"notes"_s, u"example/tools"_s, u"desktop"_s, u"home"_s,
                   u"Sort the notes by month"_s);
        made.start(now - 50min);
    }
    {
        Maker made(events, u"old"_s, u"example/tools"_s, u"laptop"_s, u"home"_s,
                   u"Compare the two parsers"_s);
        made.start(now - 40h);
        made.turn(now - 40h, now - 38h);
        made.summary(now - 38h, u"The second one is quicker on long files."_s);
    }
    {
        Maker made(events, u"done"_s, u"example/site"_s, u"laptop"_s, u"home"_s,
                   u"Update the contact page"_s);
        made.start(now - 70min);
        made.turn(now - 70min, now - 42min);
        made.summary(now - 42min, u"New address and opening hours."_s);
        made.add(EventType::SessionEnd, now - 40min).reason = u"exit"_s;
    }
    {
        // Of an agent that says when it waits for me.
        Maker made(events, u"import"_s, u"example/tools"_s, u"laptop"_s, u"work"_s,
                   u"Import the old address book"_s, u"codex"_s);
        made.start(now - 55min);
        Capabilities can;
        can.background = false;
        can.title = u"first_prompt"_s;
        events.last().capabilities = can;
        made.work(now - 55min, now - 4min);
        made.tokens(88000, 272000);
        events.last().tokens->model = u"gpt-5-codex"_s;
        Event &asks = made.add(EventType::InputRequired, now - 4min);
        asks.nativeEvent = u"PermissionRequest"_s;
        asks.origin = EventOrigin::Hook;
        asks.confidence = Confidence::Announced;
        asks.needs = Needs{u"approval"_s, {}, u"Bash"_s, {}};
    }
    {
        // Of one that does not: it is guessed from its silence.
        Maker made(events, u"tides"_s, u"example/site"_s, u"desktop"_s, u"home"_s,
                   u"Draw the tides as a chart"_s, u"antigravity"_s);
        made.start(now - 40min);
        Capabilities can;
        can.approval = Capabilities::Wait::Inferred;
        can.sessionEnd = false;
        can.tokens = Capabilities::TokenUse::PerTurn;
        can.contextWindow = false;
        can.title = u"first_prompt"_s;
        events.last().capabilities = can;
        made.turn(now - 40min, now - 15min);
        made.tokens(31000, 0);
        events.last().tokens->model = u"gemini-3-pro"_s;
        made.work(now - 12min, now - 7min);
        made.tasks({u"Ask the harbor's service for the tides"_s,
                    u"Take them from the printed table instead"_s, u"Draw the chart"_s},
                   2, now - 9min);
        events.last().tasks->first().status = Task::Status::Failed;
        Event &runs = made.add(EventType::ToolStart, now - 7min);
        runs.nativeEvent = u"PreToolUse"_s;
        runs.origin = EventOrigin::Hook;
        runs.tool = u"run_command"_s;
        runs.worryAfter = 20s;
    }
    {
        // Known from its summary only.
        Maker made(events, u"unknown"_s, u"example/tools"_s, u"server"_s, u"home"_s,
                   u"Renew the certificates"_s);
        made.summary(now - 15min, u"Two of five are renewed."_s);
    }
    return events;
}

QList<Event> fewEvents(Time now)
{
    QList<Event> events;
    {
        Maker made(events, u"few-login"_s, u"example/shop"_s, u"laptop"_s, u"work"_s,
                   u"Fix the login button"_s);
        made.start(now - 50min);
        made.work(now - 50min, now - 4min);
        made.tokens(48000);
        made.tasks({u"Find every use of the old layout"_s, u"Move the button on the login page"_s,
                    u"The same on the registration page"_s, u"Run the tests"_s},
                   2, now - 12min);
        made.repos({repo(u"example/shop"_s, u"fix-login"_s, now - 4min)});
        Event &asks = made.add(EventType::InputRequired, now - 4min);
        asks.needs = Needs{
            u"question"_s, u"Should I change the print view too, or leave it as it is?"_s, {}, {}};
        asks.needs->options = {u"Change it too"_s, u"Leave it"_s};
    }
    {
        Maker made(events, u"few-taxes"_s, u"example/shop"_s, u"desktop"_s, u"work"_s,
                   u"Charge the new tax rates"_s);
        made.start(now - 95min);
        made.work(now - 95min, now - 1min);
        made.tokens(72000);
        made.repos({repo(u"example/shop"_s, u"new-tax-rates"_s, now - 2min)});
        made.pull(now - 20min, pullUrl(u"example/shop"_s, 150));
        for (const auto &[id, task] :
             {std::pair{u"a"_s, u"Test the rates of each country"_s},
              std::pair{u"b"_s, u"Compare the invoices with last month's"_s}}) {
            Event &subagent = made.add(EventType::SubagentStart, now - 6min);
            subagent.subagentId = id;
            subagent.subagentType = u"general-purpose"_s;
            Event &details = made.add(EventType::Details, now - 6min + 1s);
            details.subagentId = id;
            details.subagentTask = task;
        }
        Progress report;
        report.percent = 70;
        report.done = 3;
        report.total = 5;
        report.etaSeconds = 20 * 60;
        report.everySeconds = 10 * 60;
        report.now = u"Testing the rates, and comparing the invoices with last month's"_s;
        made.progress(now - 1min, report);
    }
    {
        Maker made(events, u"few-release"_s, u"example/shop"_s, u"desktop"_s, u"work"_s,
                   u"Prepare release 4.2"_s);
        made.start(now - 3h);
        made.work(now - 3h, now - 13min);
        made.tokens(61000);
        made.repos({repo(u"example/shop"_s, u"release-4.2"_s, now - 14min)});
        made.pull(now - 14min, pullUrl(u"example/shop"_s, 140));
        Event &end = made.add(EventType::TurnEnd, now - 12min);
        end.waitPr = pullUrl(u"example/shop"_s, 140);
        Progress report;
        report.percent = 85;
        report.done = 4;
        report.total = 5;
        report.etaSeconds = 18 * 60;
        report.now = u"The checks of the release branch"_s;
        made.progress(now - 11min, report);
    }
    {
        Maker made(events, u"few-blog"_s, u"example/site"_s, u"laptop"_s, u"home"_s,
                   u"Dark theme for the blog"_s);
        made.start(now - 2h);
        made.turn(now - 2h, now - 34min);
        made.tokens(43000);
        made.summary(now - 34min, u"Both themes work."_s);
    }
    {
        Maker made(events, u"few-notes"_s, u"example/notes"_s, u"desktop"_s, u"home"_s,
                   u"Sort the notes by month"_s, u"codex"_s);
        made.start(now - 50min);
    }
    return events;
}

Session withForge(Session session, Time now)
{
    const QString id = session.id.section(u':', -1);
    const auto add = [&](const QString &name, const QString &dir, const QList<PullStatus> &pulls) {
        RepoStatus status;
        status.repo = u"github.com/"_s + name;
        status.dir = dir;
        status.pulls = pulls;
        session.forge.append(status);
    };
    const auto pull = [now](const QString &name, int number, const QString &title) {
        PullStatus pull;
        pull.url = pullUrl(name, number);
        pull.number = number;
        pull.title = title;
        pull.state = u"open"_s;
        pull.polledAt = now - 20s;
        return pull;
    };
    if (id == "checkout"_L1) {
        PullStatus open = pull(u"example/shop"_s, 123, u"Keep the login button in its row"_s);
        open.review = u"approved"_s;
        open.mergeable = u"mergeable"_s;
        open.mergeQueue = 2;
        open.checks = checks(14, 0, 3, 2, 4);
        PullStatus merged = pull(u"example/shop"_s, 119, u"Show the label"_s);
        merged.state = u"merged"_s;
        add(u"example/shop"_s, u"."_s, {open, merged});
    } else if (id == "prices"_L1) {
        PullStatus open = pull(u"example/shop"_s, 131, u"One way to round"_s);
        open.review = u"changes_requested"_s;
        open.mergeable = u"conflicting"_s;
        open.checks = checks(9, 2, 0, 0);
        add(u"example/shop"_s, u"."_s, {open});
    } else if (id == "release"_L1) {
        PullStatus open = pull(u"example/shop"_s, 140, u"Release 4.2"_s);
        open.draft = true;
        open.checks = checks(3, 0, 5, 12);
        // What went into it: more than a row has room for.
        QList<PullStatus> pulls{open};
        const QStringList titles{
            u"Say why a card was refused"_s,          u"Keep the cart for a guest"_s,
            u"Load the pictures of a list later"_s,   u"Send the receipt again on request"_s,
            u"Round each line of the invoice once"_s, u"Show the delivery date"_s,
            u"Remember the last address"_s,           u"Name the tests after what they check"_s};
        for (const QString &title : titles) {
            pulls << pull(u"example/shop"_s, 139 - int(pulls.size()), title);
            pulls.last().state = u"merged"_s;
        }
        add(u"example/shop"_s, u"."_s, pulls);
    } else if (id == "site"_L1) {
        PullStatus merged = pull(u"example/site"_s, 18, u"Dark theme"_s);
        merged.state = u"merged"_s;
        add(u"example/site"_s, u"."_s, {merged});
        // Released after the merge: the tag's runs go on.
        TagStatus tag;
        tag.name = u"v2.3.0"_s;
        tag.url = u"https://github.com/example/site/releases/tag/v2.3.0"_s;
        tag.sha = QString(40, u'e');
        tag.checks = checks(4, 0, 2, 3);
        tag.polledAt = now - 20s;
        session.forge.last().tags = {tag};
    } else if (id == "taxes"_L1) {
        const auto one = [&](const QString &dir, int number, const Checks &its) -> PullStatus & {
            PullStatus open = pull(u"example/"_s + dir, number, u"Read the tax rates"_s);
            open.mergeable = u"mergeable"_s;
            open.checks = its;
            add(u"example/"_s + dir, dir, {open});
            return session.forge.last().pulls.last();
        };
        one(u"shop"_s, 150, checks(16, 0, 0, 0)).review = u"approved"_s;
        one(u"shop-api"_s, 88, checks(9, 0, 2, 1));
        one(u"shop-cart"_s, 41, checks(7, 0, 0, 0)).review = u"approved"_s;
        one(u"shop-invoices"_s, 63, checks(12, 0, 0, 0));
        one(u"shop-reports"_s, 27, checks(5, 0, 0, 0));
        one(u"shop-admin"_s, 35, checks(8, 0, 0, 0)).mergeable = u"conflicting"_s;
        one(u"shop-mail"_s, 12, checks(4, 1, 0, 0));
        one(u"shop-search"_s, 19, checks(6, 0, 0, 0)).review = u"changes_requested"_s;
        add(u"example/shop-docs"_s, u"shop-docs"_s, {});
        session.forge.last().status = u"not_pushed"_s;
    } else if (id == "few-taxes"_L1) {
        PullStatus open = pull(u"example/shop"_s, 150, u"Read the tax rates"_s);
        open.review = u"approved"_s;
        open.mergeable = u"mergeable"_s;
        open.checks = checks(16, 0, 0, 0);
        add(u"example/shop"_s, u"."_s, {open});
    } else if (id == "few-release"_L1) {
        PullStatus open = pull(u"example/shop"_s, 140, u"Release 4.2"_s);
        open.mergeable = u"mergeable"_s;
        open.checks = checks(12, 0, 5, 3);
        add(u"example/shop"_s, u"."_s, {open});
    } else if (id == "search"_L1) {
        add(u"example/shop"_s, u"."_s, {});
        session.forge.last().status = u"not_pushed"_s;
    }
    // As the collector works it out, with its minute of grace after work (M20).
    session.status = statusOf(session);
    session.work = workOf(session, now, std::chrono::minutes(1));
    return session;
}

QList<Session> many(int count, Time now)
{
    using enum SessionState;
    constexpr SessionState states[] = {Working, Finished, NeedsInput, Background,
                                       Idle,    Working,  Error,      Ended};
    QList<Session> sessions;
    for (int i = 0; i < count; ++i) {
        Session session;
        session.id = u"claude:many-%1"_s.arg(i);
        session.agent = u"claude"_s;
        session.machine = u"machine-%1"_s.arg(i % 4);
        session.accountId = session.account = u"account-%1"_s.arg(i % 3);
        session.project = u"example/project-%1"_s.arg(i % 24);
        session.title = u"Session number %1, which does something with a longer title"_s.arg(i);
        session.titleSource = TitleSource::Custom;
        session.state = states[size_t(i) % std::size(states)];
        session.startedAt = now - 5h - std::chrono::seconds(i);
        session.lastEventAt = session.stateSince = now - std::chrono::seconds(i * 37 % 9000);
        session.summary = u"A summary of some length, as one of these has: what was done, what is "
                          u"left, and what stands in the way of it. Number %1."_s.arg(i);
        session.summaryAt = session.lastEventAt;
        session.times = {3600 + i, 600, 1200};
        Tokens tokens;
        tokens.context = 1000 * (i % 200);
        tokens.window = 200000;
        session.tokens = tokens;
        session.repos = {repo(u"example/project-%1"_s.arg(i % 24), u"branch-%1"_s.arg(i), now)};
        if (session.state == NeedsInput)
            session.needs = Needs{u"question"_s, u"Shall I go on with number %1?"_s.arg(i), {}, {}};
        sessions.append(session);
    }
    return sessions;
}

QList<Event> manyEvents(int count, Time now)
{
    QList<Event> events;
    for (int i = 0; i < count; ++i) {
        const Time start = now - 3h - std::chrono::seconds(i * 13);
        Maker made(events, u"many-%1"_s.arg(i), u"example/project-%1"_s.arg(i % 24),
                   u"machine-%1"_s.arg(i % 4), u"account-%1"_s.arg(i % 3),
                   u"Session number %1"_s.arg(i));
        made.start(start);
        made.turn(start, start + 30min);
        made.summary(start + 30min, u"What number %1 did"_s.arg(i));
        if (i % 3 == 0)
            made.work(now - 5min, now - 1min);
    }
    return events;
}

} // namespace highraven::samples
