# Events, states and API

What the watcher sends, what the collector makes of it, and how the UI reads it.

## Principles

1. **Translate at the edge.** The watcher turns each agent's hook into neutral events. The collector's rules know neutral events only, never an agent's own event names.
2. **Newer only.** Every event has the time it happened. A late event, from a queue, never rolls back what a newer one set.
3. **Once only.** Every event has an ID, and a collector ignores one it already has.
   What a session is depends only on its events and the clock, never on the order they came in. Two events of the same millisecond are ordered by their place in a session's life, then by their ID.
4. **Absent means "not said".** An event without a field leaves what the collector has. An empty list says there are none.
5. **Say how it is known.** An event names the agent's own event behind it, so the UI can explain a state.

## The event

The envelope uses [CloudEvents](https://cloudevents.io/) attribute names, without its HTTP binding:

```jsonc
{
  "v": 1,
  "id": "…",                           // unique per event, from the hook's random ID
  "type": "turn.end",                  // neutral event, below
  "agent": "claude",
  "agent_version": "2.1.352",          // when the agent says
  "native_event": "Stop",              // the agent's own event name
  "origin": "hook", "confidence": "announced", // how it is known: below
  "capabilities": { … },               // what the agent can report: below
  "machine": "laptop",                 // from the watcher's config, not the host name
  "account_id": "…",                   // whose session it is: below
  "account_place": "~/.claude-work",   // where that account is signed in on this machine, for people
  "session_id": "…",                   // the agent's own ID
  "subagent_id": "…",                  // events from inside a subagent
  "turn_id": "…",                      // when the agent has one
  "time": "2026-12-18T10:30:00Z",
  "cwd": "…", "project": "example/shop", "title": "…", "title_source": "custom",
  "open": { "web": "…", "app": "…", "local": "…", "terminal": true }, // where it can be opened: below
  // more fields, by type: below
  "claude": { "remote_control": true } // an agent's own data, under its name
}
```

- **The session's key** is the pair (agent, the agent's own session ID), written `claude:<id>` in the API, which treats it as opaque. The machine and the account are attributes for grouping, not part of the key.
- **The time** is the machine's own. One that is more than 10 minutes ahead of the collector's clock is wrong, and the event then [counts with the time it arrived](collector.md#late-events). None is refused for its time.
- **The account** is [an ID that the watcher makes](watcher.md#accounts), opaque to everyone else and the same for one account on every machine. It can be missing: then what the session had counts. In a session and in the feed `account` is the name that the collector shows, left out while there is none, and a session has `account_id` and `account_place` too.
- **The title** is the custom one when the session has it (`title_source` `custom`), which I gave it or the agent's app shows ([Claude Code](claude-code.md#the-title), [Antigravity](antigravity.md#the-title)), else the first line of its first prompt (`prompt`), at most 80 characters. A custom title always wins; a prompt title is used only while the session has none.

### Whose a session is

The collector goes by the token that an event came with, not by what the event says of itself:

- **A session belongs to the machine that sent the first of its events,** also when that is only a summary. While that machine is paired, an event for it with another machine's token is refused, one of `refused` in the answer. The rest of the request counts, and the watcher drops the event and logs why.
- **It is free again when its machine is not paired any more.** The next machine that sends for it gets it. So a computer that was removed and pairs again goes on with its running sessions, whatever its name is then, as does one that moved to a new primary. A session from before the collector kept this belongs to nobody at first.
- **A machine that is paired under the same name** may go on with it too: that is the same computer, paired again without having been removed. If it has another name by then, remove the old entry. Only the sessions of the collector's own computer are never another one's, as that has one entry however often it pairs.
- **`machine` is the machine's to say,** as its user can change the name in the watcher's `config.json` after pairing, and the UI on it knows its own sessions by it. But the name of another paired machine is not taken: the event then counts with the name that its own machine was paired under.
- **[The owner's token](#the-collectors-own-machine) is no machine's.** What it sends counts for every session, and gives it to nobody. So does what the collector finds out itself, such as the end of a wait on CI.

### How it is known

| Field | What |
|---|---|
| `native_event` | the agent's own name of the event behind this one. It is only shown: no rule compares it |
| `origin` | where it comes from: `hook`, `protocol` (the agent's own protocol or notes, as a side source), `timer`, `text` (read from a reply or a transcript), `process` (the agent's process) or `liveness` (looking whether the session is still there) |
| `confidence` | `announced` when the agent said it, `inferred` when it is a guess |

Each may be left out, and then nothing is known of it: an event without `confidence` counts as announced. An end by `liveness` has none: the agent did not say it, and it is no guess. An unknown value is as one left out, and never a reason to refuse the event. `origin` is not called `source`, because that says how a session was opened.

### Capabilities

What the agent can report, since that differs by agent and by version:

```jsonc
"capabilities": {
  "needs": { "approval": "announced", "question": "inferred" }, // announced | inferred | none
  "subagents": true, "session_end": true,
  "tokens": "per_turn",      // none | per_turn | totals
  "context_window": false,   // whether the size of the model's window is known
  "background": false,       // whether it says that work goes on after a turn
  "title": "first_prompt"    // where titles come from, a word
}
```

- **Any event may carry it,** and the newest one of a session counts. The watcher sends it with the first event that it sees of a session, whichever that is: a resumed session of some agents has no `session.start`.
- **What is left out, or not known here, counts as reported in full** (`announced`, `true`, `totals`). So a session whose agent never said anything has no rule or note of its own. This one default serves every agent, and the collector needs no list of them.
- It is always written whole, since that something is missing has to be said.

### Links

`open` says where the session can be opened in its agent's own app or page ([design.md](design.md#opening-a-session-in-its-own-app)). Each field is absent when there is none:

| Field | Opens | For Claude |
|---|---|---|
| `web` | a page, on any computer or phone | `https://claude.ai/code/session_…` |
| `app` | the agent's app, on any computer that has it | `claude://claude.ai/code/session_…` |
| `local` | the agent's app, only on the session's own machine | `claude://claude.ai/epitaxy/local_…` |

`terminal` is no link: `true` says that the session runs in a terminal window, which [its own computer can show](design.md#showing-the-terminal), and it is left out otherwise. Any agent can have it. Nothing more of that terminal or its process is sent.

Every event of the session's own carries it, and it takes the place of what was there: `{}` says that there is none any more. A link of any other form is dropped on both sides. `GET /sessions` gives it as it is.

One hook call can make two events, such as a turn's end and the summary taken from its reply. Their IDs come from the hook's ID and a fixed suffix, so a retry makes the same ones.

### Event types

| Event | Meaning | Claude Code |
|---|---|---|
| `session.start` | a session opened or resumed; `source` says how | `SessionStart` |
| `turn.start` | I sent a prompt, or with `own` the agent goes on with one of its own | `UserPromptSubmit` |
| `input.required` | the session is blocked on me; carries `needs` | `PermissionRequest`, some `Notification` types |
| `tool.end` | a tool finished; the heartbeat of a working session | `PostToolUse` |
| `turn.end` | the turn ended; carries `stop_reason`, and `needs` when it ended by asking me something | `Stop` |
| `turn.idle` | the turn ended a while ago and I have not typed since: a reminder, not a new state | `Notification` `idle_prompt` |
| `turn.error` | the turn ended with an error; carries `failure` when it is known why | `StopFailure` |
| `subagent.start`, `subagent.end` | a subagent started, finished | `SubagentStart`, `SubagentStop` |
| `context.compact` | the context was compacted | `PreCompact` |
| `session.end` | the session closed; `reason` says why. Two are the watcher's own: `process_exit`, [the agent's process is gone](watcher.md#when-the-process-ends), and `archived`, [I archived it in the agent](watcher.md#a-session-that-was-archived) | `SessionEnd`, the watcher |
| `summary` | a summary of a few short lines | the watcher |
| `progress` | [how far the session says that it is](#progress) | the watcher |
| `pr.link` | pull requests linked by hand | the watcher |
| `details` | [more of the session or of a subagent](#details), which changes no state | [the mod](watcher.md#the-mod) |
| `seen` | [I looked at the session](#seen-and-unseen) in the agent's own app, up to `until` | [the watcher](watcher.md#a-session-that-i-read-in-the-desktop-app) |

The other agents' events are in [other-agents.md](other-agents.md#events). `tool.start` (a tool is about to run) exists in the protocol for them, and is sent only where a rule needs it.

### Fields by type

| Field | On | What |
|---|---|---|
| `stop_reason` | `turn.end` | `end_turn`, `cancelled`, `max_tokens`, `max_turn_requests`, `refusal` or `error` (the Agent Client Protocol's names, plus `error`) |
| `needs` | `input.required`, `turn.end` | `reason` (`approval`, `plan`, `question`, `confirmation`, `auth`, `other`; an agent's own are prefixed, such as `claude:elicitation`), `message` (the question, or [what an approval is for](watcher.md#what-an-approval-is-for)), `tool`, `subagent_id`, and `can_wait`, `true` when the agent does not stop for the answer ([below](#questions-that-can-wait)). Also `options` and `questions` ([below](#questions)) |
| `failure` | `turn.error`, `turn.end` | [why the turn failed](#why-a-turn-failed) |
| `tool` | `tool.start`, `tool.end` | the tool's name, as the agent has it |
| `worry_after_ms` | `tool.start` | for how long silence after it means nothing, when the agent says how long it waits for the tool. Between 1 s and 1 h. The watcher adds what the agent needs beyond its own limit |
| `repos` | any but `session.end` | the repositories the session works in ([watcher.md](watcher.md#repositories)): `[{"dir", "repo", "branch", "head_sha", "touched_at", "changed_at", "worktree"}]`, at most 10, the most recently touched first. `changed_at` is when the session last edited a file or committed there, and left out when it only looked. `worktree` is `true` for a git worktree, and left out for a main checkout |
| `last_seen_at` | `session.end` | when the session was last heard of. It is there only when nobody knows when the session ended: some time between the two |
| `pr_urls` | `tool.end`, `pr.link` | pull or merge request URLs, at most 5 |
| `tags` | `tool.end`, `pr.link` | the tags that the session pushed ([watcher.md](watcher.md#tags)): `[{"repo", "name"}]`, at most 5. A session keeps the 5 pushed last, each with `linked_at`, when it was pushed |
| `pushes` | `tool.end`, `pr.link` | the branches that the session pushed ([watcher.md](watcher.md#pushes-to-a-branch)): `[{"repo", "branch", "sha"}]`, at most 5. `sha` is as short as git writes it, and left out when it is not known. A session keeps the 10 pushed last, each with `pushed_at` |
| `background` | `turn.end` | `true` when the agent says that something it began goes on, and that it will go on itself when that is over: a command, or anything else that has no events of its own. The watcher sends it at every turn's end, with a question or without (M20). Left out otherwise |
| `offers_archive` | `turn.end` | `true` when the agent says that nothing is left to do, and [offers to archive the session](claude-code.md#questions-at-the-end-of-a-turn) in its own app. A `needs` beside it wins. A session has it until it goes on. Left out otherwise |
| `running_subagents` | `turn.end` | how many subagents the agent says still run, `0` to `100`, when it says so: Claude Code's `Stop` lists them. Left out by an agent that does not say ([Background](#background)) |
| `wait_pr` | `turn.end` | the CI wait the turn left armed: the pull request's URL, `ci` when it is not known, or `run` for a run of CI that no pull request is known to hold, such as a pushed tag's |
| `tokens` | `turn.end`, `subagent.end` | `model`, `effort` (how hard it thinks, in the agent's own word, when it says so), `context`, `window`, and the totals `input`, `cache_write`, `cache_read`, `output`, subagents included |
| `subagent_effort` | any with a `subagent_id` | the effort of that subagent's model, as in `tokens` |
| `cache`, `subagent_task`, `subagent_parent` | `details` | [below](#details) |
| `until` | `seen` | the time of the last event of the session that I have seen, [below](#seen-and-unseen) |
| `tasks` | any of the session's own | the list that the agent keeps of its work, whole: `[{"text", "status", "started_at"}]`, at most 30, each text one line of at most 160 characters. `status` is `pending`, `in_progress`, `completed` or `failed`, and one that is not known counts as `pending`. `started_at` is there for one in progress. It is sent when the list changed, and `[]` says that there is none any more |
| `unreadable` | any of the session's own | what the watcher [cannot read](watcher.md#when-a-format-changes) of this session, since the agent writes it in another way than it did: below. It is sent when that changed, and `[]` says that all is well again |
| `progress` | `progress` | [below](#progress) |
| `resumes` | `tool.end`, `turn.start` | the reports that go on at an interval after [a pause](watcher.md#on-demand): `{"of", "every_seconds", "until"}`. `of` is `progress` or `summary`, and the other two are those of [`progress`](#progress). When both go on with one event, it is a list of two of these. A session has the time of it as `progress_resumed_at` or `summary_resumed_at`, until its next report of that kind |
| `for_report` | `turn.start` | `true` when the prompt only asks for a summary or for the progress, by hand or [at an interval](watcher.md#on-demand), or to open the window. The session works, but it was asked nothing new: what it reported before is not out of date for it |
| `own` | `turn.start` | `true` when the prompt is [the agent's own](watcher.md#a-turns-end) and not mine, such as the one with which it goes on after work in the background, or a message of another session. Left out otherwise: then the prompt counts as mine |
| `summary`, `summary_source` | `summary` | [a few short lines](#a-summary), at most 8 with 600 characters in all; `auto` or `manual` |
| `every_seconds`, `until` | `summary` | how often one comes [at an interval](watcher.md#on-demand), and when that ends by itself, as in [`progress`](#progress). A session has them as `summary_every_seconds` and `summary_until` |

"The session's own" are all but `summary`, `progress`, `details`, `seen`, `pr.link` and `session.end`. `GET /sessions` gives `tasks` and `unreadable` as they are, and leaves out empty ones, with [how old the list is](#how-old-a-list-of-tasks-is).

A session has two times of a prompt. Neither counts one with `for_report`:

- **`last_prompt_at`** is the last `turn.start`, also with `own`. A summary from before it is out of date.
- **`my_prompt_at`** is the last one of mine: without `own`, and not a subagent's. It is left out while there is none. It stays when the log's events are deleted. [A progress](#progress) from before it is out of date.

What can be in `unreadable`; a name that is not known is shown as it is:

| Name | What is left out then |
|---|---|
| `tool_calls` | the commands and files of the agent's tools, and with them repositories and pull requests |
| `task_list` | `tasks` |
| `question` | `needs.message`, or that a turn ended by asking |
| `pull_requests` | links and CI waits from the agent's own tools for them |
| `app_link`, `remote_link` | `open.local`; `open.web` and `open.app` |
| `tokens` | `tokens`, or what is new in them |
| `steps` | that a turn was broken off, for an agent whose hooks do not say it |
| `account` | `account_id`, unless it was known before |

#### Why a turn failed

`failure` is `{"reason", "limit", "until"}`. It is left out when the agent does not say why, or says something that the watcher does not know. The agent's own message is never sent. `GET /sessions` gives it while the state is `error`, and [a notice](#the-live-stream) of the kind `error` carries it.

| `reason` | |
|---|---|
| `limit` | the account has used up what its plan allows. `limit` says which part, when it is known: `five_hours`, `week`, or `model_week` for the weekly limit of one model. `until` is when it is over |
| `too_many` | too many requests in a short time |
| `sign_in` | the agent's sign-in does not work |
| `billing` | the payment, or the account is on hold |
| `server` | the model's server failed or had too much to do |
| `model` | the model is not there, or not for this account |
| `too_long` | the reply was longer than it may be |
| `refused` | the server took the request for a wrong one |
| `max_steps`, `max_tokens` | the agent's own limit for one turn cut it off: of its steps, or of its tokens. The work is not done |

A reason that is not known is shown as none. The UI writes the time in its own zone, and "over since" once it has passed. A limit that is over does not change the state: the session waits for me to go on.

A turn that I broke off did not fail: its session is `finished`, and `GET /sessions` gives its `stop_reason`, `cancelled`, until the session goes on. The desktop's tooltip then says "You stopped it". `end_turn` is left out there.

The question, the steps and the summary are cleaned the same way on both sides: runs of white space become one space, the ends are trimmed, and a longer line is cut to 300 characters, ending in "…". The watcher also cuts any absolute local path in them to its last part.

### A summary

A summary keeps its line breaks (`cleanSummary()` in `src/protocol/Text.cpp`). Each line is cleaned as above, and empty ones and the marks around a block of code go. A line that starts with `-`, `*` or `•` and a space is a bullet, and is sent with `•`. More than 8 lines, or more than 600 characters in all, are cut, ending in "…".

The details of a session show the lines as they are. A list, a feed and the timeline make one line of them, where the bullets keep the parts apart: "4 of 9 pages are done. • Now: the address page".

## States

What the agent reports. [The status](#status) is made from it, and says whose move it is.

| State | Meaning |
|---|---|
| `idle` | open, no turn yet |
| `working` | a turn is running |
| `needs_input` | blocked on me, with a reason, and the question when there is one |
| `finished` | the turn ended, and nothing goes on: it asked nothing. Its time is idle, as that of `idle` |
| `background` | the turn ended, and work goes on: subagents, a task of its own, or a wait on CI |
| `error` | the turn failed |
| `ended` | the session closed |
| `unknown` | events arrive, but none has said yet what the session is doing |

**Possibly stuck** and **stale** are not states. They are read from the clock ([collector.md](collector.md#clocks)), and the state stays what the session last reported.

### Details

A `details` event says more of a session than its state. It is no sign of life: it neither changes the state nor `last_event_at`. It has one of two things, and is refused with neither:

- **Without `subagent_id`: `cache`**, `{"until", "tokens"}`. The agent's service keeps the session's context in a cache until then. `tokens` is what the next prompt after that writes again, and is left out when it is not known. The session keeps it as `cache` until its next `turn.start` or compaction, since a turn moves the time all along.
- **With `subagent_id`: `subagent_task`**, what the subagent was started for, one line of at most 160 characters, and **`subagent_parent`**, the ID of the subagent that started it. That is left out when the session itself did. It can come before the `subagent.start`.

A session has its subagents in **`subagent_runs`**, `[{"id", "type", "task", "parent", "effort", "started_at", "ended_at"}]`, by their start:

- Those that run, and those that ended up to 5 minutes before the session's last event. At most 30: those that run come first.
- What is not known is left out: `task` and `parent` without the mod, `effort` until the subagent's first tool, `started_at` when its start was not seen.
- `subagents` stays the number of those that run. It is higher than in the list when some starts were not seen ([Background](#background)).

### Status

The status says one thing at a glance: what the session is doing now. How its pull requests stand is never a part of it, as that hides whether the session works, waits or is done. That is its [work](#work), and the chips of the pull requests say it.

| Status | The UI says | When |
|---|---|---|
| `needs_you` | Needs you, Needs approval for [an approval](#approvals), or May need you for [a guess](#guessed-waits) | the state is `needs_input`: it asked something, and stopped for me |
| `failed` | Failed | the state is `error`: its turn ended with an error |
| `working` | Working | the state is `working`: a turn is running |
| `background` | Background | the state is `background`: the turn ended, and a subagent or a task of the agent's own goes on |
| `waiting` | Waiting | the state is `background` with only [a wait on CI](#waiting-on-ci): it goes on by itself |
| `finished` | Finished | the state is `finished`: the turn ended, and it asked nothing |
| `idle` | Idle | the state is `idle`: open, with no prompt yet |
| `set_aside` | Set aside | the session needs me, and I [set it aside](#setting-a-session-aside), or its [level](#attention) did: the state is `needs_input` or `error`, or it is possibly stuck |
| `ended` | Ended | the state is `ended` |
| `unknown` | Unknown | the state is `unknown` |

- **On the wire** a session has `"status": {"kind"}`. It is worked out for each answer and never stored, so its rules can change. An app that gets none, or a kind that it does not know, takes the one of the state.
- **"Finished" is said of the turn.** High Raven cannot know whether the whole job is done.
- **The words are short, and there is one per session.** If a status ever needs to say more, it gets an optional second part, and not more kinds.
- **What depends on me:** `needs_you`, `failed`, and a session that is possibly stuck and not ended: they wait for a decision of mine. The rest does not, `set_aside` included. Nor does a session whose [level](#attention) leaves it out: its `attention` has `counts: false`. The tray counts what depends on me, as `depend_on_you` in the collector's status (M19).

### Approvals

A session that stopped for a permission to use a tool needs an approval: its state is `needs_input`, its `needs` has the reason `approval`, and it is no [guess](#guessed-waits). It reads "Needs approval", with a padlock for a symbol, as it is often answered at a glance.

- **It is no status of its own,** but a part of `needs_you`. So the order, the groups, the counts and the notification settings treat it as before, and an app that does not know it says "Needs you".
- **A plan to approve is none.** It has to be read, so it is more like a question.
- **An approval that comes while a question is open** does not take its place: the session still reads "Needs you".
- **In a filter,** `status` takes `needs_approval`, which nothing has on the wire. An approval goes by both names: `needs_you` has the approvals too, `needs_you` without `needs_approval` is all else that needs me, and `needs_approval` alone is only the approvals. A collector that does not know the name finds none.
- **The feed** says "Asked for approval" in its line, and its change of state still reads "Needs you", as an entry does not say why. The filter knows it there too.

### Work

A finished turn says nothing of what became of its work: it can be merged, stuck on a conflict, or never pushed. So the collector works that out from what the [forges](collector.md#pull-requests-and-ci) say of the session's pull requests and branches. [Notifications](collector.md#notifications) go by it. The first that fits counts:

| Work | When |
|---|---|
| `pr_blocked` | an open pull request has a failed check (`checks_failed`), a conflict (`conflict`) or requested changes (`changes_requested`). The conflict of a draft does not count, as nobody merges it yet |
| `ready_to_merge` | the checks of an open one passed, it can be merged, and no review is missing |
| `not_landed` | none is open, and a branch that the session works on has a commit that no pull request has: `no_pr`, or `not_pushed` |
| `tag_passed` | none is open, and every check of the tag that the session pushed last passed. Also after the session ended |
| `merged` | at least one is merged, none is open, and every linked one is known. Also after the session ended |
| `pushed` | there is none, and the session pushed to the default branch of a repository that it works in (`pushes`). Also after the session ended |

- **On the wire:** `"work": {"kind", "reason", "pull", "branch", "left", "tag"}`. The words in brackets are its `reason`. `pull` is the address of the pull request that it is about, `branch` the name of the branch, and `tag` that of the tag. `work` is left out when there is nothing to do or to tell, such as for a draft, a review that is missing or checks that run: the pull request's chip says that. It is worked out for each answer and never stored.
- **`left` is true once the session stopped and left it so.** Until then the session may still see to it: it is often busy mending a conflict or a failed check, and goes on by itself soon after a turn. So nothing notifies and nothing is red before.
  - `pr_blocked` and `ready_to_merge` are left a minute after the stop (`pr_after_work` in the [rules](collector.md#clocks), `0` for none), from the start of the state that ended the work. One that comes up later is left at once.
  - `not_landed` is left 30 minutes after the stop, whatever `pr_after_work` is, and `tag_passed`, `merged` and `pushed` at once. None is sent before. A session commits as it goes and opens the pull request at the end, so a branch without one is most often work under way. The repository's chip says "not pushed" all the time.
  - An ended session has no such delay. One that asks something or failed has not stopped.
- With several open pull requests, one that is blocked comes before one that is ready.
- While the session itself [waits on CI](#waiting-on-ci), only `pr_blocked` is told: it has armed the merge already.
- In a merge queue nothing blocks: only a check that is not required can have failed there.
- **A branch counts as work** only with a commit of the session's own. The collector notes where its head was when the session was first there (`first_sha` of a repository), so a worktree made for a question is not `not_landed`. Files that are not committed are not known. Nor does a checkout count that is no worktree and was not worked in since the last prompt, or a commit on the default branch. Nor does a branch whose commit the forge has only from the session's push to the default branch, as after a merge on its own computer: the session never pushed the branch itself.
- `tag_passed`, `merged` and `pushed` say how the work landed and that nothing is left open, not that the session is done: some go on to another pull request.
- **The latest of the three counts,** with two exceptions. A push never takes the place of a merged pull request. Nor does it take that of a tag from the same prompt, since a release is often followed by a push of the next version's number.
- **While the checks of its last tag run, or when one failed,** `pushed` is not told. Nor is it while those of the pushed commit run, where they are known. A tag without checks is never `tag_passed`.

#### Active now

`background` also covers a session that only waits, such as one with a script that watches a pull request for comments. So a filter can ask for the sessions in which something happens now. One is **active now** when it is neither possibly stuck nor stale, and one of these is true:

- Its state is `working`.
- Its state is `background`, and a subagent runs.
- Its state is `background`, it has a task of its own, and its last event is 10 minutes old at most.
- The same with an older event, while its last [progress report](#progress) still says something of now: the next one is not overdue by a whole interval, or its time left has not run out. A report of 100%, one that is out of date, and one that names what it waits for (`after`) do not count.

A wait on CI alone does not count, as it is the forge that works. A session that asks me something is not active, also while a subagent runs.

*Why 10 minutes:* in ten days on one Mac in December 2026, 88% of 1,791 such waits were over by then, and 96% after 20 minutes. A long and silent build without reports is therefore left out until it ends, and a session that watches something counts for 10 minutes after each time it wakes. Nothing tells a task that works from one that waits.

The apps work it out, and the collector does for the feed and the hours: `isActiveNow()` in `src/protocol`, with cases in `tests/cases/view.json`. It is not on the wire.

### From event to state

| Event | State |
|---|---|
| `session.start` | `idle`; with source `compact`, no change: the session goes on with what it was doing |
| `turn.start`, `tool.start`, `tool.end` | `working` |
| `input.required` | `needs_input` |
| `turn.end` | `needs_input` when it carries a question, except for [one that can wait](#questions-that-can-wait); else `error` when `stop_reason` is `error`; else `background` when it carries that, subagents run or CI is awaited; else `finished` |
| `turn.idle` | as a `turn.end` without a question, except for an open question, below. After an `error` no change |
| `turn.error` | `error` |
| `session.end` | `ended` |
| the others | no change by themselves |

Only an event newer than the one that set the state can change it.

**`still_asks`** is `true` in a session that is `working` only on a report (`for_report`), when a question was open before it. That question was not answered, so its notification stays. When the report's turn ends with the same question, or asks nothing, the session waits on it again, and `state_since` and `wait` are [what they were](collector.md#notifications).

### Questions

- `turn.idle` leaves a session that waits on a question as it is. It comes about a minute after the turn ended, and must not turn the wait into `finished`.
- An `input.required` with no message does not replace a wait that has one. Claude Code sends a plain permission notice a few seconds after the question's own event, about the same wait.
- **A plan to approve** has the reason `plan` and no message: the plan stays on its machine. It counts as a question in these rules, so the plain notice after it does not replace it.
- **`options` has the names of the answers** that the question offers, in their order: at most 10, each cleaned like the question and cut to 80 characters. What an answer means is not sent. Left out when there are none.
- **`questions` says how many are asked at once,** when there are more than one. Only the first is sent, with its answers.
- A `turn.end` whose question was only read from the reply says so: its origin is `text`, and its confidence `inferred`. It is a [guess](collector.md#notifications) like one from silence, and shows and notifies as one.
- Any other newer event that changes the state ends the question.
- A question that a subagent asked ends only with that subagent's own events, or the session's: the other subagents go on working meanwhile.

### Questions that can wait

A session can end its turn with a question and still have work that goes on, such as a watch over a merge queue. Then nothing stops for my answer yet, and it should not look as urgent as a session that does nothing without it.

- **A question can wait when its agent does not say that it stops for it.** Claude Code's app says so with [`blocked`](claude-code.md#questions-at-the-end-of-a-turn), and a question that was only read from the reply never does. The same goes for Codex's `request_user_input_async`, whose `input.required` has `can_wait`, as the agent may work on. The session is still `needs_input` then, because in Codex's app the agent was seen to wait for the answer; only its notice comes later. Any other question cannot wait, such as one for an approval. The watcher sends `can_wait`; one from before it sends none, and its questions never wait.
- **A `turn.end` with such a question makes the session `background`** while subagents run, CI is awaited or the event has `background`. The session keeps `needs`, so the question is there to see. With nothing left to do it is `needs_input` at once.
- **When that work is over, the session is `needs_input`,** from then on, and notifies [after a minute](collector.md#how-long-a-wait-is-left-alone). Usually the agent goes on by itself before, and may ask again.
- **After 20 min of silence it is `needs_input` too** (`stuck` in the [rules](collector.md#clocks), or `background_stuck` where that is shorter), in place of possibly stuck: a server that was left running never ends. One that waits only on CI has the limit of [that wait](#waiting-on-ci).
- A subagent that needs an approval meanwhile takes the place of the question.
- An approval beside a question that the session waits on changes nothing: the question stays. So does an approval when the agent tells of it again without saying what it is for.
- The UI shows the state as "Background", with the question in gray below the title, not in the color of what waits for me. It is not counted as one that needs input. "Needs input first" puts it after those, and before the rest.

### Guessed waits

Some agents announce no approval: a tool is about to run, and then nothing comes. For a session whose [capabilities](#capabilities) say that approval is `inferred`, the collector guesses the wait from that silence:

- A `tool.start` starts a timer, of 20 s (`silent_tool` in the [rules](collector.md#clocks)) or of the event's own `worry_after_ms`. With the rule at `0` there is no guess at all.
- When it passes, the session is `needs_input` with the reason `approval` and the tool, its confidence is `inferred` and its origin `timer`. It is so from the moment when the timer passed, and `state_event_at` says when the tool began.
- **Any later event of the same agent stops the timer, or ends the guess,** whatever the event says: the session goes back to what it was, and from there the event counts as usual. A `summary` and a `pr.link` do not, as they say nothing about what runs.
- **Each subagent has a timer of its own,** and so has the session itself. One that works on says nothing about another that is silent, so its tools neither stop the other's timer nor end the guess about it. My prompt and the turn's end do end it, since they are about the whole session.
- **A `subagent.start` also stops the session's own timer:** the tool that started it is silent for as long as it works.
- While a session waits for me already, or nothing runs, a timer that passes waits too. It counts once the session works again.
- An `input.required` after a guess is a wait of its own, which begins then.
- With several tools at once only the last one is watched, and the end of any of them stops the timer. So a wait can be missed, rather than shown where there is none.
- A timer never makes a session `finished` or `ended`, and never touches one whose approvals are announced, or cannot be known (`none`).

It is worked out from the events and the clock like everything else, so a late `tool.end` takes a guess back as if it had never been there. The time is the machine's own: one whose clock is behind by some seconds is guessed at that much too early.

### Repeats

An agent can send an old event again, with a hook call and so an ID of its own. When the agent gives its turns an ID, the collector drops a `turn.end` or `input.required`:

- that says the same as the last one of its turn, when nothing else came after that one;
- of a turn that has ended, when another turn has begun since. Not one from a subagent: that can still ask for something.

Dropped means that it changes nothing, not even the time of the last activity. It stays in the log.

**A real second one counts,** since something comes between the two: the work in the background that ended, or the answer to the first question. An adapter whose agent wakes up without any event has to send one, or use another `turn_id`. Antigravity's second `Stop` follows a `PreInvocation`, which is a `tool.end`, and its hooks give no turn ID, so there the rule drops nothing. Without a `turn_id` no event is a repeat.

### Background

- The collector keeps each session's subagents: `subagent.start` opens one, `subagent.end` ends it.
- A `turn.end` with `background` makes the session `background` too, for work that has no events of its own. That lasts until the session's own next event that says what it does: the agent goes on, I send a prompt, or it ends. Neither a subagent's end nor the end of a CI wait makes it `finished` before.
- A `turn.end` or `turn.idle` with any open makes the session `background`, not `finished`.
- An event from inside a subagent (it carries `subagent_id`) after the turn has ended makes the session `background`, not `working`. While the turn runs, it is `working` as usual. It never clears an error, an end, or a question the turn ended with.
- A `subagent.start` in a `finished` or `idle` session makes it `background`.
- A subagent can start again after its end, when the session sends it more work. It is open again until its next end.
- The last `subagent.end` makes a `background` session `finished`, unless it also waits on CI or on a task of its own.
- A subagent whose end is lost is dropped when the session's next event comes after an hour without one from it (a setting), when the session ends, or when a new process starts (`session.start` with `startup` or `resume`).
- **`running_subagents` corrects the list** at a turn's end, the one moment that the agent says what runs (M20). When the collector knows more than the agent says, those silent longest are dropped: their ends were lost. When it knows fewer, the rest count as subagents whose start was not seen, and keep the session `background`. An event of a subagent that it does not know takes one of them over, and its `subagent.end` ends one. The session's next turn, a turn's end that says fewer, its end, or a new process ends them all. A turn's end that says nothing leaves the list alone.
- **Only tasks of its own, and 45 minutes without a word** (`background_stuck` in the [rules](collector.md#clocks)): the session is `finished` from then, not possibly stuck, and the feed says that its work in the background went quiet (`quiet`). A server that was left running never ends, and a wait that lasts longer wakes the session by itself. With a subagent, 45 minutes of silence make it possibly stuck. A question that can wait [becomes `needs_input`](#questions-that-can-wait) before that. *Why 45:* in a week on one Mac in December 2026, 29 such sessions were silent for more than 20 minutes. In 20 of them the agent then woke by itself, and all but two of the 29 were over within 38 minutes.
- **When the work ends, the agent goes on by itself.** Its next event makes it `working`. Claude Code wakes it with a prompt of its own that begins with `<task-notification>`: the watcher sends it as a `turn.start` with `own`, takes no title from it, and keeps its own CI waits ([watcher.md](watcher.md#a-turns-end)).

Known limits: Codex does not say that a shell command goes on in the background, so a session waiting only on one shows `finished`. Claude Code does, and from M20 the watcher says so at every turn's end; a server left running is idle after the 45 minutes. A command that watches CI is the exception: it ends with CI, so the watcher sends it as a [wait on CI](#waiting-on-ci). A permission that a background subagent asks for after the turn ended leaves the session `working`, not `background`, once approved.

### Waiting on CI

A turn often ends while GitHub works: the session turned on auto-merge, joined a merge queue, asked its app to watch the checks, or left a command running that watches them. Nothing else runs locally, so no event comes when CI ends.

- A `turn.end` with `wait_pr` makes the session `background`, with CI as the reason. A question wins over the wait, unless it [can wait](#questions-that-can-wait).
- The wait ends at the next `turn.start`, `turn.error` or `session.end`; when the [poller](collector.md#pull-requests-and-ci) sees the pull request merged, closed, failing a check, with a conflict, or with changes requested, in a poll made since the wait began (M20: nothing that the session armed moves it on then); or after 2 hours (a setting). In a merge queue only a failed check ends it.
- A wait on `run` holds no pull request, so the poller never ends it: a session that waits on a release's run is not `finished` because its pull request was merged before.
- When the poller ends the wait, the collector logs an event of its own, `ci.wait.end`, with the reason (`merged`, `closed`, `failed`, `conflict` or `changes_requested`), so the feed can say why, and leaves the session's last activity alone. Watchers cannot send that event.
- The 2 hours need no event: they are read from the clock, like a stuck spell, and the feed gives `cap` as the reason.
- A session in `background` only for CI is never possibly stuck. With subagents or a task of its own too, it can be.
- Only waits that the session armed itself are seen.

### What says nothing about the state

`summary`, `progress`, `details`, `seen` and `pr.link` leave the state, the clocks, the archive and the title alone. A summary or a progress replaces the stored one only when it is newer. No progress is in the timeline. For a session the collector has never seen, one of the first two makes a placeholder: kept, archived, with no clocks, until the session's first real event sets them and brings it back. Refusing it would lose the summary, since its first events may still be in a queue.

## API

HTTPS with JSON bodies, checked against the collector's [fingerprint](design.md#identity-and-pairing). Every request carries the token (`Authorization: Bearer …`) and the protocol version (`Highraven-Protocol: 1`). `GET /healthz` needs neither, and answers `{"app": "highraven-collector", "version", "protocol", "name"}`; with a token it answers 401 to one that is not valid, so it tells a machine or a [viewer](#a-viewers-token) whether it is still paired. With the watcher's or the UI's token it also has `successors`, the revision of [the secondaries that may take its place](#what-the-old-primary-prepares).

| Request | What |
|---|---|
| `POST /events` | `{"events": […]}`, oldest first, applied in one transaction; answers which were refused, such as those for [another machine's session](#whose-a-session-is), and why: `{"refused": [{"index", "id", "error"}]}` |
| `GET /sessions` | every session with all its fields, as a flat list: the UI groups it. Archived ones too with `?archived=1` |
| `GET /sessions/{id}` | one session, for the details window |
| `GET /sessions/{id}/history?before=…&limit=…&details=1` | its timeline, in pages, and how it spent each day. With `details=1` it has [its details](#the-details-of-a-timeline) too |
| `PUT /sessions/{id}/archived`, `PUT /sessions/{id}/category` | `{"archived": true}`; `{"category": id}`, with `0` for Uncategorized and `null` for the project's default |
| `PUT /sessions/{id}/title` | `{"title": "The cart"}` gives it [a title of mine](#my-own-titles), and `{"title": null}` restores the agent's |
| `PUT /sessions/{id}/aside` | `{"wait": "<id>"}` [sets it aside](#setting-a-session-aside), and `{"wait": null}` takes it back |
| `GET /attention` | [the levels and switches](#attention) that the collector has |
| `PUT /sessions/{id}/attention`, `PUT /sessions/{id}/switches` | [the level](#attention) of a session, `{"level": "on_hold", "note": "…"}`, and its switches |
| `GET`, `POST /categories`, `PATCH`, `DELETE /categories/{id}`, `PUT /categories/order` | my categories, and the projects' defaults; the order is `{"ids": […]}`, every category once |
| `PUT /projects/{project}/category` | a project's default category, `{"category": id}` or `null`; project names hold slashes |
| `GET /accounts` | the accounts of all sessions, the last active first: `{"accounts": [{"id", "agent", "name", "places": [{"machine", "place"}]}]}` |
| `PUT /accounts/{id}/name` | [its name](collector.md#accounts), `{"name": "work"}`, at most 64 characters; an empty one takes it away |
| `GET`, `PUT /looks` | [how pills look](#looks): all of them, `{"looks": […]}`, and one of them to change |
| `POST /usage`, `GET /usage` | [how much of each account's plan is used](#account-usage) |
| `POST /load`, `GET /load` | [how busy each computer is](#computer-load) |
| `GET /activity?before=…&limit=…&filter=…&kind=…&details=1` | the feed, newest first, in pages of 100 (at most 1000), filtered by the collector. `kind` asks for one kind of entry only, such as `notice`. With `details=1` it has [the details](#the-details-of-a-timeline) too |
| `GET /hours?day=…&filter=…&count=…` | a day's digests with each hour's working times, [counted as the panel asks](#what-an-hour-counts) |
| `GET /notices?since=…` | the notices of the last hour after that ID that are not [handled](#handling-a-notice), oldest first, and the newest ID: `{"notices", "newest"}` |
| `POST /notices/handled` | [the user acted on these](#handling-a-notice) |
| `POST /notices/{id}/claim` | [whether this machine shows the notice](#claiming-a-notice) |
| `GET /forges` | the forge tokens that do not work now: `{"troubles": [{"host", "kind", "owners", "trouble", "until"}]}`. `trouble` is `rejected` or `rate_limited`, no `owners` means the host's fallback, and `until` is when it is tried again |
| `GET`, `POST /forges/tokens`, `PUT`, `DELETE /forges/tokens/{id}` | [the tokens for GitHub and GitLab](#the-tokens-for-github-and-gitlab): what they are for, never the tokens themselves |
| `GET /forges/access` | [the tokens themselves](#the-tokens-for-a-paired-computer), for the UI of a paired computer |
| `GET`, `PUT /settings` | [the shared settings](#settings), with their revision |
| `GET`, `PUT /settings/own` | [this collector's own settings](#its-own-settings): name, address, port and role |
| `GET /stream` | [the live stream](#the-live-stream), or the notices alone with `?only=notices` |
| `PUT /following` | [that the caller follows this collector](#following), `{"following": true}`, or no more with `false`. Answers 204 |
| `POST /pair` | [pairing](#pairing), from the machine. It needs no token, and is refused unless pairing is open |
| `POST /move` | [a computer moving](#a-computer-moving) here from the collector that this one took the place of. It needs no token: the old ones are the proof |
| `GET /machines` | the paired machines and viewers: `{"machines": [{"id", "name", "kind", "local", "you", "paired_at", "last_heard", "secondary", "step_down", "took_place_at"}]}`, where `kind` is `viewer` for [a phone or tablet](#a-viewers-token) and left out for a computer, `you` marks the one that asks, `secondary` is `asked` or `allowed` for [a secondary](#a-secondarys-token), and `step_down` is `asked` or `took_place` for one that asks this collector to [step down](#stepping-down), with `took_place_at` for the second. On a collector that [took another's place](#a-computer-moving), also `"waiting": [{"id", "name", "from"}]`: that one's machines that have not moved here yet |
| `DELETE /machines/{id}` | revoke one. With `this` in place of the ID, the one that asks: what a machine sends when its user takes the collector off the list. That is all a viewer may remove. The collector's own computer is only removed from there, or by the owner: 403 `forbidden` for another |
| `DELETE /machines/waiting/{id}` | forget one that has not moved here, so that it cannot any more |
| `GET`, `POST`, `DELETE /pairing`, `PUT /pairing/{id}` | pairing, from the collector's own user: look, open, close, and `{"allow": true}` for the request with that ID, with `"secondary": true` for the tick of [a secondary](#a-secondarys-token). Each answers with the state: whether it is open, for how long, why not, and the machine that asks with its number, `"kind": "viewer"` for a phone or tablet, and `secondary` when it asks to work as one. While it is open, also `link`, [what a phone or tablet scans](#the-pairing-link), unless the collector knows no address for it |
| `POST`, `DELETE /machines/this/secondary` | [a secondary](#a-secondarys-token), from the machine: ask for its collector's token, or give it up |
| `PUT /machines/this/collector` | [a secondary's collector names itself](#what-the-old-primary-prepares), with its token: `{"name", "fingerprint"}` |
| `PUT /machines/{id}/secondary` | `{"allow": true}` or `false`, from the collector's own user: [let the machine work as a secondary](#a-secondarys-token), or take it back. 409 for a viewer |
| `POST /machines/this/primary` | [a secondary asks this collector to step down](#stepping-down), with its token: `{"since": null}`, or the time it took this one's place |
| `PUT /machines/{id}/primary` | the owner's answer to that: `{"allow": true, "then": "secondary"}` or `"off"`, or `{"allow": false}`. Answers the machine as `GET /machines` has it |
| `GET /marks?since=…`, `POST /marks` | [the marks](#marks) of the sessions of a secondary's computer, between it and its primary |
| `GET /successors` | [the secondaries](#what-the-old-primary-prepares) that may take this one's place, for the computers paired with it |
| `GET /successors/machines` | [the machines](#what-the-old-primary-prepares), with the hashes of their tokens, for a secondary's token alone |

- **Batches in one transaction** also settle a small race: when a queue delivers the event that began a wait and the one that ended it, the notification tick never sees the session between the two.
- **A refused event is dropped by the watcher,** not queued again, so the collector refuses only what is malformed. Anything else is a failure to retry. An event older than the log is not refused either: it is taken and changes nothing.
- **A newer protocol is never dropped:** a batch with one event of a higher `v` is answered 426 as a whole, and waits in the queue until the collector is upgraded.
- **What a caller may do** comes from [its token](#tokens) alone, in one place, a table of every request that the router goes by: send events, read and claim notices, everything, [what a secondary copies](#a-secondarys-token), or [what a viewer does](#a-viewers-token). `/pairing`, `/settings/own`, `PUT /machines/{id}/secondary` and a change of `ntfy` in `PUT /settings` take only [the owner's token](#the-collectors-own-machine). A path that is not in the table is answered 404 whatever the token.
- **A secondary whose switch for other computers is off** ([one-app.md](one-app.md#a-secondary-for-other-computers)) answers every token of another computer 503 `others_off`, `/healthz` too, before anything else: the tokens of its own computer, paired by [`local`](#the-collectors-own-machine), and the owner's go on. It listens on loopback alone then, so nothing from another computer should arrive, unless a port is forwarded. Not 401 or 403, which would tell the machine to look whether it was removed: it stays paired, and its events wait. `POST /pairing` is answered 409, as only its own computer pairs then, by itself.
- **A secondary changes nothing that it copies** from its primary ([one-app.md](one-app.md#what-is-copied)), whoever asks, the owner too: every request but `GET` to `/categories`, `/projects/…`, `/accounts/…`, `/looks` and `/forges/tokens`, and a `PUT /settings` with `rules` or `notify`, is answered 409 `read_only`, with `primary`, its `name` and `fingerprint`, after the check of the token and before anything else. Nothing of it changes then. A session's archive and category are marks, not settings, and stay changeable, as do `ntfy` and [its own settings](#its-own-settings).
- **A page goes on** from the `cursor` of its last entry, in `before`. `log_start` says how far back the log reaches, and `start_is_cut` that a session began before it.
- **The filter** is JSON in the query: `status`, `project`, `machine`, `account`, `category`, `agent`, `attention`, `switches` and `active`, each `{"include": […], "exclude": […]}`, and `max_age_seconds`. For an entry of the feed and for the hours, `status` is the one that the session had then, but `set_aside` is of now. `active` is of now too, also for an entry. Its one value is `now` ([Active now](#active-now)).
- **Times** are UTC with milliseconds, and durations are whole seconds (`worked_seconds`, `waiting_seconds`, `idle_seconds`). `worked_seconds` holds `background_seconds`: the time while only subagents, a task of the agent's own or a wait on CI went on.

#### The details of a timeline

With `details=1`, a session's history and the feed also have entries of these kinds, each after the change of state that came with it:

| `kind` | When | Fields |
|---|---|---|
| `need` | the session asked me something else than before, or its turn failed and it is known why | `question`, `reason` and `tool`, as in [`needs`](#fields-by-type); `failure` |
| `steps` | steps of its list of tasks are done that were not before | `steps`, their texts |
| `pull` | it linked a pull request for the first time | `pull`, the URL |
| `tag` | it pushed a tag | `repo`, `tag` |
| `compact` | its own context was compacted; a second word of it within 10 minutes is of the same one | |

- **Only for who asks:** an app that does not know them would show each as a change of state. `kind=` of `GET /activity` can name one of them. A collector older than 1.16.0 has them in a history alone, and its feed ignores `details`.
- They come from the event log like every other entry, so they reach back as far, also for what happened before the collector knew them. They hold nothing that `GET /sessions` does not give of a session as it is now.
- **`my_prompt`** is `true` on the entry of a change of state that a prompt of mine made, by the rule of `my_prompt_at` ([fields by type](#fields-by-type)), with the details or without. The UI begins [a turn](design.md#the-timeline) there.

#### What an hour counts

`count` is JSON in the query, as the filter is: `{"waiting": false, "background": true, "longest_wait_seconds": 1800, "least_seconds": 60, "list": "worked"}`, the defaults of an Hours panel. A field left out takes its default.

- `waiting` adds the time that a session waited for my answer: a question, a permission prompt or an error. A wait is the run of such time from its start, and counts for `longest_wait_seconds` at most; `0` is no limit. A finished turn is idle either way.
- `background: false` leaves out the time while only subagents or the agent's own tasks ran.
- `list` is `worked`: an hour lists the sessions whose counted time in it is at least `least_seconds`. With `summary`, also those whose summary changed in it.
- Each hour and each session in it has `counted_seconds`, by these rules; `worked_seconds` stays the working time. An hour's times add up its listed sessions, and an hour is there when it is the current one or lists a session. The counts of its heading are of every session that the filter lets in.
- **Without `count`** the defaults count.

**A session says how its state is known:** `state_event` (the agent's own name of the event), `state_origin` and `state_confidence`, as in [the event](#how-it-is-known). `state_event_at` is there for a guess: when the event happened after which nothing came. It is also there for an end whose time nobody knows, as its `last_seen_at`. `capabilities` is left out while its agent never said them. An entry of the feed has `"inferred": true` when its state is a guess, and a notice's entry the `question` that its session asked and the `reason` of the wait, or the `status` that it tells of.

The JSON of sessions, categories, entries, hours, notices and settings is written and read by `src/protocol`, which every app uses.

### How old a list of tasks is

An agent can stop keeping its list of tasks, most often after its context was compacted: it no longer knows the list, and a step stays in progress long after it was done. So a session says how old its list is, and whether it may be out of date ([M18](milestones.md#m18-stale-task-lists)):

| Field | What |
|---|---|
| `tasks_at` | when the agent last changed the list: the time of the event that last carried `tasks` with another list than before. There while the list is not empty |
| `tasks_confirmed_at` | when the agent last sent the list again as it was: the time of the last event since `tasks_at` that carried the same `tasks`. Left out when it did not, and for a list that is over |
| `compacted_at` | when the context of the session's own agent was last compacted: the time of its last `context.compact`, or `session.start` with source `compact`. A subagent's does not count, since a subagent does not keep the list |

- **A list may be out of date** when it still has a step that is pending or in progress, and `compacted_at` is before neither `tasks_at` nor `tasks_confirmed_at`: the agent did not send it after the compaction. The next list that the agent sends takes the mark away, also the same one. A list whose steps are all done or failed says nothing that goes on, and is never marked.
- **No limit of time** makes a list out of date, since a step can wait an hour on CI. Only its age is shown.
- **An agent that does not tell of a compaction** (Antigravity, [the table](other-agents.md#events)) has no `compacted_at`, so its list has only its age.
- **A session that ended** keeps the mark, since its list stays as it was left, and is no truer for the end.
- **The same list again confirms it:** a step can go on for hours, and the agent then says now and then that it is still at it. The watcher sends the list for a call that changes nothing, such as `{"start": 2}` for the step in progress. It does not for a call that names a step which the list has not, since that agent follows another list, nor for a list that is over. A confirmation moves neither `tasks_at` nor the pace, and starts no automatic report. A watcher older than 1.20.0 sends a list only when it changed. A collector older than that takes the same list for a changed one.
- **Both come from events that the collector has already,** in its log and in a session's base, so nothing more leaves a machine and nothing more is stored. A session whose list came before the collector kept `tasks_at` has none, and shows no age.

`Session::tasksMayBeOutOfDate()` in `src/protocol` is the rule, for every app.

### When a list of tasks may end

A session also says when its list began, and how long the rest of it may take by earlier lists:

| Field | What |
|---|---|
| `tasks_since` | the time of the event that began the current list. There while the list is not empty and its beginning is known |
| `tasks_rest_seconds` | how long the session rested from `tasks_since` until the step in progress began, or until `tasks_at` between two steps |
| `step_rest_seconds` | how long it rested since then, without the rest that goes on now |
| `rest_since` | when the rest that goes on now began. Left out while the session works |
| `tasks_estimates` | `[{"after", "least", "most"}]`, in seconds of work, with the lowest `after` first: once the step in progress has taken `after`, half of the [earlier lists](collector.md#when-a-list-of-tasks-may-end) took between `least` and `most` from then on. Left out without enough of them |

- **A list begins anew** when the one before was empty or over (every step done or failed), or when it has fewer steps done than the one before: the agent started on other work. Steps added or reworded on the way keep the beginning. A list that began before the collector kept `tasks_since` has none until the next one begins.
- **A rest** is all that is no [working time](collector.md#working-time): the time between two turns, a wait for my answer, a turn that waits only on CI, and a session that is possibly stuck. So a night between two turns does not make the steps look slow.
- **The time left** is a range, as it is a guess. The estimate that counts is the last one whose `after` is not more than the work on the step in progress: since it began, or since `tasks_at` between two steps, less `step_rest_seconds`. Both its ends go down by the work since that `after`, and the lower one stops at 0.
- **The UI writes it roughly:** "~20–60 min", "~40 min–3 h", or "<60 min" once the least has run out. The least is rounded down and the most up, to 5 minutes from 10 on, to 10 minutes from an hour on, and to whole hours when the most is over two. Once the most has run out there is none, as the list takes longer than all that it could go by.
- **There is none** without an estimate, as from an older collector, while the session rests, for a list that is over or [may be out of date](#how-old-a-list-of-tasks-is), and for a session that is neither `working` nor in the `background`.
- **The pace of the list itself** is only for [the question of an automatic report](watcher.md#how-far-it-is-automatically): the time that the finished steps took, from `tasks_since` to the start of the step in progress (or to `tasks_at` between two steps) without `tasks_rest_seconds`, divided by how many are done, times the steps still to do, the one in progress included, less how long the session has worked on that one. Never below nothing. There is none without a step done, for a list that is over or may be out of date, and for a session that ended, and it stands still while the session rests. *Why the apps do not show it:* it is far too short. In 12 days of one user's lists it was typically 0.4 times the real time.
- `tasks_since` comes from events that the collector has already, and is kept in a session's base. The rests are worked out with the working time, so they cover only what the log keeps. What it no longer has counts as work.

`Session::listLeft()` in `src/protocol` is the rule, for every app, with its cases in `tests/cases/tasks.json`. `Session::leftAtPace()` is the one of the pace.

### Progress

What a session says of how far it is, when it is asked with [`/highraven-progress`](watcher.md#on-demand), or what its watcher [had written about it](watcher.md#how-far-it-is-automatically). It sends what it has at hand, so every field can be missing, the percentage too. An event with none of them is refused.

| Field of `progress` | What |
|---|---|
| `percent` | 0 to 100 |
| `guess` | `true` when the percentage is the agent's own figure, and was not counted. The UI writes "~60%" |
| `done`, `total` | "13 of 20", of its list of tasks, when it keeps one. `Session::reportsAnotherCount()` says that the count is not that of `tasks`, as when it counted something else |
| `eta_seconds` | until all of it is done, as a rough figure of the agent's own, counted from the time of the report. From 1 to 604800 (7 days); any other is left out |
| `after` | what the session waits for when nobody knows how long, such as "!123 merges", at most 160 characters. `eta_seconds` is then only of the work that follows. Only with `eta_seconds` |
| `every_seconds` | how often the session reports, when it does so [at an interval](watcher.md#on-demand). The same limits. Alone it is no report |
| `until` | when that ends by itself, for one that was given a duration. Only with `every_seconds` |
| `goal`, `now`, `next` | one line each, at most 160 characters |
| `steps` | its checklist, in the form of `tasks`, at most 30 |

A session has the last one as `progress`, with `progress_at`:

- **It is out of date** when I asked the session something after it (`my_prompt_at`), other than a report (`for_report`). A prompt of the agent's own, such as the one after work in the background, goes on with the same work.
- **At an interval** a newer report is about to come, so it is out of date only once one was left out: two intervals after it. A scheduled prompt can come late by half the interval, and later while a turn goes on. The UI says [when the next one is due](#when-the-next-report-comes).
- **It is dropped** once I asked something else and it is old: three intervals after it, or an hour after it when it names no interval. One of 100% is dropped as soon as I asked, also at an interval, as it says nothing of that. No app shows a dropped report, in the line of the session or in its details. While I asked nothing else, a report stays, however old it is. The collector keeps sending it, as this is a rule of the apps.
- **The time left** is `eta_seconds`, less the time since the report. It goes down while the session works, or while work goes on in the background. While the session is stopped (`finished`, `idle`, `needs_input` or `error`), it stands still at what it was at `state_since`, since the work that is left stays as much. The UI writes "~45 min", as for the checks of a pull request, and "<1 min" in the last minute.
- **During a wait that nobody knows the end of,** named in `after`, it stands still in every state until the next report, since the work that it is of has not begun. The UI writes "∞ + 45 min" and names the wait beside it: "∞ + 45 min after !123 merges". An app that does not know the field counts down.
- **Once it has run out** while the session still works, or work goes on in the background, the UI writes by how much, rounded up: "+5 min", in [a color of its own](design.md#a-sessions-line). Where there is room it is "Overdue by 5 min". It is only "overdue" in the second in which it runs out. *Why:* the time went away before, just when I wanted to know whether the work ends or something went wrong.
- **No time left** shows when it had run out before the session stopped, when the count of the report is full, when the report is out of date, at 100%, and once the session ended. An app or a collector that does not know the two fields leaves them out, and shows the rest.

`Session::reportedLeft()`, `Session::isProgressOutdated()` and `Session::hasReportToShow()` in `src/protocol` are the rules.

- **By earlier lists,** when the session reported no time and works on [a list of its own](#when-a-list-of-tasks-may-end): the range of that. Checks that need more than its least raise the least, and checks that need more than its most take its place. A reported time that has run out stays overdue beside it, as that says more than a guess. `Session::shownLeft()` is what a row shows, and what [the order "Finishes soonest"](design.md#panel-types) goes by.
- **The least time left,** when the session reported none or its time has run out: how long [the whole run](collector.md#the-time-left-of-a-run) of the session's checks still takes, the longest of them, less the time since `polled_at`. They are those of its open pull requests, of the tags that it pushed, and of a branch without a pull request, [as for the bar of its checks](#progress): not those of the default branch, nor any that nobody polled for 20 minutes. As work can follow the checks, the UI writes ">28 min", rounded down, and not "~28 min". It shows beside a list of tasks alone too, and goes down in every state, since the checks do not stop with the session. In the last minute it is "<1 min", and "+5 min" once [a poll found that they are late](collector.md#the-time-left-of-a-run), which goes on from that poll. From an older collector it is "overdue", without by how much. Between the two it stays at "<1 min" until the next poll, and goes away when none came for two minutes, as nobody knows then whether they still run. It does not show for a list that may be out of date without a report, for a report that is out of date, at 100%, or once the session ended. A session can also work on something that does not wait for its checks: nothing tells the two apart. `Session::checksLeft()` is the rule.

**What the line of a session shows** is its agent's own list of tasks, the report, or both together. Only the apps merge them: the watcher sends both apart, and the collector keeps both. `tests/cases/progress.json` has the cases for all apps:

- The list counts only while the session works on a step of it. Its percentage is the steps done of all, rounded down, so that only a list that is all done has 100%.
- **With both,** each part comes from the one that knows it best:

  | Part | From |
  |---|---|
  | the count, and the piece for each step | the list, which is exact. Another count in the report is only in the tooltip |
  | the time left | the report, or else earlier lists, or the session's checks that run. The [gray bar](design.md#the-choices) of a session that stopped before its list was done has the latter too |
  | the percentage | the report, as it knows how long a step is. One of 100% is not true while a step goes on, so then it is counted |
  | what it works on | whichever changed last |

- **A list that [may be out of date](#how-old-a-list-of-tasks-is)** stays beside the report, with its count and its pieces grayed. The percentage, the time left and what it works on are then the report's alone. Without a report, all of the line is grayed. *Why:* a compaction made the line swap a list from a minute ago for an older report, with another count.
- **A report that is out of date gives way** to the list. A prompt of mine alone does not make it so: one at an interval still counts, as the next one is about to come. Without a list it is grayed, until [it is dropped](#progress).
- **A bar has a piece for each step of the list,** when there are 12 at most. More would be too thin.
- **A whole bar with the percentage** shows for a longer list, and for a report without a list. A report with only a count has the percentage of that.
- **Both bars** show when the percentage is the agent's own figure (`guess`) and there is a list: the whole bar, with the pieces under it. The two can be far apart, as 70% with no step done. A percentage that was counted has only the pieces, which tell it, unless the list may be out of date.
- **With neither,** a session that follows its checks has a bar of them, one piece for each job:
  - **Which checks:** those that go on, of its open pull requests, of the tags that it pushed, and of a branch without a pull request. Not those of the default branch, which are everybody's. Those of one commit count once. A bar that nobody polled for 20 minutes goes away, as nobody knows then whether the jobs still run.
  - **When:** the session has no list, its list is all done, or it works with no step of the list in progress. One that stopped before its list was done keeps its gray bar. An ended session has none.
  - **How full a piece is:** a job that runs is as far as the time that it took the last time, or else as its steps, where the forge tells them. *Why not a piece for each step:* one step can take most of the time of a job, so that the bar would stand still.
  - **The order** is passed, failed, running, queued. Skipped jobs have no piece.
  - **More than 12 jobs** have a piece for each stage, which only GitLab has. A stage is as far as its jobs are done. Without stages, or with an older collector, it is one whole bar.
  - **The numbers** are the jobs that are done of all ("4/7") and the least time left. The count of all can grow, as GitHub makes a job that waits for others only once they are done.

  `Session::checksProgress()` is the rule.

#### When the next report comes

A progress report and a summary that come [at an interval](watcher.md#on-demand) say so with `every_seconds` and `until`. `Session::progressSchedule()` and `Session::summarySchedule()` are the rules, with their cases in `tests/cases/schedules.json`:

- The next one is due one interval after the last. It can come late, as while a turn goes on, and is then "due".
- Reports [pause](watcher.md#on-demand) while a question waits for me, or while the work can only wait. The last one before that names no interval, and the event with which they go on does ([`resumes`](#fields-by-type)). The next one is due one interval after that event. A session does no work while it waits, so the age of the last progress report, and the time that is gone from its `eta_seconds`, count from there too. "Reported 14 min ago" is still the time of the report.
- Once one was left out, two intervals after the last, no other may come, and the apps say nothing of it. The same goes for a session that ended, and after `until`.
- When the next one would come after `until`, the apps say only when they end.

### Pull requests in a session

A session's `forge` holds what [GitHub and GitLab say](collector.md#pull-requests-and-ci) about its repositories. It is left out when nothing is known, and the UI draws what is there:

| Key | What |
|---|---|
| `dir`, `repo` | which of the session's `repos` it is about. No `dir`: only a pull request of it was linked |
| `status` | why there is nothing more: `token_failing`, `no_access` or `not_pushed` |
| `pulls` | open ones first, then the newest: `url`, `number`, `title`, `state` (`open`, `merged`, `closed`), `merged_at` and `merge_seen_at` ([below](#when-it-was-merged)), `draft`, `review` (`approved`, `changes_requested`, `review_required`), `mergeable` (`mergeable`, `conflicting`, `unknown`), `merge_queue` (its place), `merge_queue_seconds` (until it is merged, at `polled_at`; left out when it is [not known](collector.md#the-time-left-in-a-merge-queue)), `unpushed` (`true` when the session has commits for it that the forge does not have, so that all the rest is of an older one), `head_branch`, `head_sha`, `head_since` (the first poll that found it at that commit), `checks`, `status`, `polled_at` |
| `commit` | the head commit, when its branch has no pull request: `sha`, `default` (it is on the default branch), `checks`, `status`, `polled_at` |
| `tags` | the tags that the session pushed in this repository: `name`, `url` (its release page on GitHub, the tag's page on GitLab), `sha` (its commit, once looked up), `checks`, `status` (`not_pushed` while the forge does not have it, `no_access`), `polled_at`. A tag of a repository that the session does not work in has an entry of its own, without `dir` |
| `pushed` | the session's last push to the repository's default branch: `repo`, `branch`, `sha`, `pushed_at` |

`checks` is `{"state", "total", "passed", "failed", "running", "queued", "skipped", "failing": [{"name", "url"}], "eta_seconds", "overdue", "overdue_seconds", "jobs", "stages"}`. The time left is the one at `polled_at`, and is left out when it is not known. It is [that of the whole run](collector.md#the-time-left-of-a-run), and can be there while all that is left is queued. `overdue` is `true` in its place when the run takes longer than earlier ones. `overdue_seconds` is by how much then. An app that does not know `overdue` shows no time left.

`jobs` is there while some of them go on, for 12 at most, without the skipped ones: `[{"name", "state", "started_at", "took_seconds", "steps_done", "steps", "step"}]`. All after `state` (`passed`, `failed`, `running`, `queued`) is only of one that runs, and only what is known: `took_seconds` is how long it took the last time, and `step` the step that goes on. With more jobs, `stages` has the same for each stage of GitLab, and its steps are its jobs.

#### When it was merged

`merged_at` of a pull request is the forge's own time of the merge, not that of the poll that found it. It is left out for one that is open or was closed without a merge. **A `merged` one without it was merged at a time that is not known:** the forge did not say, or the collector stored the pull request before it read that time and [has not asked about it again](collector.md#what-is-polled). So a missing time never means "just now".

`merge_seen_at` is when a poll of this collector first found it merged, by the collector's own clock. It is left out for one that is not merged. With both, the collector tells [whether a merge is news](collector.md#ongoing).

### The tokens for GitHub and GitLab

Each request answers with all of them, as they are after it: `{"tokens": [{"id", "host", "kind", "api", "owners", "state", "until"}]}`. The collector keeps them in [its config file](collector.md#tokens-and-forges) and uses a change at once.

- `state` is `new` while the first check or poll is under way (saving a token, or starting the collector, starts one at once even without a session), `works`, `rejected`, `rate_limited`, or `failed` when the forge could not be reached. `until` is when one that is rejected or rate limited is tried again. `api` is left out when it is the usual address, and `owners` for the host's fallback.
- `POST` and `PUT` take an entry as the config file has it: `host`, `kind`, `token`, and maybe `owners` and `api`.
- **None of these answers holds a token.** [One request](#the-tokens-for-a-paired-computer) gives them, and [a secondary](#a-secondarys-token) gets them with the settings. A `PUT` without `token` keeps the one there is, and is refused when the host, the kind or the address changes. So a token never goes to another server by mistake.
- The `id` is made from everything but the token. So it changes with what the token is for, and a `PUT` or `DELETE` for one that somebody else changed meanwhile is answered 404.
- **Another computer than the collector's own** may add and change tokens too, also for a server in the local network and one with plain `http`. But it is refused, with 400 and a message to show, a `host` or an `api` that is the collector's own computer or that only that one reaches: `localhost`, a loopback, unspecified or link-local address, and where a cloud keeps a server's secrets, in any spelling. Where an entry of the collector's own user already sends a token, another computer may change it. What a name stands for is [looked at with each request](collector.md#tokens-and-forges).
- 409 stands for a second fallback of a host, an owner that another entry has, or a config file with a mistake in it, which is left as it is.

### The tokens for a paired computer

`GET /forges/access` answers `{"forges": [{"host", "kind", "token", "owners", "api"}]}`, the entries as the config file has them. With them the UI asks GitHub and GitLab from its own computer, for what the user looks at now and the collector would poll too seldom.

- **Who may ask:** the UI's token of a paired computer, and the owner's. The watcher's token does not open it, nor does [a viewer's](#a-viewers-token): a phone is lost more easily, and its app does not use them.
- **A secondary answers another computer 403.** Its tokens are a copy, and the primary's owner did not pair that computer. Its own computer's UI gets them.
- **The UI keeps them in memory alone,** in no file and no log. It asks again when the stream says `settings`, and forgets them when the collector refuses it or another collector is shown.
- **A removed computer** cannot ask again, but may have kept what it got, so the question before removing it says to revoke the tokens at GitHub and GitLab when it is lost.
- **A token that a forge rejects** is left alone for an hour, and one that is rate limited until the forge takes it again, as the collector does.

### Looks

How the pill of one agent, project, machine or account looks ([pills.md](pills.md)). `PUT /looks` changes one, and answers 204:

```json
{"field": "machine", "value": "laptop", "icon": "lucide:laptop", "shows": "text", "text": "Lap"}
```

- **`field`** is `agent`, `project`, `machine` or `account`, and **`value`** its name, at most 256 characters. The name is in the body, as a project's holds slashes.
- **`image`** is an icon [from a file](pills.md#an-icon-from-a-file): a PNG of 128 by 128 pixels and at most 80 KB, in base64. `icon` is then `image:` and the first 32 hexadecimal digits of its SHA-256. With such an `icon` and no `image`, the collector takes the image that a look has under that ID.
- **What is left out** has its default: no `icon` is the field's own, and `shows` is `name`. With both, the look goes away.
- **Refused with 400:** another field or `shows`, an `icon` over 64 characters, a `text` over 64, an `image` that is no such PNG or whose ID is not `icon`, the ID of an image that no look has, a new look when there are 1000, and an image that would take all of them together over 2 MB. The collector does not know the icon set, so it takes any ID.

### Account usage

The watchers send these to the collector, and the [Account usage panel](design.md#account-usage) shows them. A **reading** is what an agent said once of one account's plan. It belongs to an account and not to a session, so it is no event: it is not in the log, and it changes no state.

```jsonc
{
  "agent": "claude",
  "account_id": "…", "account_place": "~/.claude-work", // as in an event
  "taken_at": "2026-12-24T10:30:00.000Z",
  "limits": [
    { "minutes": 300, "used": 12, "resets_at": "2026-12-24T14:00:00.000Z" },
    { "minutes": 10080, "used": 40, "resets_at": "2027-01-02T15:00:00.000Z" },
    { "minutes": 10080, "scope": "Fable", "used": 3, "resets_at": "2027-01-02T15:00:00.000Z" }
  ]
}
```

| Field of a limit | What |
|---|---|
| `minutes` | how long the limit lasts, from 1 to 527,040 (366 days). The UI makes "5 hours", "Week" or "30 days" of it, so no limit is built in |
| `name` | the agent's own name of the limit, only when `minutes` is not known |
| `scope` | the model or the group of models that it is for. Left out for one that counts everything |
| `used` | the percentage used, a whole number from 0 to 100. Left out when it could not be read: that is unknown, not 0 |
| `resets_at` | when it starts again. Left out when the agent does not say, or when nothing is used and the time means nothing |

- **`trouble`** stands in place of `limits` when there are none: `no_plan` (the account has no such limits, as with an API key), `unreadable` (an answer in another form than is known) or `no_answer`. A trouble that is not known is shown as `no_answer`.
- **`POST /usage`** is `{"readings": […]}`, from a watcher, at most 20 with at most 20 limits each. The collector keeps those of the 50 accounts of a machine that were read last. `name` and `scope` are one line of at most 64 characters. The machine is that of the token. It answers 204, or 400 for a malformed request, and then nothing changes. A reading that is not newer than the one there from the same machine changes nothing.
- **A `taken_at` more than 10 minutes ahead** of the collector's clock counts as the time it arrived, as [for events](#the-event).
- **`GET /usage`** is `{"usage": […]}`: one reading for each account, [chosen by the collector](collector.md#account-usage), with `machine`, the name of the one that took it. The UI's, the owner's and a viewer's token may read it.
- **The stream** says `usage` with the same data when one changes, to whoever sees the board.

How a reading is shown is the same for every program (`src/protocol/Usage.h`), with its cases in `tests/cases/usage.json`:

- **Once `resets_at` has passed,** `used` belongs to the time before. It is left out, and the limit says that it started again since.
- **A reading older than 30 minutes** is marked as old, with its age.

### Computer load

The watchers send how busy their computers are, and the [Computers panel](design.md#computers) shows it. It belongs to a computer and not to a session, so it is no event.

**`POST /load`** has two percentages, whole numbers from 0 to 100:

```jsonc
{ "cpu": 12, "memory": 61 }
```

- **`cpu`** is the share of the time that all cores together were at work since the reading before, and **`memory`** the share of the memory in use. One that could not be read is left out: that is unknown, not 0.
- **It answers 204,** or 400 when neither is there or one is no such number, and then nothing changes.
- **The machine is that of the token.** Whatever else the request says is ignored, a name or a time too. The owner's token is that of no machine, so it gets 400.
- **It counts from when it comes in,** by the collector's clock. A reading is old after two minutes, and the clocks of two computers can differ by more than that. So a watcher never sends one that is older than the time between two of them.

**`GET /load`** is `{"load": […]}`, the [newest of each computer](collector.md#computer-load) in the order of their names:

```jsonc
{ "machine": "laptop", "cpu": 12, "memory": 61, "taken_at": "2026-12-27T10:30:00.000Z",
  "history": [ { "cpu": 9, "memory": 60, "taken_at": "2026-12-27T10:29:30.000Z" }, … ] }
```

- **`history`** has the readings of the last hour, the oldest first and the newest one at the end. A collector from before it leaves it out.
- **The UI's and the owner's token may read it.** [A viewer's](#a-viewers-token) may not, as no app for phones shows it.
- **The stream** says `load` with the same data at each reading that comes, to the same ones, but without `history`. Who follows it adds each reading to the history by itself. A viewer never gets it, so that it wakes no phone.
- **One older than two minutes** is old (`src/protocol/MachineLoad.h`): four readings are missing then.

### Settings

What a collector's settings window changes, through the API as every program beside the collector does, and what a secondary will copy from its primary ([one-app.md](one-app.md#settings-through-the-api)). `GET /settings` gives the shared ones:

```jsonc
{
  "revision": 12,                  // grows with each change of what follows
  "role": "secondary",             // or "primary": a config.json without a role means a primary
  "primary": {"name": "Home", "fingerprint": "…"}, // a secondary's alone, the one it copies from
  "copied_at": null,               // a secondary's alone: when it copied them last, or null
  "copy": {"state": "failed", "error": "…"}, // a secondary's alone: how the copying goes
  "categories": { … },             // as GET /categories gives them, with the projects' defaults
  "accounts": [{"id": "0a1b", "name": "work"}], // the names given to accounts
  "looks": [ … ],                  // as GET /looks gives them
  "rules": {"stuck": "20m", …},    // every one, as config.json names them
  "notify": {"needs_input": true, …, "after": "5s", "can_wait_after": "1m", "computers": "in_use",
             "phones": "always", "away_after": "5m"}, // every one
  "ntfy": {"address": "http://ntfy.example/topic", "has_token": true}
}
```

- **No token is in it,** neither ntfy's nor those for GitHub and GitLab, which have [requests of their own](#the-tokens-for-github-and-gitlab). The one exception is the answer to [a secondary's token](#a-secondarys-token), which has `forges` too, and `forges_of_others`: the places in it, from 0, of those that another computer than the primary's own added. The secondary asks them with [the same care](collector.md#tokens-and-forges).
- **The revision** grows with each change, whatever request made it: of the categories, the projects' defaults, the names of accounts, the looks of pills, the tokens for GitHub and GitLab, and of `PUT /settings`. A `config.json` changed by hand counts at the next start. A session's own category or archive is no setting.
- **The stream** says `settings` at each change, so that a client asks again.
- **`primary` and `copied_at`** are there for a secondary only. Its settings are [read-only](#api), and the UI and the settings window turn their commands off and say where they are changed. A client skips keys and rules that it does not know.
- **`copy`** is a secondary's alone too, and says how [its copying](#how-a-secondary-copies) goes: `waiting` (for the primary, with the last copy meanwhile), `copied`, `failed` (a set with a mistake in it, or another answer that copies nothing, with the `error` that the log has too), `no_token` (its computer has no token of the primary for it) or `revoked` (taken back or removed; the copied tokens for GitHub and GitLab are deleted). A change of it grows the revision.

`PUT /settings` changes `rules`, `notify` and `ntfy`, which count at once, and answers as `GET` does:

- **Each holds only what changes:** `{"rules": {"stuck": "1h"}}` leaves the other rules as they are. A change to what is there already changes nothing, not even the revision.
- **Anything else is refused** with 400, the categories, the names of accounts and the looks too, which keep their own requests. So is a wrong name or value, and then nothing has changed. So are `"phones": "away"` and `"computers": "all"` [together](collector.md#phones-only-when-away), whichever of them the request changes.
- **`ntfy` takes only [the owner's token](#the-collectors-own-machine).** Where it sends is what leaves the network, so the UI's token of a paired machine gets 403 for a request that holds it, and nothing of that request changes.
- **ntfy's `token` stays when it is left out,** except for an address on another server: then it has to come again, or `""` for none.
- 409 stands for a `config.json` with a mistake in it, which is left as it is, and `read_only` for `rules` or `notify` on a secondary, with or without `ntfy`.
- **ntfy is a secondary's own,** as it is never copied: the owner can change it, and it is kept unused, as only the primary sends to ntfy.

#### Its own settings

`GET /settings/own` gives what is this collector's alone, as its `config.json` says it, and `PUT` changes any of the same keys. Only for [the owner's token](#the-collectors-own-machine), as `/pairing`:

| Key | What |
|---|---|
| `name` | what people see for it |
| `listen` | `"*"` for every address, `"localhost"` for this computer only, or one address, as in [config.json](collector.md#configuration-and-commands) |
| `port` | the one it is to listen on: the usual one unless `config.json` says another; `0` takes any free one |
| `role` | `"primary"`, `"secondary"`, or `"off"` for one that the app does not start, as `config.json` says. A `PUT` takes only the one there is, or `"primary"` on a collector that is not a secondary: a collector becomes a secondary with its primary's yes, and a secondary the primary with **Make This the Primary…** ([one-app.md](one-app.md#becoming-a-secondary)), neither through this |
| `other_computers` | a secondary's alone: whether [other computers may report to it](one-app.md#a-secondary-for-other-computers), `false` at first. A primary takes them wherever it listens, so its answer has no such key, and a `PUT` of `true` there is answered 409 |
| `restart` | only in the answer: `true` while `config.json` says another name, address, port, whether it is a secondary, or whether it takes other computers, than the collector runs with |

- **They count after a restart,** which the collector does not make by itself: whoever changed them stops it and starts it again. The collector's app does so with **Save and Restart** under **Role** in its settings, when the answer to its `PUT` says `restart`.
- **A `PUT` first tries** that the collector could listen there, and answers 409 with the reason if not. Nothing has changed then.

### A secondary's token

A paired machine whose collector is to be [a secondary](one-app.md#becoming-a-secondary) gets a third token, for that collector, with the yes of the primary's owner alone. It opens what a secondary copies, and nothing else:

| Request | the watcher's | the UI's | the owner's | a secondary's |
|---|---|---|---|---|
| `POST /events` | yes | yes | yes | no |
| `GET /notices` | yes | yes | yes | no |
| `POST /notices/{id}/claim` | yes | yes | no: it is no machine | no |
| `POST /notices/handled` | no | yes | yes | no |
| `GET /stream` | `reset`, `notice` and `handled` | everything | everything | `settings` and `successors` |
| `GET /settings` | no | without tokens | without tokens | **with the tokens for GitHub and GitLab** |
| `GET`, `POST /marks` ([marks](#marks)) | no | no | no | yes |
| `GET /successors` ([moving](#what-the-old-primary-prepares)) | yes | yes | yes | no |
| `GET /successors/machines`, `PUT /machines/this/collector` | no | no | no | yes |
| `PUT /machines/{id}/secondary`, `/pairing`, `/settings/own` | no | no | yes | no |
| `POST`, `DELETE /machines/this/secondary` | no | yes | no | no |
| every other request | no | yes | yes | no |

A request that its token does not open is answered 403 `forbidden`. [A viewer's token](#a-viewers-token) has a table of its own.

- **The tokens for GitHub and GitLab** leave the collector in two answers only: `GET /settings` to this token, as `forges`, each as the config file has it, with `host`, `kind`, `token`, and maybe `owners` and `api`, and [`GET /forges/access`](#the-tokens-for-a-paired-computer), which this token does not open.
- **A secondary is never copied from:** a collector that is a secondary itself answers every request that this token may make 409 `read_only`, naming its own primary, the stream too. Nor does it give the token: `POST /machines/this/secondary`, and the owner's `PUT /machines/{id}/secondary` with `{"allow": true}`, are answered 409 `read_only` too, with a message that says to ask the primary; giving it up and taking it back are answered as ever, for a token from before it was a secondary. A machine that asks with `"secondary": true` when pairing is paired as any other: the state of `/pairing` does not say `secondary`, and a tick in `PUT /pairing/{id}` gives nothing.

How a machine gets it:

- **When pairing,** the machine says `"secondary": true` in `start`. The owner sees it with the request, as a tick beside **Allow**, off at first, and `PUT /pairing/{id}` with `{"allow": true, "secondary": true}` says yes to both. `collect` then answers with `collector_token` too. Without the tick the machine is paired as any other. The flag is not covered by the number: a program in between can add it or take it away, but only the owner's tick gives the token, and only to the machine with the proof.
- **When it is paired already,** `POST /machines/this/secondary` with the UI's token of the machine asks. The answer is `{"state": "asked"}` until the owner says yes; the machine asks again to learn it, which changes nothing. After the yes it is `{"state": "allowed", "collector_token": "hrc_…"}`: a new token at each request, which takes the place of the one before, so a machine that lost its answer asks again. The streams that the one before opened get `revoked` and end, so a replaced token has no channel left: a secondary that gets `revoked` looks in its list for a newer token before it deletes what it copied.
- **The owner says yes** with `PUT /machines/{id}/secondary` and `{"allow": true}`, whether or not the machine asked: the app asks the question for a machine that asked, and `highraven-collector machines allow-secondary <number or name>` gives it where there is no screen. The answer is the machine, as `GET /machines` has it.
- **The machine keeps the token** in its list of collectors (`watcher/collectors.json`), beside the other two, readable by its owner only. Its own collector reads it there.

How it ends:

- **Taking it back:** `PUT /machines/{id}/secondary` with `{"allow": false}`, or `machines deny-secondary <number or name>`; or the machine gives it up with `DELETE /machines/this/secondary`. The token stops working at once. From then on it gets 401 `revoked`, and its open stream gets `revoked` and ends. The machine's other two tokens go on.
- **Removing the machine** revokes all three: 401 `removed`, and `removed` on the stream.
- **Either is the signal to delete the copied tokens** for GitHub and GitLab on the secondary. One that is lost or offline never gets it and keeps them, so the question on the primary says to revoke them at GitHub and GitLab too.
- The collector keeps the hash of the last token that was taken back, only to answer `revoked` in place of `unauthorized`. A yes later never makes an old token work again: the machine gets a new one.

#### How a secondary copies

- **It finds its primary** as the watcher does: its computer's list of collectors (`watcher/collectors.json`) has the primary's token, its last address and those set by hand, and discovery looks for its fingerprint. The secondary reads the list itself, as a program of the same user, and looks at it again when it changes, so a new token counts at once. It keeps an address that it found in memory, and never writes the list.
- **It follows the stream** with its token, and asks `GET /settings` at the first message of each connection, and again at each `settings`. Without the primary it goes on with the last copy, and tries again with growing pauses, from 2 s to 30 s.
- **It takes the whole set in one transaction:** the categories with the primary's IDs, order and colors, the projects' defaults and the names of accounts in its database, and `rules`, `notify` and `forges` in its `config.json`, written before the transaction ends and put back if it fails, then `copied_at`. A set with a mistake in it changes nothing: an unknown kind of forge, a category without a name, a color that is not `#rrggbb`, a project's default that is no category of the set, a rule that the secondary knows with a wrong value. Rules and notices that it does not know are kept in `config.json` and not used.
- **Its own categories go** at the first copy from a primary. A session given a category by hand keeps it where the primary has one of the same name, with the primary's ID; any other loses it, and follows its project's default again, as when a category is deleted. After that, the IDs are the primary's, so a session keeps its category by ID.
- **A collector that is a secondary itself** answers 409 `read_only`, to the stream too, and is not copied from: the copy says "failed", naming it a secondary itself, and the stream is asked again with the same pauses, in case it becomes a primary. One that is a secondary with its [switch for other computers](one-app.md#a-secondary-for-other-computers) off answers 503 `others_off`, even to `/healthz`, which the secondary takes the same way: its copy says "failed", naming it a secondary itself.
- **`revoked` or `removed`** on the stream, or 401 with either: it looks in its list for a newer token for 15 s, as a machine that asked again writes the new one after the old one's streams ended. With none, it deletes the copied tokens for GitHub and GitLab, keeps the rest, and stops copying until the list has a new token. Its settings stay read-only, as it is still a secondary: [**Make This the Primary…**](one-app.md#when-the-primary-is-gone-for-good) or Off are what its user can do.

### Marks

A session's archive, its category, [its title](#my-own-titles), [its level and its switches](#attention), given by hand, and [how far I have seen it](#seen-and-unseen), are its **marks** ([one-app.md](one-app.md#sessions-marks)). Each has the time when it was made, on whichever collector, and they go between a primary and the collector of [a secondary](#a-secondarys-token), with that one's token alone. Only for the sessions of its computer: those whose `machine` is the name that the computer was paired with. On a secondary, never a session that had an event with the token of another computer: two computers can have the same name, and the sessions of [the others](one-app.md#a-secondary-for-other-computers) stay there. A collector that is a secondary itself answers both 409 `read_only`.

| Request | What |
|---|---|
| `GET /marks?since=…` | the marks of those sessions that changed on the primary after the change numbered `since`; all of them without it: `{"marks": […], "newest": 12}`, where `newest` is the `since` of the next time |
| `POST /marks` | `{"marks": […]}`, the secondary's own. Answers `{"unknown": ["claude:…"]}`: the sessions that the primary does not know yet |

A mark is `{"session", "at"}` with one of these kinds. An entry may hold several, made at the same time; `GET` gives one entry for each.

| Kind | Value |
|---|---|
| `archived` | `true` or `false` |
| `category` | a category's ID, `0` for Uncategorized, or `null` for the project's default, as `PUT /sessions/{id}/category` takes it |
| `attention` | the level: `{"level": "on_hold", "note": "The vendor", "since": "…", "wait": "…", "known_until": "…"}`. The default level is one too |
| `switch` | one switch: `{"id": "ongoing", "on": true}` |
| `seen` | that I looked at the session: `{"until": "…"}`, [below](#a-look-as-a-mark) |
| `title` | [a title of mine](#my-own-titles), or `null` for the agent's own again |

- **The latest one counts,** of each kind and of each switch for itself, by `at`. Of `seen` [the later `until`](#a-look-as-a-mark) does. **A tie goes to the primary's:** the primary keeps its own, and the secondary takes the primary's. `at` is the clock of the collector where the mark was made.
- **A mark does what it did at its time.** An archive leaves a session that had an event after it as it is, as that event brought it back. Bringing one back starts the clocks of the archive at that time, so a session that they would have archived since is archived at the next tick.
- **What the clocks archive, and what a new event brings back, is no mark,** and never goes anywhere: each collector does it by itself. A secondary does not send back what it took from the primary.
- **A mark that cannot count is skipped:** for a session of another computer, or for a category that is not there, deleted meanwhile. The rest of the request counts.
- **A mark for a session that the primary does not know** is in `unknown`. The secondary keeps it and sends it again, until the session's events have arrived, and for 30 days at most after it was made. A level, a switch or a look that waited longer is sent once all the same. Sending a mark again changes nothing.
- **A session that was deleted for its age** is one that the collector does not know ([collector.md](collector.md#old-sessions)). `GET /marks` has none of its marks, and a secondary passes over a mark for one that it does not have.
- **A kind that a collector does not know** makes the entry malformed when it has no other. So after a title is changed, two collectors exchange no marks until both have a version with `title`. Nothing is lost meanwhile.
- **A malformed entry** refuses the whole request with 400, and nothing changes. So do more than 500 entries, and a `session` or a `wait` over 400 characters.
- **A switch that the collector does not know** is kept for a newer version, but a session has 32 switches and levels at most. A mark of one more is skipped.
- **A mark that does not count, as the primary's is later or as late, and says something else,** makes the primary give its own again with the next `GET /marks`, so that both end the same: the secondary may have fetched that one already, before it sent its own.

#### A level as a mark

- **`at`** is the last change by hand, also of the note alone, and also when I [take back](#setting-a-session-aside) what On Hold set aside. The whole level goes with it, so the later change counts, whatever it changed.
- **`since`** is what the level ends by, as the collector where I set it worked it out. The other one takes it as it is, so both end the level at the same prompt. Priority ends by `known_until` in the same way, at [the first finished turn](collector.md#a-finished-turn) after it. That a level ended is no mark.
- **It does what setting it there would have done:** the notifications that it silences go away on every device of that collector too, and it counts from then on. A level that has ended already does nothing.
- **`wait`** is [what the session waited for](#setting-a-session-aside) when I set the level, and is left out for nothing. **`known_until`** is how far the session had come then, as that collector knew it, by the clock of the session's computer. With both, each collector tells an open question from a new one in the same way:
  - The one that it waited for is left out where the level says so, also when its event reaches the other collector only after the level.
  - A question from after `known_until` is new. It counts and notifies on both, also when it was there before the level arrived, and a notification of it stays.
  - Without that event, the other collector knows the same question by another one, such as a repeat. So one that was asked until `known_until` is the open one too, unless it came after the event `wait`, where the collector has that.
- **A session that the clocks archived** on the other collector comes back when the level keeps it on the board, and was set before the clocks would have archived it. One that I archived stays there.
- **A level that I end** starts the clocks of the archive at `at`, on both.

#### A look as a mark

- **`until`** is how far the session had come when I looked, `seen_until` in [the collector](collector.md#seen-and-unseen), by the clock of the session's computer. `at` is when I looked, by the clock of the collector, and decides nothing.
- **The later `until` counts.** Each side takes one that is later than its own, so both end with the latest, in whatever order they are exchanged. There is no conflict and no tie.
- **Only a look made by hand on a collector is a mark,** and only when it moved `until` forward: opening the session or clicking its notification, bringing it back from the archive, setting it aside, and On Hold while it waits for me. My prompts and the event [`seen`](#seen-and-unseen) are none, as the watcher sends them to both collectors.
- **Only the side that is behind gets an answer.** What a collector took, it does not send back. A primary that gets an earlier `until` than its own gives its own with the next `GET /marks`. A secondary that gets an earlier one sends its own with its next round. Either happens once, as the other side then has the same.
- **A side with fewer of the session's events** takes `until` as it is. The events until then have been seen when they arrive, and news from after it is news.
- **It goes beside another mark** when one click is both: bringing a session back from the archive makes `archived` and `seen`, and On Hold `attention` and `seen`. So the other collector shows no news either. Setting a session aside is no mark, but the look that goes with it is.
- **One with an `until` over 10 minutes ahead** of the clock of the collector that gets it is skipped, as [the events of such a clock](collector.md#late-events) have other times there.

#### How a secondary sends and takes them

- **Over the connection that it copies on** ([above](#how-a-secondary-copies)), with the same token. A round sends the marks that the primary has not taken yet with `POST /marks`, at most 500 in a request, keeps those of the sessions in `unknown`, and then asks `GET /marks?since=` the `newest` of the last answer, and takes what comes.
- **A round begins** once the settings were asked for at the start of each stream, so that the categories are the primary's first; 2 s after a mark made on the secondary, so that a few clicks go together; 10 s after a look, for all looks until then, unless another mark makes it sooner; and every 5 minutes while the stream is open, as the stream does not tell of the primary's marks. Never before the first copy from that primary: a category's ID would name another one there. At a `successors` on the stream a round takes the primary's marks and sends none, as it can be [the last chance](#stepping-down) to get them.
- **Its sessions** are those whose `machine` is the computer's name as the primary has it, the one that it paired with: the watcher's `machine` in its `config.json`, beside the list of collectors, or else the system's name. The watcher names the sessions' machine so too. Never one that had an event with another computer's token, whatever its name.
- **Every request has a limit of 30 s.** A round that fails leaves the marks as they were, for the next one: 401 makes it look whether the token was taken back, and 409 `read_only` is a primary that is a secondary itself. The collector's `status` has `marks`, with `synced_at`, when a round ended well last, and `error`, why the last one did not.

### My own titles

**`PUT /sessions/{id}/title`** takes `{"title": "The cart"}`, and answers 204. `null` restores the agent's own title. So does the agent's own title as the text. A text that is empty or has over 80 characters is answered 400, as is anything else.

- **`title` of a session is then mine,** in every answer that has one: also in the activity and the notices. So an app from before this shows it too.
- **`renamed`** is `true`, and **`original_title`** has the agent's own title as it is now, and is left out when it has none. `title_source` stays that of the agent's.
- **It is [a mark](#marks).**
- **Whether a collector has this request** is told by `GET /sessions/any/title`, which changes nothing. One that has it answers 405, as the address has only `PUT`. An older one looks for a session with the ID `any/title` and answers 404. The phone apps ask it whenever they load the board, and leave out the commands at 404. Any other answer says nothing, so they keep what they knew. The version in `/healthz` does not tell it, as a build between two releases has the version of the last one.

### Setting a session aside

A question that I have read and will answer later need not count until then. So I can set the session aside, and it no longer [depends on me](#status). Nothing is sent to the agent: the question stays open in the session, with its buttons.

- **What it waits for has an ID,** `wait` in the session: that of the event that asked, or that the turn failed with. For a session that is possibly stuck it is made from the time of its last event. It is there while the session is in `needs_input` or `error`, or possibly stuck, also while it is set aside.
- **`PUT /sessions/{id}/aside`** takes `{"wait": "<id>"}`, the ID that the user saw. `{"wait": null}` takes it back. The answer is 204.
- **409 `conflict`** when the session waits for something else by now, or for nothing. So a new question that comes at the same moment is never set aside unseen. A `wait` that is missing, empty or no text is answered 400.
- **It belongs to the wait and not to the session.** The next question has another ID, so the session counts again. A second question while the first is still open is a new one too.
- **While it is set aside** the status is `set_aside`, with no reason. The state stays as it is, and so does its [work](#work).
- **In a filter,** a session that is set aside is left out where the filter asks only for the statuses `needs_you`, [`needs_approval`](#approvals) and `failed`, or for some of them. One that asks for others too still has it, unless it excludes `set_aside`. In the feed and in the hours, the filter goes by the status that it had then.

What the collector does with it is in [collector.md](collector.md#set-aside).

### Attention

How much a session may disturb me ([collector.md](collector.md#attention)). It has one **level**, and any number of **switches** beside it. Nothing is sent to the agent, and the state of the session stays as it is.

**`GET /attention`** says what there is, in the order of the menu. An app makes its menu from it:

```json
{"levels": [
  {"id": "priority", "name": "Priority", "about": "Always notifies, until it has told you that the turn finished.",
   "icon": "lucide:bell-ring"},
  {"id": "normal", "name": "Normal", "about": "Notifies and counts as your settings say.",
   "icon": "lucide:bell", "default": true},
  {"id": "on_hold", "name": "On Hold", "about": "Only new questions, errors and good news, until your next prompt.",
   "icon": "lucide:circle-pause"},
  {"id": "muted", "name": "Muted", "about": "Notifies nothing and never counts, until your next prompt.",
   "icon": "lucide:bell-off"}],
 "switches": [
  {"id": "ongoing", "name": "Ongoing", "about": "Stays on the board, as its work has no end.",
   "icon": "lucide:infinity"},
  {"id": "favorite", "name": "Favorite", "about": "Stays on the board. A filter can show only your favorites.",
   "icon": "lucide:star"}]}
```

- **An app knows none of them by its ID,** but for the switch `favorite`: a session list [can put the favorites first](design.md#panel-types).
- `default` marks the level of a session that has no `attention`. `icon` is a name of [the icon set](pills.md#the-icon-set). An app that does not have it shows a plain one.

**`PUT /sessions/{id}/attention`** takes `{"level": "on_hold", "note": "The vendor"}`, and answers 204.

- **The note** is one line of at most 200 characters. Without `note`, a session that has this level already keeps the one it has, and an empty text removes it. The default level has none.
- **The same level again** changes only the note. It goes on from when it was set.
- **400** for a level that the collector does not have, a note that is too long or no text, and a note with the default level. 404 for a session that there is not.

**`PUT /sessions/{id}/switches`** takes `{"favorite": true}` or `false`, for as many as are named, and leaves the others. It answers 204, and 400 for one that the collector does not have. Then none of them changes.

**A session** has what counts now:

```json
{"attention": {"level": "on_hold", "note": "The vendor", "since": "2026-12-18T12:00:00.000Z",
               "counts": false, "dimmed": false, "held": true},
 "switches": ["ongoing", "favorite"]}
```

- **`attention` is left out** for the default level, and once a level has ended. `note` is left out when it is empty, and `switches` when none is on.
- **`counts`** says whether what the session waits for now [depends on me](#status). It is `false` too while it waits for nothing. **`dimmed`** says how its line is drawn. So an app counts and draws a session rightly also with a level that it does not know.
- **`held`** is `true` when the level puts the session off, as On Hold and Muted do, and left out otherwise. It belongs to the level, so it stays while the session asks something new. A session list [can put these last](design.md#panel-types), for as long as `counts` is `false`. `counts` alone does not say it, as it is `false` also for a session with Priority that waits for nothing.
- **What a switch changes of the status** is in [`status`](#status) already.
- **Out of my way** is a session with `dimmed: true` and `counts: false`. The apps put it after the others, and in a group of its level where they group by status. No field says it, as it follows from the two: a level that dims a session but lets a question count gives it back to the group of its status for as long as it asks.
- **In a filter,** `attention` has the IDs of levels, with an empty text for the default one, and `switches` those of switches, of which one that is on is enough. A filter that asks only for what needs me leaves out a session with `counts: false`, as it does [one that is set aside](#setting-a-session-aside).
- **A change goes to every follower** as [`session`](#the-live-stream). So does the end of a level.
- **A [finished turn](collector.md#a-finished-turn)** of a session with the level Priority is a notice of the kind `turn_finished`. An app that does not know the kind shows it with the session's title alone.

### Seen and unseen

What is new since I last looked, the same on every device ([what counts](collector.md#seen-and-unseen)). It says nothing of whose move it is: the status, the state, the counts, the order and the notices are the same with it and without.

**A session** has `unseen_since`, the time of the oldest news that I have not seen, by the clock of the session's computer:

```json
{"id": "claude:…", "state": "working", "unseen_since": "2026-12-18T10:26:00.000Z"}
```

- **It is left out** when there is nothing new, once the news is older than [the limit of the badge "New"](collector.md#clocks), and for a session that is archived or has a [level](#attention) that hides its news, such as Muted. An app needs only to know whether it is there.
- **A session at work can have it:** a turn that failed or finished stays news when the agent goes on by itself.
- **A change goes to every follower** as [`session`](#the-live-stream), also when nothing else changed.

**`seen_until`** says how far I have seen a session, by the same clock: the later of my last look and my last prompt. It is left out for one that I never looked at. A look goes to every follower as [`session`](#the-live-stream) too, also when it found nothing new.

#### Since I last looked

The timeline in the details of a session has the line "You last looked here" ([design.md](design.md#the-timeline)). `tests/cases/timeline.json` has the cases:

- **Opening the details is a look itself,** so the app keeps the `seen_until` that the session had when they were opened, until they are closed.
- **A turn is new as a whole** when anything in it, or its end, came after that. The line stands under the last one that is, and a prompt of mine is a look, so a turn that I began stands above it.
- **There is no line** for a session that I have not looked at before, or with nothing new, or while all that is loaded is new.

**Opening a session** marks it as seen: `POST /notices/handled` with `{"session": "claude:…"}` ([above](#handling-a-notice)), also when it has no notice. [A viewer](#a-viewers-token) may send it too. With `{"notices": […]}` it marks no session.

**The event `seen`** says that I looked at the session in the agent's own app:

```json
{"v": 1, "id": "…", "type": "seen", "agent": "claude", "machine": "laptop", "session_id": "…",
 "time": "2026-12-18T10:30:00.000Z", "until": "2026-12-18T10:26:00.000Z"}
```

- **`until`** is the time of the last event of the session that I have seen, by the same clock as the `time` of its events. News from then or before is seen. An `until` from before what was seen already changes nothing.
- **It is refused** without `until`, and with one that is after its own `time`: that would hide what has not happened yet.
- **It is no sign of life.** Like `details` it changes neither the state nor `last_event_at`, and brings nothing back from the archive. The collector keeps how far I have seen the session, and not the event.
- **It changes nothing** for a session that the collector does not know, and makes none. Nor when its `time` is [over 10 minutes ahead](collector.md#late-events) of the collector's clock, as the session's events have other times there. The answer is the same as for any event that was taken.

### A viewer's token

A **viewer** is a phone or tablet ([mobile.md](mobile.md)): it shows the board and reports nothing. It pairs [as a machine does](#pairing), with `"kind": "viewer"`, and gets one token, `hrv_…`. The Android app [does so](mobile.md#v2-android-the-first-apk).

| A viewer may | |
|---|---|
| `GET /sessions`, `/sessions/{id}`, `/sessions/{id}/history`, `/attention`, `/categories`, `/accounts`, `/looks`, `/activity`, `/hours`, `/usage`, `/forges` | read the board |
| `GET /stream`, and `GET /stream?only=notices` | [follow it](#the-live-stream), or its notices alone |
| `GET /notices` | the notices of the last hour that its stream has too, without those [held back](collector.md#phones-only-when-away). `newest` is the last one that is decided. For [the bell](mobile.md#a-sessions-row) of what came while the app was closed |
| `PUT /following` | say that it [follows](#following) this collector |
| `POST /notices/handled` | say that its user [acted on a notice](#handling-a-notice) |
| `PUT /sessions/{id}/archived`, `PUT /sessions/{id}/aside`, `PUT /sessions/{id}/attention`, `PUT /sessions/{id}/switches`, `PUT /sessions/{id}/category`, `PUT /sessions/{id}/title`, `PUT /looks` | the seven things that it may change |
| `DELETE /machines/this` | remove itself |

**Every other request is answered 403 `forbidden`**, but `/healthz` and `/pair`, which need no token, and `POST /move`, for which its token is no proof. So it sends no events, claims no notice, sees and changes no settings, and neither sees, pairs nor removes other machines.

- **It is a right of its own** (`view` in `Access`), not everything with exceptions: a new request is closed to viewers until the table of requests opens it.
- **It never claims,** so it is never [the computer in use](collector.md#the-computer-in-use). It shows each notice that it gets, also one with `"claim": true`. With [`"phones": "away"`](collector.md#phones-only-when-away) it gets only those that came while no computer was in use.
- **It is no computer to move:** it is not in [the list of machines](#what-the-old-primary-prepares) that a secondary gets, and so in none of those that have not moved yet. Pairing or removing one leaves the revision of the lists as it is. It cannot be [a secondary](#a-secondarys-token) either: `secondary` in its `start` means nothing, and allowing it later is answered 409.
- **When its collector is not the one any more,** it hears what a machine hears: 401 `moved` with the new primary, on the stream too, and it pairs again there, as it has no events to lose; 401 `removed`; and 503 `others_off` from [a secondary](one-app.md#a-secondary-for-other-computers) that takes no other computers for now, since a viewer never is the secondary's own computer.

### Claiming a notice

With `"claim": true` in a notice, from the stream or from `GET /notices`, a machine asks before it shows it, so that only [the computer in use](collector.md#the-computer-in-use) does. Without it, the machine shows the notice at once.

| `POST /notices/{id}/claim` | |
|---|---|
| `idle_ms` | how long ago the machine was last used, in milliseconds. Left out when it cannot tell |
| `shown` | `true` when this wait was shown already, there or on another machine. Left out, it is `false` |

The answer is one of two, and comes at once:

- `{"wait_ms": 1500}`: not decided yet. Ask the same again after that time.
- `{"show": true}` or `{"show": false}`.

Its rules:

- A machine that gets neither within **5 s**, for whatever reason, shows the notice: no answer, an error, or the 404 of a collector that does not know this path.
- Asking again is harmless. The first claim of a machine counts, and the winner gets its yes as often as it asks, also after another machine said `shown`.
- Only for a notice of the last hour. Another one is answered 404.
- It takes the token of a machine, since the collector must know who asks.
- The claims also say whether [phones get the notice](collector.md#phones-only-when-away), which changes nothing of the answers.
- A notice that was [handled](#handling-a-notice) meanwhile is answered `{"show": false}`.

### Handling a notice

A device says that its user acted on notices, so that every other one takes its notification away ([what counts](collector.md#handled-on-one-device)). `POST /notices/handled` has one of two bodies:

- `{"notices": [41, 42]}`: these, at most 200. For a notification that was closed.
- `{"session": "claude:…"}`: every notice of that session until now. For a session that was opened, also by a click on its notification. It also marks the session [as seen](#seen-and-unseen), whether it has a notice or not.

The answer is 204, also when the collector knows none of them or they were handled before. Another body is answered 400.

- **Every client hears of it** with the event `handled` of [the live stream](#the-live-stream), also the one that said it.
- **It is asked once.** There is no second try without an answer.

### Errors

`{"error": "<code>", "message": "…"}`:

| Status | Code | When |
|---|---|---|
| 400 | `bad_request` | malformed, or no protocol version |
| 401 | `unauthorized` | no token, or a wrong one |
| 401 | `removed` | the token of a machine that was removed: it has to be paired again |
| 401 | `revoked` | [a secondary's token](#a-secondarys-token) that the collector's owner took back, or that its machine gave up: the machine stays paired, and deletes what it copied |
| 401 | `moved` | the collector [stepped down](#stepping-down); `primary` has the `name` and `fingerprint` of the one in its place |
| 403 | `forbidden` | the token does not open this |
| 404, 405 | `not_found`, `method_not_allowed` | no such route or thing; `Allow` says what the route takes |
| 409 | `conflict` | a category's name is taken, a session to [set aside](#setting-a-session-aside) waits for something else, a token does not go with the others, a `config.json` with a mistake in it, or a port that is taken |
| 409 | `read_only` | a change on a secondary of what it copies from its primary, or of any setting on a collector that [steps down](#stepping-down); `primary` has the `name` and `fingerprint` of the one that holds them |
| 409 | `no_stream` | `{"following": true}` from a token that has no stream open |
| 413 | `too_large` | a body over 16 MB, or over 4 KB without a valid token |
| 431 | | a head over 32 KB. The connection is closed |
| 426 | `protocol_version` | another protocol; `version` is the collector's |
| 500 | `store` | the database failed, or the config file cannot be written, and nothing has changed: try again |
| 503 | `stopping` | the collector is stopping: try again |
| 503 | `too_many_streams` | this machine has 64 [live streams](#the-live-stream) open already, which is far more than its programs need |
| 503 | `others_off` | the token of another computer, at a secondary whose switch [for other computers](one-app.md#a-secondary-for-other-computers) is off: the machine stays paired, and its events wait until it is on again |

### The live stream

Server-sent events:

| Event | Data |
|---|---|
| `reset` | load everything again. Always the first of a connection, so a client that reconnects catches up on whatever it missed. Also sent instead of more than 200 changed sessions, and when the collector [deleted old sessions](collector.md#old-sessions): no event names those |
| `session` | one session, as `GET /sessions` gives it |
| `categories` | all of them, as `GET /categories` gives them |
| `looks` | all of them, as `GET /looks` gives them |
| `accounts` | all of them, as `GET /accounts` gives them. Only when one comes, goes or gets another name |
| `usage` | as `GET /usage` gives it |
| `load` | as `GET /load` gives it. Not to a viewer |
| `activity` | empty: the feed has something new |
| `forges` | the tokens that do not work now, as `GET /forges` gives them. Only when that changes |
| `settings` | empty: [the shared settings](#settings) have changed. Not to a viewer |
| `successors` | empty, and only to [a secondary's token](#a-secondarys-token): the list of [machines](#what-the-old-primary-prepares) has a new revision |
| `notice` | one notice, with its ID as the event's |
| `handled` | `{"notices": […]}`, the IDs of notices that the user [acted on](#handling-a-notice) at some device: take their notifications away. After the `reset` and the notices that were missed it has the newest 200, if there are any, then the new ones |
| `waiting` | only to [a viewer](#a-viewers-token) with `?only=notices`, for [the number on its app's icon](mobile.md#the-number-on-the-icon): `sessions`, the IDs of those that need input, and `meanwhile`, those that asked something and go on without the answer for now. No archived ones, and none that is [set aside](#setting-a-session-aside) or that its [level](#attention) leaves out. Once after the `reset` and the notices that were missed, then when either list changes |
| `removed` | the machine was removed. The stream ends, and the client must not try again with this token |
| `revoked` | only to [a secondary's token](#a-secondarys-token): it was taken back. The stream ends, and the client must not try again with this token |
| `moved` | the collector [stepped down](#stepping-down), with `primary`, as the 401 `moved` has it. Not to a secondary's token. The stream ends, and the client must not try again with this token |

A caller that may only read notices gets `reset`, `notice` and `handled`. So does any other that may read them and asks for **`GET /stream?only=notices`**, such as a phone's app while nobody looks at it, and a viewer then gets `waiting` too. Another value of `only` is answered 400, and a secondary's token 403. [A viewer](#a-viewers-token) without it gets everything but `settings`, `successors` and `load`. [A secondary's token](#a-secondarys-token) gets `settings` and `successors`, and nothing else: one `settings` first, in place of `reset`, and one of either at each change, then `revoked` or `removed` at the end.

Its rules:

- **A slow client never holds up the collector.** Each client has a small set of pending changes, and changes fold into it before it is served. Wait about 250 ms before writing, so a burst of events goes out as one.
- **Drop a client** that does not take a write within 10 s. It reconnects. Also limit how long sent data may stay unacknowledged to 30 s, or a client whose network vanished stays for minutes ([platforms.md](platforms.md#the-http-server)).
- **Send a comment line every 25 s,** so proxies keep a quiet stream open, and no write timeout on the server may cut the stream.
- **Shutting down ends every stream first,** or the server waits for clients that never leave.
- **Notices carry IDs.** A client that reconnects with `Last-Event-ID` gets the notices it missed, for at most the last hour. Without one, it starts at the newest. IDs are never used again, even after old notices are deleted.
- **To a viewer, notices come once they are decided.** With [`"phones": "away"`](collector.md#phones-only-when-away) its stream, whole or with `?only=notices`, stops at the first notice that is not decided, so that the notices keep the order of their IDs and `Last-Event-ID` skips none. Everything else goes on meanwhile. One that was held back or [handled](#handling-a-notice) never comes, whatever `Last-Event-ID` says. Without a `Last-Event-ID` it starts before the first undecided one: the `id` of its `reset` is never that of a notice that it could still get.

### Following

A program that shows a collector's board and its notices says that it follows it, so that a [secondary](one-app.md#when-it-works-and-when-it-is-quiet) asks GitHub and GitLab only while somebody does. A primary asks them always, followed or not.

- **`PUT /following` with `{"following": true}`** counts for as long as a stream of the same token is open. When the last one closes, or the machine is removed, it is over. `{"following": false}` ends it earlier, and is harmless when it did not follow.
- **The stream comes first:** without an open one of that token the answer is 409 `no_stream`, and nothing counts. So the UI sends it after the `reset` of each stream it opens, and it does not matter which stream of the token stays open. One with `?only=notices` does not count: it goes on while nobody looks at the board.
- **One token is one follower,** whatever number of streams it has open. The UI's token of a machine, the owner's and a viewer's may follow; the watcher's token, which reads only notices, gets 403.
- **The UI follows the collector that it shows** ([the main collector](design.md#the-main-collector), or the one that stands in for it), and sends `false` to the last one when it moves to another, or is paused.
- **The last request that arrives counts,** and requests on several connections can overtake each other. So the UI waits for the answer to one before it sends that collector the next. When `true` gets no answer, or a 5xx, it sends it again after 15 s, for as long as the stream is open. The phone apps send a failed `true` again in the same way.
- The collector's program channel gives the count in its status, `following`, and `asks_forges`: whether its poller asks GitHub and GitLab now.

### What a stranger can make it hold

Anyone on the network reaches the port, and Qt's HTTP server reads a whole body before our code sees it ([platforms.md](platforms.md#the-http-server)). So a guard (`RequestGuard`) reads each connection first, and passes a request on only when its head is whole and what it announces is allowed:

- **Without a valid token:** a body of 4 KB, which is more than pairing needs, 10 s for the whole request, and then 10 s for the next one to begin on the same connection.
- **With one:** 16 MB, and 60 s without a byte.
- **64 connections** that have not shown a valid token yet, 16 from one address. More are closed at once. A connection stops counting with its first valid token, and those from the collector's own computer are counted apart.
- **256 connections** from one address, with or without a token, but for the collector's own computer. Behind a router or a proxy many computers can have one address, and this is enough for all of them.

So strangers together can make it hold a few megabytes. What they cannot do is end the connections that paired machines have, or keep out the programs beside the collector. What they can do, from four addresses or more and only while they go on, is delay a new connection: nobody can tell whose it is before its token. The events wait in their queue meanwhile. A machine's regular look is such a new connection too. When it is turned away, a program stays with the collector as long as its live stream there still speaks.

## Pairing

How a machine gets its tokens from a collector it has never spoken to ([the steps for the user](design.md#pairing-a-machine)). The code is `CollectorPairing`, `MachinePairing` and `MachinePairer` in `src/secure`.

### The messages

Every message is a `POST /pair` with a JSON object, over HTTPS and with no token. Binary values are lower-case hexadecimal. The random values, the proof and the hashes are 32 bytes.

| `step` | From the machine | The collector's answer |
|---|---|---|
| `start` | `version` (1), `name`, `machine_key`, `commitment`, `"kind": "viewer"` from [a phone or tablet](#a-viewers-token), and `"secondary": true` when it asks to [work as a secondary](#a-secondarys-token) too | `id`, `name`, `random` (the collector's) |
| `reveal` | `id`, `random` (the machine's) | `{"state": "waiting"}` |
| `status` | `id`; about once a second | `{"state": "waiting"}` or `{"state": "allowed"}` |
| `collect` | `id`, `proof` | `reporter_token`, `ui_token`, and `collector_token` when the owner ticked [secondary](#a-secondarys-token). To a viewer `viewer_token` alone |
| `cancel` | `id` | `{}` |
| `local` | `version`, `name`, `secret`, and `replaces` when it [pairs again](#the-collectors-own-machine) | `name`, `reporter_token`, `ui_token` ([below](#the-collectors-own-machine)) |

`H(label; a, b, …)` is the SHA-256 of the label and of each part in turn, each after its size in bytes as four bytes, the high one first. Names are UTF-8.

- `machine_key` = `H("highraven pairing 1: machine key"; proof)`
- `commitment` = `H("highraven pairing 1: commitment"; machine's name, machine_key, machine's random)`
- **The number** = the first eight bytes of `H("highraven pairing 1: number"; fingerprint, collector's name, machine's name, machine_key, machine's random, collector's random)`, the high one first, modulo 1,000,000, written with six digits. The fingerprint is the collector's own on its side, and the one that the machine saw on its connection on the other.

| Status | Code | When |
|---|---|---|
| 400 | `bad_request` | malformed, such as a name with control characters, or over 64 characters |
| 400 | `unknown_kind` | a `kind` that is not `viewer`, or any in `local`. It costs no try |
| 403 | `pairing_closed`, `forbidden` | the collector is not open for pairing; `local` from elsewhere, or with a wrong secret |
| 409 | `pairing_busy`, `pairing_waiting` | it is pairing another machine; `collect` before Allow |
| 410 | `pairing_over` | this pairing has ended. `reason` is `refused`, `expired`, `cancelled`, `failed` or `unknown` |
| 426 | `protocol_version` | another version of pairing; `version` is the collector's |
| 500 | `store` | the machine could not be stored, so it gets no tokens |

**A caller without `kind` is a machine.** The collector's question says when a viewer asks, and the number and the two yeses are the same. The number does not cover the kind, and need not: a program in between that changes it has a key of its own, so the numbers differ already, and what the owner allows is the kind that the question named.

### Why it is like this

**The collector has a key, the machine has none.** HTTPS proves that the program at the other end holds the key it shows, but not whose key that is. So the number covers the fingerprint that each side sees. A program in between must show the machine a key of its own, and then the two numbers are made from different keys.

**The machine's stand-in for a key** is a secret made for this one pairing, the proof. Its hash goes into the number, and the tokens are given only for the proof itself. So the tokens go to the machine that the user saw the number on, whoever else learns the `id`. The proof is sent once, to the key that the number has covered, after both users agreed.

**Six digits are few,** so a program in between must not be able to look for a match. It speaks to both sides and can let either go first:

- Towards the machine it plays the collector. It has to send its `random` before the machine reveals its own, so it cannot know which number the machine will show.
- Towards the collector it plays a machine. It has to commit to its `random` before it gets the collector's, and a `reveal` that does not fit the commitment ends the pairing. So it cannot know, or change afterwards, which number the collector will show.

Whichever number comes second is out of its hands: one chance in a million for each try. One commitment is enough, as the side that answers it has nothing left to choose.

**Tries are counted at `start`.** With the collector's answer to it, a program in between already knows the number that the collector would show. It could leave before anyone sees it, and try again until it fits. So each `start` that is answered costs one of **five** tries, and then pairing closes until the user opens it again. That leaves five chances in a million for each opening. For the same reason the machine never starts again by itself.

**Both users say yes.** The collector's user clicks Allow, and the machine's user says that the numbers are the same, before the machine asks for its tokens. Allow alone is not enough: a false collector would simply answer `allowed`, and the machine would be paired with it and send it every event.

### Limits

- Pairing is open for **five minutes**, for one machine. Nothing starts outside them, and a request that nobody has allowed by then ends.
- **One request at a time.** Others get `pairing_busy`, which costs no try and shows nothing to the user.
- `reveal` has 10 s, as no person has a part in it. A machine that says nothing for 20 s has left.
- After Allow the machine has two minutes to collect. Until then it can ask again, in case the answer was lost, and gets the same tokens.
- **Allow names the request** that was on the screen. If another took its place at the moment of the click, nothing happens.

### What a program in between can do, and cannot

| It can | It cannot |
|---|---|
| stop pairing, use up the tries, or keep the collector busy | make both sides show the same number, but for the five chances in a million |
| read the names and the fingerprint, which are no secrets | read the tokens or the proof |
| pass every message on unchanged: the numbers differ all the same | use messages of an earlier pairing: the collector's `random` and `id` are new each time |
| call itself by the name of the real machine or collector | get events, or a token, unless a user says yes to two different numbers |

It all rests on the comparison. Nothing helps a user who says yes without looking, so the button must ask for it. And it does not keep out another program of the same user on either machine, which could read the stored tokens as well.

### The collector's own machine

The watcher and the UI pair with the collector beside them without any step. Each time it starts to listen, the collector writes `pairing.json` in its folder, which only its user can read: its port, its fingerprint and a new secret of 32 bytes. `local` with that secret gives the tokens.

- The client connects to `127.0.0.1` and accepts only the fingerprint from the file, so a program of another user that took the port gets nothing, not even the secret.
- The collector takes it from loopback only. It does not need to be open for pairing, and can be used again: the watcher and the UI may both ask.
- **It is one machine for the collector,** however often it pairs: a new `local` takes the place of the last one. The watcher and the UI look in [the list they share](design.md#pairing-a-machine) first, and only one at a time may pair.
- **On the list already, it may still be another computer for the collector:** **Connect to a Collector…** pairs over the network, also with the one of this computer. A primary takes its events all the same, but a [secondary](one-app.md#a-secondary-for-other-computers) that takes no other computers answers 503 `others_off`, and the computer's own events would wait for good. So the watcher and the UI ask it for `GET /machines` with the UI's token, at each start of the collector and each change of their list. When that says `others_off`, or its own entry (`you`) is not `local`, they pair by `local` with that token as `replaces`: the new entry takes the place of the old one, in one transaction. One that has removed this computer (401) is left alone.
- **The owner's token** is made from the same secret. It opens everything, from loopback only, and is how `status`, `pair`, `machines` and the UI beside the collector open pairing. It changes with each start.
- A file that others can open is not used.

### The pairing link

What the QR code of a collector says to a [phone or tablet](mobile.md#pairing): where the collector is, and which key it has. **It holds no secret.** The code is `PairingLink` in `src/secure`, and `addressesForOthers()` in `src/discovery` chooses the addresses.

```
highraven:pair?v=1&host=192.0.2.10,198.51.100.4&port=47611&name=Home&key=00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff
```

| Key | |
|---|---|
| `v` | the version of this format, 1 |
| `host` | one to eight addresses with commas between them, **the likeliest first**: IPv4 as four numbers, IPv6 with no brackets and no zone. Never a name |
| `port` | of all of them |
| `name` | the collector's name, to show before it has answered. The one that counts is in its answer to `start` |
| `key` | its [fingerprint](design.md#identity-and-pairing), 64 lower-case hexadecimal digits |

**Reading it:**

- The scheme may be in capitals; the rest is as written here, with no `//`. Everything after `?` is `key=value` with `&` between them, in any order.
- **Look at `v` first.** With another number the app says that it has to be updated, whatever the rest says. Without one, it is no pairing link.
- **A key that is not known is ignored,** also twice or without a value. One of the five that is missing, there twice or wrong makes the whole link refused, and so does one wrong address.
- `host` and `name` are UTF-8 with `%` and two digits for what a link cannot hold. A `+` is a plus, not a space.
- Refused too: more than 2,048 characters, a character that a link cannot hold, a name that [may not be shown](#the-messages), and an address that leads to no other device: loopback, link-local, a group, or everybody.
- It is a link with no `//`, and Android's `Uri.getQueryParameter` refuses those, by its documentation. Take it apart by hand.

An app then tries the addresses, accepts only that key, and starts [pairing](#the-messages) as with a typed address. `tests/cases/pairing_link.json` has links to read and to refuse, for every app.

**Which addresses go in,** looked up each time pairing opens, four at most, since each makes the code denser:

- With [`listen`](collector.md#configuration-and-commands) set to one address, that one. Else first the one that the system leaves by for everywhere else, then those of private networks, those of Tailscale's range, and public ones.
- IPv6 only when there is no IPv4.
- None of a network inside the computer, of virtual machines or containers, which are known by the names of their interfaces.
- **None at all** leaves `link` out: when it listens on its own computer only, and in a container with a network of its own, which cannot know the address of its host. There is then no code, and the address has to be typed.

### Tokens

- `hrr_` (the watcher's), `hru_` (the UI's) `hrc_` (the collector's of [a secondary](#a-secondarys-token)) or `hrv_` ([a viewer's](#a-viewers-token)), and 32 secure random bytes as 43 characters of base64url. The watcher's sends events, and reads and claims notices; the UI's reads and changes everything; the third reads what a secondary copies; the last shows the board. What a token may do comes from the collector's list, never from its first letters. Removing a machine revokes all of them.
- The collector keeps `sha256:` and the hash in hexadecimal, never the token. A token is too long to guess, so it needs no salt and no slow hash. Hashes are compared in constant time.
- On the machine, tokens are in files that only the user can read. They are never in a log or on a command line.

## Moving to a new primary

When [the primary is gone for good](one-app.md#when-the-primary-is-gone-for-good), or the collector moves to another computer, a secondary becomes the primary, and every computer moves to it after a yes, without pairing again ([M17](milestones.md#m17-moving-to-a-new-primary)). Built in December 2026, with the *As built* notes below; the requests are in [the API](#api) and [the table of tokens](#a-secondarys-token), and the user's steps in [install.md](install.md#a-new-primary).

**One rule holds it together: a computer trusts a new primary only on the old primary's word,** given over the connection that is checked by the old one's fingerprint, with the computer's own token. The old primary says it while it is there, as the list of its secondaries, or when it steps down, as `moved`. Nothing that arrives later from anyone else adds a collector to that word.

The names below: **Home** is the old primary, **Laptop** a secondary of it that becomes the primary, **Desk** another computer paired with Home.

### What the old primary prepares

**A secondary names its collector.** The primary knows a machine, not the key of the collector on it. So a secondary's collector sends `PUT /machines/this/collector` with its token, `{"name": "Laptop", "fingerprint": "…"}`, as each stream to its primary opens, and asks for the list of machines after it. The answer is 204, and 400 for a name that may not be shown or no fingerprint. The same again changes nothing, not even the revision.

- Nothing proves that the sender holds that key, and nothing needs to: only the secondary's token can name it, which the owner gave, and every computer checks the key over HTTPS before it sends anything there. *Why no proof of the key:* a token holder that names a key of somebody else gains nothing that its own key would not give it.
- **Only a secondary that has named its collector is announced.** It named it as it opened its first copy, when it also got the list of machines below, so no computer knows a successor that cannot take it in.
- **Taken back, the primary forgets the collector** that it named, as it named it with the token that goes. Allowed again, it names it as it opens its next copy.

**To each computer, the secondaries.** `GET /successors`, with the watcher's or the UI's token:

```jsonc
{
  "revision": 1766311200000,   // the revision of both lists, below
  "successors": [{"name": "Laptop", "fingerprint": "…"}]
}
```

- **Who is in it:** every machine that may be a secondary now (`allowed`), holds a token for it, and has named its collector. One taken back or removed leaves it at once.
- **How a computer hears of a change:** `GET /healthz` with the watcher's or the UI's token also answers `"successors": <revision>`. The watcher asks it every 5 to 30 s anyway, and asks `GET /successors` when the revision is greater than the one it keeps.
- **Where it is kept:** in `watcher/collectors.json`, as `successors` in that collector's entry, as the answer has it, so the watcher, the UI and the commands share it. The watcher fetches it; the UI only reads it.
- *Why no address:* an address that a laptop had once is seldom right later. Discovery finds it at home, and elsewhere the address is typed in **Connect to a Collector…**, as for pairing.

**To each secondary, the machines.** `GET /successors/machines`, with a secondary's token alone:

```jsonc
{
  "revision": 1766311200000,
  "primary": {"name": "Home", "fingerprint": "…"},
  "machines": [{
    "name": "Desk",
    "reporter_token": "sha256:…", "ui_token": "sha256:…", // the hashes the primary keeps
    "local": false,              // the primary's own computer
    "secondary": true,           // it may be a secondary now
    "collector": {"name": "Desk", "fingerprint": "…"} // a secondary's, once named
  }]
}
```

- **Every machine that is paired now,** the primary's own and the secondary's own too. Removed ones are left out. The hashes of a secondary's own token are not in it: a computer proves itself with the other two.
- **The secondary asks it** at the start of each copy, after naming its collector, and again at each `successors` event on its stream, which comes whenever the revision grows. It keeps it in its database, readable by its owner only, and **accepts nobody by it** while it is a secondary. It keeps the list of its primary of now: one from another primary takes the place of the one it has, whatever the revision.
- **Taken back or removed,** it deletes the list with the copied tokens for GitHub and GitLab.

**The revision** grows with every change of either list: a machine paired or removed, a secondary allowed or taken back, or a collector that names itself anew. It is the primary's clock in milliseconds at the change, or one more than the last revision when that is greater, and it is kept in the primary's database.

- **A list replaces another only with a greater revision from the same fingerprint.** So an answer that was delayed, or a collector brought back from a backup, never puts back a secondary that was taken back. *Why the clock:* a backup restores an old counter, but the next change after it still gets a revision greater than any it gave before.
- A last-heard time, a name of an account or a setting changes neither list, and no revision.

| Request | the watcher's | the UI's | the owner's | a secondary's | no token |
|---|---|---|---|---|---|
| `GET /successors` | yes | yes | yes | no | no |
| `GET /successors/machines` | no | no | no | yes | no |
| `PUT /machines/this/collector` | no | no | no | yes | no |
| `POST /machines/this/primary` ([stepping down](#stepping-down)) | no | no | no | yes | no |
| `PUT /machines/{id}/primary` | no | no | yes | no | no |
| `POST /move`, on a collector that took another's place | | | | | yes |

A collector that is a secondary answers `GET /successors` with an empty list: only a primary has successors.

### A computer moving

**Make This the Primary…** on Laptop writes `"replaces": {"name": "Home", "fingerprint": "…", "since": "…"}` in its `config.json` with the role `primary`, and starts it again on the network. From then on its `GET /healthz`, which needs no token, answers `"replaces"` too, as long as it is no secondary. Its own computer moves at once, as the click was its yes. When Home still answers, it is [asked to step down](#stepping-down) first.

- *As built:* the click notes the yes in `watcher/collectors.json` (`moving`, below), and the watcher makes the move with `paired_already` as soon as its own collector answers as the primary, whether Home answers or not. Since step 5 Home is [asked to step down](#stepping-down) first while it answers, and told when it is back.

**Finding it.** While Home does not answer Desk, Desk already looks for it by [discovery](collector.md#discovery) ever more rarely, down to once a minute. It now also looks at answers with a fingerprint from Home's list of successors, or the one that Home named in `moved`. For one, it connects over HTTPS to that fingerprint, sends no token, and asks `GET /healthz`. It goes on only when `replaces` names Home's fingerprint. An address typed in **Connect to a Collector…** whose fingerprint is a successor of a collector in the list leads to the same, not to pairing.

- *As built:* the watcher alone looks, at once when Home has been silent long enough, and once a minute after that. It tries each candidate at its own addresses when it is in the list, at those that discovery found for its fingerprint, at Home's last address and Home's addresses typed by hand, and at addresses typed for the move. An address is typed with `highraven-collector move <address>`, not yet in **Connect to a Collector…**, which still pairs. Each try is pinned to the candidate's fingerprint, so a stranger at one of these addresses costs a failed connection.
- A claim counts when `replaces` names Home, or a collector that this computer moved away from to Home, kept aside: Home stepped down in its turn.

**The question,** in the collector's app and in the UI, or `highraven-collector move` without a screen: "Laptop is the new primary, in place of Home. Use it from now on?" The names are those of Desk's list, never those the other side sends.

- **Only while Home is silent,** as [the main collector](design.md#the-main-collector) counts silence, or when Home says `moved`. While Home answers as before, a claim is never shown.
- **Not now** keeps Home, and asks again at the next start, or after a day while Home stays silent.
- **One move for each old primary.** Once Desk has moved, other claims in place of Home are ignored, unless the one it moved to steps down and names another with `moved`.
- *As built:* the collector's icon asks, with **Use Laptop** and **Not Now**, and keeps **Use Laptop in Place of Home…** in its menu while the question stands; `highraven-collector status` names it too. The UI does not ask: it follows the list that the watcher changes. The yes is noted in `watcher/collectors.json` as `"moving": [{"from", "to", "key"}]`, so that any program of the computer can give it, and the watcher tries the move until it is made or refused, with the same `key`. Refused, the yes is dropped, and `status` says why.

**The exchange.** One `POST /move` to Laptop, over HTTPS checked by Laptop's fingerprint, with no token. It is under the 4 KB that a request without a token may have.

| From the computer | What |
|---|---|
| `version` | 1 |
| `replaces` | Home's fingerprint |
| `name` | the computer's name |
| `reporter_token`, `ui_token` | its tokens for Home, both: the proof |
| `key` | 32 random bytes, new for this move: asking again with it after a lost answer gets the same tokens |
| `secondary` | `true` when its collector is a secondary of Home, to get a token for that too |
| `others` | other collectors that said they replace Home, `[{"name", "fingerprint", "since"}]`, for [two new primaries](#two-secondaries-that-both-became-the-primary) |
| `paired_ui_token` | its UI token for Laptop, when it is [paired with Laptop already](#a-computer-moving) |

Laptop checks, in this order:

1. it replaces that fingerprint, or 404 `not_replacing`;
2. both hashes are of the same machine in its list from Home, which has not moved, or 403 `not_known`;
3. that machine has not moved before, or 409 `moved_already`. The same `key` within two minutes is no second move: it gets the same answer, kept in memory, as `collect` does in pairing.

Then, in one transaction, it adds the machine to its own list with new tokens, keeps its name, lets it be a secondary when the list says so or when it is Home's own computer (`local`), and marks the entry as moved. *Why Home's own:* it held every setting already, and becomes a secondary when it [steps down](#stepping-down). The answer is `{"reporter_token", "ui_token"}`, with `collector_token` when it asked for one and may have it.

- **A computer that is paired with Laptop already,** as Laptop's own one, or one that [reports to it](one-app.md#a-secondary-for-other-computers), sends its UI token for Laptop as well, as `paired_ui_token`. Laptop marks the entry as moved, keeps the machine it has, and answers `{"paired_already": true}`, with `collector_token` when it may have one. A token that is not of a machine paired with Laptop is 403 `not_known`.
- *As built:* Laptop writes the names in `others` to its log; **Paired Machines…** does not show them yet.
- *Why new tokens:* the old ones were shown to Laptop, and may still work at Home.
- *Why no window to move in, as pairing has:* nothing can be tried without two tokens of 32 bytes, so there is nothing to guess, and the guard's limits for requests without a token stand.

**Afterwards, on the computer,** in one change of `watcher/collectors.json`:

- Laptop takes Home's place in the list, the main one when Home was, with the new tokens and the address it answered on.
- Home leaves the list, but its tokens and its list of successors are kept aside for 30 days, for [two new primaries](#two-secondaries-that-both-became-the-primary), and used for nothing else.
- **What waited for Home goes to Laptop:** Home's queue is sent to Laptop after Laptop's own, and then deleted. Events that Laptop has already are ignored by their IDs.
- When its collector was a secondary of Home, it now [copies from Laptop](#the-secondaries-move).
- *As built:* in that file, `moved` keeps Home aside as its entry was, with `moved_to` and `moved_at`; the watcher forgets it after 30 days. The token for its collector that Laptop gave is in Laptop's entry, where the collector finds it ([below](#the-secondaries-move)).

**On the new primary,** **Paired Machines…** shows the entries of the list that have not moved, as "from Home, has not moved yet", with **Remove**. They wait with no time limit. *Why:* a computer that is seldom on should not have to pair again, and the user sees which never came.

- *As built:* they are `waiting` in `GET /machines`, with their place in the list from Home as the ID, and **Remove** sends `DELETE /machines/waiting/{id}`. The list from Home keeps when each one moved (migration 10).

| Status | Code | When |
|---|---|---|
| 400 | `bad_request` | malformed |
| 403 | `not_known` | the tokens are not both of one machine of the old primary that waits to move |
| 404 | `not_replacing` | this collector did not take that one's place |
| 409 | `moved_already` | that machine has moved already. The computer says so, and offers to pair again |
| 426 | `protocol_version` | another version of moving; `version` is the collector's |
| 500 | `store` | it could not be stored, and the computer is no further: try again |

### The secondaries move

A secondary of Home on Desk moves with Desk: Desk's yes is for its collector too.

- When Desk's list has Laptop in Home's place with a token for its collector, Desk's collector takes Laptop for its `primary` in `config.json`, and copies from it from then on. The first copy from Laptop is taken whole, whatever its revision.
- It asks Laptop for `GET /successors/machines` as from any primary, and deletes the list it had from Home.
- Laptop took Home's category IDs when it copied, so a session's category means the same.
- A secondary whose computer has not moved goes on with its last copy from Home, as when Home is offline.

*As built:*

- **The collector notices it itself,** in `watcher/collectors.json`, which it looks at every 5 s for its token anyway: Home has left the list, and `moved` says that it went to a collector that is on the list now, through each move this computer made since, with a token for this collector there. It then stops copying from Home, writes Laptop's name and fingerprint into `primary` in its `config.json`, keeping `copied_at`, and copies from Laptop at once, without a restart. *Why the collector and not the app,* which writes the role otherwise: the move is made by the watcher, which may be the headless one, or done while the collector was off; the collector reads that list already, writes its own `config.json` as it copies, and so follows at its next start too. The list is Desk's own record of its user's yes, so it trusts nothing new. The collector's app reads the new primary from `config.json`.
- **Moved with no token for its collector,** as when Laptop did not let it be a secondary, it keeps its copy from Home and says that this computer moved to Laptop, which has no token for it; a token there later is followed. While Home is still on the list, as one paired again, its entry counts and nothing moves.
- **The categories:** as the collector switches, the categories that were Home's count as Laptop's, in one transaction with forgetting the `since` of `GET /marks`, which counted Home's changes. So the first copy from Laptop keeps a session's category by its ID, also when Laptop has renamed it since, and Laptop's marks are all asked for once. A switch that the database refuses leaves the categories to be kept by their names, and `since` is forgotten at that first copy all the same, as at any first copy from another primary.
- **The marks** that Home had not taken stay unsent, and go to Laptop at its first round, as for a session that it does not know yet: they are of the same sessions. Sending one again changes nothing there.
- **What I have seen** of the sessions on the board goes to Laptop too, also what Home had taken. Laptop can have had Desk's sessions already, when it [takes other computers](one-app.md#a-secondary-for-other-computers), and nobody told it of my looks. So no session that I have seen is unseen again after the move. This goes for the first copy from any other primary.
- **The list of Home's machines** goes at once; Laptop's comes as the copy opens.
- `tst_primarycopy` goes through the switch, by ID, the marks both ways, a computer that has not moved, one moved without a token, and the switch at the next start; `tst_movecomputer` through the whole of it with the real programs.

### Stepping down

**While Home still answers,** Laptop asks it first. **Make This the Primary…** sends `POST /machines/this/primary` with Laptop's token at Home, `{"since": null}`, and waits.

- Home asks its owner: "Laptop asks to become the primary in place of this one. This one then becomes its secondary. Step down?" Without a screen, `highraven-collector step-down <number or name>`. The answer is `PUT /machines/{id}/primary` with `{"allow": true, "then": "secondary"}`, or `"off"`, or `{"allow": false}`.
- *Why the old one's yes:* a secondary on a stolen laptop must not be able to push every computer away from a primary that works.
- Laptop asks again to learn the answer: `{"state": "asked"}`, `"refused"`, or `{"state": "stepped_down", "primary": {"name", "fingerprint"}}`. A no leaves Laptop a secondary, and says so. When Home stops answering meanwhile, Laptop offers to become the primary anyway, as below.
- **The first yes counts.** A second secondary that asks later is answered `stepped_down` with the first one's name, and stays a secondary.

With the yes, Home:

1. grows the revision one last time, and Laptop fetches that list before it becomes the primary;
2. writes `"replaced_by": {"name", "fingerprint", "since"}` in its `config.json`;
3. answers 409 `read_only`, naming Laptop as `primary`, to every change of a setting;
4. answers every token of a machine but a secondary's, on every request and on `GET /healthz`, with 401 `moved` and `primary`, and ends their streams with `moved`. Laptop's token still opens `GET /successors/machines`, for that last list;
5. moves its own computer at once, as the yes was its owner's, and becomes a secondary of Laptop, or Off.

A collector with no watcher beside it, as on a server, has no computer that could move, so it can only be turned off.

**When Home comes back later,** Laptop, which looks for Home's last addresses and its fingerprint in discovery once a minute for 30 days, sends it `POST /machines/this/primary` with its token at Home and `{"since": "…"}`: it took its place then.

- Home at once takes no changes of its settings, as in 3 above, and asks on its own computer: "Laptop took the place of this one on December 21. Make this a secondary of Laptop, or turn it off?" There is no third answer: a no would make two roots.
- After the answer it does 4 and 5 above. Until then its computers that have not moved still send it events, which it takes and keeps.
- **Two that say so** ([below](#two-secondaries-that-both-became-the-primary)): Home names the one that is first by the rule there, and answers the other `stepped_down` with that one's name.

| Status | Code | When |
|---|---|---|
| 401 | `moved` | this collector stepped down; `primary` has the `name` and `fingerprint` of the one that took its place. The machine moves there after its user's yes, and stays paired here meanwhile. *As built,* the computer's side: the watcher takes that one alone as the candidate, and asks without waiting for silence |

The stream gets `moved` too, with `primary`, and ends: the client must not try again with this token.

*As built* (step 5 of M17), where the design above leaves something open:

- **The questions are kept in memory alone,** with no migration. Laptop asks again every 3 s while it waits, and a question that is not asked again for 30 s goes, so that a yes after Laptop gave up cannot leave the computers with no primary. A no is told once; asking again after it is a new question. One that took Home's place (`since`) stays until its answer, and is asked again once a minute.
- **The answer `stepped_down` also has `revision`,** that of the last list. Laptop becomes the primary once its copy of the machines has it, or after 30 s.
- **`replaced_by` also has `at`,** when Home stepped down. A machine paired after it, as Home's own computer pairing again with its collector as a secondary, is not told `moved`.
- **A secondary's token after the yes** opens `GET /stream`, `GET /marks`, `GET /successors/machines`, `PUT /machines/this/collector`, which then changes nothing, and `POST /machines/this/primary`, which answers `stepped_down`. Anything else is 409 `read_only` naming Laptop, not 401 `moved`: another secondary keeps its copy until its computer moves. Laptop takes the marks with the last list, so what I archived or looked at on Home just before is not lost. `POST /marks` is refused, so the marks of another secondary wait for Laptop.
- **While one that took Home's place waits for the answer,** another secondary that asks is answered `stepped_down` naming it, and the owner cannot say yes to the other.
- **Without a watcher beside it,** which Home knows as no machine paired as its own computer, `"then": "secondary"` is refused with 409 `conflict`: it can only be turned off. A yes to a question that is not there, or a second one, is 404 or 409, and changes nothing.
- **Errors:** `POST` is 409 `conflict` from a secondary whose collector has not [named itself](#what-the-old-primary-prepares), and 400 for a `since` that is not `null` or a time. `PUT` is 400 without `allow`, or with a `then` that is neither.
- **On Home's computer** the question is in **Paired Machines…**, which the icon's menu opens when a secondary asks, with **Step Down** (or **Make It a Secondary**), **Turn It Off** and, while Laptop is not the primary yet, **Refuse**. Its line on the icon says who asks. `highraven-collector step-down <number or name> [secondary|off|refuse]` answers without a screen; with no answer it is `secondary` when Home's own computer is paired, `off` otherwise. Home's app follows the yes 30 s later, so that Laptop learns it first: it starts its collector again as Laptop's secondary, or stops it.
- **Home's own computer moves** as [any computer](#a-computer-moving), with no question: Home's app notes the yes in `watcher/collectors.json` (`moving`) as it follows the step down, and the watcher makes the move when it finds Laptop, which `moved` names. Home's collector is Laptop's secondary in `config.json`, and copies from it once that move gives it a token there.
- **On Laptop,** **Make This the Primary…** asks Home while it has a token there and Home has not taken it back; otherwise, and when Home does not answer at the first try, it becomes the primary at once, as before, and Home is told later. While it waits the page says so; a no leaves it a secondary; when Home stops answering after it answered, **Make It the Primary Anyway** appears. Laptop tells Home later with the secondary's token that its computer keeps, from its last address or one typed, or found by discovery, once a minute for 30 days after `since`, and stops at `stepped_down`, also naming another, or when Home takes the token back. Its status has `replaces`, with how that goes.

### What could go wrong

#### A secondary that was taken back

Taken back, or its machine removed, a secondary that still holds the list of machines could make itself the primary and ask every computer to move to it.

- **Home's word changes first.** The revision grows at once: computers leave it out of their list of successors at their next look, within 30 s while they reach Home, and do not even connect to it. Its token gets 401 `revoked` or `removed`, its stream ends, and an honest one deletes the list with the copied tokens.
- **A computer only moves while Home is silent.** While Home answers, a claim is not shown at all.
- **Its word does not reach Home:** a revoked token cannot ask Home to step down, nor tell it that it was replaced.
- **What remains:** a computer that missed the change, offline from before it until Home was lost, still has the old list. It shows the question, and only a yes moves it. A removed secondary that kept its list also recognizes the machines that it had. The user sees it as a question naming a collector that was taken back, and as a machine with an old date in **Paired Machines…** there.

#### Two secondaries that both became the primary

Laptop and a secondary on Desk are both made the primary while Home is gone, before either knows of the other. Each takes some of the computers: two roots.

- **Prevented where it can be.** **Make This the Primary…** names the other secondaries from the list, and says to do it on one alone. While Home answers, it steps down to one only.
- **How a computer decides.** It moves once for each old primary. When it has seen both claims, the question offers the first by this rule, and names the other: the earlier `since`, and for the same `since` the smaller fingerprint. *Why:* both sides decide alone, from the same two values, and agree with no exchange that could fail; and the earlier one has had longer to gather computers.
- **How the loser learns.** Each new primary has the other's fingerprint in its list of machines, and looks for it as for Home, once a minute for 30 days. When they reach each other, `GET /healthz` gives each the other's `since`. A computer that saw both names the other in `others` when it moves, which the winner shows. And Home, back, names the winner to both.
- **What the loser does:** as an old primary that is told ([above](#stepping-down)): it takes no changes, asks on its computer whether to be a secondary of the winner or Off, and then answers `moved` naming the winner. Its computers move to the winner with `replaces` naming Home, and Home's tokens that they kept aside, and the loser leaves their list. The winner still has those machines as "has not moved yet".
- **What remains:** the sessions that the loser took in between stay there, and the winner never gets them. Two that never reach each other, and with no computer that saw both, stay two roots: each shows in **Paired Machines…** the computers of Home that never came, and the user turns one off.

#### An old token used again

- **The proof again.** It goes only over HTTPS checked by the new primary's fingerprint, so nobody on the network sees it. Laptop takes it once: a second move with the same tokens is 409 `moved_already`, unless it comes with the same `key` within two minutes, which only the computer knows.
- **A token captured before,** as from a computer's disk, works as well as it does today at Home: the thief can move in that computer's place first. The real computer then gets `moved_already`, and the user sees it, pairs again, and removes the other machine.
- **A token of a removed machine.** Its hashes leave the list at the next revision, so a secondary that has copied since refuses it with `not_known`. A computer that Home removed also does not ask: it moves only from a collector that has not removed it. What remains is a secondary that was offline from before the removal until it became the primary.
- **The tokens shown to Laptop.** Laptop learns the old tokens, which still work at Home until it is told. Laptop is a secondary that the owner allowed, which has the tokens for GitHub and GitLab already, and Home is told as soon as Laptop reaches it. After that Home answers them only with `moved`.
- **Laptop's own token at Home** opens only what a secondary copies, stepping down and naming its collector. Once Home has stepped down, it opens nothing but the last list.

#### A stranger that names itself the new primary

- **Only fingerprints that Home announced count:** those in its list of successors, and the one in its `moved`, both said with the computer's own token over Home's checked connection. A stranger is in neither: getting in needs the owner's yes for a secondary on Home.
- **Discovery carries no trust.** A stranger can answer with a successor's name and fingerprint, but HTTPS fails without its key, and nothing has been sent. That costs one failed connection, as today. What a discovery answer says about primaries is not used at all: only `GET /healthz` over the checked connection.
- **The names shown are Desk's own,** from Home's list, never what the claimant sends.
- **`POST /move` is answered only by a collector that took another's place,** and a stranger who sends one learns nothing: it has no tokens to prove with.
- **What remains:** a stranger can delay a move, as it can delay any connection ([above](#what-a-stranger-can-make-it-hold)).

#### And besides

- **A computer offline during the move** finds Home silent when it is back, and Laptop as above. Its events have waited for Home, 30 days at most, and go to Laptop. One offline for longer than its queue loses those events, as it does today, and still moves.
- **A computer that was never told,** such as one paired after the last list it got, pairs as with any new collector.
- **Home brought back from a backup** is Home, with its key: nobody has to move. When Laptop was made the primary meanwhile, Home is told as when it comes back.
- **Home back after the 30 days,** or where Laptop cannot reach it, is not told, and is a second root for the computers that never moved. Its own computer shows it as before. The user turns it off, or makes it a secondary.

### What leaves a machine

Nothing more of the sessions: moving carries no events, no history and no settings beyond [what a secondary copies](one-app.md#what-is-copied). What is new:

| What | From | To |
|---|---|---|
| the names and fingerprints of the secondaries | the primary | every computer paired with it |
| the name and fingerprint of a secondary's collector | the secondary | its primary |
| the names of the computers, the hashes of their tokens, and which may be secondaries | the primary | the secondaries it allowed |
| a computer's tokens for the old primary | the computer | the new primary alone, once, over the checked connection |
| that a collector took another's place, with both names and fingerprints, and since when | the new primary | whoever asks `GET /healthz`: none of it is secret |

Prompts, replies, transcripts and tool output never leave the machine, as [before](design.md#security-and-privacy).

### Where the design left a choice

| Choice | Why |
|---|---|
| The secondary names its key with its token, with no proof | only the owner's yes gives the token, and every computer checks the key before it sends anything |
| No address in the list of successors | it would seldom be right; discovery or a typed address finds the new primary |
| The revision is a clock in milliseconds that only grows | a backup brought back cannot put a stale list in place of a newer one |
| Both old tokens as the proof, sent and not hashed | a hash would be a key that every secondary holds; the token is known only to the computer and the one it moves to |
| A `key` for the lost answer | the same answer only to the computer that moved, never to another who has its tokens |
| New tokens at the new primary | the old ones may still work at the old primary |
| The old primary's yes to step down | a stolen secondary cannot push the computers away from a primary that works |
| The earlier `since` wins between two new primaries | both decide alike with no exchange; the earlier one had longer to gather computers |
| Machines that have not moved wait with no limit, in sight | a computer that is seldom on need not pair again |
| A computer keeps the old primary's tokens aside for 30 days | for the loser of two new primaries, as long as the winner looks for it |
