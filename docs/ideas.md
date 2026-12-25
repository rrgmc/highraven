# Ideas for later

What could be worth building one day, and is not planned. Each idea says what it is, why it waits, and what to decide or check first. When one is chosen, it becomes a milestone in [milestones.md](milestones.md) and leaves this list.

## Subagents in the details window

The [details window](design.md#session-details) says how many subagents run ("2 subagents"), and not which. A section **Subagents** could list them, each under the one that started it, with its type, its state and how long it has worked. Those that ended could stay for some minutes, greyed.

Seen in [ClaudeSessionMonitor](https://github.com/avatorl/ClaudeSessionMonitor), which lists each one with its task, its type, its current step and its state: running, silent for 15 minutes, failed, stopped or finished.

- **What is there already:** the collector keeps the type, the start and the last event of each subagent that runs. The API gives only their number.
- **A first version** could show the type and the times alone. Then nothing new leaves the machine.
- **To decide:** whether the task may leave the machine too. It is one line that the session wrote for its subagent, such as "Find all product filters", and says far more than the type. The list in [Security and privacy](design.md#security-and-privacy) would change with it.
- **To check:** where the task and the parent come from. Claude Code writes them in `<session id>/subagents/agent-<id>.meta.json` (`description`, `agentType`, `toolUseId`, `spawnDepth`, and `parentAgentId` for some of those that another subagent started, 51 of 4,061 files on one Mac). The file is not documented. Seen with 2.1.355.
- **Why it waits:** it helps only when many subagents run at once.

## A narrow strip that stays on top

A small window over all others, at the top of the screen: a count for each state in its colour, and a button for the session that needs me, which goes to it. A click on the rest opens the main window. It is for a computer with one screen, where a dashboard is not in sight.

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
