# How Antigravity behaves

What an adapter for Google Antigravity can rely on. Seen in December 2026 on Windows 11, by logging every hook: the desktop app 2.40.0, and the command line (`agy`) 1.6.1 through `agy -p` and its ACP server, `agy acp`. Not seen: the IDE, the interactive terminal UI, macOS, scheduled tasks. What only the docs or the changelog say is marked so.

Reference: <https://antigravity.google/docs/hooks>

## Where hooks run

- `~/.gemini/config/hooks.json` holds them for the app and the command line. Each top-level key is a named group, so ours can be added and removed without touching others.
- Whether a running app picks up a change is not known: it had been restarted before its first hook arrived.
- On Windows they run through `cmd.exe`, in `~/.gemini/config`. The process above `cmd.exe` is `agy.exe`, or `language_server.exe` below `Antigravity.exe`. The app runs all of its conversations in that one process, so its end ends them all.
- Every hook gets `conversationId`, `rootConversationId`, `transcriptPath`, `cwd`, `modelName` and `lastUserInput`. `ANTIGRAVITY_CONVERSATION_ID` is set as well.

**What a hook prints is a decision.** `PreToolUse` may answer `{"decision":"allow"}`, which leaves the normal permission checks in place (docs; seen: the approval still came). Before app 2.41.1 an answer without a decision, such as `{}`, denied the call (changelog). What printing nothing does there was not tried.

## What happens, and what the hooks say

| What happens | Hooks |
|---|---|
| First prompt | `SessionStart`, then `PreInvocation` with `invocationNum` 0 |
| Next prompt, or a resumed conversation | `PreInvocation` with `invocationNum` 0, and no `SessionStart` |
| Each further call of the model | `PreInvocation` with 1, 2, … |
| A tool | `PreToolUse`, `PostToolUse` |
| Waiting on an approval | `PreToolUse`, then nothing until the answer |
| Approval denied, in the app | no `PostToolUse`; `PostInvocation` follows, the turn goes on and ends with `Stop` |
| Approval denied, over ACP | nothing: the turn is over, without a `Stop` |
| A question | `PreToolUse` for `ask_question`, with the question and its options; `PostToolUse` once answered |
| A plan to review | `PreToolUse` for `write_file` with `ArtifactMetadata.RequestFeedback` true, then an ordinary `Stop` |
| Turn done | `Stop`, `NO_TOOL_CALL`, `fullyIdle` true |
| Turn done, work goes on | `Stop` with `fullyIdle` false; when the work ends, `PreInvocation` with 0 and a second `Stop` |
| **Turn cancelled** | **nothing**, or a `PostToolUse` with the error `context canceled` when a command was running |
| **App closed, or agent killed** | **nothing** |
| Subagent | a `conversationId` of its own, with its own `SessionStart` and `Stop`; `rootConversationId` is the parent's |

- **`PreInvocation` with 0 is not always a prompt:** finished background work wakes the agent the same way, with the old `lastUserInput`.
- **`continuationActive` is not background work.** It says that an earlier `Stop` hook made the agent go on (changelog).

## Telling a wait from a slow tool

- File tools ended within about 0.1 s.
- `run_command` says in `WaitMsBeforeAsync` how long the agent waits for it (5 or 10 s seen). After that the command goes on in the background, and `PostInvocation` follows. So a command that is silent for clearly longer waits on me.
- Which calls ask at all depends on the permission preset. Over ACP, the default mode asked before every command, and Auto ran a script, an overwrite and a deletion without asking. In the app, Request Review asked before a file was written outside the project. Turbo runs everything (its own description).

## The transcript

`transcriptPath` is JSONL, one line for each finished step.

- A cancelled reply has the status `CANCELED`. This is the only trace of a cancelled turn outside the app's own database.
- A denied call has the status `ERROR` and says that the user denied it.
- Each reply has `model`, `input_tokens`, `cache_read_tokens` and `output_tokens`. `input_tokens` leaves out the cache. There is no window size.
- The last reply is there too. The `Stop` hook does not carry it.

## Its own state

`conversation_summaries.db`, beside the transcripts' folder, has a `status` of running or idle for each conversation. It went idle within a second or two of a cancel, and its summary grows while an approval or a question is open. It is undocumented, and stays at running when the app is closed in the middle of a turn. So it is a last resort, not a source.

The terminal UI also gives a custom status line `tool_confirmation_pending` (changelog, not tried).
