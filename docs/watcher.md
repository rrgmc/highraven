# The hook and the watcher

What runs on every machine. The decisions are in [design.md](design.md#the-apps), the events in [protocol.md](protocol.md), and the facts about the agents in [claude-code.md](claude-code.md), [codex.md](codex.md) and [antigravity.md](antigravity.md).

The rule above all others: **a session is never slowed down, broken or changed by being watched.** A failure here costs an event, never a turn.

## The hand-over

The hook posts this to the watcher on `127.0.0.1`, with the local token:

```jsonc
{
  "id": "…",              // random, made by the hook
  "at": "…",              // when the hook started
  "agent": "claude",      // from the command line, never guessed from the input
  "config_dir": "…",      // CLAUDE_CONFIG_DIR, or Codex's CODEX_HOME, or absent
  "remote_control": false,
  "remote_session": "…",  // CLAUDE_CODE_BRIDGE_SESSION_ID, or absent
  "app_session": "…",     // CLAUDE_CODE_HOST_SESSION_ID, or absent
  "app_account": { "email": "…", "organization": "…" }, // of the Desktop app, or absent: see Accounts
  "processes": [          // what ran the hook, the nearest first, at most 8; absent when it could not see
    { "id": 4711, "started": "…", "program": "…" } // started: as the system counts it, only to compare
  ],
  "process_place": "…",   // on Linux: the machine and the container in which these IDs count
  "version": "…",         // the hook's
  "input": { }            // the hook input, unchanged
}
```

- The watcher answers `202` with no body **before doing any work**.
- The whole hand-over has 200 ms, with no proxy. Anything but a `202` means the spool. A refused token or a malformed request also writes one line to stderr; no watcher running is normal, and says nothing.
- A test copy (`--data`) takes `--hand-over-ms`, up to 10 s, for a test of the hand-over itself on a machine so busy that the watcher's thread can wait longer than 200 ms for a processor. An installed hook ignores it.
- The port and the token are in `watcher/endpoint.json`, which the watcher writes when it starts, readable by its owner only: `{"port", "token", "stopped", "version"}`. The token is a new one at each start, so a hook that read the file just before is refused and spools. The port is 0 while the watcher does not run, and `stopped` is true only when it was stopped on purpose.
- **The hook sends only while the watcher holds its lock** (`watcher/instance.lock`). After a crash the file still names the old port, and a program that took it would get prompts. The system gives the lock back with the process, however it ends, so the hook tries it before it reads the file: free means that the watcher does not run. And the first thing that a watcher does with its lock is to take the old port out of the file. That costs under a millisecond. The watcher tries its own lock for 50 ms, since a hook can hold it for some microseconds.
- **The listener is open to every program of the machine,** so it reads 16 KB at most before it has seen the token, waits 5 s for that, and has room for 512 such connections. One more is dropped, and if it was a hook its event is spooled.
- The watcher's listener has a thread of its own, so an answer never waits for the work on another event. An event that was answered but not yet handled is spooled when the watcher stops.
- **What takes longer than 20 ms is in the spool meanwhile,** and its file goes when it is handled. A turn's end is held, and waits for its transcript, so without this a watcher that is killed then would lose the one event that says the turn is over. What was answered in the last 20 ms before such an end is lost: writing every event first would cost every tool call a write to disk.
- An agent can be started by another one, whose variables its hooks then have too. So the hook sends only those of the agent on its command line.
- A hook and a watcher of different versions still work together. The watcher logs the difference once.

### The spool

- One file per event, with the same content as the request, named `<microseconds>-<id>.json`, so that a plain sort gives the order of arrival. It is written as `.tmp`, then renamed. A `.tmp` that is a minute old was left by a hook that was killed: the watcher takes it when it is whole.
- The watcher takes the files in order when it starts, when an event of a session with spooled files arrives, and on a look every 30 s.
- Past its size limit, 256 MB, the hook deletes the oldest files first.
- A file is deleted only when its event was handled. The watcher keeps the last 20,000 IDs that it handled in `watcher/handled-ids`, so an event that came both ways counts once, also across a restart.
- A `SessionEnd` hook has 1.5 s for everything, and Codex's 1 s: it spools first, and starts the watcher only with time left.

### Starting the watcher

- A hook that found nothing listening starts the watcher, at most once a minute per machine, whatever the number of hooks (a small file with the time, under a lock).
- When the watcher is set to start at logon, the hook starts the same program as that entry, the app. It has no time to ask the system, so `watcher/start.json` names the program: `{"program": "…"}`. The watcher writes it when it starts and when the entry changes, and removes it when there is none. A program that is not there any more counts as none.
- Without such an entry, on macOS the hook starts the app when it is installed, by the program inside the bundle, so that the user sees that it runs.
- Stopping it from its menu or with `stop` leaves a mark that keeps hooks from starting it. The next start or logon clears it. A crash or a sign-out leaves none.
- The started process does not inherit the session's variables (`CLAUDE_CONFIG_DIR`, `CLAUDECODE`, the `CLAUDE_CODE_*` ones, `CLAUDE_PROJECT_DIR`, `CLAUDE_ENV_FILE`, the `CODEX_*` and `ANTIGRAVITY_*` ones), since it serves every session.

### Pausing

**Pause tracking**, in the menu of the collector's icon, or `highraven-collector pause`, makes the hooks of this computer do nothing: none sends, spools or starts the watcher. What happens meanwhile is lost, never sent later. `resume`, or the same entry, ends it.

- It is in `watcher/hook.json`, `{"disabled": true}`, which the hook reads at every event. So it counts at once, for sessions that already run too, whether the watcher runs or not, and it stays across restarts.
- A file of its own, since the hook reads it for every event, and `config.json` belongs to the watcher, which does not start with a wrong one. With a damaged `hook.json` the hook goes on as if there were none, and says so on stderr: events that are lost without a word would be worse.
- The hook still takes its input to the end, so the agent never writes into a closed pipe.
- `summary` and `link` refuse while it is paused, and say why.
- What the watcher already had still goes out, and the [notifications](design.md#notifications) still come: they are about the sessions of every computer. The icon has a dot, and its menu and `status` say that tracking is paused.
- A session that worked when the pause began stays so on the dashboards until it counts as [possibly stuck](collector.md#clocks), or until its next event.

### The mod

A mod is a plugin for Claude Code whose module runs inside the session ([what it can see](claude-code.md#mods)). Ours (`src/watcher/ClaudeMod`) watches, asks for [the reports at an interval](#reports-without-a-message-in-the-chat), and adds one row to a menu. It is installed with the hooks, and without it everything works, as with a Claude Code that is too old for it. It says five things:

| News | When | What for |
|---|---|---|
| `HighRavenState`: `busy`, `waiting` or `idle` | at each change | [an approval that was given](#an-approval-that-was-given) shows at once |
| `HighRavenDetails` with `cache`: when the prompt cache goes cold (`until`), and how many tokens the next prompt would then write again | after each turn | the section **Tokens** of the details window |
| `HighRavenDetails` with `agent_id`: a subagent's `task`, the few words that Claude wrote for it, and `parent_id`, the subagent that started it | when one starts | the section **Subagents** there |
| `HighRavenProgress`: the line of a report (`text`), the interval, its end, and whether the reports are `paused` or `ended` | at the interval that I set | [how far it is](protocol.md#progress) |
| `HighRavenSummary`: the same, with a short status as `text` | at the interval that I set | its summary, as one that I asked for |

- **The row "Open in High Raven"** is in the menu of a right click in the conversation, in Claude's desktop app only. It runs [`highraven-collector open`](#on-demand) with the session's ID, so it takes no turn as `/highraven-open` does. When that fails, the app shows the command's error for a moment. The menu of the session list, with its **Open in**, [takes no row from anybody](claude-code.md#the-menus-of-the-desktop-app). For a session over SSH the window is on the other computer.
- **It speaks through the hook's program,** started with `--live-only`. So the limit of 200 ms, the token and the pause are the same, and the mod has no connection of its own. Its input is that of a hook, with one of the names above as `hook_event_name`. The task and the text of a report are the only texts of the session in it, and are cleaned [as any other](#what-is-hidden-in-a-text).
- **It is never spooled,** and does not start the watcher: old news of this kind is none.
- **The state is no event:** nothing goes out for it by itself. The details go out as [`details`](protocol.md#details). An unknown session stays unknown with both.
- **Lost news is not said again.** A subagent whose task got lost shows its type, and the next turn's end has the cache anew.
- **The session does not wait for it,** except at its end, for as long as the program runs. The mod gives it 500 ms, one after the other, so that two changes arrive in their order.
- **It is a folder,** `skills/highraven` in the config folder, which Claude Code loads by itself in new sessions. Only files with our mark are changed or removed. One that someone else wrote stays, and then ours is not there.
- **`install`** or the button in **Coding Agents** puts it in, or right, with the hooks. `uninstall` takes it out with them.
- **Tried** on macOS with Claude Code 2.1.358 and `claude -p`, where a program answered: the event had a time 24 ms after the answer, and the next command ended 9 s later. The answer was a refusal, after which the session works again too. An approval, a session in a terminal or in an app, and Windows were not tried.
- **The plan's limits still come from `/usage`:** a mod is told only of those for 5 hours and for the week, and not of those for one model.

#### Reports without a message in the chat

`/highraven-progress every 10 minutes` and `/highraven-summary every 10 minutes` are answered by the mod. The skill's own way, [a scheduled prompt](#on-demand), is a turn in the chat for each report, and [no setting hides it](claude-code.md#a-report-that-does-not-show-in-the-chat).

- **Setting it up** takes no turn and no model: the mod shows one line that says so. `stop` does the same. When Claude takes the skill by itself, as I asked in other words, the mod answers that call too. Only an interval that the mod does not understand, or one of more than a day, goes to the skill. So does the command without an interval, whose reply shows in the chat.
- **At the interval** the mod asks the session's model with `$.model.fork`: the conversation as it was last sent, and one question behind it. Each of the two has its own question, interval and end, and both can run in one session. Nothing of it is in the chat or in the conversation. It works during a turn too, so the session needs no [milestones](#on-demand).
- **What the model cannot look up** the mod puts into the question, as no tools work there: the time, the last report and its age, the calls that run now, and the commands in the background with the last 300 characters of their output.
- **It asks only when there is something new:** a turn or a subagent runs, something ran since the last report, or a command runs in the background. When nothing goes on after a report, that report names no interval, and the reports pause. The next turn takes them up again, and the watcher tells the collector so with that turn's start ([`resumes`](protocol.md#fields-by-type)), for both when both had paused. An open question or a review therefore costs nothing, and the box with a question stays in the chat.
- **A server that was left running** would keep it asking. So the model says `WAITING` in a line of its own when nothing that runs moves the work on, and the reports pause then too.
- **It ends** at the second 100% in a row with nothing running, or for a status at the second one with the line `DONE`, after the duration, or with `stop`. The first only pauses the reports: Haiku once said it with two of three parts still to do. With `forever` they go on.
- **The interval is kept with the conversation,** so it goes on when the session is opened again.
- **What it costs:** each report reads the whole conversation on the session's model, nearly all of it from the cache, and writes a few lines at most. A session that sends both pays for both. It asks for low effort. When the model writes the cache anew for that, the next questions ask for none.
- **Tried** on macOS with Claude Code 2.1.358: the question on a timer in the desktop app, idle and during a turn, and all of it in `claude -p`.

## Handling an event

1. Drop it if its ID was already handled.
2. Put it on its session's queue. Events of one session are handled one at a time, in the order they arrived; sessions run beside each other.
3. Record it in the session cache: the prompt, the reply, the question, repositories, waits.
4. Translate it into neutral events, through the agent's adapter.
5. Apply the throttle.
6. Add repositories, the question, the CI wait and tokens, as they apply.
7. Put it on the queue of every paired collector.

### The agents

One `Agent` (`src/watcher/Agent.h`) for each, found by the name that the hook brings. It says:

- what a hook's input means, as a neutral event, with what the rest of the watcher needs: the prompt, the reply, the question, and the tool call as a command line, the paths in it, a pull request it makes the session's, and waits on CI;
- what it can report at all ([capabilities](protocol.md#capabilities)), when that is not everything: it goes out with the first event of each session, and again when it changes;
- how its transcripts are read: which lines count, and what a line adds;
- the project of a worktree that it made itself;
- [which process](#when-the-process-ends) above the hook ends with the session, if any;
- which file holds its hooks, which events we use, how a command is written there, and whether ours are in a group with our name; the editing of the file is the same for all;
- which config folders there are, and which one is meant when none is named;
- what the user still has to do after installing, and whether the agent runs the hooks.

What a hook cannot say, the event marks as being in the transcript. The watcher reads it and then drops the event or sends it: whether a model answers an approval, and whether a failed request ended the turn. Antigravity's reply is only there too.

### When a format changes

Much of what the watcher reads is not documented by the agent: its own tools, its transcript, the IDs of its app. Any update can change it. So every reader checks that what it looks for is as it is known to be (`FormatCheck`), and what is not counts as not said:

- **Nothing is guessed and nothing is held up.** The event goes out without it. A list of tasks that cannot be followed any more is taken away, and token counts stay as they were.
- **A field that may be missing is no change.** Only what is always there, or is there in another form, counts.
- **It is told, once for each thing and agent:** as a warning in the log, which names the missing field and never what was there instead, in `status`, and in the tray's menu. The session says it too, in `unreadable`, for its [details window](design.md#session-details). An answer about an [account's usage](#account-usage) belongs to no session: the panel says that it cannot be read. The tray's icon stays as it is, since all else works.
- **It goes away by itself** with the next one that can be read.

A whole transcript with no reply in it, after a turn that ended, counts as one whose lines have changed. A hook without its event's name or its session's ID makes no event, and is told as well.

### What still waits

[Codex asks without stopping](codex.md#what-happens-and-what-the-hooks-say), and a tool's end tells the collector that nothing is asked any more. So while such a question is open, the watcher keeps the session's own tool ends back. The answer, another prompt, or breaking the turn off ends it. A turn that ends meanwhile ends with the question.

Codex also runs several tool calls at once, and one can wait for an approval while another ends. The watcher remembers which calls wait, by tool and command, and keeps the end of any other one back. A declined call has no end of its own: it is over once the transcript shows another reply of the model. Of a subagent, any end of its own tools counts.

A tool's end that is kept back and has a pull request link goes out as `pr.link`.

### A turn's end

- **A `Stop` is held for 300 ms** from its arrival. A `PostToolUse` of the main thread that arrives meanwhile goes first, unless a new prompt, start, end or stop came before it. That is how a question or a wait armed at the last moment is not missed. Each move is logged with its gap, to see whether 300 ms is right. The turn's end then takes the time of that tool's end when it was the earlier one, since the collector goes by the time.
- **The transcript read waits** up to 3 s for the turn's last reply to be whole, trying again every 20 ms. Not for a turn that was broken off: its reply may never come.

- **A question that closes the reply** counts as one that the turn ends with ([the rule](claude-code.md#questions-at-the-end-of-a-turn)), when the agent has asked nothing itself. Codex's `Stop` carries the reply, and Antigravity's is read from the transcript. The event then says that it is a guess, with the origin `text` and the confidence `inferred`, whatever the agent. Only that question leaves the machine, as a question always does, and nothing else of the reply.
- **Work that goes on after it** is `background` on the event, when the agent says so, at every turn's end, with a question or without (M20). From Claude Code's `background_tasks`: a task that is not a subagent and is `running` is `background`, except a command that [watches CI](#waits-on-ci) and the [watch on an artifact](claude-code.md#work-in-the-background) that the session published; the subagents that are not over are counted, as `running_subagents`. The key's absence says nothing, and sends neither. Nothing else of the list leaves the machine: no command, and no description. Antigravity starts again by itself when that work is over, in a way that looks like my last prompt sent once more. Then it goes out as a `tool.end`, and is no new prompt. A real prompt with the same words just then is taken for it too. The end of a tool that comes after such an agent's turn says nothing of the session, so it is not sent.
- **The agent's own prompt.** When its work in the background ends, Claude Code goes on by itself with a prompt that begins with `<task-notification>`. The Desktop app begins one with `<ci-monitor-event>` when it tells of CI, and a message of another session or agent has [a first line of its own](claude-code.md#prompts-that-nobody-typed). That is a `turn.start` as any other, so the session is `working` again, but with `own`. It is no title, it is not kept among my prompts, and it leaves the session's waits on CI and its list alone: I asked nothing. A prompt that is not surely the agent's own counts as mine. The beginnings were seen in transcripts, not in the hook's input: they are `kOwnPromptTags`, `kPeerPreamble` and `kPeerTags` in `src/watcher/ClaudeAdapter.cpp`. Whether `Stop` counts subagents was not checked on a real session (M20 step 1), and is `kStopCountsSubagents` there. Codex and Antigravity have no such prompts that are known, so nothing is sent for them: when Antigravity goes on by itself, that is a `tool.end`, as above.
- **A prompt that no hook tells of.** Antigravity has no hook for a prompt, and calls its model as before when I type one into a turn that runs. So at each call the watcher reads what is new in the transcript, and looks for [what I typed](antigravity.md#the-transcript). A new one is a `turn.start`, with the time of that call. The same words count as often as I type them.
  - **The hook counts where the transcript says nothing:** at the first look, as what is there can be old, and when the file cannot be read. When the hook names a prompt before the transcript has it, the two are one.
  - **One of our skills** that is typed into a turn that runs begins none: its reply is that of the work.

### A tool that is about to run

Only [an agent that cannot announce an approval](protocol.md#guessed-waits) has a hook before every tool, and sends `tool.start` with the time for which silence means nothing. It waits 1 s here: when the tool has ended by then, nothing was asked, and it is dropped. So a session that reads a hundred files does not send a hundred events. A later `tool.start` that went out lets the tool's end pass the throttle, or the collector would guess a wait that is over.

### A session that was archived

Antigravity's app has no hook for a conversation that I archive, and its process goes on with the others. So the session would stay on the board until the app is closed. The app [notes the archive in a file](antigravity.md#the-archive), and the watcher looks there (`src/watcher/ArchivedSessions`):

- **Every 10 s,** at all sessions of such an agent that the watcher knows, and only while there is one. A look has 2 s. What was archived while the watcher was not running is found after its start.
- The end is a `session.end` with the reason `archived`, the origin `protocol` and the time of the archive. The same archive gives the same event ID, so one that is sent again counts once. From then on the session is [hidden after an hour](collector.md#clocks), as any that ended.
- **Only an archive that is newer than the session's last event counts,** so a session that went on after it stays.
- **What the session left says nothing any more,** such as the end of a command that still ran, or of its turn: it would set the session working again. Only a new turn brings it back. The watcher knows this for a day, and not after a restart.
- When the file cannot be read, the session stays, as before.

Claude's Desktop app needs none of this: archiving a session there [ends it](claude-code.md#hooks).

### A session that I read in the desktop app

No hook tells that I look at a session. Claude's desktop app notes in a file of each session [when I last selected it](claude-code.md#when-the-desktop-app-had-a-session-in-front), and the watcher looks there (`src/watcher/SelectedSessions`). When that was after something new, the event [`seen`](protocol.md#seen-and-unseen) goes out, and the session is no longer [unseen](collector.md#seen-and-unseen).

- **Only while a session of that app has something new:** its turn ended or failed, it asks me something, or a subagent ended that the turn had left. My next prompt ends the looking. So does breaking the turn off, an answer to what it asked, or its end. A turn that only reports is not new, and the agent's own prompt ends nothing.
- **`until` is the time of the session's last event before the selection.** What came after it is still new, and is looked for further. With nothing new left, nothing more is read. A selection from before the news says nothing, since I may have been away when it came.
- **When:** first 3 s after the news, then each time after a twentieth of the time since, between 3 s and 5 min: some 100 looks in the first hour, and 12 in each one after. So a selection within the first minute is told within about 5 s, as the app takes a second to write its file.
- **It ends 7 days after the last news,** or when the watcher forgets the session ([the cache](#the-session-cache)). The times of the news are in the cache, so a restart goes on with them.
- **Only one file:** the app's ID of the session, which the hook brings, is the file's name. It is looked for in all data folders of the app when something new happens, and again only while there is none. A look asks for its time and size, and reads it only when they have changed. The others are never read: they are half a megabyte each. The same name in two folders is two files, and the later time counts.
- **Two values are used,** the session's ID and the time, and nothing else is kept. The ID has to be the session's own, as a `claude -p` that a session runs brings the app's ID of that one.
- **What it cannot use says nothing:** no folder, no file, no time, half a file, a list, or a time that is still to come. The session then stays unseen, nothing is logged, and the next look tries again. A look has 2 s, in a thread of its own, and holds up no event. Nothing is written to the app's folders, and on Windows an open file is not in the way of the app replacing it.
- **What leaves the machine** is only the event, with the time at which it is sent and not that of the selection.
- **It is no sign of life:** it goes to the queue of every collector, behind what it is about, past the throttle, and counts neither as the session's last event nor as use of its account. An event that cannot be queued is tried again with the next look.
- **Not in a test copy, nor while tracking is [paused](#pausing).** There is no such app on Linux.

**What it does not tell:** news that comes from the clock alone has no event, so a selection before it does not cover it, and one after it only tells of the last event. That is a turn that left work in the background, [when that work goes quiet](protocol.md#background), and a question that waited for such work.

### Turns that end without a word

Some agents say nothing when I break a turn off, and the session would seem to work, or to wait for me, until its next event. Their transcripts do say it, so the watcher looks there (`src/watcher/BrokenTurns`):

- **Antigravity:** I cancel a turn, or decline an approval over ACP.
- **Claude Code:** I press Esc, stop the session in the app, or decline an approval without a word ([what it writes](claude-code.md#a-turn-that-is-broken-off)). Its hook `Interrupt` says so at once, and then nothing is looked for. The transcript is for an older version, and for a session that ends before the hook has run.

How it looks:

- **Only while a turn is open and silent.** The first look is 3 s after the session's last event, and the next ones each after a tenth of the silence so far, between 3 s and 5 min. A wait of an hour is some 60 looks.
- **Only at the last step,** in the last 256 KB, and only when the file has changed since the last look. For Antigravity that is the last line. Claude Code writes lines of other kinds behind it, so there the search goes back to the last one of the conversation. A look has 2 s.
- **What counts** for Antigravity: a step that was canceled and is not older than the turn, or the failed step of the very call that nothing was heard of since. A tool that fails is no end. For Claude Code: the line that says so, when it is not older than the turn's prompt and nothing of the conversation follows it. A command such as `/model` is nothing of the conversation. The line has to be 2 s old, since another one may follow it.
- The end is a `turn.end` with `cancelled` and the origin `text`. It has the time of that line, and the same ID for the same turn, so one that is sent again after a crash counts once. When the session goes on meanwhile, nothing is sent.
- **Not known:** whether Claude Code reports the end of the subagents that such a break takes with it. If it does not, the session shows "Background" until the collector [drops them](protocol.md#background).

### What an approval is for

An approval says in a few words what it is about, as the question of its `input.required` (`src/watcher/ApprovalText`): "Run git push?", "Edit main.cpp?", "Open github.com?", "Use WebSearch?". So the lists, the notifications and the phones show it as any other question. For Claude Code and Codex.

- **Of a command line only names leave the machine:** those of its programs, at most three. For some known ones, such as `git`, `gh` and `npm`, also what they are told to do: "Run gh pr merge?". Of any other program the first word could be a password.
- **Never an option, a path, or anything in quotes,** nor the lines of a here-document or a comment. A file has only its name, and a web page only its host.
- **"…" says that there is more:** a fourth program, one whose name is in a variable, and a command inside another one, as in `echo $(…)`. When nothing can be named it reads "Run a command?". Only `cd`, conditions and loops go unsaid.
- **It is not enough to approve by.** `git push` and `git push --force` read the same. The agent shows the whole command, and there it is answered.
- **Antigravity has none:** its status line says that an approval is open, and not of which call. A [guessed wait](protocol.md#guessed-waits) has none either.

### An approval that was given

Claude Code's hooks say that an approval is asked for, and then nothing until the tool has ended, well or with an error. So a session would show "Needs input" for as long as an approved command runs. Its program lists what its sessions do, so the watcher asks that (`src/watcher/AnsweredApprovals`, [the list](claude-code.md#the-list-of-this-computers-sessions)):

- **Only while an approval is open.** The first look is 0.3 s after it was asked for, and the next ones each after a tenth of the wait so far, between 1 s and 15 s. A look takes 0.07 s, and has a limit of 5 s. Sessions of one config folder share it.
- **The list must have shown the session as `waiting`,** and then as `busy` twice, half a second apart: between two approvals it can be `busy` for a moment. A version that never says `waiting` changes nothing, and after a minute it is asked no more.
- Then a `tool.end` without a tool goes out, for the subagent that asked if it was one, with the origin `protocol`. When the session has gone on meanwhile, nothing is sent.
- **When it fails** three times in a row, that approval is left alone, and the end of its tool ends the wait as before. So it is for an approval that I gave before the first look.
- Only for a config folder that [Claude Code may be run for](#accounts). Of the list, which has names and folders, nothing is kept or sent.

**With [the mod](#the-mod)** the session itself says that it waits, and that it works again. Then the list is asked only every 15 s, for news that got lost. The approval counts as given half a second after the session worked again, for the same reason as above. This also works in a config folder that Claude Code may not be run for.

**Antigravity's command line** tells its [status line](antigravity.md#the-status-line) whether an approval is open, over and over, and our hook hands that over:

- Only a change is news. An approval that opens is an `input.required` with the tool that began last, and one that closes a `tool.end` without a tool, both with the origin `protocol`.
- While a question is open it counts for nothing, and neither does what is older than the last event of the session.
- **In a turn in which it has spoken, the session's own `tool.start` is not sent,** as that is only there [to guess from silence](protocol.md#guessed-waits). In the app, which has no status line, and for subagents the guess stays.
- The hook sends it only while the watcher runs. It is never spooled, and does not start the watcher: old news of this kind is none.

### What can block

All of this runs in one thread, driven by its event loop. Finding repositories (2 s at most), asking git (2.5 s) and reading a transcript (5 s) run aside, on 8 threads. What is not back by then is left behind, and its event goes on without it, so something that hangs holds up its own session only.

### When the process ends

An agent that is killed or crashes says nothing, and some never do. So the watcher watches the process of every session, and when it is gone sends `session.end` with the reason `process_exit` and the origin `liveness`. A wrong end is worse than none: where it is not sure which process it is, there is no such end.

**The hook names the processes above it,** without knowing any agent, and the watcher's adapter picks one. The watcher cannot look for itself: when it gets an event, the hook, the shell between and the agent can be gone, and a spooled event comes hours later. Asking each process for its parent takes 0.3 ms for seven of them on Windows, of the 17 ms that a hook lives there, and 0.02 ms for four on Linux (`task bench-hook`), so nothing has to list them all.

| Agent | Its process |
|---|---|
| Claude Code | the nearest program `claude`, or one in its `claude/versions` folder. There is [one for each session](claude-code.md#processes) |
| Codex | the nearest `codex`, unless it is [the one that all terminals share](codex.md#processes): its parent is another `codex`, or gone, or its path has `app-server-daemon`. There only `SessionEnd` counts |
| Antigravity | the nearest `agy` or `language_server`. The app runs all of its conversations in one, so its end ends them all. Not the `agy server` that all terminals share: its parent is another `agy`, or gone. Such a session has no end |

- **Only shells may be between** the hook and the agent. Any other program means that it is not known, since it can itself run inside another session. So Claude Code run by `node`, as an npm package, has no end by its process.
- **A process is its ID and its start,** since IDs are used again, on Linux with the boot too. One that cannot be looked at, as another user's or in another container, is not gone: nothing is known of it.
- **The newest event says which process it is,** by its time and not its arrival. A session that was resumed in another process does not end with the old one. An event of an older hook, or of one that had lost its parent, changes nothing.
- **The watcher waits 3 s** after the end, for the agent's own `SessionEnd` and for a process that takes the session over. Then it takes all that is in the spool and lets the session's queue run empty, and looks again. When its own `SessionEnd` still comes later, it is dropped.
- **What ended while the watcher was not running** is noticed when it starts, also after a restart of the computer. Nobody knows when that was, so the event has the time when it was noticed, and `last_seen_at`, the time of the session's last event.
- **The programs above that process also say whether it is in a terminal** that [can be shown](design.md#showing-the-terminal): Windows Terminal, a console host, or only shells up to Explorer, since Windows gives a program started from there to the user's terminal without being its parent. It is kept with the process, and every event says it (`open.terminal`).
- The same end has the same event ID, so sending it again after a crash changes nothing. The session is forgotten only when its end is safe in the queue. Until then it is tried every minute.

### The heartbeat throttle

`PostToolUse` comes with every tool call, or `PostToolUseFailure` when it failed. Send at most one per session every 30 s (a setting), except:

- the first after any state but `working`, so that approving a permission clears the wait at once;
- one that carries a pull request link, a changed list of repositories or branches, or a list of tasks that is changed or [confirmed](protocol.md#how-old-a-list-of-tasks-is);
- one with a new title from the agent's own file;
- one with which [paused reports](#on-demand) go on;
- a subagent's first after its own question, which the tools of the others do not use up;
- the end of a tool whose [start went out](#a-tool-that-is-about-to-run);
- the session's own first after its turn ended, also when a subagent has worked since.

## The session cache

Per session, in a file readable by its owner only, and **never sent**:

- the last 5 prompts (2,000 characters each) and the last reply (4,000), for the summaries and [how far it is](#how-far-it-is-automatically);
- whether either changed since the last summary, and when summaries were tried and sent, and the same for how far it is, with the last report;
- the open question, and the CI waits;
- when something happened that I may [not have seen](#a-session-that-i-read-in-the-desktop-app), for a session of the desktop app;
- the list of tasks with when it began, what cannot be read, and whether the collector was told of both. A session that is resumed after its end has lost its list here, while the collector still has it. The first change to it that is not a whole list, or my next prompt, then sends an empty list, as the old one would stand still for good;
- the repositories, the transcript positions, the token totals, the ID of Remote Control, and the title that the agent's app shows, where a file has it before a hook does ([Claude Code](claude-code.md#the-title)) or [only a file has it](antigravity.md#the-title);
- the process that runs it, whether that is in a terminal, the time of its newest event, and its link in the agent's own app;
- for an agent whose turns can end without a word: the open turn's place in the transcript, a hash of the last prompt, and how far the transcript was read for prompts.

An entry goes when the session ends, or after 24 hours without an event. With a process to watch it stays for 30 days, or the end of a session that was left open over a weekend would be missed. Nothing that outlives the session may create it again.

## Accounts

The watcher says which account a session runs under, and the collector has [its name](collector.md#accounts). An event carries an ID and a place to recognize it by, such as `~/.claude-work` (`src/watcher/AccountIds`):

- **The ID is a hash** (SHA-256, cut to 32 digits) of the agent, the email address and the organization's ID that the config folder is signed in to. So it is the same on every machine, whatever the folder is called. The address itself stays on the machine, also out of the log. Who knows an address and its organization's ID can check whether an ID is theirs, so it is no secret, only not readable.
- **Claude Code is asked,** with [`claude auth status --json`](claude-code.md#accounts): for each folder with our hooks when the watcher starts, at a session's start when the last answer is over a minute old, and else once an hour. The program is the one that [writes the summaries](#automatic).
- **No event waits for it.** One that comes before the answer goes without an ID, and the session's next one has it. When Claude Code cannot say, the session keeps the one it had. An answer that [cannot be read](#when-a-format-changes) is told: without the address it would pass for a key, and without the organization for another account.
- **Only for folders that are noted,** or the usual one: what a hook names is no reason to run a program on it.
- **Without an address,** as with a key, or for Codex and Antigravity, the folder stands for the account: a hash of the agent, the machine and the folder. It differs on each machine, and the collector can give several IDs one name.
- **A session of the Desktop app** runs under the app's own sign-in. Its hooks have it in `app_account`, which counts only when the app's program is directly above the session's `claude`: a session started from inside it has the same variables, but the account of its folder. With no processes to see, the session keeps what was known of it, else it is the folder's.
- **A test copy** runs no `claude` that its config does not name, so there every folder stands for its account.

## Project

- A project is the last two segments of the git remote (`example/shop`), so one repository is one project on every machine. Without a remote it is the main repository's folder name, then the folder's own.
- Inside `<repo>/.claude/worktrees/<name>`, it is `<repo>`'s.
- The full name is kept beside it (`github.com/example/shop`, `gitlab.example/group/sub/shop`), since GitLab groups nest: the remote without scheme, user and `.git`, with an http port kept and an ssh port dropped.
- Both are remembered per folder, in `watcher/projects.json`, and asked again after a day, or after 10 minutes where there was no remote. `git` gets 2 s. When it times out, the event says no project, and the collector keeps the one it has.
- A name found from a remote stays when the remote or the whole folder is gone, as after a merged worktree is deleted. A folder that is still there but in no repository any more, since its `.git` was deleted, gets its own name within 10 minutes, at the session's next event.

## Repositories

A session can work in several, such as one started in a folder that holds many.

- **Finding them.** From `cwd`, and from each path in a tool's input: `file_path`, `path`, `notebook_path`, and in shell commands the folder after `cd`, `chdir`, `Set-Location`, `sl` or `git -C`, at the start and after `&&`, `||`, `;`, `|`, `&` or a line break. Each `cd` moves the folder that later paths start from, until one that cannot be resolved (`cd -`, a variable). In Git Bash on Windows, `/x/folder` is a drive. The repository is the nearest folder upward with a `.git` folder or file. A worktree is a repository of its own.
- **Only where it works.** Sessions look into each other's worktrees: for a build, a diff, a test's log. So another worktree of a repository that the session already works in counts only once the session starts there, moves there (`EnterWorktree`), edits a file there with a tool, or runs `git commit`, `push`, `merge`, `rebase`, `cherry-pick`, `revert` or `am` there. `cwd` alone does not say so, since it [follows `cd`](claude-code.md#events-used). Files that only a shell command changed are not seen until they are committed. Once it counts, a look is enough to keep it.
- **Not on other servers.** On Windows, only looking at `\\server\share` signs in to that server, and one that is not there takes seconds. So such a path counts only when the session itself works on that server. The same goes for what the `.git` file and `commondir` of a repository lead to, which may be a stranger's: git is not asked there either. A drive that is connected to a server counts as being on it.
- **Reading one,** with no git process: a `.git` file leads to the worktree's git folder, and its `commondir` to the main one; that is also how a worktree is told from a main checkout, which a submodule is too. `HEAD` holds a branch or a commit. The commit of a branch is in its loose file, else in `packed-refs`. What cannot be read is sent with no branch. Only files are read, never a pipe or a device, and of `packed-refs` the first 64 MB.
- **Looked at or changed.** The time of the last touch counts any of these. The time of the last change counts only an edit with a tool, or one of those `git` commands: the UIs [put the changed ones first](design.md#the-order-of-repositories). Both are renewed at most every 10 minutes.
- **Remembering them.** At most 10 per session, the most recently touched first, each dropped after a day untouched, or at the next event once its folder is gone, as a worktree's is after the merge. One that is there but cannot be read stays. Branches are read again for every event, since they change under a session.
- **On the wire,** `dir` is relative to `cwd`: `.` for the nearest repository holding it, a relative path inside it, and only the folder's name for one outside, such as the main checkout around a worktree, so no other absolute path is sent.
- `SessionEnd` sends none.

## Pull requests

A session's pull requests come from its own actions, so reading someone else's does not link it.

- **Which calls count.** Shell commands with `gh pr create|view|checks|merge`, `glab mr create|view` or `git push`; MCP tools ending in `create_pull_request`, `create_merge_request` or `pull_request_read`; and the Desktop app's `bind_pr`.
- **What is taken.** `https://<host>/<owner>/<repo>/pull/<n>` and `https://<host>/<path>/-/merge_requests/<n>`, rebuilt from their parts, with anything after the number dropped. Not `…/pull/new/<branch>`, which `git push` prints before there is one. At most 5 per event, and never the output itself.
- **By hand:** `highraven-collector link --pr <url>`, run in the session, for what the hooks did not see.

### Waits on CI

- **Armed by** the Desktop app's `set_auto_merge` (`enabled`) and `set_monitor` (`auto_fix`), `gh pr merge --auto`, `gh pr merge` whose output mentions a merge queue, and `glab mr merge --auto-merge` or `--when-pipeline-succeeds`. Turning one off ends only that kind of wait on that pull request.
- **A watch left running.** A command still `running` at the end of the turn is a wait while it runs when it watches CI: `gh run watch`, `gh pr checks --watch`, `glab ci status --live` or `glab ci trace`, or a loop or a `sleep` with `gh run|pr|api` or `glab ci|mr|api` in it. Its pull request is the link it names; `ci` when it names a pull request only by its number; else `run`. It is not other work in the background, and the next turn ends it, since the agent goes on when the command ends.
- A new prompt clears them, except those of our two skills.
- Every `turn.end` carries the newest wait that names a pull request, else `ci` when one does by number or not at all, else `run`.

### Tags

A release is set off by pushing a tag, and it holds no pull request. So the tags that a session pushes are sent too, and the collector follows [their checks](collector.md#tags).

- **Which calls count.** `git push` of `refs/tags/<name>`, of `tag <name>`, or of a name that looks like a version (`v1.7.0`, `2.0`), also after `-C`, `cd` or `pushd`; and `gh release create <tag>` or `glab release create <tag>`, which push it, but not a `--draft`, nor a deletion.
- **Which repository.** The remote's, from the folder that the push ran in, as for [repositories](#repositories). A remote other than `origin` counts only when the output names its address. A release names it in its output.
- **Variables.** `R=/code/shop; cd "$R"` is followed when the same call sets the variable to a plain text, with or without `export`; `$HOME` is known too. A variable that is set inside a condition or a loop, or from the output of a command, is not known, and neither is one set PowerShell's way. While the folder is not known, a tag counts only when the output names both the tag and its address: no tag is better than one on another repository.
- `[new tag]` lines of the output are read too, so a tag pushed by `--tags`, `--follow-tags` or a name of its own is found, but only one that the remote did not have. A `-q` push has no output, and is found by its command alone.
- At most 5 per event. The name leaves the machine as a branch's does, and nothing of the output.

### Pushes to a branch

Work can also land with no pull request: a session merges on its own computer and pushes the default branch. So the branches that a session pushes are sent too, each with the short commit that git names. The collector knows which one is the default branch, and [works out the rest](protocol.md#work).

- **Which calls count.** `git push`, by the lines that it writes: `1a2b3c4..5d6e7f8  HEAD -> main`, a forced one, and `[new branch]`. Not what was rejected, and not the same lines of a `git fetch` or a `git pull`, which stand below `From`. A `-q` push writes nothing, so there the branches that the command names count, unless the output tells of a failure.
- **Which repository.** As for [tags](#tags). When one call pushes to several, each line goes by the address above it.
- **Not found:** a push inside a script, and a `-q` push that names no branch.
- At most 5 per event.

## Tokens

- On `Stop`, read the transcript from where the last read stopped, add each new reply's use once, and take the context size from the last reply. On `SubagentStop`, add the subagent's file: it counts towards the use, not the context.
- Keep the position and the last reply's ID per file. Skip a line over 64 KB unless its start shows a reply. Leave a line still being written for the next read. Read a file that got shorter from its start. A transcript is any file that the hook names, but not a device, nor one on another server than those of the session's folder, its agent's settings and the home folder.
- **A fork of a Claude Code session** has a transcript that [begins with a copy](claude-code.md#the-transcript) of the other one's. Replies older than its `SessionStart` with `fork` do not count as its use. The context size still comes from the last reply, copied or not. A fork whose start was missed counts them.
- The model, its effort and the window come from the hook's input. The effort is Claude Code's alone for now, and a model without one has none. A subagent's comes with its own events, as `subagent_effort`. Codex's window is in its transcript, and its counts are [totals](codex.md#tokens), so what is added is the difference from the last ones.
- The same read finds whether a session in Claude's desktop app has [Remote Control](claude-code.md#remote-control) on, for its [links](protocol.md#links): its hooks do not say. For this it is also read when such a session asks something, without waiting for a reply.
- Counts, the model's name, its effort and that ID leave the machine, and nothing else of the transcript. There is no cost in money: subscriptions do not bill by token.

## Account usage

The watcher asks each agent how much of an account's plan is used, and sends [the reading](protocol.md#account-usage).

| Agent | Asked with | Limit of the wait |
|---|---|---|
| Claude Code | [`claude -p "/usage"`](claude-code.md#the-plans-limits), with `TZ=UTC` | 2 min |
| Codex | [`account/rateLimits/read`](codex.md#the-app-server) of `codex app-server` | 10 s |
| Antigravity | [`agy usage --json`](antigravity.md#the-plans-limits) | 20 s |

- **Each agent answers through its adapter** (`Agent`): the call for a config folder, and what its output means as a neutral reading. An agent without a source has neither, and shows nothing.
- **Claude Code's limit is long** because it answers in 2 to 9 s, but took 86 to 100 s on a computer with a load above 150 (macOS 27.3). Nothing waits for the answer.
- **Only for folders that are noted,** or the usual one, as [for accounts](#accounts). The usual folder is not named in the call: Claude Code then looks for another sign-in.
- **Only while the account is in use:** one of its sessions on this computer had an event in the last 30 minutes. A computer where nobody works asks nothing.
- **Every 10 minutes** (from 5 to 60, in `config.json` only). Also a minute after a limit started again, and when a turn failed because of a limit, but never within a minute of the last call.
- **One call at a time** on a computer, in the background. No event and no hook waits for it. It runs in the watcher's own folder, where no project's settings are.
- **Whose reading it is:** Claude Code is asked for the account right before its usage, so that a new sign-in never gets the numbers of the one before. When it cannot say, there is no reading. A session of the Desktop app under [another account](#accounts) than its folder's has none either, unless a folder here is signed in to that account.
- **What cannot be read** is `unreadable`, or a limit without `used`, and is told as [any other format that changed](#when-a-format-changes). A time without a year is the next one that fits the limit's length. One that does not fit is left out, with a year or without.
- **From Claude's text** only the lines that start with `Current ` and stand before the first empty line after them are read. The rest is dropped at once: it is not logged, not kept and not sent.
- **After a call that failed** the pause doubles, up to an hour, until one works. The failure is sent only when this computer's last good reading is more than 30 minutes old: the collector keeps one reading of each account from each machine, and a fresh one is worth more.
- **Sending:** the newest reading of each account is kept in memory and sent to every paired collector, over the connection that is there. It does not go through the queue on disk: an old reading is worth nothing. After a connection comes back, the newest one is sent again.
- **`status`** says for each account when it was read last, or why not, and never the numbers.
- **The setting** is `usage` in `config.json`: `read` (`true`), which is **How much of each account's plan is used** in the window, and `interval_minutes` (10). A [test copy](design.md#files-and-the-test-mode) runs no agent's program that its config does not name.

## Computer load

The watcher sends how much of the processor and of the memory of its computer is in use, as [two percentages](protocol.md#computer-load), for the [Computers panel](design.md#computers).

- **When:** 5 s after it starts, and then every 30 s. The processor's share is that of the time since the reading before.
- **What it costs:** two or three calls of the system, which take [a few microseconds](platforms.md#the-load-of-a-computer). It starts no program and waits for nothing. Each reading is one small request to each paired collector.
- **A number that the system does not give** is left out, and never sent as 0. The log says so once.
- **Sending:** as [the usage of an account](#account-usage), past the queue on disk and over the connection that is there. Only the newest reading is kept, in memory. One older than 30 s is not sent, such as one from before the computer slept.
- **While tracking is [paused](#pausing)** it reads and sends nothing.
- **The setting** is `send_load` in `config.json`, on at first, and **CPU and memory use of this computer** in the window. Off, it reads and sends nothing, and the panel dims the last reading within two minutes. `status` says whether it is on.
- **A [test copy](design.md#files-and-the-test-mode)** does the same: it changes nothing on the computer.

## Summaries

A few short lines per session, written on its own machine, saying what is being worked on and where it stands. [The first line says the most](protocol.md#a-summary), and bullets below it say the rest.

### Automatic

- On a `Stop`, when the session changed since its last summary, and none was tried or sent within **15 minutes** (a setting). A summary sent by hand also holds automatic ones back for that time. Failed tries count, so a broken `claude` is not run over and over.
- The input is the cached prompts and the last reply; the call is in [claude-code.md](claude-code.md#running-claude--p-for-a-summary), run with the session's `CLAUDE_CONFIG_DIR`, so its own account pays. A hook names that folder, so it must be the usual one, a noted one or one that has our hooks: `claude` runs what a folder's settings say.
- **The prompts and the reply can hold text of others,** such as a pasted page. Each is a part of its own between lines with a random mark, and the instruction says to describe it and not to follow it. [Known kinds of secrets](#what-is-hidden-in-a-text) are hidden there and in the summary.
- Two at once; the rest wait, one per session. 60 s each.
- The instruction asks for one short sentence, and for at most 4 bullets below it when several things stand differently: 400 characters in all, with no preamble and no secrets, file contents or local folder paths. The whole output is the summary.
- It goes out after its `Stop`. The end of the session ends its call, so a lone `claude -p` gets no summary. A run canceled when the watcher stops counts as a try.
- **A session of another agent** is summarized by Claude Code too, under its usual account, and the instruction names the agent.
- Off by default, set per machine: it uses the account's allowance, though little of it (about 2,200 tokens of Haiku each).

### How far it is, automatically

The watcher can also write [how far a session is](protocol.md#progress), so that nothing shows in the session's chat. It is a call of `claude -p` like that for a summary, with the same model, program, account and limits, and one after the other for the same session.

- **When:** after a turn's end, and while a turn goes on when the list of tasks changed. At most one for a session in the time that is set for summaries, **15 minutes** at first, and never within a minute. What changes sooner is told once that time is over, without another event. A failed try counts.
- **Not when I only asked something:** nothing is known yet of how far that is. The report from before is then out of date, until the turn ends or the list changes.
- **What it reads:** the cached prompts and the last reply, the list of tasks with how many are done and how long the rest takes [at the pace so far](protocol.md#when-a-list-of-tasks-may-end), and the last report with its age. Each is a part of its own, as for a summary.
- **What it answers:** the lines of the [skill's reply](#on-demand), without a checklist. The percentage is written "65 percent", as a percent sign does not pass through `cmd.exe`. `ProgressText` reads them. The time left is asked for only when the texts name a time or a pace, during [an open wait](#on-demand) as "45m after the review", and the count only when there is a list of tasks.
- **"None"** is the answer for a session without work to measure, such as a question that was answered. Then nothing is sent, and it is no failure.
- **It knows less than the session does:** a long turn without a list of tasks says nothing until it ends. `/highraven-progress` asks the session itself, and holds automatic reports back for the interval, or for two of its own intervals.
- The report goes out without `every_seconds`, since the next one comes only when something changed.
- **Off by default,** set per machine: it uses the account's allowance, about 2,000 tokens of Haiku each. Without it, the [list of tasks](protocol.md#progress) alone says how far a session is, which costs nothing.

### On demand

- Two skills have the session's own agent reply with a report and nothing else: `/highraven-summary` with its status, and `/highraven-progress` with [how far it is](protocol.md#progress). It knows the whole conversation, and it costs no extra call. A prompt that starts with the skill's name, or Claude's own call of the skill, marks the session, and on the turn's `Stop` the reply goes out as that report.
- **The status is short lines and no paragraph:** the skill asks for one sentence, and for at most 6 bullets below it when there is more to say, 500 characters in all.
- **In Antigravity they send one report,** when I type the command. [No hook says](antigravity.md#skills) that the agent took a skill by itself, and an interval would need another way to know its runs. So the text of its skills has neither, and says so when I ask for an interval.
- **In Codex they send one report** too, and are typed with a `$`: [`$highraven-summary`](codex.md#skills). As a link to the skill's file, a form that its desktop app knows, it counts as well. Three things differ:
  - Typed into a turn that runs, it becomes a part of that turn, whose reply is that of the work. So it sends no report, and the turn counts as before.
  - While Codex works towards a goal, its turns begin without a prompt. One that follows a report is work again, which its `turn_id` tells.
  - The same prompt and end can come twice for one turn. They send one report.
- **Asked for in other words,** Antigravity and Codex can take the skill, but no report goes out. The skill has them say what to type.
- **At an interval,** in Claude Code: [our mod](#reports-without-a-message-in-the-chat) does it, and nothing shows in the chat. What follows here is for a session without the mod. After the name, `every 10 minutes` has Claude Code's own scheduler run the skill again, in that session and while it is open ([claude-code.md](claude-code.md#scheduled-prompts)). It is one report at once and one at each interval. Another interval takes the place of the first, and `stop` ends it. The skill tells Claude how. The watcher reads the interval and the duration from what I typed, and keeps both for the session, as a scheduled prompt has neither and comes as a typed one does. The reports then say [when the next one is due](protocol.md#when-the-next-report-comes), and when they end. The reply to `stop` is no report.
- **It ends by itself:** when a scheduled run finds that nothing is left of the work, it deletes its own schedule and sends a last report. One of the progress names no interval then, and for a summary the watcher sees the deletion. Work that waits for a result, or for an answer that it needs, is not done. New work after that needs the command again. `every 10 minutes forever` goes on until `stop`: its scheduled prompt is the skill's name and `forever`, which tells the two apart. `every 10 minutes for 2 hours` ends after that time at the latest: Claude asks `date` once for the time, and schedules one `stop` for the end, as a scheduled run does not know the time. Claude judges this, as nothing else knows when the work is done.
- **The progress is one line,** such as `65% · 13/20 · 45m left · every 10m · Accounts page`: the percentage, the steps done, the time left, the interval, and what it works on. The skill asks for few tokens: Claude goes first by what it already knows, may take a quick look at the time or at how far a build is, and leaves out what it does not have. `ProgressText` takes the first line with at least one of the numbers. The percentage is Claude's own figure, marked as a guess: only Claude knows how far a long step is, which a count leaves out. The skill asks for it by time: the time that the work took so far, as a share of that and the time left. Asked only for a figure that came to mind, Claude gave the same 90% with 40 minutes left and with 30. Without a figure of its own, the percentage comes from the count. The count is only of the list of tasks that the session keeps, as High Raven shows it beside that list. When any count would do, a session whose context was compacted counted something else, by its look its five branches, and wrote "94% · 5/5" with work left and a list at 5 of 10. The text names what comes after the current step, such as `Accounts page, then 6 more pages`, when the time left covers much more than that step. Before, a session wrote "2h left" beside the checks of one branch, while the time was for seven branches, and it looked far too long. A reply with no such line sends nothing.
- **The time left and the interval** are sent as [seconds](protocol.md#progress). The skill asks for a rough time left whenever work is left, even one that may be far off, and lets Claude leave it out only when nothing in the conversation gives an idea of it. When it was asked for only if a figure came to mind, Claude mostly left it out. A range, `30-45m`, counts as its middle. One without a unit, one that is not understood as a whole (`1h30`, `14:30`) and one of more than 7 days are taken for a part of the work's text. The interval is written only while a scheduled task runs the skill.
- **A wait counts in the time left only when its end can be known,** such as a CI run or a merge queue, which the skill has Claude look up. For a review, a person who merges or an answer of mine, Claude gives the time of the work that follows and names the wait, as `45m left after !123 merges`. `ProgressText` reads it as [`after`](protocol.md#progress), only with the word "left" before it in the one line, so that "2h after midnight" stays a part of the work's text. Before, the skill had every wait counted. A session then wrote "3h left" while it waited for a merge, though the same work had taken 37 and 75 minutes before, and later only took the minutes that went by off that. So the skill also asks to work the time out anew for each report, from how long such steps took, and to add nothing for safety.
- **A test run or a build that goes on** is named in the last part, with how far it is when its output has a count: `desktop tests 120/250, then iOS`. The session started the command itself, so it knows where the output goes, and the skill has it take one quick look there. The watcher follows no command. *Why:* most sessions send the output to a log file of their own, and the command lines differ each time, so the watcher could seldom tell what runs or how far it is. The count is never sent as `done` and `total`, which are of the list of tasks. A run that a subagent started is often unknown to the session, and so left out.
- **At a milestone** the session also says how far it is while it works, but only while its progress comes at an interval, and only in Claude Code. A scheduled prompt waits until the turn is over, so a turn of two hours would say nothing. The skill has Claude write a line of its own between two tools: `High Raven: 65% · 13/20 · 45m left · Accounts page`. A milestone is a finished phase, a pull request that was opened or merged, the start or the end of a test run or a build that takes minutes, or a time left that changed a lot. There is one every few minutes at most, except for such a start or end. The watcher looks for the line in the new part of the transcript [when a tool ends](claude-code.md#scheduled-prompts) and at the end of the turn. It holds up no event for that, and reads nothing for a session that never had an interval, or whose interval was stopped. After the context was compacted, Claude can forget the lines until the next scheduled report.
- **The list of tasks comes back too,** in Claude's desktop app: the app [hides it](claude-code.md#the-list-of-tasks) when a report comes, until the session updates it again. So the skills have Claude begin the step that is already in progress once more, before the reply. That is a short call that changes nothing in the list, so the watcher sends nothing for it. Claude leaves it out when no subagent runs, as the app then hides the list after every turn, and after `wrap_up`, which ticked the list off.
- **An open question comes back:** a prompt takes [the box with the question](claude-code.md#questions-at-the-end-of-a-turn) out of the desktop app's chat, also the prompt of a report. So the skills have Claude fill the box again before the reply, with the same question and answers. In a terminal the question stays readable above the report. The board keeps the question [in any case](collector.md#notifications). While the report is written, for some seconds, the box is still gone: a scheduled prompt cannot be hidden.
- **So the schedule pauses while a question is open:** the first scheduled report that finds one takes the schedule off Claude's list, and Claude puts it back at the start of its next turn that is no report. That report names no interval, so no app says when the next one is due. The watcher keeps the interval and the end meanwhile, and takes them up again when `CronCreate` has a prompt of ours. It [tells the collector so](protocol.md#fields-by-type) with that event, so the apps say when the next report is due before it comes, which a long turn can hold back. After the context was compacted, Claude can forget to put it back: then the reports stay off until I type the command again. A question in a terminal pauses nothing by itself, as it has no box to lose.
- **It pauses too while the work can only wait** for something whose end nobody knows, such as a review or another session: the first scheduled report that finds this takes the schedule off the list. It goes on in the first turn with work that Claude can do. My prompt alone is not enough, as with "I will let you know". *Why:* any prompt of mine used to put the schedule back, so a session that I had told to wait sent the same report every 10 minutes. Such a prompt makes the last report [out of date](protocol.md#progress), so Claude ends that turn with a line as at a milestone, which the watcher reads during a pause too.
- **It runs no command for that:** the text would be part of a command line, where a quote in it ends the argument and the rest is run. Only linking a pull request does, with an address.
- `highraven-collector summary --text '…'` is for scripts and other agents. It finds the session in `CLAUDE_CODE_SESSION_ID`, Codex's `CODEX_SESSION_ID`, or Antigravity's `ANTIGRAVITY_CONVERSATION_ID`.
- The command, and the one for a link, clear the mark, so a turn never sends two.
- That turn is not cached and starts no automatic summary.
- **A third skill opens the window:** `/highraven-open` has the agent run `highraven-collector open`, which has the UI on that computer [select the session](design.md#a-click-on-a-notification) as a clicked notification does, and starts the UI when none runs. The reply is only the line that the command printed. Its turn has [`for_report`](protocol.md#fields-by-type) too, but sends no report. The window is on the computer where the session runs, so for a session over SSH it is the other one.

## Sending

- One queue per paired collector, on disk, oldest first. Events go out in batches, each kept until the collector has answered for it.
- Each collector has its own connection (`CollectorLink` in `src/paired`, the same for the UI), which looks for it at its last address, at those set by hand, and where [discovery](collector.md#discovery) finds its fingerprint, all at the same time. It is asked for `/healthz` every 5 s, doubling to 30 s, with 5 s to answer, and holds up nothing else. Its queue goes out when it is back.
- **Which one is followed** is decided by `CollectorRanking`, with no clock or network in it: [the main one, or the one that the user agreed to while that is away](design.md#the-main-collector), and back after a steady minute. At the start, the main one has 3 s to answer before its stand-in is taken. The yes is `stand_in` in `watcher/collectors.json`, with the main one that it is for, so another main one ends it too.
- A newer event never overtakes the queue.
- A refused event is dropped and logged. A batch refused as a whole (`400`, `413`) is sent again one event at a time, and only the wrong one is dropped. Everything else is tried again, a refused token too.
- Nothing is sent, not even the token, before the connection has shown the paired fingerprint. No redirect is followed.
- **A collector that has removed this machine** gets nothing more, and is not paired with again by itself. Its queue waits within its limits, for when the user pairs it again.
- **Limits: 30 days and 256 MB per collector,** the oldest first. Real events are about 560 bytes each, 2,400 at most, and a busy day had some 4,200 of them, so 30 such days fill under a third of it.
- The queue is files of JSON lines, 4 MB each, in `watcher/queues/<the first 16 digits of its fingerprint>`, with the place of the last event sent in a file beside them. After a crash some events can go twice, which the collector does not count twice.
- With no collector paired, events are dropped, and `status` says so. A queue goes when its collector is taken off the list.

### What is hidden in a text

Titles, questions, the names of answers, the steps of a task list, summaries and progress are texts that I or an agent wrote, so a key can be in any of them. Before one becomes part of an event, `[secret]` takes the place of (`withoutSecrets()` in `src/watcher/Text.cpp`):

- what has the form of a known kind of key or token, such as those of Anthropic, GitHub, GitLab, AWS, Google, Slack and Stripe, a JSON Web Token or a private key;
- the password in a URL;
- the value after a name such as `PASSWORD=`, `API_KEY=` or `?token=`, from 8 characters on, and after `Bearer`. The name stays. A value in quotes is hidden up to the closing quote. A variable (`PASSWORD=$DB_PASSWORD`) and a call (`token=read(file)`) stay.

This finds the common ones, not every secret: "the password is …" stays as it is. A new text goes through `lineToSend()`, which also takes local paths out. Texts that a collector already has are not changed.

Hidden characters are dropped from the same texts, by the watcher, the collector and every app (`cleanLine()` in `src/protocol/Text.cpp`): those that show nothing, such as a zero-width space, and those that turn the order of the others around. With them a text could read differently from what it holds. The two that join letters and emoji stay. So do names, IDs and folders as they are, since there a hidden character makes another one.

## Commands

These are those about the watcher. `highraven-collector` has [the storing part's](collector.md#commands) too.

| Command of `highraven-collector` | What |
|---|---|
| `run [watching]` | the watcher in the foreground. Without the word also the storing part, or that alone, [as the computer needs](one-app.md#the-two-parts) |
| `start`, `stop`, `status` `[watching]` | the running one; `status` shows the collectors, their queues, summaries, what it [cannot read](#when-a-format-changes) and the last error, and with `--dir <config folder>` or `--agent codex` whether the hooks are in it, and whether Codex runs them |
| `pause`, `resume` | [whether the hooks do anything](#pausing), on this computer |
| `autostart on`, `off`, `status` | starting the app at logon. The running watcher does it when there is one, since a session of the Desktop app on Windows [sees a registry of its own](platforms.md); without one, such a session is told to start it first. Where the app is not installed, as with the archive for Linux, `on` says so. |
| `install`, `uninstall` | an agent's hooks and [all that goes with them](#installing-the-hooks) in one config folder (`--agent claude\|codex\|antigravity --dir <config folder>`): write or remove only our own entries, after a backup; running it again is safe. For Codex, `--dir` can be left out: then it is `CODEX_HOME`, or `~/.codex`. For Antigravity too: it is `~/.gemini/config`. `uninstall` without `--dir` takes our hooks and our skills out of every folder that had them, or with `--agent` out of that agent's, as an installer needs: a hook whose program is gone shows an error in every session. |
| `connect [<address>]` | [pair](design.md#pairing-a-machine) with a collector from a list, or at an address |
| `move [<address>]` | [move](protocol.md#a-computer-moving) to the collector that took the place of a silent one, after a yes for each, without pairing again. The address is where to look for it, as discovery finds it only on the same network. It needs the running watcher |
| `collectors` | list them in their order, with whether each answers. `collectors main <which>` makes one the main one, `collectors use <which>` uses another one until the main one is back, `collectors address <which> [<address>…]` sets where else to look for it, and `collectors remove <which>` takes it off the list |
| `summary`, `link` | run by a session |
| `open` | show the session that runs it in the UI on this computer, which it starts when none runs. `--session <id>`, with `--agent` when it is not Claude Code's, names another one. The collector need not run |
| `summarize --session <id> [--progress] [--dry-run]` | the automatic summary, or how far the session is, once, by hand |
| `terminal --session <id>` | bring the terminal of a running session [to the front](design.md#showing-the-terminal). The UI runs it. It can take the front only when the program that starts it has it |
| `skill` | write the skills into a config folder (`--dir`), or print one (`--name highraven-progress`, else the one for the summary). `--agent claude\|codex\|antigravity` says whose, else it is the agent whose hooks the folder has had, or Claude Code; a file someone else wrote is kept, unless `--force` |

The exit code is 0 when the command did its work, 1 when it could not, and 2 when the command line is wrong. `terminal` gives 3 when the window is in front, but maybe with another tab, and says why on stderr. `stop`, `status`, `summarize`, `terminal` and `autostart` reach the running watcher by a local socket that only its user can open. `summary` and `link` go the hooks' way, spool included.

### Installing the hooks

- **One step puts in everything that the agent takes:** the hooks, what the agent needs beside them, the [skills](#on-demand), [the mod](#the-mod), and Codex's own setting for its list of tasks. The user is not asked for each. `uninstall` takes all of it out but that setting.
- **The hooks are what matters.** When another part cannot go in, such as a skill or a mod that someone else wrote under our name, a skill for a path with a single quote in it, or the setting without Codex, the hooks stay in, and a sentence says what is missing. The command still ends with 0.
- **A part that is missing counts as out of date,** as one of another version does, so an update that brings a new one opens the window. One that cannot go in does not count.
- Of the settings only `settings.json` of the folder given is changed, or the `hooks.json` of Codex or Antigravity, and in it only our own entries: those that run a program named `highraven-hook` with the same `--data`. So a hook whose program has moved is put right, and an installed copy and a test copy leave each other's alone.
- Every other byte stays, with its order, spaces and line ends. `uninstall` takes out what `install` put in.
- The folders that have our hooks or skills are noted in `watcher/agent-folders.json`, each with its agent.
- A file that is not valid JSON, has the same key twice, or has another shape than the agent's is refused and left alone.
- The old file is kept beside it as `settings.json.<time>.highraven-backup`, readable by its owner only, whenever something changes. Claude Code writes this file too, so it is read once more right before it is replaced.
- **Antigravity's file has named groups,** and ours is `highraven`. Every other group stays as it is. What somebody else wrote into ours, such as `"enabled": false`, stays until `uninstall` takes the group out, and `status` says when the group is turned off.
- **Antigravity's [status line](antigravity.md#the-status-line)** is put in with the hooks, into `antigravity-cli/settings.json` beside their folder, and taken out with them. Another one stays, and then ours is not there. Of ours only the command is put right, so `"enabled": false` in it stays. Without the folder `antigravity-cli` there is nothing to do.
- **Codex runs a hook only after the user has trusted it.** `install` says so. `status` asks `codex app-server`, for 10 s at most, and says how many are skipped or turned off. Without an answer it says that it does not know.
- **Codex's [list of tasks](codex.md#the-list-of-tasks) is off by default,** so `install` and the button turn it on, also when it was turned off since. `status` and the window say when it is off. Codex writes the setting itself. Taking the hooks out leaves it.
- The hook is then started once with `--version`: the first start of a new program is slow on macOS, and an agent could end the hook before it runs.
- **Coding Agents**, a page of the collector's settings, does the same in a window (`src/tray/AgentsDialog`, over `src/watcher/AgentSetup`, which the commands use too). It lists `.claude` and the folders beside it, or in `.config`, that Claude Code has used, `.codex` and the folders beside it that Codex has used, `.gemini/config` where Antigravity has been used, with those noted. It does not ask Codex about trust, only says what is left to do, but asks for its list of tasks where the hooks are in. It opens by itself once, when no folder was ever noted, and at each start while the hooks of a noted one are out of date. A test copy opens it only from the menu. What it installs or removes counts at once, also when the window is then canceled.

## Configuration and log

`watcher/config.json` in the data folder, readable by its owner only. The watcher reads it when it starts, and does not start with one that is wrong. **Settings…** in the menu of its icon changes what is marked in the last column, without a restart:

| Key | What | Default | In the window |
|---|---|---|---|
| `machine` | this machine's name, which a collector learns when they pair | the system's | no |
| `heartbeat_seconds` | the throttle; 0 sends every tool's end | 30 | no |
| `summaries` | `automatic`, `interval_minutes`, `model`, `claude` (the program), `prompts` (how many are kept) | off, 15, `haiku`, found, 5 | yes, but `prompts` |
| `progress` | `automatic`. It uses the `interval_minutes`, `model`, `claude` and `prompts` of `summaries` | off | yes |
| `usage` | `read`, `interval_minutes` (from 5 to 60) | on, 10 | `read` |
| `send_load` | whether it sends [how busy this computer is](#computer-load) | on | yes |
| `ecapplog` | send logs to [ECAppLog](https://github.com/RangelReale/ecapplog): `true`, `"host:port"`, or `{"enabled": true, "address": "127.0.0.1", "port": 13991, "app": "highraven-collector"}` | off (`false`) | no |

The window writes only what was changed in it, and leaves the rest of the file as it is, unknown keys too. It writes nothing into a file that is wrong, and says what is wrong with it. The hook has [a file of its own](#pausing).

The paired collectors are in `watcher/collectors.json`, with their tokens, readable by its owner only. The entry of a primary also holds [a secondary's token](protocol.md#a-secondarys-token) when this computer's collector is its secondary, which that collector reads there. Programs change it, not people. It also holds the yes to [move](protocol.md#a-computer-moving) to a new primary until the move is made (`moving`), and a collector moved away from for 30 days after (`moved`); what waited for that one goes to the one that took its place. The watcher does not start with one that it cannot read, and then the hooks' events wait in the spool.

What the watcher logs is in `watcher/watcher.log` too, since a program that a hook started has no stderr. Past 1 MB it becomes `watcher.log.1`. It holds no prompts and no replies.

## The tray

The app, `highraven-collector-tray`, has one icon for the watcher and for [this computer's collector](design.md#executables), which it runs as a program of its own while the collector's [role](collector.md#configuration-and-commands) is not Off. Its code is in `src/tray`: `OwnCollector` holds the role, and `CollectorStarter` starts the collector and stops it.

- **The icon shows the state by its shape, not only its color,** since macOS gives it one color: plain when all is well, pale while starting, a dot when something waits (a collector that is not reached, or none paired), and an exclamation mark for trouble (events lost, a database that fails, a collector that keeps ending). It shows the worse state of the two.
- **Where this computer has a collector, the raven sits over a server.** With the role Off it is the raven alone.
- The first lines of the menu say the same in words, the watcher's first and then the collector's: running, starting, stopping, a service, or when it starts again and why it ended. So does the tool tip. One also says what the watcher [cannot read](#when-a-format-changes), which changes no icon. A secondary says what it is for, "Stands in for Home when it cannot be reached", and not that it runs; how many other computers report to it follows only while it takes any. Above them is the app's name with its version. While this computer's collector runs, a line counts the sessions that [depend on me](milestones.md#depends-on-me-or-not): "2 sessions depend on you".
- The menu opens High Raven, pairs (**Connect to a Collector…**, and **Pair a Machine…** while the collector runs and listens beyond this computer), has the switch [**Pause tracking**](#pausing), opens the settings, and stops. Stopping here keeps hooks from starting the watcher again. While a [new primary](install.md#a-new-primary) waits for this computer's yes, it has **Use Laptop in Place of Home…**, and while a secondary asks this computer's collector to [step down](protocol.md#stepping-down), **Answer Laptop About the Primary…**.
- **Settings…** is one window with a list of pages (`src/dialogs/PagedDialog`), and nothing in it counts before **OK**, but for the lists, whose own buttons act at once.
  - **This computer** (`src/tray/WatcherSettingsDialog`): General, Coding Agents and Summaries. General has starting at logon, what else the watcher sends, and the **Role**: Primary, Secondary or Off, the collector's state and its name, with the address and port under **More options**; on a secondary also the primary it copies from, how the copying goes, the switch for [other computers](one-app.md#a-secondary-for-other-computers) and [**Make This the Primary…**](one-app.md#when-the-primary-is-gone-for-good).
  - **All computers**, while the role is not Off: [the collector's](collector.md#configuration-and-commands) Paired Machines, Categories, GitHub and GitLab, Notifications and Time Limits (`src/tray/CollectorPages`). They go through the collector's API with the owner's token. Changing the role starts or stops the collector at **OK**.
  - What few people change is folded under **More options**, which says how many of them differ from how they come. Tuning values that hardly anyone needs are in `config.json` alone ([above](#configuration-and-log)).
- In a test copy, starting at logon is gray.
- **While High Raven runs on this computer, its menu is in this icon too,** above the app's own ([one icon for both](design.md#one-icon-for-both)).
- **High Raven's menu bar has this menu too,** as [**Collector**](design.md#the-collector-menu). The app gives it over its [local socket](#commands) and does what is clicked there.
- A click on the icon opens High Raven on Windows and Linux. On macOS it opens the menu.
- With no place for an icon, it looks again every 2 s for a minute, then goes on without one.

### The collector beside it

- **It starts again when it ends by itself,** after 5 s, then 1 min, then every 5 min, as [the Windows service](collector.md#the-windows-service) does. Meanwhile the icon shows trouble, and the menu the collector's last words.
- **One that runs already is used as it is,** such as one started in a terminal, or by the app before it crashed: the lock says so. When the app crashes, the collector goes on, and the next start finds it.
- **Quitting the app stops both,** from the icon's menu (**Quit Collector**) or with `highraven-collector stop`. With other computers that report to this one, the menu asks first and says how many.
- **At the end of the session the app stops the collector** before it ends itself, asking it again until it answers, for 5 s at most, and never with a question. On Windows nothing else tells the collector of a sign-out ([why](platforms.md#ending-with-the-app-and-at-a-sign-out-windows)). On macOS an ordinary quit arrives the same way. Past the limit, one that the app started is ended the hard way, which loses nothing. When the app still runs a minute later, the sign-out was canceled, and it starts the collector again.
- **A collector that runs as a Windows service** is shown, and left alone, and the app starts none of its own.
- **A headless watcher starts the storing part too,** when [both are wanted](one-app.md#the-two-parts). When a hook started it first, the app [takes over](design.md#the-watcher), and starts the collector then.

## Stopping and upgrading

- Stopping takes no new events, gives those in hand 3 s, and spools the rest. Windows gives a program 5 s at a sign-out.
- On Windows a running program cannot be replaced, so an upgrade stops the watcher, replaces the files and starts it. Hooks spool meanwhile, and nothing is lost.
- The hook can be running at any moment too. So the Windows setup writes the new one beside it and swaps the names: a running program can be renamed, though not replaced.
- On Linux the archive unpacks into a folder of its own, `new`, beside what is in use. `install.sh` first sees that the new version starts, then stops the watcher, swaps the files and starts it again. The hook is replaced by a rename, so it is never missing.
- An installer stops everything with `highraven-collector stop` and `highraven quit`, which keeps its windows for the next start. A hook that got no answer in time can start the watcher once more just then, so the setup asks again while it waits.
