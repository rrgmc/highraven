# How Antigravity behaves

What an adapter for Google Antigravity can rely on. Seen in December 2026 on Windows 11, with a hook on its events: the desktop app 2.40.0, and the command line (`agy`) 1.6.1 through `agy -p` and its ACP server, `agy acp`. Not seen: the IDE, the interactive terminal UI, macOS, Linux, scheduled tasks. What only the docs or the changelog say is marked so. What is marked (app) was seen in the desktop app alone, before our own hooks were there.

Reference: <https://antigravity.google/docs/hooks>

## Where hooks run

- `~/.gemini/config/hooks.json` holds them for the app and the command line. Each top-level key is a named group, so ours can be added and removed without touching others. `"enabled": false` in a group turns it off (docs).
- `PreToolUse` and `PostToolUse` have groups with a `matcher`. The other events are a plain list of commands. `timeout` is in seconds, 30 when it is left out.
- Whether a running app picks up a change is not known: it had been restarted before its first hook arrived.
- On Windows they run through `cmd.exe`, in `~/.gemini/config`. A path in double quotes works, also with spaces and `&` in it. Before 1.5.8 double quotes were broken there (changelog).
- The process above `cmd.exe` is `agy.exe`, or `language_server.exe` below `Antigravity.exe`. The app runs all of its conversations in that one process, so its end ends them all. `agy server` is one that all terminals share, and it outlives them.
- Every hook gets `conversationId`, `rootConversationId`, `transcriptPath`, `cwd`, `modelName` and `lastUserInput`. `ANTIGRAVITY_CONVERSATION_ID` is set as well, also for the commands that the agent runs. `rootConversationId` came with 1.5.22 and app 2.38.0 (changelog).

### What printing nothing does

What a hook prints is a decision, and `PreToolUse` can allow or deny a call with it. Ours prints nothing, and that decides nothing:

| `PreToolUse` prints (1.6.1, over ACP) | The tool |
|---|---|
| nothing, and exits with 0 | goes on as without a hook: the approval came 0.1 s later, and a file was read without one |
| `{}` | the same |
| `{"decision":"allow"}` | the same: it does not take the place of my approval |

So the hook needs no answer for this agent. **Older versions could not be tried.** Before 1.5.30 and app 2.41.1 an answer without a decision, such as `{}`, denied the call, and before 1.5.25 an answer that is not valid JSON blocked it (changelog). Whether an empty one counted as either is not known. If every tool is refused once our hooks are in, update Antigravity.

### Events used

