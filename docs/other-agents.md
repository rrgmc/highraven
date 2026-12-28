# Other agents

Status: proposal, for [M10](milestones.md#m10-other-agents). How the sessions of OpenAI Codex, Gemini CLI, Google Antigravity, and Cursor with Grok Build show beside Claude's, with the same notifications. The [protocol](protocol.md) is neutral from the start, so each needs an adapter in the watcher and not a new collector.

The facts below come from the agents' docs, source and forums in December 2026, not from running them, except [Codex's](codex.md) and [Antigravity's](antigravity.md), which were seen on Windows. [A0](#steps) checks the others first.

## Goal and limits

- **Goal.** Any session of a supported agent, on any machine, shows with its state, and notifies when it needs me.
- **The hard part is "needs me".** Start, working, turn done and errors are easy for every agent. Waiting on an approval or an answer is not: only Claude and Codex announce both. Gemini CLI announces approvals only, Antigravity questions only, and Cursor neither.
- **Honesty, not harder guessing.** Each state says where it came from. A guess shows and notifies as a guess. What cannot be told is `unknown`, never `finished`.
- **Not in scope:** controlling sessions, reading the terminal's screen, cloud agents, and an OpenTelemetry receiver ([Decided against](#decided-against)).

## What the agents expose

All four have hooks shaped like Claude's: a command per event, JSON on stdin with a session ID and a transcript path, and a config file per user.

| | Codex CLI | Gemini CLI | Antigravity (app, IDE, CLI) | Cursor / Grok Build |
|---|---|---|---|---|
| Hook config | `~/.codex/hooks.json` (or `[hooks]` in `config.toml`) | `~/.gemini/settings.json` | `~/.gemini/config/hooks.json` (one file for every product) | `~/.cursor/hooks.json` (Agents Window); the `grok` TUI also reads `~/.claude/settings.json` |
| Session ID | `session_id` | `session_id` (changes on model fallback) | `conversationId`; a subagent's `rootConversationId` is its parent's | `conversation_id`; TUI `sessionId` (camelCase) |
| Waiting on approval | `PermissionRequest`, also when a model reviews it instead of me | `Notification` type `ToolPermission` | none: `PreToolUse`, then silence | none (TUI `Notification`, meaning undocumented) |
| Waiting on an answer | `request_user_input_async` tool through `PreToolUse` | `ask_user` tool through `BeforeTool` (unverified) | `ask_question` tool through `PreToolUse`; a plan to review through `write_file` | none (AskQuestion fires no hook) |
| Turn done | `Stop` (`last_assistant_message`); `Interrupt` when canceled | `AfterAgent` | `Stop` (`terminationReason`, `fullyIdle`); nothing when canceled | `stop` (`status`) |
| Error | per request only | `AfterTool` errors only | `Stop` reason `ERROR` | `stop` status `error`, `postToolUseFailure` |
| Session end | `SessionEnd` (1 s timeout); nothing when the app closes | `SessionEnd` (best effort) | none | `sessionEnd` (with reason) |
| Subagents | `SubagentStart`/`Stop` | none | their own `SessionStart` and `Stop`, told by `rootConversationId` | `subagentStart`/`Stop` |
| List of tasks | [`update_plan`](codex.md#the-list-of-tasks), off by default | `write_todos`, whole, also with `cancelled` and `blocked` (documented, not tried) | [`update_steps`](antigravity.md#the-list-of-tasks) | Cursor documents none; TUI `todo_write`, which changes single entries by ID (documented, not tried) |
| Tokens | rollout JSONL `token_count`, window size included | chats JSONL `tokens` (needs replay) | transcript JSONL, per reply, no window size | `stop` carries per-turn counts (undocumented, parent only) |
| Install catch | hooks must be trusted once in `/hooks` | `BeforeTool` reads stdout as a decision | runs under `cmd.exe` on Windows; `PreToolUse` reads stdout as a decision | Grok project hooks need `/hooks-trust` |

No existing tool watched several agents' sessions, started anywhere, across machines, from their hooks. The closest are hook notifiers with no collector (peon-ping, anotifier, CodeStatus) and terminal multiplexers that see only their own panes (herdr, agent-deck).

## Events

| Event | Codex | Gemini CLI | Antigravity | Cursor |
|---|---|---|---|---|
| `session.start` | `SessionStart` | `SessionStart` | `SessionStart` (not when resumed) | `sessionStart` |
| `turn.start` | `UserPromptSubmit` | `BeforeAgent` | `PreInvocation` with `invocationNum` 0, when it is a prompt | `beforeSubmitPrompt` |
| `input.required` | `PermissionRequest`, `PreToolUse` `request_user_input_async` | `Notification` `ToolPermission`, `ask_user` | `PreToolUse` `ask_question`; approvals by timer | none |
| `tool.start`, `tool.end` | `PreToolUse`, `PostToolUse` | `BeforeTool`, `AfterTool` | `PreToolUse`, `PostToolUse` | `preToolUse`, `postToolUse(Failure)` |
| `turn.end` | `Stop`, `Interrupt` | `AfterAgent` | `Stop`; a cancel from the transcript | `stop` |
| `turn.error` | `PostModelRequest` failed | `AfterTool` error | `Stop` `ERROR` | `stop` `error` |
| `subagent.start`, `subagent.end` | same as Claude | none | `SessionStart`, `Stop` of a conversation with another root | `subagentStart`, `subagentStop` |
| `context.compact` | `PreCompact` | `PreCompress` | none | `preCompact` |
| `session.end` | `SessionEnd` | `SessionEnd` | none (liveness, the archive) | `sessionEnd` |

- **Stop reasons.** Antigravity's `NO_TOOL_CALL` is `end_turn`, `USER_CANCELED` is `cancelled` (documented, but a cancel sent no `Stop`), `MAX_INVOCATIONS` is a `turn.error` with the reason `max_steps`. Cursor's `completed`, `aborted` and `error` map the same way.
- **Codex's reviews.** A `PermissionRequest` is no `input.required` when the transcript's last `turn_context` has `approvals_reviewer` `auto_review`.
- **Codex's questions** stay open after the tool's `PostToolUse` and even after `Stop`. The answer comes as a `UserPromptSubmit` that begins with `<send_user_message_question_reply>`, which ends the wait and is no new turn.
- **Repeats.** The collector drops a `turn.end` or `input.required` that is sent again with the same `turn_id` ([the rule](protocol.md#repeats)): Codex Desktop was reported to send old ones again, with new hook calls and so new event IDs. This was not seen.
- **`fullyIdle` false** on Antigravity's `Stop` is a `turn.end` with [`background`](protocol.md#background). When that work is over, the agent goes on by itself, which is a `tool.end`. `continuationActive` is something else: a `Stop` hook made the agent go on.
- **An offer to archive the session** is [`offers_archive`](protocol.md#fields-by-type) on `turn.end`, for any agent. The collector and the apps go by that field alone and name no agent. Only [Claude's app](claude-code.md#questions-at-the-end-of-a-turn) is known to make such an offer. For another one, only its adapter changes: it sets `AgentEvent::offersArchive` with the question of a tool, or `Event::offersArchive` when the turn's end says so. It goes by a mark of the agent's own, never by the words of a reply, and takes what it does not know for a question.
- **A canceled turn** of Antigravity sends nothing, so the session would stay `working`. While a turn is open and silent, the watcher [looks at the end of its transcript](watcher.md#turns-that-end-without-a-word): a last step with the status `CANCELED`, or the open call with the status `ERROR`, is a `turn.end` with `cancelled`.

The names of events, states and fields were chosen to line up with CESP, AG-UI, ACP, A2A and MCP Tasks where those have one.

## Where a state came from

Each state change stores its `origin` (`hook`, `protocol`, `timer`, `text`, `process` or `liveness`), whether it was `announced` or `inferred`, and the agent's own event ([protocol.md](protocol.md#how-it-is-known)). The details window can then explain a state:

> This is a guess: `PreToolUse` `run_command` at 14:02, and nothing after it for 20 s

A timer may infer a wait, or move a silent session to `unknown` or stale. It never makes one `finished` or `ended`: an end needs `session.end`, a dead process or an archive.

**An inferred wait** shows as "may need you", in a style of its own, and notifies only after 3 minutes (a setting, or off), as "May need input: …".

## Capabilities

Each adapter says what its agent can report, with the first event that it sees of a session, since it changes by version. What an agent does not say counts as reported in full, so there is one default and no list of agents ([protocol.md](protocol.md#capabilities)).

```jsonc
"capabilities": {
  "needs": { "approval": "announced", "question": "inferred" }, // announced | inferred | none
  "subagents": true, "session_end": true, "tokens": "per_turn",  // none | per_turn | totals
  "context_window": false, "background": false, "title": "first_prompt"
}
```

The UI uses it to say "no context window from Antigravity" instead of leaving a blank that looks like a fact.

## "Needs input", per agent

Every agent stops at the first rung it has:

| Rung | How | Example |
|---|---|---|
| 1 | a hook that announces the wait | Claude `PermissionRequest`, Gemini `ToolPermission`, Antigravity `ask_question`, Codex `request_user_input_async` |
| 2 | the vendor's protocol, as a side source | Antigravity's status line, Codex app-server `waitingOnApproval` |
| 3 | a hook before the tool and a timer, canceled by the next event | `PreToolUse` with no `PostToolUse` after 20 s |
| 4 | reading the last reply at the turn's end | "does this reply ask me something?" |
| 5 | plain `finished` | |

| Agent | Approval | Question |
|---|---|---|
| Claude Code | 1 | 1 |
| Codex | 1, unless a model reviews | 1, and 4 on `last_assistant_message` |
| Gemini CLI | 1 | 1 if `BeforeTool` fires for `ask_user`, else 4 |
| Antigravity | 2 in the command line, 3 in the app | 1 for `ask_question` and a plan to review, 4 on `Stop` `NO_TOOL_CALL`, else 5 |
| Cursor Agents Window | 5 | 5 |
| Grok TUI | 1 if its `Notification` means a wait, else 5 | 5 |

- **Rung 3** runs in the collector, for agents whose capability says so: `tool.start` arms the timer, and any later event disarms it. Antigravity makes it dependable: a command says how long the agent waits for it (`WaitMsBeforeAsync`), and an event follows then even when it still runs. So the event says when to start worrying, and 20 s is only the default.
- **Rung 4** starts with the free rule for a closing "?" ([claude-code.md](claude-code.md#questions-at-the-end-of-a-turn)). Where a summary is written for that turn anyway, the same call can also answer it.

## The watcher

- **One adapter per agent** behind one interface: turn a hook call into neutral events, say the capabilities, read the token use, and install, remove and check the hooks. An agent's quirks live in its adapter and its part of the session cache.
- **The agent is named on the command line** (`--agent codex`), written by the installer. Claude's and Gemini's inputs look alike, and Gemini even sets `CLAUDE_PROJECT_DIR`. One check stays: a hook installed for Claude that gets camelCase `hookEventName` is Grok reading Claude's settings, and is reported as `grok`.
- **The hook's rules matter more here.** Gemini and Antigravity read stdout as a decision, and Codex gives `SessionEnd` 1 s. Our hook writes nothing, and with Antigravity 1.6.1 [that decides nothing](antigravity.md#what-printing-nothing-does): the tool goes on, and so does my approval. Versions before 2.41.1 of its app could not be tried.
- **Install** also prints what no installer can do, such as trusting the hooks in Codex's `/hooks`. Codex skips an untrusted hook in silence, so `status` asks `codex app-server` (`hooks/list`) and says when that step is missing.
- **Tools** are mapped to `shell`, `edit` and `read`, so that repositories, pull request links and CI waits work for all.
- **Liveness.** The hook sends the processes above it, the adapter picks the agent's, and the watcher, which stays running, watches it and sends `session.end` with `process_exit` ([how](watcher.md#when-the-process-ends)). Beside [the archive](watcher.md#a-session-that-was-archived) this is the only end Antigravity has, and it also ends crashed sessions of every agent. Antigravity's app runs all of its conversations in one process, so a conversation that is merely left open has no end. Codex in a terminal runs its sessions in a shared background process that outlives them, so there the end is `SessionEnd`; its app sends none when it closes, so there the process is.
- **Accounts** come from the config folder where an agent lets it move (Codex's `CODEX_HOME`), else the machine's default.
- **Summaries** run `claude -p` under the machine's default Claude account, with what the adapter can give. A machine without Claude writes none.

## Steps

Codex comes first, since it announces nearly everything and so shapes the adapters' interface. Antigravity is next, because it has been seen running; Gemini CLI has not.

- [ ] **A0 Checks.** Install each agent on a test machine with a hook that logs every event. Codex: mostly [done](codex.md); left are turns in the terminal UI, the IDE extension, macOS, and a real usage limit in the middle of a turn. Gemini CLI: `BeforeTool` for `ask_user`, `AfterAgent` on cancel and on errors, hooks inside subagents. Antigravity: mostly [done](antigravity.md); left are scheduled tasks, the IDE, the terminal UI and macOS. Grok: what `Notification` carries, and which Claude hooks fire. Cursor: whether `stop` has token counts. Each finding moves a cell in the tables above, before any adapter is written.
- [x] **A1 Agents in the UI.** The source and confidence of a state, `unknown`, capabilities, and the agent's icon. The agent as a filter and a level of grouping is built.

  **As built** (checked on Windows 11 and in a Debian 13 container, with invented events only):
  - The collector's side of rung 3 and of the repeats came with it: [guessed waits](protocol.md#guessed-waits) and [repeats](protocol.md#repeats). Each subagent has a timer of its own.
  - The field is `origin`, since `source` already says how a session was opened. An adapter fills `origin`, `confidence`, `capabilities`, `tool.start` with `tool`, `worry_after_ms` and `turn_id`.
  - A guess notifies by default, after 3 minutes; `may_need_input` in the collector's `notify` turns it off.
  - Work in the background that is neither a subagent nor a wait on CI got its field with A4.
- [x] **A2 Liveness.** The end of a session whose process is gone, for Claude Code and Codex.

  **As built** (checked on Windows 11, in a Debian 13 container and on macOS 27.3, with a stand-in for the agent):
  - The hook sends what is above it and knows no agent, so a new one needs no new hook. Which process counts is [the adapter's](watcher.md#when-the-process-ends): for Antigravity (A4) it is `agy` or `language_server`, above `cmd.exe`.
  - An end that the watcher did not see happen says so: it has the time when it was noticed, and when the session was last heard of.
  - An end by the process has no `confidence`. In the details it reads "Its process ended", or "Its process was gone by then. It was last heard of at 14:02".
  - Seen with the real Codex 0.179.0 on Windows and a stand-in for the model: `codex exec` and `codex --no-daemon` killed, with the watcher running and stopped, and [terminal sessions in the shared process](codex.md#processes), which are left alone. Not seen: a real session of Claude Code that is killed, and Codex's app closing.
- [x] **A3 The adapters' interface, and Codex.** Built together, so that a second agent shows where the line runs. Codex is the closest to Claude: hooks for everything, tokens with the window, `turn_id`. Its own parts are the trust step, reviews by a model, and answers that look like prompts. As built:
  - The interface is [`Agent`](watcher.md#the-agents). Installing, transcripts, tools, worktrees and config folders are behind it.
  - An open question is kept by [the watcher](watcher.md#what-still-waits), and so is an approval while other calls end, so the collector needs nothing for them. Another prompt ends both.
  - `tool.start` is not sent for Codex: a hook before every tool would hold the session up, and its approvals are announced.
  - Seen with sessions of Codex 0.179.0 and a stand-in for the model. Sessions with OpenAI's models, and a question over `request_user_input_async`, are still to be seen with these hooks.
  - It sends `origin`, `confidence`, `turn_id`, and the capabilities: everything but work that goes on after a turn. That its app sends no end of a session when it closes is not among them, as its command line does: there [the process is the end](watcher.md#when-the-process-ends).
  - After a declined approval, a second one for the same tool with nothing in between counts as a repeat, and does not notify again.
- [x] **A4 Antigravity.** Hooks, the approval timer, `fullyIdle`, canceled turns from the transcript.

  **As built** (seen with real sessions of `agy` 1.6.1 over ACP on Windows 11):
  - Our hook stays silent for this agent too: printing nothing [lets the tool go on](antigravity.md#what-printing-nothing-does), and my approval still comes.
  - `turn.end` has a new field, [`background`](protocol.md#background), for work that has no events of its own.
  - A `tool.start` [waits 1 s in the watcher](watcher.md#a-tool-that-is-about-to-run), so quick tools send none. A command's `WaitMsBeforeAsync` and 5 s more is the time for which its silence means nothing.
  - Canceled turns and approvals declined over ACP are [found in the transcript](watcher.md#turns-that-end-without-a-word), 3 to 10 s later.
  - A plan to review shows as a question, "Please review implementation_plan.md".
  - The hooks are a group of their own in `hooks.json`, so there is one set for the app and the command line.
  - Not seen: the desktop app, the IDE, the terminal UI and `agy server` with these hooks, macOS, Linux, and versions that refuse a tool when a hook gives no decision.
- [ ] **A5 Gemini CLI.** Hooks, `ask_user`, tokens, and the session ID that changes on fallback (linked by `transcript_path`).
- [ ] **A6 Cursor and Grok.**
- [x] **A7 Questions from the reply.** Rung 4 for Codex and Antigravity, with the rule for a closing "?".

  **As built:**
  - The question goes out with the `turn.end`, as [a guess](watcher.md#a-turns-end): it shows as "may need you", and notifies after 3 minutes. One that the agent asks itself wins, and is certain.
  - Claude Code's was certain at first, and is a guess since 2026-12-25, as for the others.
  - A summary that is written for the turn does not answer it yet.
  - Seen with real sessions of `agy` 1.6.1. For Codex with invented events only.

## Later

- **Codex's app-server** as a side source, only if approvals slip through. It sees only sessions on its shared daemon, and may change without notice.
- **Starting a session over ACP.** Sessions started that way report every wait exactly. It is a feature of its own. [running-sessions.md](running-sessions.md) has the research on it.

## Decided against

- **Reading the terminal's screen.** It needs to own the terminal, and breaks when an agent's interface changes.
- **An OpenTelemetry receiver, for now.** Spans arrive when work ends, and no agent emits a "waiting" event.
- **ACP, A2A or AG-UI as the format.** No agent emits them about sessions I start myself. Their names are borrowed instead.
- **Guessing the agent from its input** as the main way to tell.
- **Cloud agents.** They need each vendor's API and an account token on the collector.

## Open questions

- The timer's length per agent. Whether inferred waits should notify by default at all: they do for now, and use will show.
- Whether summaries of another vendor's sessions should use Claude's allowance.
