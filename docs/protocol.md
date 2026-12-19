# Events, states and API

What Reporter sends, what the collector makes of it, and how the UI reads it. Field and route names are proposed until M2 builds them.

## Principles

1. **Translate at the edge.** Reporter turns each agent's hook into neutral events. The collector's rules know neutral events only, never an agent's own event names.
2. **Newer only.** Every event has the time it happened. A late event, from a queue, never rolls back what a newer one set.
3. **Once only.** Every event has an ID, and a collector ignores one it already has.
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
  "machine": "laptop",                 // from Reporter's config, not the host name
  "account": "work",
  "session_id": "…",                   // the agent's own ID
  "subagent_id": "…",                  // events from inside a subagent
  "turn_id": "…",                      // when the agent has one
  "time": "2026-12-18T10:30:00Z",
  "cwd": "…", "project": "example/shop", "title": "…", "title_source": "custom",
  // more fields, by type: below
  "claude": { "remote_control": true } // an agent's own data, under its name
}
```

- **The session's key** is the pair (agent, the agent's own session ID), written `claude:<id>` in the API, which treats it as opaque. The machine and the account are attributes for grouping, not part of the key.
- **The title** is the custom one when the session has it (`title_source` `custom`), else the first line of its first prompt (`prompt`), at most 80 characters. A custom title always wins; a prompt title is used only while the session has none.

One hook call can make two events, such as a turn's end and the summary taken from its reply. Their IDs come from the hook's ID and a fixed suffix, so a retry makes the same ones.

### Event types

| Event | Meaning | Claude Code |
|---|---|---|
| `session.start` | a session opened or resumed; `source` says how | `SessionStart` |
| `turn.start` | I sent a prompt | `UserPromptSubmit` |
| `input.required` | the session is blocked on me; carries `needs` | `PermissionRequest`, some `Notification` types |
| `tool.end` | a tool finished; the heartbeat of a working session | `PostToolUse` |
| `turn.end` | the turn ended; carries `stop_reason`, and `needs` when it ended by asking me something | `Stop` |
| `turn.idle` | the turn ended a while ago and I have not typed since: a reminder, not a new state | `Notification` `idle_prompt` |
| `turn.error` | the turn ended with an error | `StopFailure` |
| `subagent.start`, `subagent.end` | a subagent started, finished | `SubagentStart`, `SubagentStop` |
| `context.compact` | the context was compacted | `PreCompact` |
| `session.end` | the session closed; `reason` says why | `SessionEnd` |
| `summary` | a one-line summary | Reporter |
| `pr.link` | pull requests linked by hand | Reporter |

The other agents' events are in [other-agents.md](other-agents.md#events). `tool.start` exists in the protocol for them, and is sent only where a rule needs it.

### Fields by type

| Field | On | What |
|---|---|---|
| `stop_reason` | `turn.end` | `end_turn`, `cancelled`, `max_tokens`, `max_turn_requests`, `refusal` or `error` (the Agent Client Protocol's names, plus `error`) |
| `needs` | `input.required`, `turn.end` | `reason` (`approval`, `question`, `confirmation`, `auth`, `other`; an agent's own are prefixed, such as `claude:elicitation`), `message` (the question), `tool`, `subagent_id` |
| `tool` | `tool.end` | the tool's name |
| `repos` | any but `session.end` | the repositories the session works in ([reporter.md](reporter.md#repositories)): `[{"dir", "repo", "branch", "head_sha", "touched_at"}]`, at most 10 |
| `pr_urls` | `tool.end`, `pr.link` | pull or merge request URLs, at most 5 |
| `wait_pr` | `turn.end` | the CI wait the turn left armed: the pull request's URL, or `ci` when it is not known |
| `tokens` | `turn.end`, `subagent.end` | `model`, `context`, `window`, and the totals `input`, `cache_write`, `cache_read`, `output`, subagents included |
| `summary`, `summary_source` | `summary` | one line of at most 300 characters; `auto` or `manual` |

The question and the summary are cleaned the same way on both sides: runs of white space become one space, the ends are trimmed, and a longer line is cut to 300 characters, ending in "…". Reporter also cuts any absolute local path in them to its last part.

## States

| State | Meaning |
|---|---|
| `idle` | open, no turn yet |
| `working` | a turn is running |
| `needs_input` | blocked on me, with a reason, and the question when there is one |
| `ready` | the turn ended, my move |
| `background` | the turn ended, and work goes on: subagents, or a wait on CI |
| `error` | the turn failed |
| `ended` | the session closed |
| `unknown` | events arrive, but none says what the session is doing (other agents only) |

**Possibly stuck** and **stale** are not states. They are read from the clock ([collector.md](collector.md#clocks)), and the state stays what the session last reported.

### From event to state

| Event | State |
|---|---|
| `session.start` | `idle` |
| `turn.start`, `tool.end` | `working` |
| `input.required` | `needs_input` |
| `turn.end` | `needs_input` when it carries a question; else `background` when subagents run or CI is awaited; else `ready` |
| `turn.idle` | as a `turn.end` without a question, except for an open question, below |
| `turn.error` | `error` |
| `session.end` | `ended` |
| the others | no change by themselves |

Only an event newer than the one that set the state can change it.

### Questions

- `turn.idle` leaves a session that waits on a question as it is. It comes about a minute after the turn ended, and must not turn the wait into `ready`.
- An `input.required` with no message does not replace a wait that has one. Claude Code sends a plain permission notice a few seconds after the question's own event, about the same wait.
- Any other newer event that changes the state ends the question.

### Background

- The collector keeps each session's subagents: `subagent.start` opens one, `subagent.end` ends it.
- A `turn.end` or `turn.idle` with any open makes the session `background`, not `ready`.
- An event from inside a subagent (it carries `subagent_id`) after the turn has ended makes the session `background`, not `working`. While the turn runs, it is `working` as usual. It never clears an error, an end, or a question the turn ended with.
- A `subagent.start` in a `ready` or `idle` session makes it `background`.
- The last `subagent.end` makes a `background` session `ready`, unless it also waits on CI.
- A subagent whose end is lost is dropped when the session's next event comes after an hour without one from it (a setting), when the session ends, or when a new process starts (`session.start` with `startup` or `resume`).

Known limits: a background shell command has no event when it ends, so a session waiting only on one shows `ready`. A permission that a background subagent asks for after the turn ended leaves the session `working`, not `background`, once approved.

### Waiting on CI

A turn often ends while GitHub works: the session turned on auto-merge, joined a merge queue, or asked its app to watch the checks. Nothing runs locally, so no event comes when CI ends.

- A `turn.end` with `wait_pr` makes the session `background`, with CI as the reason. A question wins over the wait.
- The wait ends at the next `turn.start`, `turn.error` or `session.end`; when the [poller](collector.md#pull-requests-and-ci) sees the pull request merged, closed, or failing a check in a poll made since the wait began; or after 2 hours (a setting).
- When the wait ends without an event of the session's own, the collector logs an event of its own with the reason, so the feed can say why, and leaves the session's last activity alone. Reporters cannot send that event.
- A session in `background` only for CI is never possibly stuck. With subagents too, it can be.
- Only waits that the session armed itself are seen.

### What says nothing about the state

`summary` and `pr.link` leave the state, the clocks, the archive and the title alone. A summary replaces the stored one only when it is newer. For a session the collector has never seen, a summary makes a placeholder: kept, archived, with no clocks, until the session's first real event sets them and brings it back. Refusing it would lose the summary, since its first events may still be in a queue.

## API

HTTPS with JSON bodies. Every request carries the machine's token and the protocol version. `GET /healthz` needs neither.

| Request | What |
|---|---|
| `POST /events` | a batch of events, oldest first, applied in one transaction; answers which were refused, and why |
| `GET /sessions` | every session with all its fields, as a flat list: the UI groups it. Archived ones on request |
| `GET /sessions/{id}` | one session, for the details window |
| `GET /sessions/{id}/history` | its timeline, in pages |
| `PUT /sessions/{id}/archived`, `PUT /sessions/{id}/category` | archive or unarchive; set, clear or make Uncategorized |
| `GET`, `POST /categories`, `PATCH`, `DELETE /categories/{id}`, `PUT /categories/order` | my categories |
| `PUT /projects/{project}/category` | a project's default category; project names hold slashes |
| `GET /activity?before=…&filter=…` | the feed, in pages, filtered by the collector |
| `GET /hours?day=…` | a day's digests with each hour's working times |
| `GET /notices?since=…` | the notices of the last hour |
| `GET /stream` | the live stream |
| `POST /pair`, `GET`, `DELETE /machines/{id}` | [pairing](design.md#pairing-a-machine), the paired machines, and revoking one. `/pair` needs no token, and is refused unless pairing is open |

- **Batches in one transaction** also settle a small race: when a queue delivers the event that began a wait and the one that ended it, the notification tick never sees the session between the two.
- **A refused event is dropped by Reporter,** not queued again, so the collector refuses only what is malformed. Anything else is a failure to retry.

### The live stream

Server-sent events. Proposed content: `session` (one session as `GET /sessions` gives it), `categories`, `activity` (there is something new), `notice`, and `reset`, which tells the client to load everything again. The first event of every connection is a `reset`, so a client that reconnects catches up on whatever it missed.

To get right from the start:

- **A slow client never holds up the collector.** Each client has a small set of pending changes, and changes fold into it before it is served. Wait about 250 ms before writing, so a burst of events goes out as one.
- **Drop a client** that does not take a write within 10 s. It reconnects. Also limit how long sent data may stay unacknowledged to 30 s, or a client whose network vanished stays for minutes ([platforms.md](platforms.md#the-http-server)).
- **Send a comment line every 25 s,** so proxies keep a quiet stream open, and no write timeout on the server may cut the stream.
- **Shutting down ends every stream first,** or the server waits for clients that never leave.
- **Notices carry IDs.** A client that reconnects with `Last-Event-ID` gets the notices it missed, for at most the last hour. Without one, it starts at the newest. IDs are never used again, even after old notices are deleted.