| Hook | Event |
|---|---|
| `SessionStart` | `session.start` |
| `PreInvocation` with `invocationNum` 0 | `turn.start`; `tool.end` when it goes on by itself |
| `PreInvocation` with 1 and more | `tool.end` |
| `PreToolUse` | `tool.start`; for `ask_question`, `input.required` |
| `PostToolUse` | `tool.end` |
| `Stop` | `turn.end`, with `background` when `fullyIdle` is false; `turn.error` for `ERROR` and for a limit |
| the first `PreInvocation` of a subagent, its `Stop` | `subagent.start`, `subagent.end` |
| none | a turn that was broken off, from the [transcript](#the-transcript) |
| none | `session.end`, from [the process](watcher.md#when-the-process-ends) or [the archive](#the-archive) |

- A question ends with the `PostToolUse` of `ask_question`. A plan to review is a question too, and the session waits on it from its `Stop` on.
- A reply that closes with a question makes the `turn.end` a [guess](watcher.md#a-turns-end) that it waits for me. With `fullyIdle` false it [can wait](protocol.md#questions-that-can-wait).
- `terminationReason`: `NO_TOOL_CALL` is `end_turn`, `USER_CANCELED` is `cancelled`. `MAX_INVOCATIONS` and `MAX_FORCED_INVOCATIONS` are a [failure](protocol.md#why-a-turn-failed) with the reason `max_steps`, and `MAX_TOKEN_BUDGET_EXCEEDED` one with `max_tokens`, as the work is not done. Only the first was seen.

## What happens, and what the hooks say

| What happens | Hooks |
|---|---|
| First prompt | `SessionStart`, then `PreInvocation` with `invocationNum` 0 |
| Next prompt, or a resumed conversation | `PreInvocation` with `invocationNum` 0, and no `SessionStart` |
| Each further call of the model | `PreInvocation` with 1, 2, … |
| A tool | `PreToolUse`, `PostToolUse` |
| Waiting on an approval | `PreToolUse`, then nothing until the answer |
| Approval denied (app) | no `PostToolUse`; `PostInvocation` follows, the turn goes on and ends with `Stop` |
| Approval denied, over ACP | nothing: the turn is over, without a `Stop` |
| A question | `PreToolUse` for `ask_question`, with the question and its options; `PostToolUse` once answered |
| A plan to review | `PreToolUse` for `write_file` with `ArtifactMetadata.RequestFeedback` true, then an ordinary `Stop` |
| Turn done | `Stop`, `NO_TOOL_CALL`, `fullyIdle` true |
| Turn done, work goes on | `Stop` with `fullyIdle` false; when the work ends, `PreInvocation` with 0 and a second `Stop` |
| A timer (app) | its turn ends with `fullyIdle` false; when it runs out, `PreInvocation` with 0, as for any work that ends |
| A prompt into a turn that runs, or beside work in the background (app) | no hook of its own: the next `PreInvocation` |
| A server left running | `Stop` with `fullyIdle` true; its `PostToolUse` when it ends, after the turn |
| **Turn canceled** | **nothing**, also while a command runs (app: a `PostToolUse` with the error `context canceled`) |
| **App closed, or agent killed** | **nothing** |
| **Conversation archived** (app) | **nothing**, and its process goes on with the others |
| Subagent | a `conversationId` of its own, with its own `SessionStart` and `Stop`; `rootConversationId` is the parent's |

- **`PreInvocation` with 0 is not always a prompt:** finished background work wakes the agent the same way, with the old `lastUserInput`.
- **A prompt of mine is not always a `PreInvocation` with 0 and new words.** In a session of the app 2.43.1 on macOS, on 2026-12-25, three of ten prompts were not told so. Two were typed into a turn that ran, and one beside a command in the background. Their words came in `lastUserInput` with 0 only when work woke the agent, 4 to 9 minutes later. Which number and which words the call right after them had was not recorded. So [the transcript](#the-transcript) decides.
- **There is a hook `UserPromptSubmit`,** but only for a plugin in the format Agent Plugins 1.1.0, and only the app is said to take those ([documentation](https://antigravity.google/docs/build-plugins)). Not tried.
- **The parent can wake before the subagent's `Stop`:** the subagent reports to it with a tool, `send_message`, and then ends its own turn.
- **`continuationActive` is not background work.** It says that an earlier `Stop` hook made the agent go on (changelog).

## The list of tasks

The agent keeps a list of its work with the tool `update_steps`. Both `PreToolUse` and `PostToolUse` carry it in `toolCall.args`, whole every time (seen with `agy` 1.6.1): `{"steps": [{"title": "…", "status": "pending"}]}`, with `pending`, `in_progress`, `done` or `failed`.

- Measured on 2026-12-20, in 116 conversations: 53 used it or `update_focus`, with at most 9 steps of at most 62 characters. In 102 of 597 calls no step was in progress, and in a few there were several. Then the first one is shown.
- `update_focus` is one line on what it does now, `{"focus": "…"}`. It is not read.

## Skills

A skill is `skills/<name>/SKILL.md` in a config folder, with a `name` and a `description`, so ours are in `~/.gemini/config/skills` for the app and the command line. The agent sees only the two fields until the skill is used, and `/<name>` in the chat uses it (its built-in guide).

Tried on 2026-12-25 with `agy -p` 1.6.4 on macOS, with a skill in the project's own `.agents/skills`:

- **A typed skill is a prompt as any other:** `PreInvocation` with 0 has `/highraven-summary` in `lastUserInput`, as I typed it. No tool ran to read the skill. The reply was the report and nothing else.
- **The same words can be no new prompt:** when work in the background wakes the agent, `lastUserInput` is [still the last one](#what-happens-and-what-the-hooks-say). So a skill that ran beside such work gives no second report. If I type the same command again while that work still runs, [the transcript](#the-transcript) tells it from such a wake.
- **It has a tool `schedule`,** for timers and repeated runs in a session (changelog). We do not use it for our skills. [What the hooks say of a timer](#what-happens-and-what-the-hooks-say) was seen, of a repeated run not.
- Not seen: the app, the terminal UI, Windows, and whether a running agent finds a new skill.

## Instructions

It reads `AGENTS.md`, `GEMINI.md` and `.agents/rules/*.md` in the workspace folder and its parents up to the repository's root, and its documentation does not name `CLAUDE.md` ([documentation](https://antigravity.google/docs/rules.md)). So this repository's rules are in `AGENTS.md`, which `CLAUDE.md` imports.

- With `agy` 1.6.4 on macOS, `agy -p` in a git worktree knew the text of that worktree's `AGENTS.md` without opening it. Not seen: the desktop app.
- A file is cut off after 24,000 bytes, and all rules that are always on share 20,000 tokens (docs).

## Telling a wait from a slow tool

- File tools ended within about 0.1 s.
- `run_command` says in `WaitMsBeforeAsync` how long the agent waits for it (5 or 10 s seen). After that the command goes on in the background, and `PreInvocation` follows. So a command that is silent for clearly longer waits on me. We give it 5 s more.
- Which calls ask at all depends on the permission preset. Over ACP, the default mode asked before every command, and Auto ran a script, an overwrite and a deletion without asking. In the app, Request Review asked before a file was written outside the project. Turbo runs everything (its own description).

## The transcript

`transcriptPath` is JSONL, one line for each step, with its number in `step_index`, the same as `stepIdx` of the hooks.

- A canceled reply has the status `CANCELED`, and so has the step of a command that was running. This is the only trace of a canceled turn outside the app's own database.
- A denied call has the status `ERROR` and says that the user denied it. A tool that failed has that status too, but then the turn goes on.
- Each reply has `model`, `input_tokens`, `cache_read_tokens` and `output_tokens`. `input_tokens` leaves out the cache. There is no window size.
- **What I typed** is a step of the type `USER_INPUT` with the source `USER_EXPLICIT`, in `content` between `<USER_REQUEST>` and `</USER_REQUEST>`, with the time and more behind it. All 40 prompts on one Mac had that form, of the app and of `agy`. What the agent hears of its own work, its timers and its subagents is a `SYSTEM_MESSAGE`.
- The last reply is there too, in `content`. The `Stop` hook does not carry it.

## The plan's limits

`agy usage --json` answers them (`agy` 1.6.2, macOS 27.3, one account; the numbers here are invented):

```jsonc
{ "status": "SUCCESS", "conversation_id": "", "num_turns": 0, "response": "…", // the same as text
  "command": { "name": "usage", "data": { "groups": [
    { "name": "Gemini Models", "description": "…", "buckets": [
      { "id": "gemini-weekly", "window": "weekly", "remaining_fraction": 0.88, "reset_time": "2027-01-02T15:00:00Z" },
      { "id": "gemini-5h", "window": "5h", "remaining_fraction": 1, "reset_time": "2026-12-30T17:00:00Z" } ] },
    { "name": "Claude and GPT models", "buckets": [
      { "id": "3p-weekly", "window": "weekly", "remaining_fraction": 1 }, … ] } ] } } }
```

- It says what is **left**, not what is used.
- **The time means nothing while nothing is used:** it was missing for one group, and for the other it was exactly five hours after the call.
- It took 3 s, used no tokens, and left no conversation and no process behind.
- Not seen: an account that is not signed in, a limit that is used up, and Windows.

## Its own state

`conversation_summaries.db`, beside the transcripts' folder, has a `status` of running or idle for each conversation. It went idle within a second or two of a cancel, and its summary grows while an approval or a question is open. It is undocumented, and stays at running when the app is closed in the middle of a turn. So it is a last resort, not a source, and we do not read it.

### The archive

The app notes what I archive in `~/.gemini/antigravity/annotations/<conversationId>.pbtxt`, in protobuf's text format (seen with the app 2.43.1 on macOS; not documented). The watcher [ends the session](watcher.md#a-session-that-was-archived) by it:

```
title:"Fix it"  archived:true  archival_status_timestamp:{seconds:1798214652  nanos:225503000}  last_user_view_time:{seconds:1798214652  nanos:250000000}
```

- A conversation that was never archived has no `archived`, and may have no such file.
- `antigravity-cli` has the same folder with the same kind of file, but none that was archived was seen. `antigravity-ide` had no such folder.
- Not seen: what is written when an archive is taken back, what a new prompt in an archived conversation does to it, whether archiving stops a turn that runs, and Windows.

### The title

The same file has the title that the app shows, `title:"…"`, which it makes from the conversation. The watcher reads it when the model is called and at a turn's end, and sends a new one as a [custom title](protocol.md#the-event), which wins over the first prompt.

- The command line wrote one too, in both of its two files that were there.
- Not seen: how long after the first prompt it comes, whether a new name that I give the conversation goes there, and how a letter outside ASCII is written. The escapes of protobuf's text format are read.

### The status line

The terminal UI pipes its state as JSON to a command, set as `statusLine` in `~/.gemini/antigravity-cli/settings.json` ([documentation](https://antigravity.google/docs/cli/statusline.md)). Tried on 2026-12-25 with `agy` 1.6.4 on macOS. Ours is there to say when an approval is open: `highraven-hook --agent antigravity --status-line` ([what the watcher makes of it](watcher.md#an-approval-that-was-given)).

- **It says when an approval is open.** `tool_confirmation_pending` was `true` from the dialog on, with the `agent_state` `tool_use`, and gone when I approved, as the command began. It is left out when none is open.
- **It says what goes on after a turn:** `task_count` was 1 while a command ran on in the background and the `agent_state` was already `idle`. Both changed when the command ended. We do not use it: `Stop` says the same.
- `conversation_id` is the one that the hooks have, by the documentation, and is empty before the first prompt.
- It runs when the state changes, at most every 0.3 s, is ended after 5 s, and is turned off for the session after 30 failures in a row (docs).
- **In the mode `auto` nothing was asked:** it approved the command itself. `--mode accept-edits` asked.
- **There is one status line,** so one of the user's own stays and ours is not put in. With `stack_with_default` the built-in line stays above ours, which prints nothing.
- It is documented for the command line only, so the app keeps [the guess from silence](protocol.md#guessed-waits).
- **Its input has the account's email, the plan and folders.** The hook hands over the conversation's ID and whether an approval is open, and nothing else.
- Not seen: whether an empty line takes a row of the terminal, whether a running `agy` takes a change of its settings, whether a question or a subagent's approval sets `tool_confirmation_pending`, and Windows.
