# How Codex behaves

What an adapter for OpenAI Codex can rely on. Seen in December 2026 on Windows 11, with a hook on its events: the command line 0.179.0 through `codex app-server` and `codex exec`, and the desktop app 26.1215. Of the terminal UI only the first turn of a session was seen (stand-in). Not seen: the IDE extension, macOS. What only the docs say is marked so. What is marked (stand-in) was seen on 0.179.0 with an invented model on the same computer in the place of OpenAI's, so Codex's own part is real and the model's answers are not.

Reference: <https://learn.chatgpt.com/codex/hooks.md>

## Where hooks run

- `hooks.json` in `CODEX_HOME` (`~/.codex`) holds them for the command line and the app. Its shape is Claude's: an event, a list of groups, a list of commands.
- The running app picked up new hooks without a restart.
- On Windows they run through `powershell.exe`, in the session's folder. A path in quotes is only a text there, so ours are written `& 'C:\my folder\highraven-hook.exe' --agent codex`, with a single quote doubled. That works with spaces and quotes in the path, and prompts in other alphabets arrive whole.
- A hook gets no variable that names the session. It has `CODEX_HOME` when Codex was started with it. Commands that Codex's shell tool runs have `CODEX_SESSION_ID`, `CODEX_HOME` and more.
- Printing nothing and exiting with 0 changes nothing.
- A hook holds the session up. Each step with one took about a quarter of a second, with a hook that itself needs under 0.1 s.
- **`async` is not worth it** (stand-in). Such hooks start in no fixed order: one of a request to the model came before the prompt's. At most 8 run at a time, and the ninth waited 2 s. At the end of `codex exec` those still running are lost, and of a whole short session only `SessionEnd` arrived. We use it for `PostModelRequest` alone, where only a failure counts.
- `matcher` works on the tools' hooks. On `PostModelRequest` it does not pick the `status`.

**Each hook must be trusted once,** in `/hooks` on the command line or under Settings > Hooks in the app (docs). Trust belongs to the hook's exact definition, so a changed command must be trusted again (docs). An untrusted hook is skipped, and over the app server nothing warned about it. `hooks/list` of `codex app-server` gives a `trustStatus` for each (`untrusted`, `trusted`, `modified`, `managed`), so `status` can tell. It answers in 0.1 s, or 0.7 s at first. Its input must stay open until then: it leaves at the end of it, answered or not.

### Events used

