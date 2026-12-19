# How Codex behaves

What an adapter for OpenAI Codex can rely on. Seen in December 2026 on Windows 11, with a hook on 13 of its 14 events: the command line 0.179.0 through `codex app-server` and `codex exec`, and the desktop app 26.1215. Not seen: turns in the terminal UI, the IDE extension, macOS, compaction, an error or a usage limit in the middle of a turn. What only the docs say is marked so.

Reference: <https://learn.chatgpt.com/codex/hooks.md>

## Where hooks run

- `hooks.json` in `CODEX_HOME` (`~/.codex`) holds them for the command line and the app. Its shape is Claude's: an event, a list of groups, a list of commands.
- The running app picked up new hooks without a restart.
- On Windows they run through `powershell.exe`, in the session's folder. A hook gets no variable that names the session.
- Printing nothing and exiting with 0 changes nothing.
- A hook holds the session up. Each step with one took about a quarter of a second, with a hook that itself needs under 0.1 s. `async` avoids that, for at most 8 at a time and not for `SessionEnd` (docs; not tried).

**Each hook must be trusted once,** in `/hooks` on the command line or under Settings > Hooks in the app (docs). Trust belongs to the hook's exact definition, so a changed command must be trusted again (docs). An untrusted hook is skipped, and over the app server nothing warned about it. `hooks/list` of `codex app-server` gives a `trustStatus` for each, so `status` can tell.

## What happens, and what the hooks say

Every hook has `session_id`, `transcript_path`, `cwd` and `model`, and all but `SessionStart` and `SessionEnd` a `turn_id`.

| What happens | Hooks |
|---|---|
| First prompt | `SessionStart` with `source` `startup`, then `UserPromptSubmit` with the `prompt` |
| A resumed session | `SessionStart` with `resume`, at its first prompt |
| A tool | `PreToolUse`, `PostToolUse`; a command is `Bash`, in PowerShell too |
| Waiting on an approval | `PermissionRequest`, just before the question shows |
| Approval given | nothing until the next call of the model or the command's end |
| Approval declined | no `PostToolUse`; the turn goes on and ends with `Stop` |
| Turn cancelled, also from an approval | `Interrupt` |
| Turn done | `Stop` with `last_assistant_message` |
| A question | `PreToolUse` and at once `PostToolUse` for `request_user_input_async`, with the question and its options |
| Subagent | `SubagentStart`, `SubagentStop` with `agent_id`; `session_id` is the parent's |
| Session closed | `SessionEnd`, also for a terminal session that never had a prompt and so no `SessionStart` |
| **App closed, or process killed** | **nothing**, not for a running turn and not for an idle session |

- **An approval is not always mine.** With automatic review ("Approve for me" in the app), `PermissionRequest` comes just the same, and a model answers it seconds later. The hook does not say so. The transcript does: the last `turn_context` has `approvals_reviewer`, which is `auto_review` or `user`.
- **A question does not stop the turn.** The tool returns at once, so its `PostToolUse` is no answer. In the app the agent then waited with a tool of its own, and over the app server the turn ended with the question still open.
- **The answer is a `UserPromptSubmit`** that begins with `<send_user_message_question_reply>`. In the app it had the `turn_id` of the running turn. It is neither a new turn nor a title.
- `permission_mode` was `default` everywhere, in plan mode too.

## Processes

- A session in the app runs in a `codex.exe` below `ChatGPT.exe`, one for all of them.
- **A session in the terminal runs in a shared background process,** `codex app-server --managed-daemon`. It stays after the terminal closes. So the process above the hook says nothing about the terminal's session.

## Tokens

- The transcript has a `token_count` after each reply: the total, the last reply and `model_context_window`. `PostModelRequest` gives the use of one request, without the window.
- `input_tokens` **includes** the cached ones, which Claude's does not: take `cached_input_tokens` off.
- The transcript also has `task_complete` and `turn_aborted`. After the app was closed in the middle of a turn it has neither.

## The app server

`codex app-server` gives each session a status, with `waitingOnApproval` while an approval is open. It matched the hooks, and is not needed for them.
