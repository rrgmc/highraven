# Ideas for later

What could be worth building one day, and is not planned. Each idea says what it is, why it waits, and what to decide or check first. When one is chosen, it becomes a milestone in [milestones.md](milestones.md) and leaves this list.

## A narrow strip that stays on top

A small window over all others, at the top of the screen: a count for each state in its color, and a button for the session that needs me, which goes to it. A click on the rest opens the main window. It is for a computer with one screen, where a dashboard is not in sight.

Seen in [VitalSignsStrip](https://github.com/avatorl/VitalSignsStrip), earlier ClaudeSessionMonitor, as its collapsed window.

- **What it could reuse:** the numbers on [the Dock icon](design.md#the-numbers-on-the-dock-icon) count sessions through a filter already, and the strip could have a filter for each of its numbers in the same way.
- **To decide:** whether it hides while another program fills the screen, where it goes with several monitors, and whether it is one more kind of dashboard window or a thing of its own.
- **To check:** a window that stays on top on every Space of macOS, and on every virtual desktop of Windows.
- **To keep in mind:** [M27](milestones.md#m27-a-session-list-under-an-icon), which is not decided either, would show a session list after a click on an icon. The strip would show its counts all the time.
- **Why it waits:** the notifications, the tray icon and the numbers on the Dock icon tell most of it. It would be worth most on Windows, which has no such numbers.

## A notice when a limit is over

A session that stopped at a usage limit says when it can go on: "5-hour limit, resets at 07:00". Nothing tells me when that time has come. One notice for the account could say it, with the sessions that wait for it: "The 5-hour limit is over. 3 sessions can go on."

[Coral](https://github.com/subgentic/coral) goes further and can resume such agents by itself. High Raven only watches, so it would only tell.

- **What is there already:** [why a turn failed](protocol.md#why-a-turn-failed), with the time when the limit is over. Nothing new leaves the machine.
- **To decide:** whether it is on at first, and whether it stays silent when I have already gone on with all of them.
- **To keep in mind:** the time is not always known. Codex's failed request has none, so there it needs the limits of [M13](milestones.md#m13-account-usage).
- **It goes well with** M13, which could also count how often each account reached a limit, for each day. Coral shows such a count.

## OpenCode as another agent

Sessions of [OpenCode](https://opencode.ai) beside those of the [other agents](other-agents.md). It announces its approvals, its questions, my answers to them and its work in the background, so few waits would need a guess.

What follows is from the documentation and the source of [version 2.6.7](https://github.com/anomalyco/opencode/tree/v2.6.7), read in December 2026. Nothing was tried.

**Its events fit [our states](protocol.md#states),** and none has to be added:

| State | OpenCode's event |
|---|---|
| `idle` | `session.created` |
| `working` | `session.execution.started`; after a wait `permission.replied`, `form.replied` or `form.cancelled` |
| `needs_input` | `permission.asked`; `form.created` for a question |
| `background` | `experimental.job.updated`, which names shells, subagents and more, with their status |
| `finished` | `session.execution.succeeded`; `session.execution.interrupted`, with the reason `user`, `shutdown`, `superseded` or `inactivity` |
| `error` | `session.execution.failed`, with a type and a message |
| `ended` | nothing that fits: only `session.archived` and `session.deleted` |

- **A first version** could be a small plugin in `~/.config/opencode/plugins/`, which OpenCode loads for every project ([documentation](https://opencode.ai/docs/plugins/)). It would hand each event to our hook, and an adapter in the watcher would do the rest.
- **What the protocol lacks:** an event that says that a wait is over. A `tool.end` stands in for it now.
- **To decide:** how a session shows that waits to try again. `session.retry.scheduled` says when it will. Without a rule for it, the session would read "Working" and then "Possibly stuck".
- **To decide:** when a session is over. By default [one server in the background](https://opencode.ai/docs/cli/) owns the sessions of all local clients, so its process says nothing of a single one.
- **To check:** whether a plugin can hold a session up. It reads a stream of events and is not called before each step, so probably not.
- **To check:** whether an event comes twice, since a plugin may be loaded once for each project, and whether the desktop app uses the same server.
- **To keep in mind:** a plugin is TypeScript or JavaScript that runs inside OpenCode's server, unlike the hooks of the other agents. An error in it must not reach the session.
- **To keep in mind:** version 2 has another interface for plugins than version 1, so only version 2 is worth supporting. Its event for work in the background is marked as experimental.
- **Why it waits:** no agent is added for now beyond the [planned ones](other-agents.md#steps), as decided on 2026-12-31. Of these, Gemini CLI, Cursor and Grok are still to be built. If that changes, OpenCode could go before Cursor, which announces neither approvals nor questions.

## Token use for each day

How many tokens each account used on each day and with which model, for the last 30 days. It would stand beside [the plan's limits](milestones.md#m13-account-usage), which say how much is left and not where it went.

Seen in [easelbot](https://github.com/jscr3ator/easelbot)'s page **Usage**, which reads the transcripts of Claude Code and Codex, also of sessions that it did not start. It keeps only counts, days, models and the IDs of replies, and reads on from where it stopped.

- **What is there already:** the watcher counts the tokens of each session, with the model. It keeps no days, and knows no session from before the hooks were installed.
- **To decide:** whether the transcripts of sessions that the board never had count too. Only sums would leave the machine: the day, the account, the model and the four counts.
- **To keep in mind:** a reply can be in several files, since [a fork begins with a copy](claude-code.md#the-transcript), and a session that moves to another folder can leave its old file behind. On one Mac, counting each file by itself gave 17% too much, nearly all of it from moved sessions. So each reply counts once, by its ID, over all files.
- **To check:** how long the first read takes, with files of over 100 MB.

## When a plan's limit will be reached

The [Usage panel](design.md#account-usage) says how much of a limit is used and when it starts again. It could also say whether the limit will be reached before that, and when: "full at about 16:30, starts again at 18:00".

Seen in [claudeMon](https://github.com/todddube/claudeMon), a terminal dashboard for Claude Code. It gives three estimates: from the recent use (the last hour of a 5-hour limit, the last day of a weekly one), from the average since the limit started, and from its busiest stretch.

- **What is there already:** a reading every 10 minutes for each account in use. The collector [keeps only the newest one](collector.md#account-usage), so it would have to keep a short history. No new kind of data would leave the machine.
- **To keep in mind:** nobody reads while an account is not in use here, and it can be used on a phone or on the web meanwhile. claudeMon leaves a rise of a point or more after 15 minutes without a reading out of the rate, and shows it as use that it cannot place. Our gap has to be longer than the interval, which can be up to 60 minutes.
- **To keep in mind:** within one limit the use never falls, so a lower reading is an old one. After the limit started again, the readings from before say nothing.
- **To keep in mind:** with too few readings it should say so, and give no time.
- **To decide:** whether to show one estimate or a range, and whether it comes before or with the notice of [M13](milestones.md#later) for a limit that is nearly used up.
- **Why it waits:** M13 needs its day of use with real accounts first.

## Claude's limits as JSON

The watcher reads how much of a plan is used [from text](claude-code.md#the-plans-limits), whose wording changes between versions. Claude Code also saves the same numbers as JSON, in `cachedUsageUtilization` of `.claude.json`. The watcher could read them there when it cannot read the text.

Seen in [Tokometer](https://github.com/sidharth-venadan/tokometer), a menu bar app for macOS, which reads only the JSON.

- **What was seen** (2.1.358, macOS, one account): the watcher's own call of `/usage` renews it, and `fetchedAtMs` says when. `limits` has an entry for each limit, with `group` (`session` or `weekly`), `percent`, `resets_at` in ISO 8601 with the year, and the model in `scope`. The percentages and times were those of the text.
- **What it would have saved:** at the end of December 2026 the text began to name the year, and High Raven showed no time for the weekly limits until it was changed.
- **Not in place of the text:** neither is documented, and a second way is worth most when the first one fails. The text also comes with the answer, and needs no file.
- **To keep in mind:** the numbers count only when `fetchedAtMs` is later than the start of our call. Without a call they can be days old.
- **To keep in mind:** the file also has the account's name and email address, and its projects. Only this key may be used, and nothing else of it logged or kept.
- **To keep in mind:** Claude Code writes the file while sessions run, so a read can find half of it. The place differs too: `~/.claude.json` for the usual folder, and `.claude.json` inside any other config folder.
- **To check:** whether each version that High Raven meets saves it, and whether it is the same on Windows.
- **Why it waits:** the text can be read again, and a wording that changes is told in the panel, the log and `status`.

## Where merged work is now

A session whose pull requests are all merged has the badge "merged", and that is the last that its line says of them. In a repository where work goes through an integration branch, it may still wait for its promotion and its release. The pull request could say how far it came: merged into `next`, on `master`, or in `v1.3.1`.

Seen in [Coral's Merges view](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/merges-view.md), which shows each change as waiting, landed or released, with the tag that holds it. When it cannot tell, it says "unknown" and why.

- **What is there already:** a tag that the session pushed itself, with its checks, and a push to the default branch ([work](protocol.md#work)). Missing is a promotion or a release that another session made, or that I made by hand.
- **A first version** could show it in the details window and in the tooltip of the pull request's chip alone.
- **To decide:** whether a session can be found by it, such as all that is merged and not released.
- **To check:** what it costs to ask GitHub and GitLab whether a branch or a tag holds a commit, and how to find a pull request that was squashed or rebased.
- **To keep in mind:** the poller stops an hour after a session ends, and a release can come weeks later. It would need a slow round of its own, for each repository and not for each session.

## A note on any session, and finding old ones

A short text of my own on a session, whatever its level, that stays until I remove it. Now only a session with a [level](protocol.md#attention) other than Normal can have a note, and the note of On Hold or Muted goes with the level at my next prompt.

Coral has [notes, tags and a search](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/session-history.md) over all past sessions.

- **What is there already:** the note of a level, on the session's line and in its details, and [a title of my own](design.md#renaming-a-session), which lasts and can say what a session is about. The [search](design.md#searching) finds both, and the newest summary, but an archived session only in a list that shows archived ones.
- **To decide:** whether the search should offer the archived ones by itself when nothing else fits, and whether it should also look in older summaries.
- **To decide:** how it stands beside the note of a level: one note for both, or two. As a [mark](protocol.md#marks), which a secondary trades with its primary, it would be a kind of its own, as the title is.
- **To keep in mind:** the collector can search only what it has. Prompts, replies and transcripts stay on their machine, so Coral's search in the text of the conversations is not possible here.

## Local checks that passed, and changes since

A session could say that its tests passed, and take it back once the code changed: "Tests passed", then "Changed since the tests". It would help most where a pull request runs no CI, as in our own branch `next`.

Seen in [ActraDeck](https://github.com/actradeck/actradeck), a local web dashboard for Claude Code and Codex. It knows test, lint, type check, build and format commands, and compares the state of the repository after the check with the one now. Its [design record](https://github.com/actradeck/actradeck/blob/main/docs/adr/0015-evidence-based-completion.md) has the rules.

- **What is there already:** the watcher sees the command line of each call that succeeded, and reads each repository's branch and commit without running git.
- **A check that failed** has to count too, or an older "passed" stays. The watcher hears of a [call that failed](claude-code.md#a-call-that-failed), but reads only its tool so far, and not its command.
- **To decide:** how a change is noticed. A new commit and an edit with the agent's own tools are seen now. A file that a shell command changed is not, unless git is asked.
- **To decide:** which commands count. Known programs such as `ctest` and `pytest` are simple. `task test` or `npm test` is a guess from a name, so a list of my own for each project may be better.
- **To decide:** the kind of check, its result and its time would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change. The command would stay.
- **To keep in mind:** it is easy to say "passed" wrongly: `pytest | tee log`, `npm test || true` and a command in the background all end well after a failure. When in doubt it has to say nothing.
- **To keep in mind:** it says what ran, and not that the work is right.

## Finished, with something open

A session whose turn ended reads the same whether all of its work is done or not. It could say "Finished, 2 open" when steps of its list are not done, or when the last run of a check failed.

Seen in [OpenBar](https://github.com/wrr-studio/OpenBar), whose [handoff](https://github.com/wrr-studio/OpenBar/blob/main/docs/session-handoff.md) counts both. With its previews turned on, it also counts what the reply lists under a heading such as "Next steps".

- **What is there already:** an unfinished list shows as "4/6" beside the title, also after the turn. The new part is the failed check, and one count for both.
- **The checks** are those of [the idea above](#local-checks-that-passed-and-changes-since), with the same questions of which commands count and what leaves the machine. This one needs only the failed ones: a check that ran again and passed is no longer open.
- **It is safer than "passed":** a command that ended with an error did fail in most cases. A few use an error for something else, such as a formatter that found files to change.
- **To decide:** whether a list that [may be out of date](protocol.md#how-old-a-list-of-tasks-is) counts. Its open steps can be done long since.
- **To decide:** whether it is only shown, or can also be found with a filter. It should not notify: the agent often leaves a step open on purpose.
- **Not from the reply's text:** "Next steps" is often a list of offers, and a guess from words would count them as work.

## Two sessions in one checkout

Two sessions that change the same checkout can overwrite each other's work, and nothing on the board says so. Each could name the other: "Also changed by: Fix the login page".

Seen in [agent-supervisor](https://github.com/mkh01/agent-supervisor), a local web dashboard for Claude Code. It compares the files that the sessions of one folder edited in the last 2 hours, and the tasks of their subagents.

- **What is there already:** each session's [repositories](watcher.md#repositories), with the branch, whether it is a worktree, and when the session last changed something there (`changed_at`). A first version could compare these in the collector, and nothing new would leave the machine.
- **One checkout can be told from another** by the machine, the repository, the branch and whether it is a worktree, as git does not check out one branch in two worktrees unless it is forced to. Only two clones of one repository on the same branch look the same.
- **To keep in mind:** `changed_at` also counts a push and a merge. Sessions with worktrees of their own do both in the main checkout, so it would be named all the time. Either only worktrees count, or the watcher has to tell an edit and a commit from the rest.
- **To keep in mind:** files that a shell command changed are not seen before the commit, so a warning often comes late, and comparing the files says little. Nor is it known whether a session that has ended left changes that are not committed.
- **To decide:** how recent a change has to be. Two hours is a good start.
- **To keep in mind:** sessions that each have a worktree are the usual case here, and must never show it. Their conflicts are [an idea of their own](#a-merge-conflict-before-the-merge).
- **Why it waits:** it is rare, and much of it would be missed. On one Mac, the transcripts of Claude Code from 12 to 26 December 2026 had 13 pairs of sessions that changed the same worktree within 2 hours. In 9 of them one session followed the other, and in 4 they took turns. The main checkouts had 307 such pairs, all of them from pushes and merges. From 18 December on there were about 50 edits with the agent's own tool, beside some 2,700 git commands that change something.

## A merge conflict before the merge

Two sessions in worktrees of their own can change the same lines, and nobody knows before the second one merges. A session could say so while it still works: "Conflicts with `next`", or "Conflicts with: Fix the login page".

Seen in [kith](https://github.com/connorhriley/kith), a local tool that lists coding agents and keeps them off each other's files. [Its forecast](https://github.com/connorhriley/kith/blob/1fbfb7733463d25b593af5f638a7b3cf0ea8c371/internal/merge/forecast.go) was read on 2027-01-02 and not run.

**How kith does it:** it tries each merge with `git merge-tree --write-tree`, which needs Git 2.38 and touches no checkout, branch or index.

- **Uncommitted work counts:** it makes a commit of it from a copy of the index. New files count too, up to 200 of at most 1 MB each.
- **Nothing is left in the repository:** the objects go to a temporary folder (`GIT_OBJECT_DIRECTORY`), with the repository's own as alternates.
- **Each is tried against the target branch,** and against each other worktree that changed one of the same files. The same two commits are tried only once. It looks at 12 worktrees at most, and leaves out one where a merge or a rebase is under way.

**What it could be worth here:** the merges behind `next` from 19 December 2026 to 2 January 2027 were tried again, without those of the pull requests. Of 677, 127 had a conflict, and in 85 of these at least one file was not Markdown. That does not say how many an early warning would have prevented. A trial took 14 ms (median) and 75 ms at most, on one Mac, for two commits that were there already.

- **What is there already:** each session's [repositories](watcher.md#repositories), with the branch and whether it is a worktree. For a pull request, the forge says whether it conflicts with its target.
- **A first version** could look only at commits, and only at worktrees of sessions on the board.
- **To decide:** whether the watcher may run git. It reads the branch and the commit without it now. A trial would need a limit, a turn of its own in the background, and a rule for when to look, such as at a turn's end.
- **To decide:** what leaves the machine. That there is a conflict, and with which session, may be enough. The names of the files would be a new entry in [Security and privacy](design.md#security-and-privacy).
- **To decide:** what the target is: the default branch, or one such as `next`. kith takes the branch of the main checkout, which is `master` here and would be wrong.
- **To keep in mind:** the target is only as new as the last `git fetch`. The watcher should not fetch by itself.
- **To keep in mind:** only worktrees on one computer can be compared with each other.
- **To keep in mind:** a merge without a conflict can still break the code.
- **To keep in mind:** a conflict in a list that every branch adds to is common and quickly solved. So it should be shown, and not notify.

## Open in Codex

[Open in Claude](design.md#opening-a-session-in-its-own-app) goes to a session in Claude's desktop app. Codex has no such link here. Its threads in the ChatGPT app could have one: `codex://threads/<thread's id>`.

Seen in [kith](https://github.com/connorhriley/kith), which [opens it](https://github.com/connorhriley/kith/blob/1fbfb7733463d25b593af5f638a7b3cf0ea8c371/internal/fleet/jump.go) on macOS with the app `com.openai.codex`. Read on 2027-01-02. The link was not tried.

- **What is there already:** the field for a link that works [only on the session's own computer](protocol.md#links), and the button, which names the agent. `OpenLinks.cpp` lists the forms that may be opened, and would get this one.
- **Only for threads of the app:** kith goes by `originator` in the first line of the transcript, which is `Codex Desktop` or `codex_work_desktop` there.
- **To check:** that the link goes to the thread and does nothing else, also when the thread is archived or the app is closed, and whether it works on Windows.
- **To check:** that the `session_id` of our hooks is the thread's ID. kith takes them for the same.
- **To check:** what the link does for a session in a terminal. Claude's `resume` link takes such a session over, so until this is known they get none.
- **Why it waits:** only for the trial. It is small.

## What a session left running

A session can leave a development server or a test watcher behind, which keeps its port and its memory after the session is forgotten. The details could list them: "vite, port 5173, for 3 h".

Seen in [OpenBar](https://github.com/wrr-studio/OpenBar), which [lists such commands](https://github.com/wrr-studio/OpenBar/blob/main/docs/session-running.md) with their ports, also after the agent has exited. It can stop them too. High Raven only watches, so it would only tell.

- **What is there already:** Claude Code names its [work in the background](claude-code.md#work-in-the-background) at every turn's end, with the command line. The watcher knows [the process of a session](watcher.md#when-the-process-ends), and looks at no process below it.
- **A first version** could look below the agent's process, as OpenBar does: each command of an agent runs in a shell of its own. Then Codex is covered too, which does not say what it left running.
- **To check:** what it costs to list processes and their ports every few seconds, on each system. Only while the details are open, or once at a turn's end, may be enough.
- **To check:** which processes are the agent's own helpers, such as MCP servers. OpenBar tells them by when and how they started.
- **To keep in mind:** a server started with `nohup` or `disown` leaves the tree of its agent. OpenBar then guesses by the folder and the time, and marks it as a guess.
- **To keep in mind:** the terminals of Codex can share one process, so what runs below it can belong to several sessions.
- **To decide:** the program's name, the port and the time would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change. The command line would stay.
- **To decide:** whether an ended session stays on the board while something of it runs.

## A check against the real agents

Our tests use [stand-ins for the agents](../tests/watcher/CMakeLists.txt), which do what an agent did when they were written. So they do not notice when a new version of Claude Code or Codex renames a hook or changes a field. A check could run the real, newest programs with our hooks and see that the events still come.

Seen in [OpenBar](https://github.com/wrr-studio/OpenBar), whose [nightly check](https://github.com/wrr-studio/OpenBar/blob/main/docs/agent-compat.md) installs the newest release of each agent in an empty home folder and adds its hooks. Claude Code and Codex then run one turn against a small server that stands in for the model. It needs no account and no key, and uses no tokens. A failure opens an issue with the version and the step.

- **What is there already:** the watcher [tells when a format changed](watcher.md#when-a-format-changes), but only on a computer where it happened, and not when an event never comes. Every app has [a test mode](design.md#files-and-the-test-mode) with a folder of its own.
- **A first version** could be a task that I start by hand, such as `task agent-check`. One turn has a prompt, a tool call, an approval and an end, and the board has to show each.
- **To decide:** whether it also runs each night in CI. [Our rules](../AGENTS.md#build-and-test) allow no such run now. OpenBar's takes 5 to 15 minutes on standard Linux runners, for about 30 agents.
- **To check:** whether Claude Code and Codex still take another address for the model without a sign-in. OpenBar sets `ANTHROPIC_BASE_URL` for one, and a provider in `config.toml` for the other.
- **To keep in mind:** Codex runs a hook only once it is [trusted](codex.md), so the check has to trust ours in its own home folder.
- **To keep in mind:** it must never touch the real config folders, and each version comes from the internet. On a computer that is in use it needs a home folder of its own.
- **What it would not find:** changes in the desktop apps, in Antigravity, which needs a sign-in, and in the text of [the plan's limits](claude-code.md#the-plans-limits), which needs an account with a plan.
