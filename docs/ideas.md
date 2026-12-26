# Ideas for later

What could be worth building one day, and is not planned. Each idea says what it is, why it waits, and what to decide or check first. When one is chosen, it becomes a milestone in [milestones.md](milestones.md) and leaves this list.

## Subagents in the details window

The [details window](design.md#session-details) says how many subagents run ("2 subagents"), and not which. A section **Subagents** could list them, each under the one that started it, with its type, its state and how long it has worked. Those that ended could stay for some minutes, grayed.

Seen in [ClaudeSessionMonitor](https://github.com/avatorl/ClaudeSessionMonitor), which lists each one with its task, its type, its current step and its state: running, silent for 15 minutes, failed, stopped or finished.

- **What is there already:** the collector keeps the type, the start and the last event of each subagent that runs. The API gives only their number.
- **A first version** could show the type and the times alone. Then nothing new leaves the machine.
- **To decide:** whether the task may leave the machine too. It is one line that the session wrote for its subagent, such as "Find all product filters", and says far more than the type. The list in [Security and privacy](design.md#security-and-privacy) would change with it.
- **To check:** where the task and the parent come from. Claude Code writes them in `<session id>/subagents/agent-<id>.meta.json` (`description`, `agentType`, `toolUseId`, `spawnDepth`, and `parentAgentId` for some of those that another subagent started, 51 of 4,061 files on one Mac). The file is not documented. Seen with 2.1.355.
- **Why it waits:** it helps only when many subagents run at once.

## A narrow strip that stays on top

A small window over all others, at the top of the screen: a count for each state in its color, and a button for the session that needs me, which goes to it. A click on the rest opens the main window. It is for a computer with one screen, where a dashboard is not in sight.

Seen in the same program, as its collapsed window.

- **What it could reuse:** the numbers on [the Dock icon](design.md#the-numbers-on-the-dock-icon) count sessions through a filter already, and the strip could have a filter for each of its numbers in the same way.
- **To decide:** whether it hides while another program fills the screen, where it goes with several monitors, and whether it is one more kind of dashboard window or a thing of its own.
- **To check:** a window that stays on top on every Space of macOS, and on every virtual desktop of Windows.
- **Why it waits:** the notifications, the tray icon and the numbers on the Dock icon tell most of it. It would be worth most on Windows, which has no such numbers.

## A notice when a limit is over

A session that stopped at a usage limit says when it can go on: "5-hour limit, resets at 07:00". Nothing tells me when that time has come. One notice for the account could say it, with the sessions that wait for it: "The 5-hour limit is over. 3 sessions can go on."

Coral goes further and can resume such agents by itself. High Raven only watches, so it would only tell.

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
- **Why it waits:** Gemini CLI, Cursor and Grok come first in [M10](milestones.md#m10-other-agents). OpenCode could go before Cursor, which announces neither approvals nor questions.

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

## When a session's cache goes cold

Claude Code keeps a session's context in a cache, which goes cold when the session is not used for some time. The next prompt then writes the whole context again, which counts for more than reading it. A session could say until when its cache is warm, and how many tokens a later prompt would write.

Seen in claudeMon too, with the time left for each session.

- **How often it happens:** on one Mac, in 7 days of December 2026, main sessions had 61 such rewrites of more than 20,000 tokens. They came to 8.4 million tokens, 11% of all that these sessions wrote to the cache. The middle one was 109,000 tokens. 24 of them came less than an hour after the cache went cold.
- **What is there already:** the watcher reads the lines of the transcript that say it. `message.usage.cache_creation` has the tokens written for an hour (`ephemeral_1h_input_tokens`) and for 5 minutes (`ephemeral_5m_input_tokens`). There, nearly all replies of main sessions wrote for an hour, and those of subagents for 5 minutes. The time counts from the last reply, and the size is the context's.
- **To decide:** where it shows. The details window and the tooltip of the context size need no room on the line. No notification: there are enough of them.
- **To decide:** the time when the cache goes cold would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change.
- **To check:** whether other agents say how long their cache lasts. Without that they show nothing.
- **To keep in mind:** a warm cache is no reason to send a prompt that is not needed.

## The effort beside the model

A session shows its model, and not the effort that it runs with, such as `medium` or `high`. Both decide how fast it uses up a plan, and a wrong effort is easy to miss.

Seen in claudeMon too. Its plans have a warning for a subagent that runs with a higher effort than its session.

- **What is there already:** each reply in Claude Code's transcript has it, in `effort` beside `message`. The field is not documented. Seen in December 2026.
- **A first version** could show it after the model in the tooltip and in the details window. The list of [subagents](#subagents-in-the-details-window) could show it for each of them.
- **No warning:** on one Mac, in 7 days, 28 of 416 subagents ran with a higher effort than their session, all of them `high` under `medium`.
- **To decide:** it is one more word that leaves the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change.
- **To check:** whether a hook's input has it, which would be better than the transcript, and what the other agents say.

## Seen and unseen

A session counts as unseen from the moment it starts to need me, finishes its turn or fails, until I open it, click its notice or prompt it. A mark on its line shows it. The collector already knows which [notices were handled](collector.md#handled-on-one-device), on any device. So I can tell what is new since I last looked, which matters more as the board fills up.

Coral has a dot on each finished run of its automations that was not opened yet. Opening the run on one device clears the dot on all of them.

- **To decide:** what counts as opening it: the details window, the session's own app, or also selecting its line.
- **To keep in mind:** the collector has to keep it, so that what I saw on one computer is seen on all.
- **To keep in mind:** it says what is new, and never whose move it is. The status and the counts do not change with it.

## Where merged work is now

A session whose pull requests are all merged reads "Merged", and that is the last that its line says. In a repository where work goes through an integration branch, it may still wait for its promotion and its release. The pull request could say how far it came: merged into `next`, on `master`, or in `v1.3.1`.

Seen in [Coral's Merges view](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/merges-view.md), which shows each change as waiting, landed or released, with the tag that holds it. When it cannot tell, it says "unknown" and why.

- **A first version** could show it in the details window and in the tooltip of the pull request's chip alone.
- **To decide:** whether a session can be found by it, such as all that is merged and not released.
- **To check:** what it costs to ask GitHub and GitLab whether a branch or a tag holds a commit, and how to find a pull request that was squashed or rebased.
- **To keep in mind:** the poller stops an hour after a session ends, and a release can come weeks later. It would need a slow round of its own, for each repository and not for each session.

## A note on a session, and finding old ones

A short text of my own on a session, such as "waits for the answer of the design team", shown on its line and in its details. The [search](design.md#searching) would find it too.

Coral has [notes, tags and a search](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/session-history.md) over all past sessions.

- **Planned already:** a note with a level of attention, such as On Hold, in [M25](milestones.md#m25-attention-and-ongoing-sessions). Here it would be on any session.
- **What is there already:** the search finds an archived session by its title or its newest summary, but only in a list that shows archived sessions.
- **To decide:** whether the search should offer the archived ones by itself when nothing else fits, and whether it should also look in older summaries.
- **To decide:** whether a note is a [mark](protocol.md#marks), which a secondary trades with its primary, as the archive and the category are.
- **To keep in mind:** the collector can search only what it has. Prompts, replies and transcripts stay on their machine, so Coral's search in the text of the conversations is not possible here.

## Failed tool calls as a sign of life

A Claude Code session whose commands fail one after the other sends nothing, and after 20 minutes reads "Possibly stuck". A hook for a failed call would keep it "Working".

Seen in [ActraDeck](https://github.com/actradeck/actradeck), a local web dashboard for Claude Code and Codex, which installs `PostToolUseFailure` beside `PostToolUse`.

- **What is there already:** the watcher installs only [`PostToolUse`](claude-code.md#events-used), which comes for a call that succeeded. By the [documentation](https://code.claude.com/docs/en/hooks), read in December 2026, `PostToolUseFailure` comes after one that failed.
- **A first version** could send it as a `tool.end`, under the same [throttle](watcher.md#the-heartbeat-throttle). Then the protocol stays as it is, and nothing new leaves the machine.
- **It would also end a wait sooner:** an approval that I gave, for a command that then fails, without asking Claude Code's [list of sessions](watcher.md#an-approval-that-was-given).
- **To check:** whether a shell command that ends with an error comes as a failure, and what comes when I interrupt a call: the input has `is_interrupt`.
- **To keep in mind:** a hook that is new needs the hooks installed again in every config folder.

## Repeated failures

A session whose commands fail again and again reads "Working", as one that gets on does. Its line could say "3 failures in a row", so that I look before it has used up much of the plan.

Seen in [agent-supervisor](https://github.com/mkh01/agent-supervisor), a local web dashboard for Claude Code. It warns when the same action failed three times in 5 minutes, or when the last three actions all failed.

- **It needs** the [failed calls](#failed-tool-calls-as-a-sign-of-life) first.
- **A first version** could count in the watcher, which sees every call, and send only the number. The command and its error would stay on the machine.
- **To decide:** what counts as the same action. The same command line is simple, and an agent that changes one flag each time escapes it. Three failures in a row, whatever they were, need no such rule.
- **To decide:** the number would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change.
- **To check:** how often it would be wrong. A search that finds nothing and a test that is meant to fail end with an error too.
- **No notification:** there are enough of them. It would show on the line and in the details window.

## Local checks that passed, and changes since

A session could say that its tests passed, and take it back once the code changed: "Tests passed", then "Changed since the tests". It would help most where a pull request runs no CI, as in our own branch `next`.

Seen in ActraDeck too. It knows test, lint, type check, build and format commands, and compares the state of the repository after the check with the one now. Its [design record](https://github.com/actradeck/actradeck/blob/main/docs/adr/0015-evidence-based-completion.md) has the rules.

- **What is there already:** the watcher sees the command line of each call that succeeded, and reads each repository's branch and commit without running git.
- **It needs** the [failed calls](#failed-tool-calls-as-a-sign-of-life) first, or a check that failed is not seen and an older "passed" stays.
- **To decide:** how a change is noticed. A new commit and an edit with the agent's own tools are seen now. A file that a shell command changed is not, unless git is asked.
- **To decide:** which commands count. Known programs such as `ctest` and `pytest` are simple. `task test` or `npm test` is a guess from a name, so a list of my own for each project may be better.
- **To decide:** the kind of check, its result and its time would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change. The command would stay.
- **To keep in mind:** it is easy to say "passed" wrongly: `pytest | tee log`, `npm test || true` and a command in the background all end well after a failure. When in doubt it has to say nothing.
- **To keep in mind:** it says what ran, and not that the work is right.

## Why a session is possibly stuck

"Possibly stuck" means 20 minutes without an event, and one long command looks the same as a crash. The session could say what is still seen of it: "Claude Code runs, its transcript grew 2 min ago".

Seen in ActraDeck too, which lists the signs of life of a session, each with its age, and never says that it has stopped.

- **What is there already:** the watcher knows [the agent's process](watcher.md#when-the-process-ends) of most sessions, and where the transcript is. For a guessed wait, the [details window](design.md#session-details) already says what the guess is made from.
- **A first version** could show the signs in the details window alone.
- **It could also save notifications:** a session with a new sign of life could wait longer before it counts as stuck.
- **To check:** whether the transcript grows during a long command, and whether `claude agents --json` still says `busy` then. If neither tells a long command from a hang, only the text is worth having.
- **To decide:** how the signs reach the collector, as a silent session sends no events. The watcher would have to look at it by itself shortly before the limit.
- **To decide:** that the process runs and when the transcript grew would leave the machine, so the list in [Security and privacy](design.md#security-and-privacy) would change.

## Two sessions in one checkout

Two sessions that change the same checkout can overwrite each other's work, and nothing on the board says so. Each could name the other: "Also changed by: Fix the login page".

Seen in agent-supervisor too. It compares the files that the sessions of one folder edited in the last 2 hours, and the tasks of their subagents.

- **What is there already:** each session's [repositories](watcher.md#repositories), with the branch, whether it is a worktree, and when the session last changed something there (`changed_at`). A first version could compare these in the collector, and nothing new would leave the machine.
- **To check:** whether that is enough to tell one checkout from another. `dir` is relative to the session's folder, so two clones of one repository on the same branch look the same. If it is not, the watcher could compare, as it knows the whole paths of its computer's sessions.
- **To decide:** whether to compare files too. Two sessions in one checkout often work on different ones. Only the watcher could do it, since paths stay on the machine.
- **To decide:** how recent a change has to be, and whether a session that has ended with changes not committed still counts.
- **To keep in mind:** sessions that each have a worktree are the usual case here, and must never show it.

## A Claude Code mod as a source

A mod is a plugin whose module runs inside the session, unlike a hook, which is a program started for each event. It could tell the watcher what it now has to guess, to ask for or to read from the transcript.

Seen in agent-supervisor too, which connects to its sessions through one.

What follows is from the types that come with Claude Code 2.1.358. A small mod that only logs was tried with `claude -p`, and saw all of it but a parent: [what it saw](claude-code.md#mods).

| The mod's event or call | What it says | What it would help |
|---|---|---|
| `session.state` | `busy`, `waiting` with what it waits for, or `idle`, at each change | [an approval that was given](watcher.md#an-approval-that-was-given), for which the watcher asks `claude agents --json` |
| `session.stop`, `turn.complete` | that I pressed Stop, and why a turn ended | [a turn that is broken off](claude-code.md#a-turn-that-is-broken-off), which is read from the transcript |
| `session.measure` | how much of each limit is used, and when it starts again | [account usage](watcher.md#account-usage), which is read from the text of `/usage` |
| the same, `promptCache` | when the cache goes cold, and how many tokens would be written again | [the idea about the cache](#when-a-sessions-cache-goes-cold) |
| `$.agent.list()` | each subagent's task, type, state and parent | [the idea about subagents](#subagents-in-the-details-window) |
| `turn.step` | the model and the effort of each request | [the idea about the effort](#the-effort-beside-the-model) |

- **Beside the hooks, not in their place:** other agents have no mods, and an older Claude Code may not either.
- **The version:** mods came with 2.1.287, and `session.state` and `promptCache` with 2.1.333.
- **To check:** whether it loads in the desktop app, the IDE extensions and a terminal session, and on Windows.
- **To check:** an approval that I give. Only refused ones were tried.
- **To keep in mind:** a mod can hold a session up. A watcher that took the connection and never answered kept `claude -p` from ending for about 31 s, and for about 2 s with a limit of 200 ms on each request. Even that is too long for a rule that says a session is never slowed down.
- **To check:** how it reaches the watcher. agent-supervisor posts to a port on loopback, with a key from a file. With nothing listening the event is lost, unless the mod can use the spool.
- **To decide:** how it is installed. A mod is a plugin, so each config folder needs it, and the user would see it in their list of plugins.
- **To decide:** a subagent's task, the effort and the time of the cache would leave the machine, as in the ideas above.
- **To keep in mind:** it only watches. A mod can also answer approvals and send prompts, which is [answering from the board](running-sessions.md#answering-from-the-board) and a decision of its own.