| Hook | Event |
|---|---|
| `SessionStart` | `session.start` |
| `UserPromptSubmit` | `turn.start`; the answer to a question is a `tool.end` |
| `PermissionRequest` | `input.required`, unless a model reviews |
| `PreToolUse`, only for `^request_user_input` | `input.required` |
| `PostToolUse` | `tool.end`, except of `request_user_input_async` |
| `PostModelRequest`, `async` | `turn.error` when it failed and the transcript says that the turn ended so |
| `Stop`, `Interrupt` | `turn.end`, with `end_turn` or `cancelled`. A reply that closes with a question makes it a [guess](watcher.md#a-turns-end) that it waits for me |
| `SubagentStart`, `SubagentStop` | `subagent.start`, `subagent.end` |
| `PreCompact` | `context.compact` |
| `SessionEnd` | `session.end`, spooled first |

There is no hook before the other tools, since each would hold the session up and say nothing new.

## What happens, and what the hooks say

Every hook has `session_id`, `transcript_path`, `cwd` and `model`, and all but `SessionStart` and `SessionEnd` a `turn_id`.

| What happens | Hooks |
|---|---|
| First prompt | `SessionStart` with `source` `startup`, then `UserPromptSubmit` with the `prompt` |
| A resumed session | `SessionStart` with `resume`, at its first prompt; a forked one has `fork` (stand-in) |
| A tool | `PreToolUse`, `PostToolUse`; a command is `Bash`, in PowerShell too, and its output a plain text. `apply_patch` has the whole patch in `command`. An MCP tool is `mcp__<server>__<tool>` |
| Waiting on an approval | `PermissionRequest`, just before the question shows |
| Approval given | nothing until the next call of the model or the command's end |
| Several calls in one reply | they run at once, and more than one can wait on an approval (stand-in) |
| Approval declined | no `PostToolUse`; the turn goes on and ends with `Stop` |
| Turn cancelled, also from an approval | `Interrupt` |
| Turn done | `Stop` with `last_assistant_message` |
| A question | `PreToolUse` and at once `PostToolUse` for `request_user_input_async`, with the question and its options |
| A question in plan mode | `PreToolUse` for `request_user_input`, and `PostToolUse` only with the answer (stand-in) |
| A request to the model fails | `PostModelRequest` with `status` `failed`, for each try that is not repeated in silence, and no `Stop` (stand-in) |
| Compaction | `PreCompact` and `PostCompact` with `trigger`; no prompt and no `Stop` (stand-in, by hand) |
| Subagent | `SubagentStart`, `SubagentStop` with `agent_id`; `session_id` is the parent's. Its first prompt is a `UserPromptSubmit` with an `agent_id`, and the parent's `Stop` can come first (stand-in) |
| Session closed | `SessionEnd`, also for a terminal session that never had a prompt and so no `SessionStart` |
| **App closed, or process killed** | **nothing**, not for a running turn and not for an idle session |

- **An approval is not always mine.** With automatic review ("Approve for me" in the app), `PermissionRequest` comes just the same, and a model answers it seconds later. The hook does not say so. The transcript does: the last `turn_context` has `approvals_reviewer`, which is `auto_review` or `user`.
- **An approval does not say which call it is about.** It has no `tool_use_id`, only the same `tool_name` and `command` as the call. The transcript gets the calls' outputs, and then a `token_count`, once all calls of that reply are over, declined ones too (stand-in).
- **A question does not stop the turn.** The tool returns at once, so its `PostToolUse` is no answer. In the app the agent then waited with a tool of its own, and over the app server the turn ended with the question still open. So the session is `needs_input`, but the question [can wait](protocol.md#questions-that-can-wait): it notifies after a minute, or 5 seconds once the turn has ended with it.
- **The answer is a `UserPromptSubmit`** that begins with `<send_user_message_question_reply>`. In the app it had the `turn_id` of the running turn. It is neither a new turn nor a title.
- **A failed request does not say whether the turn is over.** The transcript does: `task_complete` with the `turn_id` and an `error`, such as `usage_limit_exceeded` (stand-in). That one is shown as a usage limit, without the time when it is over. `codex exec` ends the session right after it, so there the error is often not seen.
- Codex's own worktrees are in `worktrees/<id>/<project>` of `CODEX_HOME` (stand-in).
- `permission_mode` was `default` everywhere, in plan mode too.

## The list of tasks

The tool is `update_plan`. Its `PostToolUse` has the whole list in `tool_input` every time (0.179.0, stand-in): `{"explanation": "…", "plan": [{"step": "…", "status": "pending"}]}`, with `pending`, `in_progress` or `completed`, and `explanation` only sometimes.

**It is off by default since 0.152.0** (changelog), so most sessions have no list. **Coding Agents** in the collector's settings turns it on, and `install --agent codex --task-list`. It is this in `config.toml`, and does not count in plan mode, where Codex refuses the tool:

```toml
[tools.update_plan]
enabled = true
```

The watcher leaves the file to Codex, over `codex app-server` (0.179.0, Windows, `src/watcher/CodexServer`):

- `config/value/write` with the `keyPath` `tools.update_plan.enabled` changes only that. Comments and all else stay, except that an inline `tools = {…}` becomes a section. A file that is not valid TOML is refused and left alone.
- `config/read` leaves the setting out of its merged `config`. With `includeLayers` it is in `layers`, the strongest first.
- Either one puts Codex's databases into a folder that it has not used yet.

## Skills

A skill is `skills/<name>/SKILL.md` in `CODEX_HOME`, so ours are beside the hooks. The docs name only `~/.agents/skills` for a user's own, which all accounts share. Codex's own skill installer writes to `CODEX_HOME/skills` too.

Tried on 2026-12-25 with 0.179.0 on macOS. The hooks were seen with the stand-in, and the replies with OpenAI's model and no hooks:

- **It is typed as `$<name>`,** or picked from the list that `$` opens. The terminal refuses `/<name>` as an unknown command, and no hook says so.
- **`UserPromptSubmit` has the text as typed,** and Codex gives the model the skill's text by itself, so no tool runs to read it. The reply was the report and nothing else.
- `codex exec '/<name>'` goes to the model as any text. It then found the skill by its name and read the file with a command.
- **Over the app server** a client can send the text `$<name>`, a link `[$<name>](<path>/SKILL.md)`, or the skill as an input of its own. The desktop app's code reads such links in prompts. With only such an input, `prompt` is empty, so we cannot know it.
- **Typed into a running turn,** it comes with that turn's `turn_id`, and Codex does not add the skill's text. In the terminal, Enter does that, and Tab has it wait for a turn of its own.
- **An old prompt did not come again** after a resume, a fork, a compaction or a failed request.
- **With a goal, turn follows turn with a `Stop` each and no `UserPromptSubmit`.** Each has a `turn_id` of its own.
- A `Stop` hook that has the turn go on makes a second `Stop` with the same `turn_id` and `stop_hook_active` true.
- **The desktop app can run a prompt in a chat at an interval** (docs), and the command line cannot. By the app's code such a prompt is wrapped in `<heartbeat>`. We do not use it.
- Not seen: the desktop app, the IDE extension, Windows.

## Processes

- A session in the app runs in a `codex.exe` below `ChatGPT.exe`, one for all of them.
- **A session in the terminal runs in a shared background process,** `codex app-server --managed-daemon`. It stays after the terminal closes. So the process above the hook says nothing about the terminal's session.
- That process is a `codex.exe` in `packages/app-server-daemon/releases/<version>` of `CODEX_HOME`. Beside it runs `codex app-server daemon pid-update-loop`. **The first terminal's `codex` starts both,** so it is above the hooks of every terminal's session until it ends (0.179.0, Windows, stand-in).
- **When the terminal's `codex` is killed, the turn goes on** in the shared process, and no hook says anything in the 12 s after it. When the shared process is killed, nothing does either (stand-in). Such a session stays `working`, until it looks stuck.
- **`codex --no-daemon`, and `codex exec`, run in a `codex.exe` of their own,** right below what started them. So does a terminal session with `--dangerously-bypass-hook-trust` (stand-in). Their end is the session's: killed ones ended in the watcher with `process_exit`, at the moment of the kill, and those killed while the watcher was stopped ended when it started again.
- Above each hook is the `powershell.exe` that Codex starts for it, and then that `codex.exe`.
- To try the shared process, `CODEX_HOME` must be short: its socket is in there, and at about 108 characters the process does not start.

## Tokens

- The transcript has a `token_count` after each reply: the total, the last reply and `model_context_window`. `PostModelRequest` gives the use of one request, without the window.
- `input_tokens` **includes** the cached ones, which Claude's does not: take `cached_input_tokens` off.
- **Count the differences of the total** (`total_token_usage`), since the same `token_count` can come twice. The file of a forked session begins with the total of the other one. After a compaction the last reply's counts are 0, with only `total_tokens`, a guess at what is left (all stand-in).
- A subagent has a transcript of its own, in `agent_transcript_path`.
- **The plan's limits** are beside the counts, in `rate_limits`: `primary` and `secondary`, each with `used_percent`, `window_minutes` and `resets_at` (seconds since 1970), and `plan_type`. Seen once, on a free plan: one window of 43,200 minutes (30 days), and `secondary` was null. [The app server](#the-app-server) gives the same without a session.
- The transcript also has `task_complete` and `turn_aborted`. After the app was closed in the middle of a turn it has neither.

## The app server

`codex app-server` gives each session a status, with `waitingOnApproval` while an approval is open. It matched the hooks, and is not needed for them.

**The plan's limits** come from its method `account/rateLimits/read` (0.179.0, macOS 27.3, signed in with ChatGPT on a free plan; the numbers here are invented):

```jsonc
{ "rateLimits": { … },              // one of those below, for older clients
  "rateLimitsByLimitId": { "codex": {
    "limitId": "codex", "limitName": null, "planType": "free",
    "primary": { "usedPercent": 12, "windowDurationMins": 43200, "resetsAt": 1798900000 },
    "secondary": null, … } },
  "accountId": "…", … }
```

- It took 1.4 s with the start of the program, needs no session and starts none, and costs no tokens. No folder `sessions` was there before or after.
- So it works where the transcripts have nothing: that computer had no session file of Codex at all.
- By the schema that the program writes (`codex app-server generate-json-schema`), `resetsAt`, `windowDurationMins`, `limitName`, `primary` and `secondary` can be null, and `rateLimitsByLimitId` can hold several.
- Not seen: a paid plan with a 5-hour and a weekly limit, an API key, and what it answers when nobody is signed in.
