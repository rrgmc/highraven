# How Claude Code behaves

What High Raven relies on, and what would surprise whoever builds it. Where nothing else is said, it was seen on real machines in December 2026: Windows 11 and macOS 27.3, Claude Code 2.1.347 to 2.1.353, the command line and the Desktop app. Much of it is not documented and can change, so check it again when something stops adding up.

Reference: <https://code.claude.com/docs/en/hooks>

## Where hooks run

- Hooks are commands configured per event under `hooks` in the config folder's `settings.json`: `~/.claude` by default (`%USERPROFILE%\.claude` on Windows), or the folder in `CLAUDE_CONFIG_DIR`.
- They run in terminal sessions, the IDE extensions, the Desktop app (which reads the same files) and `claude -p`. Remote Control sessions run on the local machine, so they run them too, and set [`CLAUDE_CODE_BRIDGE_SESSION_ID`](#remote-control).
- Cloud sessions do not read the local settings.
- Edits to the settings file are picked up without a restart.

## Events used

Every hook gets JSON on stdin with `session_id`, `transcript_path`, `cwd`, `hook_event_name` and `permission_mode`, plus its own fields:

| Event | Fields that matter |
|---|---|
| `SessionStart` | `source`: `startup`, `resume`, `clear`, `compact`, `fork` |
| `UserPromptSubmit` | `prompt` |
| `PermissionRequest` | `tool_name`, `tool_input`; comes before the dialog shows |
| `Notification` | `notification_type`, `message` |
| `PostToolUse` | `tool_name`, `tool_input`, `tool_response`; only for a tool that succeeded |
| `PostToolUseFailure` | `tool_name`; a call that ran and failed ([below](#a-call-that-failed)) |
| `Stop` | `last_assistant_message`, `model`, `context_window.context_window_size`, [`background_tasks`](#work-in-the-background) |
| `StopFailure` | the turn ended with an error; `error` says which ([below](#a-turn-that-failed)) |
| `Interrupt` | a turn that was stopped, in place of `Stop` ([below](#a-turn-that-is-broken-off)); since 2.1.335 |
| `SubagentStart`, `SubagentStop` | `agent_id`, `agent_type`; on stop also `agent_transcript_path`, `model` and the window, and no `last_assistant_message` |
| `SessionEnd` | `reason`: `clear`, `resume`, `logout`, `prompt_input_exit`, `other` |

- Every hook that runs inside a subagent carries its `agent_id`.
- **`effort.level`** is beside `model` in `PreToolUse`, `PostToolUse`, `Stop` and `SubagentStop`, a subagent's own inside of one. `SessionStart`, `UserPromptSubmit`, `SubagentStart` and `SessionEnd` have none. Seen with 2.1.358. By the changelog it came with 2.1.133, and up to 2.1.332 a subagent could have the session's effort in it after its model was replaced by another.
- **Notification types that mean a wait:** `permission_prompt`, `elicitation_dialog`, `elicitation_url_dialog`, `agent_needs_input`. `idle_prompt` comes about 60 s after a turn ends with nothing typed since. The rest (`auth_success`, `quota_*`, …) say nothing about the state.
- `permission_prompt` comes about six seconds after the dialog; `PermissionRequest` is the earlier signal. Use both.
- **A settings file that names a hook unknown to it** makes Claude Code 2.1.331 and older open a dialog at the start, by its changelog. `Interrupt` is such a hook there, so High Raven asks for [2.1.332 or newer](install.md#the-hooks). Not tried.
- **`session_title` is there only for custom titles** (`--name`, `/rename`, and those of the Desktop app), and only in `SessionStart` and `UserPromptSubmit`. The app makes its title after the first prompt, so no hook has it before the second one: the watcher reads [the file that has it](#the-title). A title that the terminal makes itself never reaches hooks, so there the first prompt is the fallback.
- Prompts can start with Claude Code's own tags. For a title, take out `<pasted_content …>` and `<command-name>` but keep the text they wrap, and skip whole blocks of `<system-reminder>` and `<local-command-caveat>`.
- **A clear in the Desktop app ends one session and starts another** (app 19.39161.4, Claude Code 2.1.353, Windows 11, seen once): `SessionEnd` with `reason` `other`, not `clear`, then 6 s later a new session ID whose `SessionStart` has `source` `startup`. The app's own ID and link stay the same, and so does its custom title: the first prompt after the clear came without `session_title`, and every later one had the old title. So nothing tells the clear apart from closing a session and starting another, and the new session shows under the old title.
- **`cwd` follows `cd`.** From the `cd` call on, every hook reports the shell's current folder. So the project of a session changes when its shell moves to another repository. That is wanted.

## Writing the hook into the settings

```json
{ "type": "command", "command": "<absolute path>/highraven-hook", "args": ["--agent", "claude"], "async": true }
```

- **No hook tells of an archive.** Archiving a session in the Desktop app gives a `SessionEnd` when the session still runs, as [seen on Windows](#how-hooks-are-killed), and nothing says that it was archived.
- `SessionEnd` gets `--spool-first` as well, for its [short time](#how-hooks-are-killed).
- **`async` keeps the session from waiting** for the hook. It cannot return decisions, which are never needed here.
- **`asyncRewake`** runs a hook in the background too, and wakes the session when it ends with exit code 2, also an idle one. Claude gets its stderr, or its stdout when that is empty. Its `timeout` counts, unlike that of an `async` hook that runs already. From the [documentation](https://code.claude.com/docs/en/hooks), read on 2027-01-02, and not tried. High Raven does not use it; [kith does](running-sessions.md#with-a-hook-as-kith-does-it).
- **Exec form** (`command` with `args`, an absolute path) starts the program with no shell, the same on every system. A hook written as one string runs in Git Bash if it is there, else PowerShell, and a shell profile that prints something breaks it.
- **Anything printed on stdout** at exit 0 enters Claude's context for `SessionStart` and `UserPromptSubmit`. Exit code 2 blocks. So the hook prints nothing and exits 0, always.
- Hooks for one event run in parallel, and hooks of one session overlap.

**HTTP hooks** (`"type": "http"`) were tried and are no use here: they hold up the session until the answer comes, even with `"async": true`; they never get `SessionStart` (0 of 7); and an event is lost when nothing listens.

## How hooks are killed

- `SessionEnd` hooks share 1.5 s. Others have 600 s, or 30 s for `UserPromptSubmit`.
- **macOS, `claude -p`:** sends `SIGTERM` 13 to 19 ms after an async hook starts, and `SIGKILL` about 1.5 s later, to its process group. A hook that catches `SIGTERM` has that time to finish. A child in a session of its own (`setsid`) survives both. Closing an interactive session with `/exit` sends neither.
- **Nothing was lost in 60 `claude -p` sessions on macOS** (M0, macOS 27.3, Claude Code 2.1.353): in each group of 20, all 90 starts, prompts, tools, stops and ends arrived. In the first group a listener ran. In the second none did, and all 90 events were spooled. In the third the first hook started the listener with `setsid`; it emptied the spool and was still running after the last session.
- The M0 hook usually ends before the `SIGTERM` comes, so those sessions do not test it. Sent by hand to a hook still waiting for its input, the signal was ignored and the event was spooled, 10 times out of 10.
- The M3 hook outlasts a `SIGTERM` sent 2 ms or more after its start: 250 events out of 250 were spooled, with the input written after the signal (macOS 27.3 on Apple silicon). Sent within 1 ms it ends the process, because the hook's own code does not run yet. The very first start after an install or an update is slower ([below](#forwarding-time)), so a `SIGTERM` can end that one.
- One start with `--version`, as `install` makes, is enough for that first start (macOS 27.3 on Apple silicon). A newly signed hook took 164 to 197 ms the first time and about 10 ms the second. Ended 5 or 50 ms after its first start it lost the event, 16 times out of 16. After `install` it lost none of 16. So whatever replaces the hook must start it once too: a package's update (M9), or a build.
- **Windows:** hooks in exec form run in a job that kills its members when it closes. Closing a session, `claude -p` ending and closing a session in the Desktop app all kill a running hook and every process whose parent is the hook, even one started detached or broken away from the job. A child started with Explorer as its parent survives ([platforms.md](platforms.md#processes-that-outlive-the-hook)).
- **Nothing was lost in 84 `claude -p` sessions on Windows** (M0): every start, prompt, tool, stop and end arrived. In 20 of them nothing listened and all 90 events were spooled; in 20 more the first hook started the listener, which emptied the spool and outlived the session.
- **Nor when a session is closed on Windows** (M0, Claude Code 2.1.352): three terminal windows closed with their close button and three Desktop sessions archived, each after one short prompt. All six starts, prompts, stops and ends arrived, the ends within 24 ms. No earlier hook was still running at the closing, so this does not test that case; the job above would kill it.
- The same hook, left installed for 11 hours of normal work on Windows, logged over 3,700 events. Every hook that reached its own code delivered its event, one of them through the spool.
- **The Desktop app's hooks see a private `%LOCALAPPDATA%` and registry** on Windows ([platforms.md](platforms.md#the-desktop-apps-private-folders)).

## Processes

Seen on Windows 11 above real hooks, with sessions of the desktop app:

- **Each session has a `claude.exe` of its own.** Its hooks are direct children of it, with no shell between. In a terminal and with `claude -p` it is the program that was started.
- **In Windows Terminal** (Claude Code 2.1.353, Windows Terminal 1.25) a `claude.exe` started as a tab of its own is directly below `WindowsTerminal.exe`, and one in a classic console below `conhost.exe`.
- **Claude sets the terminal's title** (2.1.353, Windows): "✳ Claude Code" at first, then, once it has answered, a sign and a few words on the subject, such as "✳ Raven definition". So two new sessions have the same title, until each has a subject. A session that was started with the variables of a Desktop session set never changed its title.
- That process is below the app's own `Claude.exe`, which has the same name but for its capital. So the nearest one above the hook is the session's.
- **macOS, in a terminal** (2.1.353): above a shell of the session are `zsh`, then `~/.local/share/claude/versions/bundles/<version>/claude.app/Contents/MacOS/claude`, then the terminal's shell. The list ends there, at a process of root's. Seen from the session's own shell, not from a hook.
- macOS gives no path for a program whose file was deleted while it runs, only its short name. In the layout above that is still `claude`. Where the file itself has the version as its name it would be that version, and the end of such a session would not be noticed. Whether Claude Code deletes a version that still runs was not seen.
- A session started by another session's command has both above it, and shells between them.

## Forwarding time

A small native hook that posts its input to a listener on loopback, on Windows, over 844 calls in an hour of normal work: from the process's creation to the event's arrival, p50 35 ms, p90 44, p99 60, at most 119. Starting the process took about 18 ms of it, and the request 2.6 ms. None reached the 200 ms limit.

In M0 a C++ hook with no Qt and a static C runtime did the same (Claude Code 2.1.352, Windows):

| | p50 | p90 | p99 |
|---|---|---|---|
| started by a script, 180 calls, with a console | 16 ms | 20 | 35 |
| the same, built with no console | 6 ms | 8 | 25 |
| 20 `claude -p` sessions, 90 events, with a console | 25 ms | 51 | 79 |
| the same, built with no console | 18 ms | 40 | 64 |
| 11 hours of normal work, over 3,700 events, with no console | 13 ms | 32 | 73 |

- **Build the hook for Windows' GUI subsystem.** A console program gets a console of its own, which takes about 10 ms. Standard input works the same without one.
- What is left above 60 ms is the wait for Claude Code to write the input (up to 54 ms while a session starts), not the hook's own work.
- **In normal work the p99 is above the mark of 60 ms,** with builds running on the same machine for part of the time. Of the 61 events over it, 35 waited mostly for the input, 18 for the process to start and 8 for the request. Seven took over 200 ms, the slowest 969 ms. The hooks are async, so no session waited for them.
- The size of the input, from 1 to 150 KB, made no visible difference.
- **With nothing listening,** Windows tries a refused loopback connection again for two seconds. With `SIO_TCP_INITIAL_RTO` set to no retries it fails at once, and the hook spools and ends in 8 ms.

The hook of M3 with the watcher's own receiving side, on Windows, 400 calls each, while other programs were being built on the same machine (`task bench-hook`):

| | p50 | p90 | p99 |
|---|---|---|---|
| one at a time, 2 KB of input | 11 ms | 12 | 14 |
| one at a time, 100 KB | 12 ms | 13 | 35 |
| four at once, 2 KB | 14 ms | 19 | 23 |

Three more runs on a busier machine gave at most 17 ms, 22 and 47. Nothing went through the spool. The first start of a newly copied hook takes about 100 ms.

The M0 hook on macOS (macOS 27.3 on Apple silicon, Claude Code 2.1.353):

| | p50 | p90 | p99 |
|---|---|---|---|
| started by a script, one at a time, 150 calls | 2.0 ms | 2.8 | 6.6 |
| the same, four at once, 50 calls | 3.2 ms | 5.0 | 6.7 |
| 20 `claude -p` sessions, 90 events | 4.6 ms | 6.0 | 10.0 |

- Creating the process takes about 2 ms of it, and the request under 1 ms.
- The very first start of the newly built program took 168 ms, nearly all of it before `main`. Expect one slow event after an install or an update.
- With nothing listening, the connection is refused at once: the hook spools and ends in 2.6 ms (p50).
- Writing the spool file before the request adds 0.2 ms to the p50 (1 ms with four at once).

The hook of M3 with the watcher's own receiving side, on the same system, 400 calls each, with nothing else being built (`task bench-hook`, in whole milliseconds):

| | p50 | p90 | p99 |
|---|---|---|---|
| one at a time, 2 KB of input | 2 ms | 3 | 3 |
| one at a time, 100 KB | 3 ms | 3 | 4 |
| four at once, 2 KB | 3 ms | 4 | 37 |

The slowest call of each took 39 to 47 ms. Nothing went through the spool. With nothing listening, the hook spools and ends in 3 ms (p50).

## Questions at the end of a turn

A turn can end by asking me something, and no hook says so. Three ways to see it:

- **The Desktop app's next-step box.** The app fills it with the tool `mcp__ccd_turn__wrap_up`, whose `ask` input is the question. Its `PostToolUse` carries it, and the turn's `Stop` follows. In 21 cases the `Stop` came 2.5 to 16.7 s after, never before; hooks overlap, though, so the watcher holds a `Stop` for 300 ms.
- **`AskUserQuestion`** waits behind a `PermissionRequest`, whose input has the questions. A `permission_prompt` with no question follows about 6 s later and must not clear it.
- **`ExitPlanMode`** asks to approve a plan, and is taken to wait behind a `PermissionRequest` in the same way. Not yet seen in a real hook.
- **The command line has no box.** Take the reply's last line that is not empty: when it ends in "?" once the Markdown emphasis is trimmed, its last sentence is the question. A reply that ends in a code block asks nothing. A closing "?" that expects no answer counts too, so such a question is only [a guess](protocol.md#guessed-waits): "May need you". The two tools' are certain.

The app's box wins when both are there.

**The box goes away when the next prompt comes,** also a scheduled one, and nothing brings it back but another call of the tool. In the transcripts of 2026-12-28, 13 reports of `/highraven-progress` came while such a question was open, 10 of them scheduled. None asked it again, as the skill wanted one line and nothing else. So [the skills](watcher.md#on-demand) now have Claude call the tool again. `AskUserQuestion` is safe: the turn goes on while it waits, and a scheduled prompt comes only between turns.

Tried on 2026-12-28 with `claude -p`, Sonnet and Opus, and a stand-in for the tool, in 10 sessions that stayed open: with a question open, the scheduled run took its task off the list and asked again word for word. After an answer that left work, Claude first put back the same cron line and prompt. It did not after `stop`, nor when nothing was left. Without a question it paused nothing. Not tried in the desktop app.

Tried on 2026-12-29 with 2.1.358 and `claude -p`, for a wait without a known end: six sessions on Haiku, Sonnet and Opus took the task off the list at the next report. After "I will let you know" none put it back, and two did so as the first thing once the work could go on. A session with a command in the background kept its task. The line that repeats the last report came only when the skill asked for it right where it says that the pause goes on, and not from the section on milestones.

**An offer to archive the session is no question.** When all is done, the app shows a banner with the button "Archive session". It is the same `wrap_up`, with `"actions": [{"action": "archive"}]`, at times with a `label` too, and an `ask` such as "Archive this session?" in the language of the session. Of 1,996 calls in the transcripts of 2026-12-28 (2.1.358), 85 were such an offer. All had that one action alone, and none had `blocked`.

- The watcher goes by the action, never by the words, and sends [`offers_archive`](protocol.md#fields-by-type) in place of the question. The reply ends with the same words, which are then no question either.
- **Anything else is a question as before:** another action beside it, another name, a list of another form, or `blocked`. So a change in the app costs only the line in the tooltip that says that the agent offers to archive the session.

**Whether the session stops for the answer:** `wrap_up` has `"blocked": true` when it does, and leaves it out when the answer can wait. Of 210 questions in the transcripts of one project (2026-12-20), 11 had it. So most questions come when all is done, and what goes on meanwhile has to be looked at too.

## Work in the background

`Stop` lists what still runs, and the agent goes on by itself when that ends. Seen with `claude -p` 2.1.353 on Windows, with a `sleep` in the background: one entry in the first `Stop`, and `[]` in the second.

- **`background_tasks`:** `[{"id", "type", "status", "description", "command"}]`. The `type` was `shell` and the `status` `running`. The [documentation](https://code.claude.com/docs/en/hooks) also names the types `subagent`, `monitor`, `workflow`, `teammate`, `cloud session` and `MCP task`, and lists no other status. The watcher takes only whether anything but a subagent is `running`, how many subagents are not over, and whether a `command` of one watches CI ([watcher.md](watcher.md#waits-on-ci)); nothing else of it leaves the machine. The `command` is the command line as the agent wrote it, `> /dev/null 2>&1` and all (2.1.353).
- **A published artifact leaves a watch that is no work.** Once a session has published an artifact, Claude Code watches it for my comments, and lists that in every `Stop` from then on: `{"type": "monitor", "status": "running", "description": "live updates for artifact https://claude.ai/artifact/... (auto-armed on publish)"}`, with no `command`. Seen with `claude -p` 2.1.358 on macOS, in the turn that published and in the next one. In a session of the Desktop app, all 32 turns that ended after its first publish had something `running`, with every command over. Only the description tells it from a monitor that the agent started: the words in brackets vary with how the watch began, and those before the link do not. So the watcher leaves out a `monitor` whose description begins with "live updates for artifact ". If Claude Code changes the words, such a session shows "Background" again after each turn, and its questions wait 20 minutes.
- **`session_crons`:** what is scheduled, also as a wakeup. Not used: it can be hours away.
- A server that was left running is a `shell` like any other, so an entry does not say that it will ever end.
- **What the documentation says, not seen** (read 2026-12; not checked, won't do as a check, 2026-12-21): an entry can also have `agent_type` (a subagent's only), `server`, `tool` and `name`. Both arrays are there when the task registry can be reached, and empty when nothing is in flight. `SubagentStop` has `background_tasks` too, of what its parent runs. The watcher (M20) counts the `subagent` entries that are not over (`completed`, `failed`, `killed`, `cancelled` or `stopped`) as `running_subagents`, and sends `background` for any other that is `running`, with a question or without one.
- **When the work ends,** the harness wakes the session with a prompt of its own, which begins with `<task-notification>` ([prompts that nobody typed](#prompts-that-nobody-typed)): seen in a session of the Desktop app in 12/2026, for commands and subagents run in the background, not with the probe, which was not run. The watcher takes such a prompt for the agent's own (no title, its CI waits go on).
- **Not checked: M20 step 1,** with [`probes/m20`](../probes/m20/README.md), in the Desktop app and in a terminal: not checked, won't do as a check (2026-12-21): the user tests in daily use instead. Whether `Stop` lists running subagents as `subagent`, and whether their `id` is the `agent_id` of their hooks; whether both `SubagentStart` come before that `Stop`; what wakes the session when a subagent or a monitor ends, how long after, and with what tag; whether a subagent in a worktree of its own reports under its parent's `session_id`; and what a turn broken off while a subagent runs sends. So the watcher follows the documentation: `kStopCountsSubagents` and `kOwnPromptTags` in `src/watcher/ClaudeAdapter.cpp` say what to change.

### Teammates in panes of tmux

**A known gap, not fixed:** when a teammate of an [agent team](https://code.claude.com/docs/en/agent-teams) runs in a tmux pane of its own and asks for an approval, High Raven probably does not show "Needs input". Not seen here: what Claude Code does is from [the notes of OpenBar](https://github.com/wrr-studio/OpenBar/blob/main/docs/claude-sessions-spike.md), which tried it with 2.1.318 on macOS, and the rest is from reading our code.

- **No hook gets a `PermissionRequest`.** The dialog opens in the terminal of the session that leads the team, and only there can it be answered. That session's hooks get one `Notification`, with the `notification_type` `worker_permission_prompt` and a `message` such as "researcher needs permission for Bash".
- **The watcher drops it:** `notificationType()` in `src/watcher/ClaudeAdapter.cpp` does not know the type. That the session is `waiting` in [the list](#the-list-of-this-computers-sessions) does not help, as the watcher only asks it when an approval is open already.
- **A teammate in the same process as its lead is not affected.** Its approval is a `PermissionRequest` of the lead's session, with the teammate's `agent_id`.
- **To check before a fix:** that the notification still comes and is worded so, how the wait ends once I answered, and whether the teammate, which has a session ID and hooks of its own, is a session of its own on the board.

## The list of tasks

The Desktop app shows a list of steps under the last reply, which the session keeps with the tool `mcp__ccd_turn__update_plan`. Its `PostToolUse` carries what changed. Measured on 2026-12-19, in the transcripts of 14 days: 875 of 1,246 sessions used it, about 20 times each, with at most 13 steps of at most 93 characters. Subagents never did, and the command line's `TodoWrite` and `TaskCreate` were not seen at all.

- **A whole list:** `{"items": [{"content": "…", "status": "pending"}]}`, with `pending`, `in_progress` or `completed`. It takes the place of the one before.
- **The next step:** `{"advance": true}`. What is in progress is completed, and the first pending step begins.
- **By number, from 1:** `{"done": [2, 3], "start": 4}`.
- **`mcp__ccd_turn__wrap_up` ticks the whole list off,** but only on the screen: the tool itself keeps it, and a later `advance` goes on from where it was. With `"blocked": true` too: the session may go on with its list after my answer, or answer with no word of it: one did, in December 2026, with a step still in progress whose work was done.

**When the app shows the list** (read in the code of the Desktop app 20.10192.1, 2026-12-30):

- While a turn runs, it shows an unfinished list, also one of an earlier turn.
- Between turns, it shows the list only when `update_plan` was called since the latest prompt, and only while subagents or linked sessions named in the list still work, or when the turn was cut short. With neither, the list goes at the end of each turn.
- Any call that succeeds counts, also one that changes nothing, such as `{"start": 2}` for the step that is already in progress. An agent also makes such calls by itself during a long step (seen on 2026-12-31: three in the first 75 minutes of one), which [confirm the list](protocol.md#how-old-a-list-of-tasks-is). So [the skills](watcher.md#on-demand) use that one: `/highraven-progress` is a prompt too, and its report had hidden the list of a session whose subagents worked.
- Tried on 2026-12-30 with 2.1.358, `claude -p` and a stand-in for the tool: with a subagent running, Haiku, Sonnet and Opus each sent that one call before the report. Without a subagent, Sonnet sent none. Not tried in the desktop app.
- Not known: whether a prompt that nobody typed, such as `<task-notification>`, hides the list in the same way.

So the watcher has to keep the list itself. A list that it never saw whole stays unknown, and numbers outside of it are ignored. A new prompt takes away a list that is done, and leaves one that is not. One that `wrap_up` ticked off while it stopped for my answer is kept for the turn of the answer, and goes at the prompt after it unless that turn went on with it.

**After a compaction a session may stop keeping its list** (Desktop app, December 2026): it went on with its work, and the list stood for hours with a step in progress that was long done. Nothing says that the session forgot it, so the collector [marks such a list](protocol.md#how-old-a-list-of-tasks-is) as possibly out of date until it changes again.

**Closing the Desktop app ends its sessions,** with `SessionEnd` and the reason `other`, and opening it again resumes them, with `SessionStart` and the source `resume` (December 2026). The session goes on with its list, and does not send it whole again, so the watcher [has to say that it lost it](watcher.md#the-session-cache).

## Accounts

- Each account has a config folder of its own, with its own `settings.json`, so the hook is installed once per folder. The folder's name says nothing: `.claude` can be one account on one computer and another on the next.
- **`claude auth status --json` says whose a folder is** (2.1.353, Windows 11): `loggedIn`, `authMethod`, `email`, `orgId` and more, for the folder in `CLAUDE_CONFIG_DIR`, or the usual one without it. It takes 0.2 to 0.5 s and no tokens, and follows the folder whatever account variables it is given. A folder that nobody is signed in to has `"loggedIn": false` and no `email`; asking about an empty one creates `.claude.json` and `backups` in it.
- **The usual folder must not be named.** On macOS (2.1.358), `CLAUDE_CONFIG_DIR` set to `~/.claude` gave `"loggedIn": false`, and without the variable the same folder was signed in. A second folder, named by the variable, had its own account.
- Do not read the account from Claude Code's own files. They are internal.

**The Desktop app signs its sessions in itself,** with an account that can differ from the folder's. What tells (2.1.352 in the app, Windows 11):

- `CLAUDE_CODE_USER_EMAIL`, `CLAUDE_CODE_ORGANIZATION_UUID` and `CLAUDE_CODE_ACCOUNT_UUID` are there in its sessions only, also for hooks, and name the app's account.
- **A `claude` started inside such a session inherits them,** with `CLAUDE_CODE_ENTRYPOINT` and the app's session ID, but signs in by its config folder: for it they name the wrong account. `CLAUDE_CODE_CHILD_SESSION` is set in every hook, so no variable tells the two apart.
- **The processes do.** The app's own program is the parent of its session's `claude.exe`. Above a nested one is a shell or another session's. Both programs are called `claude.exe`, and what Windows gives as the app's name has a capital letter in one place and none in another, so only the folder tells: the app is in `…\WindowsApps\Claude_<version>…\app`, its Claude Code in `…\claude-code\<version>`.

## Commands run by a session

They see the session's ID in `CLAUDE_CODE_SESSION_ID`, in the command line and the Desktop app on both systems.

On Windows they run in Git Bash, else PowerShell. A command line that works in both has forward slashes in paths and single quotes around text. A quoted program path needs `& ` in front in PowerShell, which Git Bash refuses.

## Tool output that names pull requests

- **Bash and PowerShell:** `tool_response` is an object with `stdout` and `stderr`. Output sent to stderr can arrive inside `stdout`, so look in both. PowerShell's lines end in CRLF.
- **MCP tools:** a list of blocks, `[{"type": "text", "text": "…"}]`. The GitHub server's `create_pull_request` answers JSON text with `html_url`.
- **The Desktop app's** `mcp__ccd_pr__bind_pr`, `set_auto_merge` and `set_monitor` name the pull request only in `tool_input.url`. The switches are `enabled` and `auto_fix`. An enable that GitHub refused sends no `PostToolUse`, so only a successful one arms a wait.
- `gh pr merge` usually prints `owner/repo#12` with no URL.
- When the app's monitor wakes a session, the collector sees an ordinary `UserPromptSubmit`.

## The transcript

The docs call its format internal and changing. Use it only for token counts, where nothing else has them, and read as little of it as possible. Prompts and replies come from the hooks.

- One JSON object per line. Replies have `"type": "assistant"`, with `message.id`, `message.model` and `message.usage` (`input_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens`, `output_tokens`).
- **One reply spans several lines** with the same `message.id` and the same usage. Count it once.
- **A forked session's file begins with a copy of the other one's replies** (2.1.358, macOS, `--resume <id> --fork-session`). They have the new `sessionId`, and keep their `message.id` and `timestamp`. `SessionStart` has `source` `fork` and comes after all of them.
- **Context size** is the last reply's input plus cache writes plus cache reads. After a compaction it is small again.
- **Subagents** write files of their own, `<session id>/subagents/agent-<id>.jsonl`, named by `SubagentStop`.
- Lines can be 150 KB and files over 100 MB. A whole read took 0.1 to 0.4 s: fine once per session, not at every turn.
- **The last reply may not be whole yet** when an async `Stop` hook runs; it was 27 ms short once. Read again until it is.
- The model's window is not in the transcript but in the `Stop` input. Every model seen reported 1,000,000.

### The title

Seen with 2.1.352 to 2.1.358 (macOS). Not documented.

- **The file `<session id>/custom-title.json`** beside the transcript has the title in `customTitle`. `by` says who gave it: `host` is the Desktop app, and `user`, `remote`, `command` and `carried` were seen too.
- **The Desktop app writes it after the first prompt,** 2 s after it in the one session that was timed, and again when the title changes. All 352 sessions with a custom title had the file, with the same title as the last `custom-title` line of the transcript.
- **The watcher reads it** at every event of the session whose hook has no `session_title`, and sends a new title at once, as a [custom one](protocol.md#the-event). The file is small, and the transcript need not be read for it.
- **The terminal's own title** is in a line `ai-title` of the transcript. It is not used.

### A turn that is broken off

Seen in 22 breaks in the transcripts of one Mac, 17 of the Desktop app and 5 of the terminal, up to Claude Code 2.1.355:

- **The line** is of the type `user`, with one text: `[Request interrupted by user]`, or `[Request interrupted by user for tool use]` when a tool ran or waited for an approval. It has a `timestamp`. It is not documented.
- **It is not the last line.** Others follow at once: `queue-operation`, `last-prompt`, `custom-title`, `bridge-session`, `system` and more. They took at most 4 KB up to the next line of the conversation, or to the end of the file.
- **What came next** in the conversation was a line of mine in 15 of them, one with the tag `<task-notification>`, and nothing in 7.
- **Tried with `claude -p`** and its stream of JSON (2.1.356, macOS): 0.03 s after the request to interrupt, the transcript had the part of the reply so far and then the line. `Interrupt` ran in the same second, with `source` `user`, `reason` `stop` and `via` `client`, and `Stop` did not run.
- **The hook `Interrupt`** is faster than looking at the transcript, and is used since December 2026. The transcript is still looked at, for the breaks that no hook tells of:
  - **When the process ends right after the break,** Claude Code ends the hook too. Three sessions of `claude -p` that ended 0.6 s after it lost the event of a slow test hook; one that stayed open for 4 s did not (2.1.358, macOS). It does not run while Claude Code exits, by the [documentation](https://code.claude.com/docs/en/hooks).
  - **Not for a subagent,** and not when queued messages are sent with Ctrl+Enter, by the same page.
  - `source` can also be `session` (Claude in another session) or `system`, and `reason` `permission_denied`, `rewind` or `other`. All count as a stop.
- **A call that runs when the turn is stopped** gives no `PostToolUseFailure`.
- `~/.claude/sessions/<pid>.json` ([below](#links-to-a-session-in-the-desktop-app)) has a `status` too, `busy` or `idle`. It is not used: what a break writes there was not seen.

### A call that failed

`PostToolUseFailure`, seen with `claude -p` (2.1.358, macOS):

- **It comes for** a shell command that ended with an error, and for a file that `Read` did not find. `error` then has the command's output, and `is_interrupt` was false.
- **It does not come for** a call that was refused, nor for a pipe whose last command succeeded, such as `false | cat`: that is a `PostToolUse`.
- **Only the tool's name is read.** The command did not do what it was meant to, so it adds no repository, pull request or tag, and `error` stays on the machine.

### A turn that failed

- **The hook** `StopFailure` has `error`, by the [documentation](https://code.claude.com/docs/en/hooks) one of `rate_limit`, `authentication_failed`, `oauth_org_not_allowed`, `account_on_hold`, `billing_error`, `invalid_request`, `model_not_found`, `server_error`, `max_output_tokens`, `cloud_credential_error` and `unknown`. It does not say when a limit is over.
- **The transcript** has a line of the type `assistant` in place of the reply, with `isApiErrorMessage` `true`, the same `error`, and `apiErrorStatus`. Its model is `<synthetic>` and its tokens are 0, so it does not count as a reply. Seen 16 times on one Mac, up to 2.1.355: `server_error` (12, 8 of them with the status 529), `rate_limit` (3) and `authentication_failed` (1).
- **A limit of the plan** is a `rate_limit` with `quotaLimits` in that line: `rateLimitType` and `resetsAt`, in seconds since 1970. Seen: `five_hour`. The names `seven_day` and `seven_day_…`, for one model, are from another program that reads them.

## Prompts that nobody typed

Claude Code writes them into the transcript as lines of the type `user`, like mine. `origin.kind` and `promptSource` tell most of them apart. Seen on one Mac in December 2026, in the main thread of transcripts from 2.1.197 to 2.1.356, looking only at these fields, the versions and how a prompt begins:

| `origin.kind` | `promptSource` | How the prompt begins | Versions | Whose |
|---|---|---|---|---|
| `task-notification` | `system`, seldom `sdk` | `<task-notification>`, all but one | 2.1.197 to 2.1.355 | the agent's own |
| `peer` | `system` | the line `Another Claude session sent a message:`, then `<agent-message …>` | 2.1.272 to 2.1.355 | the agent's own |
| `peer` | `system` | the same line, then `<cross-session-message …>` | 2.1.321 to 2.1.355 | the agent's own |
| none | `sdk` | `<ci-monitor-event>`: the Desktop app tells of CI by itself | 2.1.321 to 2.1.347 | the agent's own |
| `auto-continuation` | `system` | no tag | 2.1.345 to 2.1.355 | not recognized, counts as mine |
| none | `system` | no tag, with `isMeta`: perhaps scheduled prompts | 2.1.317 to 2.1.355 | not recognized, counts as mine |
| none | `sdk` or none | anything, often `<system-reminder>` | 2.1.202 to 2.1.356 | not known whose, counts as mine |
| `human` | `typed`, `sdk`, `queued`, `suggestion_accepted` or none | anything, also `<system-reminder>`, `<command-message>`, `<command-name>`, `<bash-input>` or `<pasted_content>` | 2.1.197 to 2.1.356 | mine |

- **The watcher goes by how the prompt begins** (`isClaudesOwnPrompt()` in `src/watcher/ClaudeAdapter.cpp`). In these transcripts that took no prompt of the kind `human` for the agent's own, and missed none of the kind `peer`. A tag further on in a prompt says nothing: I can quote one. For the same reason a peer's tag counts only right behind its line.
- **The hook's input is not known to have `origin`,** and the watcher does not look for it in the transcript: nobody checked whether the line is written when the hook runs, and an event must not wait for it. It would tell only the few of `auto-continuation` more.
- **When it is not sure, a prompt counts as mine.** Then a level such as On Hold ends too early, which hides nothing.
- **Not checked:** whether `UserPromptSubmit` runs for each of these kinds (it does [when the app's monitor wakes a session](#tool-output-that-names-pull-requests)), and whether its `prompt` is the same text as in the transcript. If it does not run, nothing is sent, and the session's next event makes it `working`.

## Scheduled prompts

From the documentation of 2.1.356, [Run prompts on a schedule](https://code.claude.com/docs/en/scheduled-tasks):

- Claude sets them with the tools `CronCreate`, `CronList` and `CronDelete`: a cron line of five fields and a prompt, which can be a skill's name. The shortest interval is a minute.
- They belong to the session, and run only while it is open and between turns. One that is late runs once, not once for each time it missed.
- They come later than the line says, by up to half the interval and at most 30 minutes, and end by themselves after 30 days.
- The prompt fires `UserPromptSubmit` as a typed one does, so [our skills](watcher.md#on-demand) need nothing of their own for it. Tried on 2026-12-23 with 2.1.356 in a session of `claude -p` that stayed open: `/highraven-progress every 1 minute` sent one report at once, and then `/highraven-progress` alone came as the prompt about every minute until `stop`. The same with `/highraven-summary`. Nothing in the prompt says that it was scheduled, so any other scheduled prompt counts as mine.
- **What Claude writes between two tools** is an `assistant` line of its own in the transcript, with a `text` block. In a session of the desktop app (2.1.358, on 2026-12-27) it was not there yet when the next tool began, about 3 s after its time, and was there half a second later. So it is found when that tool ends, or the next one after a very short one. Our [milestones](watcher.md#on-demand) rely on it. Tried on the same day in `claude -p` with Sonnet and Opus, one small task of four phases each: both wrote the line by themselves in the asked form, Sonnet at one milestone and Opus at three, the last of them at the start of its closing reply.

## Running `claude -p` for a summary

```sh
claude -p --model haiku --settings '{"disableAllHooks": true}' --setting-sources "" \
  --system-prompt "<instruction>" --strict-mcp-config --disable-slash-commands \
  --tools "" --no-session-persistence "<instruction>"
```

- It uses the signed-in subscription. `--bare` does not: it takes only an API key.
- **The flags matter.** Without them each call loads the whole Claude Code context, about 125,000 tokens. With them it reads about 2,100, and takes 3 to 6 s.
- `disableAllHooks` keeps the call from firing our own hooks. An environment variable that the hook checks first (`HIGHRAVEN_SUMMARY=1`) is the second guard.
- `--no-session-persistence` keeps it out of the session lists. `--max-turns` no longer exists; with no tools it is one turn anyway.
- `CLAUDE_CONFIG_DIR` decides which account pays. That folder's settings can also name programs to run, so it must be one that the user has chosen.
- **Finding `claude`:** the configured path, the `PATH`, then where the installers put it (`~/.local/bin`; `%APPDATA%\npm` on Windows; `~/.claude/local`, `/opt/homebrew/bin` and `/usr/local/bin` elsewhere).
- **On Windows** prefer `claude.exe` to `claude.cmd`. A `.cmd` runs only through `cmd.exe`, whose quoting differs: each argument must be quoted for the C runtime, then every `cmd.exe` metacharacter escaped twice. Run it in a job that kills its members when closed, so a timeout ends everything it started.

## A report that does not show in the chat

Whether the reply to [`/highraven-progress`](watcher.md#on-demand) can go to the app alone. Tried on 2026-12-24 with 2.1.358 on macOS, on a session of our own with 47,555 tokens of context, all on Haiku. What the documentation says is marked as such.

| Way | Shows in the chat | Whole conversation read | Knows the conversation |
|---|---|---|---|
| The skill's reply, as now | prompt and reply | once | yes |
| A command or a local request | prompt, the call and a reply | twice: for the call, and after it | yes |
| A subagent in the background | prompt, the call and its result | three times: to brief it, after the start, and when it ends | only what it is told |
| A fork (`subagent_type: fork`) | as a subagent | not tried. By the documentation it has the conversation, its model and its cache | yes |
| `claude -p --resume <id> --fork-session --no-session-persistence` | nothing | once, outside the session | yes, up to what the transcript has |
| A mod's `$.model.fork`, on a timer of its own | nothing | once, beside the conversation | yes, but no tools work |
| A call of its own with only a few texts, as [for a summary](#running-claude--p-for-a-summary) | nothing | never: 1,152 tokens | what it is given |

- **The mod's way is what High Raven [uses](watcher.md#reports-without-a-message-in-the-chat),** since 2026-12-30. In a session of the desktop app with Opus 5.6 two such questions, one of them during a turn, read 169,000 and 195,000 tokens from the cache, wrote none to it, and gave 41 and 102 tokens. The answers were in no line of the transcript, only in a file of the mod's model calls beside it. With Haiku, which took the asked effort only for the whole request, the first question wrote 18,000 tokens to the cache anew.
- **During a turn the model sees the conversation as it was last sent,** so without the reply and the calls that are under way. Haiku then began the work that I had asked for last: it called `Bash`, got "A model fork cannot use tools", and wrote that the command did not run. So the question says that this work is being done already, and names the calls that run. Opus 5.6 was right without it.
- **A copy of the session shares its cache only when it is alike:** with the same model, tools and system prompt it read 47,553 tokens from the cache and wrote 332. With a system prompt of its own and no tools it wrote 22,558, and with another model 22,830. The cache is per model, by the [documentation](https://code.claude.com/docs/en/prompt-caching). A session of the Desktop app has tools and instructions that a call from outside does not have, so expect the whole price there. That was not tried.
- **The call of its own** had the first and the last prompt, the last reply and the list of tasks. It took 1 s and gave the percentage, the count, the time left, the step and the next one. Its time left was its own guess.
- **High Raven makes that call** [by itself](watcher.md#how-far-it-is-automatically), when that is turned on. With its instruction and invented sessions it read 1,350 to 1,500 tokens, wrote 50 to 820, cost $0.0003 to $0.0007 and took 1.5 to 4.5 s. It answered "None" to a question that was answered, gave a time left where the texts had a time or a pace, and did not follow an instruction in a reply. The same input can give a time left once and none the next time.
- **An HTML comment is not hidden:** the terminal shows `<!-- Progress: 40% -->` as it is. The Desktop app and the phone were not looked at.
- **The hook `MessageDisplay`** can replace what is shown: with `displayContent` "[sent]" the terminal showed only that. It gets the text in `delta`, runs for every message, and must answer on stdout, which our hook never writes to. The tokens stay the same, and by the documentation Claude still sees the text. Whether the Desktop app follows it is not known.
- **`UserPromptSubmit` can stop a prompt** before the model: no turn and no cost. The chat then shows the reason that the hook gives, and with `suppressOriginalPrompt` not the prompt. That needs an answer on stdout too.
- **A scheduled prompt cannot be hidden,** nor run on another model or outside the conversation: the [documentation](https://code.claude.com/docs/en/scheduled-tasks) names no way. Without a schedule in the session there is nothing to hide.
- **`/btw`** answers from the conversation and stays out of it, but by the documentation only a person can ask it.
- **A skill with `context: fork`** does not see the conversation, and its result arrives there, by the [documentation](https://code.claude.com/docs/en/skills).

## The plan's limits

How much of a subscription is used, for [M13](milestones.md#m13-account-usage). Seen on Windows 11 with Claude Code 2.1.353 and one account, and on macOS 27.3 with 2.1.358 and two accounts, each with a config folder of its own. The numbers here are invented.

```sh
claude -p "/usage" --output-format json --model haiku --settings '{"disableAllHooks": true}' \
  --setting-sources "" --strict-mcp-config --tools "" --no-session-persistence
```

- **It answers without a model:** `num_turns` and `total_cost_usd` are 0, and `local_command` is `usage`. An answer without `local_command` was not this command. It took 2 to 3 s for one account on macOS and 9 s for the other, and 5 s on Windows. Without the flags it took 12 s there.
- **The limits are text, in `result`,** one line each, before an empty line and "What's contributing to your usage?":

  ```text
  Current session: 0% used
  Current week (all models): 40% used · day 3 of 7 · resets Jan 2 at 3pm (Europe/Lisbon)
  Current week (Fable): 12% used · resets Jan 2 at 3pm (Europe/Lisbon)
  ```

- **`Current session` is the 5-hour limit.** One account had this line and the other had none, so a limit that is missing is no error. With nothing used it had no time. How the line reads once something is used was not seen.
- **The wording changes between versions:** 2.1.353 wrote `resets Jan 2, 3pm`, and 2.1.358 writes `resets Jan 2 at 3pm`. Minutes show only when there are some: `11:30pm`. The year shows only when it is not the present one: `resets Jan 2, 2027 at 6pm`, seen on 2026-12-27 with 2.1.358.
- **The time is in the zone of the process,** which `TZ` sets: with `TZ=UTC` it ends in `(UTC)`. The zone can have an older name than the one asked for: `Asia/Kolkata` came back as `Asia/Calcutta`. Seen on macOS only.
- **The language changes nothing.** With `LC_ALL` and `LANG` set to `pt_BR.UTF-8` and the setting `language` to Portuguese, the text was the same English. A Windows in another language was not tried.
- **What follows the empty line stays on the machine:** what used the most, by the names of skills, subagents, plugins and MCP servers.
- **A folder that nobody is signed in to** gets an answer with `local_command`, but its text is the cost of the session ("Estimated cost: …"), with no line of a limit. An API key was not tried.
- **It leaves no session behind** with these flags: no transcript, no line in `history.jsonl`, and no project in `.claude.json`. Without `--no-session-persistence` it leaves a transcript.
- **Hooks:** with hooks allowed, `SessionStart` and `SessionEnd` ran, and `UserPromptSubmit` and `Stop` did not. `disableAllHooks` keeps ours from running. Without it the board would get a session without a prompt, which counts as [archived at once](collector.md#clocks).
- **Not `--disable-slash-commands`,** which the summaries use: then the answer is "/usage isn't available in this environment."
- **Git Bash makes a path of `/usage`,** and then the call is an ordinary prompt that costs tokens. Set `MSYS_NO_PATHCONV=1` to try it there. A program that starts `claude` itself is not affected.
- **The status line's command gets them as JSON,** `rate_limits` with `five_hour` and `seven_day`, each with `used_percentage` and `resets_at` ([documentation](https://code.claude.com/docs/en/statusline)). It is for Pro, Max and Ultra, after the first reply, and each can be missing. It is the user's own command, so using it would mean wrapping theirs, and the documentation does not say whether it runs in `claude -p` or in the Desktop app.
- **Hooks do not get them,** by the [documentation](https://code.claude.com/docs/en/hooks).

## Seen with the watcher

Six sessions of `claude -p` on Haiku, Windows 11, Claude Code 2.1.352:

- The tokens that the watcher counts from the transcripts are those that `claude -p --output-format json` reports, to the last one. With a subagent, they match a separate count over both transcripts.
- The hook input gave a window of 1,000,000 for Haiku.
- A subagent in the background gives two turns: a `Stop` while it works, its `SubagentStop`, then a `UserPromptSubmit` that nobody typed, and the second `Stop`.
- `SessionEnd` comes 0.3 to 0.4 s after the only `Stop`, before any summary can be written.
- With `--setting-sources ""` and `--settings <file>` only the hooks of that file run: its debug log names no other.
- A prompt goes before `--allowedTools`, which takes all that follows it.

## Remote Control

From the [documentation](https://code.claude.com/docs/en/remote-control) in December 2026, for [opening a session in its own app](design.md#opening-a-session-in-its-own-app). Not tried, but for what says so:

- A session with Remote Control on can be used from claude.ai and the Claude app, which can also answer its permission prompts and questions. Its address is `https://claude.ai/code/<id>`.
- `CLAUDE_CODE_BRIDGE_SESSION_ID` holds that ID, as `session_…`, in hooks and in the Bash tool, while the connection is there, since 2.1.199. It is not in the hook's input. The documentation never puts the two together into an address.
- **Seen:** 47 of 166 sessions in a recorded log had the variable in their hooks. **A terminal session has it and a Desktop session does not** (2.1.353 and 2.1.352, Windows): turned on and off with `/remote-control`, `UserPromptSubmit` and `Stop` had it in the terminal only while it was on, and in Desktop never. Nor did the Bash tool of two Desktop sessions with it on. VS Code was not tried.
- **The transcript has the ID too,** in terminal and Desktop sessions alike (2.1.352, not documented): a line of the type `bridge-session`, whose `bridgeSessionId` is `cse_` and 24 letters and digits. They are the same 24 as in `session_…`: in the terminal, the line after it (`system`, `bridge_status`) has the address, `https://claude.ai/code/session_…`. When Remote Control is turned off, another such line has an empty ID, so the last one tells how it is. In Desktop both were there before the next `UserPromptSubmit`.
- **The address opens the session on an Android phone** (Android 17, Claude app 1.261217.19, the same account signed in): the app took it instead of the browser, showed that session with its waiting question, and the question could be answered there. Without the Claude app it opens as a web page in the default browser, as on an iPad with iPadOS 17, which that app no longer supports.
- **A link does not change the account of the Claude app for Android** (1.261222.19, Android 17, 2026-12-24, signed in to two accounts). For a session of the account that is not in use, the app said that it is not available, with a button to use another account. `?org=` and `?organization_uuid=` with the organization's ID, `/code/cse_…` and `claude://code/session_…` changed nothing. Others [report the same](https://github.com/anthropics/claude-code/issues/106373), also for iOS.
- **Its own notifications do.** They open an entry of the app that links do not reach (`AppOnlyDeepLinkActivity`), which asks whether to change the account. Another app with Android's notification access that sent the `contentIntent` of such a notification got the same question. The notification's extra `com.anthropic.claude.notification.extra.SESSION_ID_HASH` is the SHA-256 of `session_…`, the ID of Remote Control, in hexadecimal digits, and `android.conversationTitle` is the session's title.
- It is turned on for a session with `/remote-control`, or for all of them in `/config`. It needs a claude.ai plan, not an API key.
- The Claude app can send a push of its own when such a session needs an answer, turned on in `/config`.
- **Links to a local session:** `vscode://anthropic.claude-code/open?session=<id>` opens one of the folder that VS Code has open. `claude-cli://` only starts new ones. `claude --resume` on a session that is still open starts a second process on the same transcript. `claude --desktop --resume <id>` opens one in the desktop app, but does not move one that is open in a terminal or still runs. The desktop app's own links are below.

### Links to a session in the desktop app

Tried on Windows with app 19.39161.1 and Claude Code 2.1.353, unless it says otherwise. The documentation names only links that start a new session, so any of these can change. On a Mac (macOS 27.3, app 19.39161.4) the first two work the same, by the app's log.

- **`claude://claude.ai/epitaxy/<app's id>`** brings a session that is in the app to the front. The ID is `local_…`, and the app gives out this link itself. The environment of the app's sessions has the ID in `CLAUDE_CODE_HOST_SESSION_ID`, and hooks inherit it: seen in `SessionStart`, `UserPromptSubmit` and `Stop` of a `claude -p` that had been given the variable, not yet in a hook of a Desktop session. A terminal session has none. A `claude -p` that a Desktop session runs inherits the ID too, so its link goes to that session.
- **`claude://claude.ai/code/session_…`**, with the Remote Control ID, opens a terminal session on the same computer without taking it over: the app focused that ID, and the terminal kept the session. For a session that is in the app, it goes to that session. Whether a question can be answered there was not looked at.
- **`https://claude.ai/code/session_…`** goes to the default browser, on a Mac too, since the app takes only `claude://` links.
- **`claude://resume?session=<Claude Code's id>`** goes to a session that is already in the app, with no duplicate. **Do not use it for a terminal session.** The app takes the session over even while the terminal has it open, both when idle and when waiting on a question. The question stays in the terminal, and both can then write to one transcript. From the app's code, it refuses only while Claude is working.
- `~/.claude/sessions/<pid>.json` has `entrypoint`, `status`, `hostSessionId` (the app's ID) and `bridgeSessionId` (the Remote Control ID) of each running session, in terminal and Desktop alike. It is not documented.

### The menus of the desktop app

Read in the code of app 20.3155.2 on macOS on 2026-12-28, and in the types of Claude Code 2.1.358. None of it was tried in the app.

- **"Open in", in the menu of a session in the list, takes no other app.** Its programs are two fixed lists: VS Code, Cursor, Zed, Windsurf and Xcode, found by the kind of link that they open, and Terminal, iTerm2 and Ghostty. No setting adds one. Requests for that were closed as not planned, such as [#53427](https://github.com/anthropics/claude-code/issues/53427).
- **A mod can add rows to the menu of a right click in the conversation,** with a hook on `ui.render` for the component `ContextMenu`. A `Button` runs a function of the mod, and a `Link` opens an `https:` address. Only the desktop app asks for them. A row is missing from a menu that opened before the mod answered.

### When the desktop app had a session in front

The app keeps a file for each of its sessions, `claude-code-sessions/…/*.json` in its data folder. Seen on a Mac on 2026-12-26 with app 19.56994.1, by reading alone. It is not documented.

- **`cliSessionId`** is the ID that the hooks have, and **`lastFocusedAt`** a time in milliseconds. 906 of 988 files had one.
- **The file is named after the app's ID of the session,** `<account>/<organization>/local_….json`: it was the same as `sessionId` inside in all 762 session files looked at. Each has half a megabyte, 300 MB together, so [the watcher](watcher.md#a-session-that-i-read-in-the-desktop-app) finds one by its name and reads no other. In the environment of a session of the app, which its hooks inherit, `CLAUDE_CODE_HOST_SESSION_ID` was that name, and the `cliSessionId` inside was the session's: seen in one session on macOS, 12/2026.
- **It is when the session was last selected in the app,** and nothing else moves it. Tried on 2026-12-26 with a recorder and a person at the Mac. The file was written about a second later.

| What happened | Did the time change? |
|---|---|
| another session was selected | yes, for the one that was selected; the one that was left kept its time |
| a new session was started with a prompt | yes |
| the session stayed in front | no |
| the app went behind another one, or came back to the front | no |
| a turn ended while the session was selected, with the app in front or not | no |
| I came back to the app after such a turn, with the session still selected | no |
| I sent a prompt in the selected session | no |

- **So a time after a turn's end says that I went to the session after it.** A time from before says nothing: I may have watched the turn end, or be away still. Of 177 sessions whose last word was a finished turn, 131 had a time after that turn's end, half of them within 1.4 minutes.
- **Not tried:** a second window, a prompt from the phone, and which ID the file has after a `/clear`. Nor was Windows: there, the app's data can be in [a private folder](platforms.md#the-desktop-apps-private-folders).
- **A second copy of the app** with a data folder of its own keeps its files there. On a Mac those are beside the usual one, as `Claude-<name>`. With a model of [another provider](https://claude.com/docs/third-party/claude-desktop/data-storage) the app uses `Claude-3p`.
- **On Windows, not seen here:** the watcher looks below `%APPDATA%`, `%LOCALAPPDATA%`, and the `LocalCache\Roaming` and `LocalCache\Local` of `%LOCALAPPDATA%\Packages\Claude_<hash>`. By reports of its users, the packaged app keeps `Claude\claude-code-sessions` in that `Roaming`. The page above names that `Local` and `%LOCALAPPDATA%` for `Claude-3p`.
- **`isArchived`** says whether the session is archived in the app, which [no hook tells](#writing-the-hook-into-the-settings).

## The list of this computer's sessions

`claude agents --json` prints the sessions that run on this computer, without a terminal and without a model ([documentation](https://code.claude.com/docs/en/agent-view)). Tried on 2026-12-25 with 2.1.358 on macOS. The watcher asks it [while an approval is open](watcher.md#an-approval-that-was-given).

- **It says when an approval is given,** which no hook does. While the dialog was open, the session had `"status": "waiting"` and `"waitingFor": "permission prompt"`. It was `busy` again as soon as I approved, 44 s before the command ended. So it could end the "Needs input" that stays until the `PostToolUse` of a long command.
- `status` is `busy`, `waiting` or `idle`. The documentation also names the waits `input needed`, `sandbox request`, `worker request` and `dialog open`; they were not seen.
- **Sessions of the desktop app are in it too,** as `interactive`, with the `sessionId` that the hooks have. One that was driven as the app does it (`--permission-prompt-tool stdio`) was `waiting` for as long as its request was open. In the app itself no approval was seen yet.
- It took 0.07 s. It lists only the sessions of its own config folder, so each account's folder has to be asked with `CLAUDE_CONFIG_DIR`.

## Mods

A mod is a plugin with a module of hooks that runs inside the session. High Raven has [one](watcher.md#the-mod). Before it, one that only logs to a port on loopback was tried on 2026-12-26 with 2.1.358 on macOS, in sessions of `claude -p`, and in one session each in a terminal, in the desktop app and in VS Code. By Claude Code's changelog, mods came with 2.1.287, and `session.state` and `promptCache` with 2.1.333.

- **It loads in all four.** `--plugin-dir` names the mod's folder in a terminal and for `claude -p`. For VS Code the variable `CLAUDE_CODE_PLUGIN_DIRS` did, in the environment that VS Code was started with. In the desktop app the mod was in the folder for mods that a session writes itself, and loaded when the turn ended.
- **Where a session runs:** `$.session.surface()` was `terminal` and `desktop` there, and null in VS Code and `claude -p`. Only the terminal called itself interactive (`isInteractive`).
- **`session.state` says when an approval is open and when it is given.** In the terminal it was `waiting`, with `permission prompt`, 34 ms after the tool's call began. When I approved, it was `busy` about 3 ms after the command started, by Claude Code's log, and 9.3 s before the command ended. In `claude -p`, where a program refused two requests, it was `busy` again about 10 ms after each answer.
- **A question is a wait too:** `waiting`, with `input needed`, about 10 ms after the call of `AskUserQuestion` began, and `busy` when I had answered, in the terminal and in the desktop app.
- **It stays `busy` while a subagent works in the background,** also after the turn that started it has ended.
- **A turn that is stopped:** `session.stop`, with `source` `user`, came 8 ms after Esc in the terminal and 10 ms after the stop in VS Code, by their logs, and 3 ms after a program's request in `claude -p`. `idle` and `turn.complete` with the reason `aborted` followed within 20 ms, in either order.
- **The end of a session** by `/exit` is `session.end` with the reason `prompt_input_exit`.
- **`session.measure` has the plan's limits** as numbers, with the time of the reset in UTC, from the first reply on. That account had only `seven_day` at the time.
- **It has the prompt cache** after each turn: whether it is warm, when it goes cold, for how long it lasts (`1h`), and how many tokens would be written again. After a subagent's requests, `$.session.usage()` still had the time of the session's own cache.
- **`turn.step` has the model and the effort** of each request, a subagent's too. `$.agent.list()` has each subagent's type, state and task, and with `parentId` the subagent that started it. One that has ended is no longer in it.
- **`agent.spawn` has the task** (`description`), the type and `parentAgentId`, and its result has the new subagent's ID, which its hooks carry as `agent_id`. `next()` answers when the subagent starts, not when it ends. Seen with a subagent of a subagent in `claude -p`.
- **`tool.call` hears a call that failed,** with `isError`. A call that was refused has it too, so the two look the same there.
- **A hook that fails is skipped.** With one that failed at every event, sessions took as long as without a mod, about 3 s. So they did with nothing listening on the port, and then the events were lost.
- **A listener that takes the connection and never answers holds up the end.** Three sessions of `claude -p` ended about 31 to 35 s late, though the mod waited for its requests only in `session.end`. With a limit on each request (`timeoutMs`) it was 0.4 s for 200 ms and 0.1 s for 50 ms: the middle of four sessions each, run one at a time, from the end of the turn to the end of the process. Not waiting in `session.end` saved half of the 0.4 s.
- **A mod can start a program,** with `$.process.run`, and it is a child of Claude Code as a hook is. The end of `claude -p` waits for one that still runs: 0.73 s from the end of the turn to the end of the process with one that ended at once, 0.69 s without a mod, and 1.70 s with one that slept for 5 s and had a `timeoutMs` of 1,000. These are the middle of three sessions each.
- **A folder in the config folder's `skills`** with a `.claude-plugin/plugin.json` is loaded as a plugin, called `<name>@skills-dir`, with no question and no command. Seen with `claude -p`.
- **`session.measure` names no limit for one model.** By the types, `kind` is `five_hour`, `seven_day` or a gateway's `spend_limit`, while `/usage` also has a week for a single model.
- **Not tried:** a mod from the `skills` folder in an interactive session, an approval and a stop in the desktop app, an approval in VS Code, the JetBrains plugin, and Windows.

- **A mod can answer a command,** also one that is a skill, with a hook on `command.run`. The session then shows the mod's name and its text. No model is called, and neither `UserPromptSubmit` nor `Stop` runs. Seen in `claude -p`.
- **It can answer the tool `Skill` too,** with a hook on `tool.call` that returns `result` with `success` and `commandName`, and says in `context` what the model should know.
- **`classic.Stop` has the commands in the background** (`background_tasks`), and the result of `Bash` the file with the output of one (`backgroundOutputPath`).
- **A value written with `lasts: "transcript"`** is there again in `session.start` when the session is resumed.
- **`$` goes only to functions declared at the top of the module.** With one inside `register`, `claude plugin validate` refuses the module, and in a session it did nothing and the chat said nothing of it.

### Acting on a session

A mod can also answer, send and stop. High Raven does none of it; [Answering from the board](running-sessions.md#answering-from-the-board) says what it would take. This is from the types that come with 2.1.358 and from the module of [agent-supervisor](https://github.com/mkh01/agent-supervisor), read on 2026-12-26. Nothing of it was tried.

| To | In a mod |
|---|---|
| allow or deny an approval | a hook on `classic.PermissionRequest` that returns `decision` with `behavior` `allow`, or `deny` and a `message` for the model |
| answer a question | a hook on `classic.PreToolUse` for `AskUserQuestion` that returns `allow` and `updatedInput` with the `questions` and `answers`, an object with the answer for each question's text |
| send a message | `$.prompt.submit({ text })`, which waits until the session is idle |
| send one into the turn that runs | the same with `wait: false` (2.1.333): it enters after the tool calls under way |
| write to a subagent | `$.session.send({ to: { agentId }, text })` |
| stop a turn | `$.turn.abort({ turnId })`, with the ID from `turn.start` |

- **`tool.check` cannot answer a question or approve a plan.** Its `allow` does not take the dialog away, since 2.1.292.
- **A message is framed** as sent by the plugin. With `asUser: true` the model reads it bare, and the transcript still names the plugin.
- **A message is not my word** for what Claude Code asks a person: only one with `consent`, sent in answer to my own press or command in that session, starts a turn that counts as mine (2.1.333).
- **A request ends after 30 s** by default (`timeoutMs`, ten minutes at most). To wait longer, agent-supervisor asks again and again. A hook may hold a question for 20 minutes in all.
- **A hook that fails is skipped,** so Claude Code then asks as usual.

## Sessions on other machines and in the cloud

Asked on 2026-12-22, for sessions that no hook of ours reports: could a computer list them, as Claude's own apps do? Yes, with little detail. Nothing is built; the plan is [M21](milestones.md#m21-sessions-elsewhere). Tried on Windows with Claude Code 2.1.353.

**No supported way gives their list to a program.** `claude agents --json` knows only the sessions of its own machine, and `claude --teleport` lists cloud sessions only for a person to pick from.

**`/list-agents` works.** It shows the user's [other sessions](https://code.claude.com/docs/en/cross-session-messaging), and those on other machines and in the cloud only while the session that asks is itself connected to Remote Control.

- With `claude -p` the program answers it itself: no model, no tokens, 5 to 50 ms, and about 0.3 s when connected.
- **To connect a `claude -p`:** run it with `--input-format stream-json --output-format stream-json --verbose` and write `{"type":"control_request","request_id":"…","request":{"subtype":"remote_control","enabled":true}}` to it, after one with the subtype `initialize`. It was connected within 2 s, said by a `system` message `bridge_state`. This request is not in the documentation of the Agent SDK. The setting `remoteControlAtStartup` and the flag `--remote-control` did nothing there.
- **A row is text for people:** `[idle]  ·  <name>  ·  Remote Control`. It has the name and `idle` or `busy`, and no machine, project, question, time, ID or address. The documentation adds `offline`, for a connection that dropped.
- While connected, names that no person chose and all folders are left out, of local sessions too.
- The session that asks is a Remote Control session itself while it runs. With `"enabled": false` and the end of its input, it was archived and gone from the list.
- From Git Bash, `/list-agents` as an argument becomes a Windows path, and so a prompt that costs tokens. `MSYS_NO_PATHCONV=1` prevents it.

**The private API is ruled out.** Claude's own apps and program use `https://api.anthropic.com/v1/code/sessions`, which [others have described](https://github.com/ThatCrispyToast/claude-rc-api/blob/main/API_REFERENCE.md) and we have not called. By that description it has all a board needs: whether the session works or waits for me, the question, a summary, the branch, the model, the tokens, and a stream of changes. But it takes only the login of claude.ai, and the [terms](https://code.claude.com/docs/en/legal-and-compliance) do not let other programs handle those credentials. It is not documented either, and has changed its address before. The public API's `/v1/sessions`, with an API key, is of another product, Managed Agents, and does not have these sessions.

**A hook in a cloud session** can come only from the repository's own `.claude/settings.json`, and only when the session has that one repository. By the [documentation](https://code.claude.com/docs/en/cloud-environments), its network reaches only the hosts that the environment allows. It would have to reach the collector over the internet, which the [design](design.md#the-collector-on-a-server) rules out. Not tried.

## Not checked yet

- A session over Remote Control: whether every event arrives as from a local one. Whether the hooks of VS Code get the variable.
- `/list-agents` with a cloud session, with a session elsewhere that waits for an answer, and from a session that stays connected for hours. Whether the one that asks shows in Claude's apps meanwhile.
- The GitHub MCP server from the command line, and `gh pr merge`'s output when it puts a pull request in a merge queue.
- The desktop app signed in to another account than the config folder: where this was tried, both were the same. The folder of the app when its own installer put it there and not the Store, taken to be `AnthropicClaude`. The processes above its sessions on macOS, where the watcher looks for `Claude.app` in the path. `claude auth status --json` on Linux, and with a key in place of an account.
- [`/usage`](#the-plans-limits) with an API key, with a 5-hour limit that is partly used, and on a Windows in another language.
- The desktop app's links with a session of another account than the app's, and whether they raise its window when it is hidden or closed.
