# The collector

Keeps every session's state, and everything worked out from it. The decisions are in [design.md](design.md), the events, states and API in [protocol.md](protocol.md).

## Storage

SQLite, in the collector's data folder. Times are stored so that they sort as text (UTC, fixed width). The database says its version (`user_version`, `src/collector/Schema.h`). A collector creates an empty one whole. It brings one of an older version along, from version 20 on (`stepsTo` in `Schema.cpp`), and refuses any other.

| Table | What |
|---|---|
| `machines` | the paired machines and [viewers](protocol.md#a-viewers-token): which of the two it is, its name, the hashes of a machine's [two tokens](protocol.md#tokens) or of a viewer's one, whether it is the collector's own, when paired, last heard from and removed. A removed one keeps its row, so that it can be told so. Also whether its collector asks to be, or may be, [a secondary](protocol.md#a-secondarys-token), with the hash of that token and of the last one taken back, and the name and fingerprint that its collector [named](protocol.md#what-the-old-primary-prepares) |
| `primary_machines` | on a secondary, its primary's machines as [it gave them](protocol.md#what-the-old-primary-prepares) last: names, the hashes of their tokens, which may be secondaries, and their collectors |
| `events` | the log: each event as it came, with its ID, session and time. Without `seen`, which only moves [a time of the session](#seen-and-unseen) |
| `sessions` | what the log does not say: archived, the category set by hand, and the **base**, which is what the session's deleted events had made of it. Also [the marks](protocol.md#marks) made by hand, each with its time: the archive by hand apart from `archived`, which the clocks change too, and when the category was given; the number of their last change, for `GET /marks`; and, on a secondary, which of them the primary has not taken yet, which a secondary made the primary forgets. Whether an event of the session came with the token of another computer than the collector's own, as a secondary [never sends or takes](one-app.md#a-secondary-for-other-computers) the marks of those. Its owner, the machine [that it belongs to](protocol.md#whose-a-session-is). And what it waited for when it was [set aside](#set-aside), and how far I have [seen](#seen-and-unseen) it (`seen_until`, version 21), with when I looked and, as it is a mark too, the number of its last change and whether the primary has not taken it yet |
| `session_attention` | what I said of a session by hand (migration 18): [its level](#attention), and each switch, in a row of its own: the value, the note, since when it counts, when I last changed it, and, of a level, what the session waited for when I set it and how far it had come. As [marks](protocol.md#marks) (migration 19), also the number of the row's last change, and on a secondary whether the primary has not taken it yet |
| `categories`, `project_categories` | my labels, and the projects' defaults |
| `account_names` | my name for each account, by its ID |
| `notices` | what was notified; IDs never used again. Also whether [phones get it](#phones-only-when-away): yes, not decided yet, or held back |
| `told_waits` | the waits of a session that were notified, or count as such, with the time each began |
| `settings` | where the log starts, which kinds of notice were on at the last start, the number of the last change of marks, and on a secondary the `since` of its next `GET /marks`. Also the revision of the lists of successors and of machines, and on a secondary the revision and the primary of the list that it keeps |
| `pulls`, `commit_checks`, `branch_pulls`, `check_durations`, `check_runs` (version 22), `forge_repos`, `forge_notices` (M8) | what GitHub and GitLab said |

**A session is worked out, not stored.** Its state, title, times, subagents, feed entries and working time are one function of its base, its events in the order of their time, and the clock. An event in order takes one step; a late one builds its session again from the log. So the board cannot depend on the order of arrival, and no row can disagree with the log.

The sessions are kept in memory. A start goes through the log once: 4.3 s for 180,000 events, about 35 busy days, with 60 MB of memory and a file of 170 MB.

## Clocks

| Rule | Default | What happens |
|---|---|---|
| Possibly stuck | 20 min | a `working` session with no event for that long. Where the watcher does not know [the agent's process](watcher.md#when-the-process-ends), this is the only sign of a crash. One long tool call also sends nothing |
| Possibly stuck in the background | 45 min | the same for `background` with subagents, with its own setting. With only tasks of its own the session is `finished` then instead, and the feed says that its work in the background [went quiet](protocol.md#background) (M20) |
| Subagent gone quiet | 1 h | an open subagent is dropped when the session's next event comes |
| Silent tool | 20 s | a tool that began, with nothing since, [counts as waiting for me](protocol.md#guessed-waits). Only where the agent cannot announce an approval. An event can bring a time of its own |
| CI wait | 2 h | the wait ends, and the session is `finished` |
| Pull request after work | 1 min | what a session's pull requests wait for counts as [left](protocol.md#work) this long after the session stopped, and notifies from then on. `0` is at once. Not for `not_landed`, which always takes 30 minutes |
| The badge "New" | 1 min | news that I have not seen [is news no longer](#seen-and-unseen) this long after it became news. `0` keeps it until I look |
| Stale | 12 h | a session that has not ended, with no event. Stale wins over stuck |
| Archive ended | 1 h | after a session's end |
| Archive idle | 7 days | after any session's last event |
| Keep events | 35 days | older events and notices are deleted, once an hour, in small batches. What they made of a session goes into its base in the same transaction |
| Keep sessions | 365 days | an archived session with no event for that long [is deleted](#old-sessions), after its events |

- `0` turns a rule off.
- Changed [while it runs](#configuration-and-commands), they count as after a restart: the sessions are made anew from the log, at once.
- A stuck spell, the end of a CI wait and the end of the minute after work are read from the clock, so nothing is logged for them, and a collector that was off at that moment still gives them their right time. The tick that sees the minute after work end, or the 30 of `not_landed`, sends the session on [the stream](protocol.md#the-live-stream).
- A tick applies them: every tenth of the stuck limit, between 1 and 30 s, and at least every quarter of the shortest delay of what the forges say, and of the minute after work. For a silent tool, for a wait that is to be told for a finished turn that becomes [news](#seen-and-unseen) and for news that is over there is a timer of its own, so that all come in time and nothing ticks faster without one.
- In `config.json` they are `rules`: `stuck`, `background_stuck`, `subagent_quiet`, `silent_tool`, `ci_wait`, `pr_after_work`, `new_badge`, `stale`, `archive_ended`, `archive_idle`, `keep_events` and `keep_sessions`, each a text such as `"20s"`, `"2h"` or `"35d"`.
- Any event newer than a session's last one brings it back from the archive; a late one does not. Bringing it back by hand restarts its clock, so the next tick does not archive it again.
- **Archive and stale leave out a session that is [kept on the board](#attention).** It still goes stale when it was at work and went silent. When I end the level myself, the clocks of the archive start again. When the archive was mine, a level does not bring the session back. When it was the clocks', a level that comes [from the other collector](protocol.md#a-level-as-a-mark) does, if it was set before they were due.
- **A session that ended without a prompt counts as archived** at once, and leaves the feed: an agent opened and closed again, such as a new session in the Claude Desktop app that was left before anything was typed. This is worked out, not stored, so a prompt that comes late brings it back. Its history keeps its start and end, and bringing it back by hand shows it, with the clock of an ended session.

### Old sessions

The clean-up that deletes old events, once an hour, then deletes the sessions that are too old by `keep_sessions`, in small batches.

- **Which:** those that are archived, whose last event of any kind is that old, and that nothing [keeps on the board](#attention): neither On Hold, Muted, Ongoing nor Favorite. Bringing one back from the archive by hand starts this clock again too, and so does ending such a level.
- **Never before its events.** With a `keep_sessions` below `keep_events`, `keep_events` counts. With `keep_events` at `0` no session is deleted.
- **What goes:** all that is stored of it, with its title, category, level, note and switches, and what it was told of. Its notices go by their own age. My names for accounts, the categories and the looks of pills stay.
- **What the panels lose:** the session itself, among the archived ones. The feed, the hours and the working times reach only as far back as the log, which had nothing of it any more. An account that no other session has leaves the list of accounts, and gets its name back with its next session.
- **An old event of it that comes late** is older than the log, so it changes nothing, as below.
- **A session that is resumed after that** begins anew with its next event, with none of the above. It belongs to the first machine that sends for it.
- **Between a primary and a secondary,** each deletes its own, by the same rule, which the secondary copies. A mark made here that the primary has not taken yet keeps the session until it is taken, for 30 days at most, but for one that only says that I looked. A mark for a session that is gone changes nothing: a primary answers that it does not know it, as [for any such session](protocol.md#marks), and a secondary passes over it. With a primary that is too old to have this rule, a secondary uses the default.
- **The apps** are told to [load everything again](protocol.md#the-live-stream), once for all the batches.

### Late events

A queue can deliver an event after 30 days. The log keeps 35, so:

- every ID that a queue can repeat is still known, and nothing counts twice;
- after a long trip the home collector's feed, working times and hours are whole, as if it had been there.

An event older than the log (a queue from a machine with a wrong clock, or a shorter `keep_events`) is accepted and changes nothing: its session's base may already hold it. Keep `keep_events` above 30 days.

**An event from the future** counts with the time it arrived. That is one more than 10 minutes ahead of the collector's clock, so its machine's clock is wrong, and with its own time it would be the session's newest for as long as that was so. Several of them keep their order, a millisecond apart. The log holds that time, so the event keeps it when it is sent again.

**A session's days** in its history are those on which it did something, and up to 31 days after its last event before them, as it was idle or waiting then: at most the newest 1000. So an event from a clock that was decades behind costs nothing.

## Categories

My own labels, such as "client work" or "side projects". Claude never sees them.

- One category per session, so it works as a level of grouping.
- **The effective one** is the session's own, else its project's default, else Uncategorized. A session can be put in Uncategorized by hand, which wins over the project's default.
- Deleting a category removes it from projects and sessions; those sessions follow their project's default again.
- Names are unique whatever their case, of at most 64 characters. They have a color and an order.
- **They are managed at the collector:** on the page **Categories** of its settings, in the menu of the app's icon on its computer, and with `highraven-collector categories` where there is no screen. The UI only gives them to sessions and projects, from any computer. On a secondary the page shows the primary's, and changes nothing.

## My own titles

I can [rename a session](design.md#renaming-a-session). The title is kept beside the session (`title` in the table `sessions`), not in its events.

- **The agent's own title goes on below it,** and follows the events as before. Restoring shows the one that it has by then.
- **Nothing ends it** but me: no event, and no archive. It goes with the session when that is deleted.

## Set aside

A session that needs me can be [set aside](protocol.md#setting-a-session-aside), from a computer or a phone. It then no longer depends on me, until it asks something new.

- **What is stored** is the ID of what it waited for, with the session (`aside_wait`). The session is set aside for as long as it waits for just that. So nothing has to be cleared when it goes on, and it stays set aside after a restart.
- **It leaves** the count of the tray, the number on the Dock icon and on a phone's, [the key to the next session](design.md#the-next-session-that-needs-you), and the panels that list only what needs me.
- **It handles the session's notices** until then, [on every device](#handled-on-one-device), and one that was still to come does not. Taking the session back notifies nothing. Its next question does.
- **It has no end time.** It ends when the session asks something new or goes on, or when I take it back.
- **The archive is apart from it:** a session that comes back from the archive with the same question is still set aside.
- **The [hours](#hours-and-the-digest) and the [working time](#working-time) do not know of it:** the session still waited on me.
- **A [secondary](one-app.md#what-is-copied) does not copy it** from its primary, nor sends it there. It is no [mark](protocol.md#marks).

## Attention

I can say [how much a session may disturb me](protocol.md#attention): it has a level, and switches beside it. **One table says what each of them does** (`AttentionTable`, in `src/collector/AttentionTable.cpp`). No other code asks for a level by its ID, so a new one with these effects is a row there:

| | Priority | Normal | On Hold | Muted |
|---|---|---|---|---|
| Notices of a question (`needs_input`, `may_need_input`) | always | as set | as set | silent |
| of a failed turn (`error`) | always | as set | as set | silent |
| of a silence (`stuck`) | always | as set | silent | silent |
| of trouble (`pr_blocked`, `ci_failed`, `not_landed`) | as set | as set | silent | silent |
| of good news (`ready_to_merge`, `pr_merged`, `all_merged`, `tag_passed`, `pushed`) | as set | as set | as set | silent |
| of [a finished turn](#a-finished-turn) (`turn_finished`) | always | never | silent | silent |
| What counts | all | all | only a new question or error | nothing |
| What it waits for already | counts | counts | is set aside | does not count |
| Dimmed | no | no | no | yes |
| Its news [has a mark](#seen-and-unseen) | yes | yes | yes | no |
| Kept on the board | no | no | yes | yes |
| Can go [last in a list](design.md#panel-types) (`held`) | no | no | yes | yes |
| Ends | once it told of a finished turn | never | at my next prompt | at my next prompt |

- **"As set"** is what [the settings](#notifications) say. "Always" also tells of a kind that is off there. It changes neither [which computer shows it](#the-computer-in-use) nor [when phones get it](#phones-only-when-away). A kind in no group goes as set. `turn_finished` has no setting, so as set it is never told.
- **A switch** is a row of what it adds: keeping the session on the board. There are two, [Ongoing](#ongoing) and [Favorite](#favorite), and both do that.
- **On Hold and Muted end at my next prompt:** `my_prompt_at` of the session is after the time when I set the level. This is worked out and not stored, so a prompt that comes late ends it too, and one from before that comes late does not. [The agent's own prompt](protocol.md#fields-by-type), an answer to a question and a permission do not end it.
- **The computers' clocks can differ.** When the session's computer is ahead, its last prompt can seem to come after the moment when I set the level. The level then counts from that prompt on, and `since` says that time. When it is behind, a prompt from the first minutes can seem to come before the level, which then ends at the next one.
- **When I set a level,** what it silences is [handled on every device](#handled-on-one-device). So are the notices of what the session waits for already, when the level leaves that out. A change of the note alone handles nothing.
- **When a level ends or changes,** nothing from before notifies. What is still open counts again at once.
- **What On Hold sets aside** has the status `set_aside`, so an app that knows no levels shows it rightly too. **Take Back** makes it count again, and the level stays. What I [set aside](#set-aside) myself stays so when the level ends.
- **The archive is apart from it:** archiving by hand works as ever, and the level is still there when the session comes back.
- **A level that this version does not have,** such as one from a newer collector, is kept in the database, and counts as Normal.
- **The [hours](#hours-and-the-digest) and the [working time](#working-time) do not know of it.**
- **A primary and its secondary have the same:** the level, its note and the switches are [marks](protocol.md#a-level-as-a-mark), and the later change by hand counts. That a level ended is no mark, as each collector works it out.

### A finished turn

The level **Priority** (`priority`) is for a session that I wait for. It tells once that the session's turn finished, with a notice of the kind `turn_finished`, and then the session is Normal again.

**A turn has finished** when nothing goes on after it: the session is `finished`, or it ended. It counts when I did not know of it yet as I set the level, and when it stays so for [15 seconds](#how-long-a-wait-is-left-alone).

| What happens | Does the turn count as finished? |
|---|---|
| It was running when I set the level | yes, once it finishes. This is the usual case |
| The session was `finished` when I set the level | no: its next turn counts. Its end alone does not, as nothing was left to finish |
| It leaves work in the background, or waits on CI | once that is over. That includes work that [went quiet](protocol.md#background), and a wait on CI that reached its limit |
| It asks me something | no: that is a question, with a notice of its own. The turn counts that finishes after my answer |
| It fails | no: that is an error, with a notice of its own. The turn counts that finishes after that |
| The session ends while it works, asks or has failed | yes |
| I break it off | no, nor does what it left in the background: I was there. The level stays for my next prompt |
| It only gave a summary or the progress, or opened the window (`for_report`) | no. A turn that finished just before is still told, once the report is over |
| The agent goes on by itself (`own`) within the 15 seconds | not yet: the turn that it goes on with counts. A later one comes after the notice |
| A new process takes the session over, as after a crash | no |

- **Whether I knew of it** goes by `known_until` of [the level](protocol.md#a-level-as-a-mark): how far the session had come when I set it, by the clock of the session's computer. So a clock that is ahead or behind changes nothing. A turn whose end reached the collector only after I set the level is told, as the board still showed the session at work.
- **That the level ended is stored** with the notice, as [what was told](#storage) of any wait: the time when that turn finished. The level is over when that time is after `known_until`. So a restart within the 15 seconds loses nothing and repeats nothing, and a late event does not bring the level back.
- **My own prompt ends it too** when it comes after a turn that finished, held for the 15 seconds and was not told. That is the case when the events of a computer that was offline come all at once. I have seen that turn, so nobody tells of it.
- **So does bringing the session back from the archive** after its turn finished, as I have seen it then.
- **A session that is archived or stale** is not told of, as for any wait. Its level stays.
- **A primary and its secondary** each tell by themselves, and the notice has the same ID of the wait on both. So a computer that follows the one and then the other shows it once. [The end is no mark](protocol.md#a-level-as-a-mark). When the level reaches the other collector only after the turn finished, that one still tells while the session rests, as of an open question. When the session has gone on, is stale or archived by then, it tells nothing. The level is over on both.
- **It changes no order and no count.** A finished turn asks nothing of me.

### Ongoing

The switch `ongoing` says that the session's work has no end, as when it coordinates a project. It stands beside any level, and only I turn it off.

- **The session is kept on the board,** as with On Hold.
- **It changes nothing else:** no notification, no count and no status. Until December 2026 it also took the status "Merged" away after my next prompt. The [status](protocol.md#status) says nothing of merges any more.

### Favorite

The switch `favorite` marks a session that I want to find again. A session is a favorite or not: there are no lists and no names. It stands beside any level, and only I turn it off.

- **The session is kept on the board,** as with On Hold. I can still archive it by hand, and it is a favorite in the archive too.
- **It changes nothing else:** no notification, no count and no status. A session can be [ongoing](#ongoing) too.
- **A filter can ask for the favorites, or leave them out,** as for [any switch](protocol.md#attention). A session list [can put them first](design.md#panel-types).

## Seen and unseen

A session is **unseen** from the moment it needs me, fails or finishes a turn, until I look at it, or for a minute. The apps get that as [`unseen_since`](protocol.md#seen-and-unseen), the time of the oldest news that I have not seen. **It says what is new, and never whose move it is:** the status, the state, the counts, the order and the notices do not change with it.

| What happens | Is it news? |
|---|---|
| The session needs me (`needs_input`, `may_need_input`) | yes, for as long as it waits. A second question is news again once I have seen the first. One [that can wait](protocol.md#questions-that-can-wait) is, once it stops doing so |
| A turn failed (`error`) | yes, until I look, also when the agent goes on by itself |
| A turn [finished](#a-finished-turn), and stayed so for the 15 seconds | the same |
| I broke the turn off, or it only gave a summary or the progress (`for_report`) | no. What finished before a report stays news during it, and so does a question that it leaves open |
| The session is possibly stuck, or a pull request of it changed | no |

| What I do | Have I seen it? |
|---|---|
| I prompt it, or break its turn off | yes, until then |
| I answer a permission or a question in the middle of a turn, which shows when the tool that it was about has run | yes, until the question |
| I open it from High Raven or click its notification: `POST /notices/handled` with the session | yes, all that there is |
| I select it in the agent's own app: the event [`seen`](protocol.md#seen-and-unseen) | yes, until its `until` |
| I bring it back from the archive by hand | yes, all that there is |
| I [set it aside](#set-aside), or give it On Hold while it waits for me, which does the same | yes, all that there is: I have read the question |
| I close a notification, set another level or a switch, or archive it | no |

- **Each news lasts for a minute,** the rule `new_badge` of [Clocks](#clocks), also a question that still waits: its status says so by itself. The minute begins when it is news, so for a finished turn after the 15 seconds. It goes by the time of the event, so a restart brings no old news back, and what comes late, as from a laptop that was offline, may never be news. That it is over is no look: `seen_until` stays. *Why:* the badge takes room from the title and the progress bars of a row, and on a session that I need not open it stayed for good.
- **The apps get the time too,** as the session's [`seen_until`](protocol.md#seen-and-unseen), or that of my last prompt when it is later. With it their timelines say [where I last looked](protocol.md#since-i-last-looked). So opening a session counts its summary and its merged pull requests as seen as well, which can come after all that the session did.
- **One time is stored** for each session, `seen_until`: how far it had come when I last looked, by the clock of the session's computer, as `known_until` of [a level](protocol.md#a-level-as-a-mark) is. News from after it is unseen. It only moves forward. So a late event, a restart or a clock that is wrong brings no old news back.
- **What I did in the session itself is worked out** from its events, as `my_prompt_at` is, and stays in its base. So a prompt that comes late counts too.
- **The news is worked out as well,** with the code that says when a turn has finished. Failed and finished turns from after my last prompt stay in the base when the log's events are deleted, the latest 200 at most.
- **A look within the 15 seconds** after a turn finished has seen that. The turn is then never news.
- **Muted and archived sessions show none.** Whether a level hides the news is an effect in [the table](#attention). The news is still there when I end the level by hand, or when the session comes back by itself.
- **A stale session stays unseen:** nobody has looked for a day. It shows only with a `new_badge` that is longer, or `0`.
- **Sessions from before version 21 of the database** count as seen, with all that they had at the first start.
- **A primary and its secondary have the same:** a look by hand is [a mark](protocol.md#a-look-as-a-mark), and the later `until` counts. What I did in the session itself, and the event `seen`, reach both as events.

## Accounts

A watcher sends [an ID for the account](watcher.md#accounts) of a session, and the collector alone has the names, so one change shows on every dashboard.

- **An account without a name shows none:** no pill, and the group "(no account)". Its config folder is no name, since the same one can be another account on the next machine.
- **Two IDs can have one name.** They are then one in pills, groups and filters, as for an agent whose ID differs on each machine.
- **Which accounts there are** comes from the sessions, so one shows with its first session. A name stays when the sessions go.

## Account usage

The collector keeps [the readings](protocol.md#account-usage) that the watchers send, in a table `usage_readings`: the newest one of each account from each machine.

- **One account on several machines is one entry.** The newest reading with limits counts while it is at most 30 minutes old. Otherwise the newest of all does, also one with a trouble. So a computer that cannot ask does not hide what another one just read.
- **The ID says that it is the same account** for Claude alone. For Codex and Antigravity it [differs on each machine](watcher.md#accounts), so there each machine has an entry of its own. Entries with one name are not made into one: two accounts can have the same name.
- **It goes** 7 days after it was taken, and with its machine when that is removed.
- **No history:** only the newest reading is kept, and no notice comes of it.
- **A secondary** gets the readings of its own computer, and of [others that report to it](one-app.md#a-secondary-for-other-computers), from their watchers. Nothing is copied from the primary.

## Computer load

The collector keeps [how busy each computer is](protocol.md#computer-load): the newest reading of each, and its readings of the last hour for the charts. They are in memory alone, and no notice comes of them.

- **A computer that stops sending stays,** with the time of its last reading, so the panel can say how old it is. It goes when the machine is removed, or when the collector restarts.
- **The history** is of the hour before the newest reading, with at most 240 readings: a watcher sends 120 in that time. A restart empties it, and it fills again.
- **A computer that was paired again** has another ID and the same name. Its new reading takes the place of the old one once that is out of date, so two computers with one name both stay. A new ID without a history takes over that of the old one.
- **A secondary** gets the readings of its own computer, and of [others that report to it](one-app.md#a-secondary-for-other-computers), from their watchers. Nothing is copied from the primary.

## Activity

One feed over all sessions, newest first: a session started, its state changed, it went possibly stuck, a summary came, a notice was sent, it ended.

- **Only changes,** worked out from the event log with the rules for states, so tool use never floods it.
- A possibly stuck entry is always followed by one when the session moves again, even to the same state, so a stuck spell has a visible end.
- A late event is put in its place: the session's entries are built again.
- It shows titles, projects, machines, states, summaries, and the question that a notice was about. Never prompts or replies, and of a tool's input only [what an approval is for](watcher.md#what-an-approval-is-for).
- It reaches as far back as the log, and says so where that cuts a session's start.

A session's timeline is the same entries for that session alone. An app can ask for [the details](protocol.md#the-details-of-a-timeline) too, in both: what the session asked, the steps it finished, its pull requests and tags, and its compactions.

## Working time

From a session's first event to its end, or now, each stretch is one of three:

- **Working:** `working`, or `background` while subagents or a task of its own run. The second is also counted apart, as background time, so that an Hours panel can leave it out.
- **Waiting on me:** `needs_input` or `error`: a question, a permission prompt or an error.
- **Idle:** the rest: `idle`, `finished` (a finished turn asked nothing, [M19](milestones.md#idle)), a turn that waits only on CI, and a working spell from the moment it became possibly stuck, so a crashed session does not run up hours.

It comes from the same replay as the feed, so late events correct it, and nothing new is stored. It covers only what the log keeps. Show it per session, per day for a session that spans several, and per hour below.

## When a list of tasks may end

The collector guesses [how long a list may still take](protocol.md#when-a-list-of-tasks-may-end) by the lists that are over, of all sessions in the log (`StepTimes`):

- **Each step of a list that is over** is kept with how many steps were left when it began, how long the steps before it took, how long it lasted itself, and how long it was to the end of its list. All of it is working time, from the same replay, so nothing new is stored. A list that began before the log does is left out.
- **It goes by steps that are alike:** as many steps left (six or more count as one), after about as much work. With fewer than 15 of them it takes those with as many steps left after any work, and with fewer than 15 of those it says nothing.
- **The middle half of them** is the range: a quarter of the lists ended sooner, and a quarter later.
- **One estimate for each of up to 19 moments of a step,** by only the steps that lasted longer than that. *Why:* the longer a step goes on, the longer it is likely to go on, so a time worked out at its beginning runs out long before the step does.
- **It is worked out once for each step,** when it begins or when the collector starts. So a range does not jump because some other list ended.
- **How good it is:** replayed over 12 days of one user's lists (2,254 of them), each by the earlier ones only, the real end was within the range half of the time. Its middle was within a factor of 2 in 40% of the minutes, against 17% for the pace of the list's own steps.

### The time left in a merge queue

- **GitHub** says in how many seconds it may merge the pull request (`estimatedTimeToMerge`). It goes by its own guess, and the collector passes it on.
- **GitLab** says no such time for its merge trains. The collector goes by how long the last merged ones took (`duration`), up to 20 of the same target branch: the middle one, less the time since this one joined. That is one more request for each poll of a merge request in a train. Once it takes longer than that, there is no time.

## Hours and the digest

- **Each hour** in which at least one session's summary changed has a digest: a line per changed session, grouped by machine and project, with its title, newest summary and state, and the number waiting on me, possibly stuck and ended. Quiet hours make none.

  > 10:00–11:00. laptop – example/shop: Fix the tray icon: icon fixed, waiting on review. 2 sessions need input; 3 ended.

- It is put together, not written by a model: free, and always the same for the same input.
- **It is worked out when asked for, and not stored.** An hour tells what was so at its end. A late event corrects its hour, and there is nothing to catch up on after a restart.
- **The Hours view** shows a day's digests with each session's counted time in that hour, and the hour's total. Sessions that work at once add up, so a total can pass the hour. The current hour is told as of now.
- **What it counts is the panel's own** ([M19](milestones.md#hours-settings), the `count` of [`GET /hours`](protocol.md#what-an-hour-counts)), and the collector works it out from the same replay:
  - **Working** (the default), with the background or without it, or **working and waiting for my answer**, where a wait counts from its start for 30 minutes at most, a setting.
  - **An hour lists** the sessions that worked in it, at least a minute (a setting), or, as before, also those whose summary changed. A listed session shows its newest summary of the hour.
  - **The hour's total** adds up the sessions it lists. An hour is shown when it is the current one, or lists a session. The counts of its heading (waiting on me, possibly stuck, ended) are of every session that the filter lets in.
- A digest is never pushed as a notification.

## Notifications

**The collector alone decides,** and everything else shows what it is given, so nothing notifies twice for one wait.

- **What notifies:** needs input, and what became of the session's work: `pr_blocked`, `ready_to_merge`, `all_merged` and `tag_passed`. Errors, possibly stuck, `ci_failed`, `pr_merged`, `pushed` and `not_landed` can be turned on. *Why `pushed` is off:* a session can push to the default branch many times as it works. A session that finishes its turn does so only with the level [Priority](#a-finished-turn), as `turn_finished`, for which there is no setting.
- **When:** a wait starts with the event that put the session in its state, by that event's time, and ends with the first newer event that moves it out. It notifies once, when it is older than [its delay](#how-long-a-wait-is-left-alone) and still there, so a prompt answered at once never does. Coming back starts a new wait.
- **A guess** ([a wait that the agent did not announce](protocol.md#guessed-waits)) is a kind of its own, `may_need_input`, and notifies only once it is older than 3 minutes. It is on as long as needs input is, and can be turned off alone. When the agent then does say that it waits, that is a new wait, and notifies as one.
- Possibly stuck notifies once per spell.
- **Those of [the work](protocol.md#work)** (`pr_blocked`, `ready_to_merge`, `all_merged`, `tag_passed`, `pushed`, `not_landed`) notify when it has been left for [their delay](#how-long-a-wait-is-left-alone), so a session that goes on at once says nothing. While the session is at work, and for the minute after it stopped, nothing is left yet: `pr_blocked` and `ready_to_merge` tell about 75 seconds after the stop, once, and nothing when the session mended it meanwhile, since my acting would cross the session's work (M20). `not_landed` tells 30 minutes after the stop, as work often rests before its pull request. Each is told once per session for what it is about: the pull request, its head commit and the reason, all the merged ones together, or the tag or the pushed branch at its commit. Only a change that was seen counts: within 30 minutes of the session's last event, or of the poll before. A failed check is left to `ci_failed` where that is on.
- **A merge from before the session's end is no news:** `all_merged` is not told of a session that ended after the last of its merges, and counts as told. Sessions often end with "Archive this session?", which hides that all is merged until I archive it, and I know of the merge then. A merge that comes after the end is told. It goes by the forge's time of the merge, or by the poll that found it when the forge gives none. The same holds for `tag_passed`, by when the collector first saw that all checks had passed, and `pushed` is never told of a session that ended.
- **Never:** archived and stale sessions, and those known only from a summary.
- **[Its level](#attention)** can silence a kind for one session, or tell of it although it is off. What was silenced counts as notified.
- **A restart repeats nothing:** what notified is stored with the session. A kind that is turned on counts what is already waiting as notified. So does bringing a session back from the archive by hand.
- A notice is also an entry of the activity feed and of the session's history, with its kind and its question. The Notifications panel shows these entries alone, for as long as the log is kept.
- Set in `config.json`: `"notify": {"needs_input": true, "may_need_input": true, "may_need_input_after": "3m", "error": false, "stuck": false, "ci_failed": false, "pr_merged": false, "pr_blocked": true, "ready_to_merge": true, "all_merged": true, "tag_passed": true, "pushed": false, "not_landed": false, "after": "5s", "can_wait_after": "1m", "computers": "in_use", "phones": "always", "away_after": "5m"}`, which shows the defaults.
- The same question asked again after an answer is a new wait, and notifies again.
- **Not after a report** (`for_report`): when a turn that was only for a summary or for the progress ends with the question that was open before it, word for word, or with no question at all, the same wait goes on: a report answers nothing. Only a question that a turn ended with is kept so, not an approval. It keeps its start and its ID, so nothing notifies again, and a session that was set aside stays so. *Why:* a session that reports its progress every 15 minutes notified of one question six times in 75 minutes. Another question is a new wait. While the report is written the session has [`still_asks`](protocol.md#from-event-to-state), so the notification stays.

### How long a wait is left alone

The delay is there for what is over without a notice. So it is short where the session is stopped until I act, and longer where nothing is lost meanwhile.

| What | Delay | Setting |
|---|---|---|
| `needs_input` that stops the session: an approval, a plan, a question in the middle of a turn that the agent waits for, or one that it says it stops for. Also `error` and `stuck` | 5 seconds | `after` |
| `needs_input` of [a question that can wait](protocol.md#questions-that-can-wait) | 1 minute | `can_wait_after`, and never less than `after` |
| `turn_finished`, `pr_blocked`, `ready_to_merge`, `all_merged`, `tag_passed`, `pushed` | 15 seconds, as the agent often goes on by itself | none, but never less than `after` |
| `may_need_input` | 3 minutes | `may_need_input_after` |
| `not_landed` | 30 minutes from the session's stop | none, but never less than `after` |

*Why these:* in the events of one Mac in December 2026, from when every wait had a minute, 20% of 259 questions that can wait were over within 15 seconds and 51% within a minute. Of 70 approvals and questions in the middle of a turn, 19% were over within 5 seconds and 34% within 15.

A wait is told at its moment by a timer of its own, and what a forge says at the next tick.

A notice carries its ID, the session, the kind, the time, the title, project and machine, the question when there is one, the reason of the wait (`plan` reads "Plan to approve"), [why the turn failed](protocol.md#why-a-turn-failed), or the status that it tells of, and the ID of the event that began the wait. The notice is sent as these separate fields, never as finished text, so that each machine can show it [in its own way](design.md#notifications). It reads:

> **shop**<br>
> **Fix the tray icon**<br>
> Should I merge it?

A guess reads "May need input: …" instead. Never a prompt, a reply or a summary. [What a notification looks like](design.md#what-a-notification-looks-like) has the rest, with its picture.

### The computer in use

Only the computer in use shows a notice: the one with the latest keyboard or mouse input. `"computers": "all"` in `notify` makes every computer show it. One computer alone is set in [the settings of its UI](design.md#notifications), and then sends no claim.

The choice is made when there is a notice, so no computer reports all the time what its user does. The notice says that it has to be asked for, and every UI that would show it [sends a claim](protocol.md#claiming-a-notice) with how long ago its computer was used.

- **1.5 s after the first claim** the collector decides. The latest input wins, and the first claim on a tie.
- A computer that cannot tell how long ago it was used shows it too.
- When a computer says that the wait was shown already, nobody else shows it. After a move to another collector the same wait can come again.
- **A claim that comes later gets no,** such as one from a computer that was asleep.
- **Unless nobody has won:** when the winner does not come for its answer within a second, the next computer that asks shows it.
- **Better twice than never.** Without an answer in time, the UI shows the notice. So after a restart of the collector, which forgets the claims, two computers can show the same one.
- **A phone or tablet never is it.** [A viewer](protocol.md#a-viewers-token) cannot claim, so it shows every notice that it gets. Which ones it gets is [a setting](#phones-only-when-away).
- The claims are in memory only: the last 200 notices, for 15 minutes. The times are dropped when it is decided, and are never stored or logged.

The collector chooses among the computers that follow it. Computers that follow different collectors each show the notice.

### Phones only when away

`"phones"` in `notify`, for the [viewers](protocol.md#a-viewers-token) and [ntfy](#ntfy) together: `"always"`, the default, or `"away"`. In the settings it is **Send it there** under **Phones and ntfy**, on the page **Notifications**.

With `away`, a notice goes to them only when no computer was used in the last **5 minutes** (`"away_after"`). The collector learns that from the claims that the computers send for the notice anyway (above), so they report nothing more than before, and nothing changes for them: they hear of the notice at once, and are answered as ever. With `always` the claims have no say, and phones get each notice at once.

- **It waits as long as the computers do,** 1.5 s from the first claim, and then sends when the latest input is older than the limit.
- **With no claim within 5 s it sends:** no computer is on, or none follows this collector. It also sends when no computer can tell when it was used. When one of several can tell, that one counts. Better twice than never.
- **It looks once.** Whoever leaves the desk just after a notice does not get it on the phone. A claim that comes too late changes nothing.
- **What was held back is marked so** in the database, for good: no viewer that connects later gets it, whatever the setting is then. It is in the feed and in the session's history as any other notice.
- **Phones get the notices in the order of their IDs.** A later one waits for an earlier one that is not decided, at most 6.5 s, and so does [a viewer's stream](protocol.md#the-live-stream), which goes on with everything else.
- **A restart before the decision sends it,** to ntfy too, if it is of the last hour. So does turning the setting off. A new `away_after` counts for what is not decided yet, and a new address of ntfy gets it.
- When the database fails, the decision stays as it was made, and is stored once the database works again.
- The waits go by a clock that a change of the system's time does not move.

What it cannot see:

- A computer whose notifications are off, or that shows every notice [whether or not it is in use](design.md#notifications), sends no claim, so its user counts as away.
- So does the user of a computer that follows another collector. A [secondary](one-app.md#what-is-copied) has this setting from its primary, and decides for the viewers paired with it, by the claims that it gets itself. While its computers follow the primary it gets none, so its viewers get every notice, 5 s later.

It needs `"computers": "in_use"`, the default, as there are no claims without it. With `"all"`, `away` is refused, at the start and by [the API](protocol.md#settings), and the message says why. The settings window offers it only with **the computer I use**.

### Handled on one device

When I act on a notification at one computer or phone, the others take theirs away. The notice is then **handled**, which the collector stores for good and [tells every device](protocol.md#handling-a-notice).

| Handles a notice | Does not |
|---|---|
| a click or a tap on it | High Raven is open, or its window is in front |
| closing it, wiping it away or clearing it | the system takes its banner away after some seconds |
| [setting its session aside](#set-aside) | |
| [setting a level](#attention) that silences it | |
| opening its session from High Raven: its details, its page or its terminal | the session shows in a list, or is selected there |

*Why only these:* an open window does not say that somebody looks. Who has gone for a glass of water still gets the notice on the phone.

- **It changes nothing of what the session needs.** It still needs me, on the board and in every count. Only the answer changes that, or [setting it aside](#set-aside), and [closes the notification](design.md#notifications) in any case.
- **A click, a tap or an opened session handles every notice of that session** until then, and marks the session [as seen](#seen-and-unseen). Closing a notification handles that one alone.
- **The next wait of the session notifies again.**
- **Nobody gets a handled notice any more:** not a device that connects later, not a phone for which it was [not decided yet](#phones-only-when-away), not ntfy, and no computer that still [asks whether to show it](#the-computer-in-use). It stays in the feed and in the session's history.
- **A device says it once.** When the collector does not answer, the other devices keep their notifications.

What it does not reach:

- **ntfy's own notifications** stay as they are, and closing one tells the collector nothing. A tap that opens the app counts.
- **An iPhone or iPad whose app is closed** takes its notifications away [once the app is open again](mobile.md#ios-only-while-the-app-is-open).
- **Devices that follow another collector.** A [secondary](one-app.md#what-is-copied) does not copy it from its primary.
- **A clear in the notification center of Windows,** of which [Windows tells nothing](platforms.md#windows). A click there counts.

### ntfy

For the phone. Off until an address is set, and meant for a server of my own on the home network: with a public one, titles and projects leave it.

- Set in `config.json`: `"ntfy": {"address": "http://ntfy.example/topic", "token": "…"}`. The token may be left out, and one with a space or an odd character in it is not sent. With an empty address the token stays for later, and nothing is sent.
- Publish as JSON to the server's root, with the topic in the body, so titles need no header encoding. No redirect is followed, and no proxy used.
- The priority is high for needs input, but not for a guess. The question is never sent.
- The title is the project without its owner. The message has the session's title and, on the next line, the status in words, such as "Needs input", or "Needs approval" for [an approval](protocol.md#approvals). Without a project, the title is the session's, and the message is the status.
- While a viewer (a phone or tablet with [the app](mobile.md)) is paired with this collector, a notice about a session has `click`, which a tap on the notification opens: `highraven:session/<id>`, with the session's ID as [the API](protocol.md#api) has it, percent-encoded but for its `:`. With no viewer paired there is no `click`, and a tap opens ntfy: without the app, nothing would open the link. It counts from the next notice after pairing or removing one. A phone that gets ntfy but has no app also gets the link while another is paired.
- With [`"phones": "away"`](#phones-only-when-away) it gets only what is sent while no computer is in use.
- A failed post is logged and dropped. One goes out at a time, with 10 s each.
- Only the primary sends. A [secondary](one-app.md#what-is-copied) keeps an address of its own, which can be changed, and sends nothing, as both would send and its server is usually on the home network.

## Pull requests and CI

Each session's repositories show their pull request and its checks. Sessions report nothing for it beyond the repositories, branches and links that the watcher finds; the collector asks the forges. No forge can reach a collector on a home network, so it polls instead of using webhooks.

### What is polled

- For each repository of a session that is not archived, and for an hour after it ends: its pull request, linked or looked up by branch, and with none, the checks of its head commit.
- **A session that is [kept on the board](#attention)** goes on after that hour, while a pull request of it is open: only those that are open, every 15 min. Its merge can be what I wait for.
- **Every 60 s** while a check is queued or running, while it is in a merge queue, for the first two minutes of a head commit without checks, since they take a while to show, and while a session waits on it or the forge has not said yet whether it can be merged; **every 5 min** otherwise. A new head commit is looked up at once. A merged or closed one is polled once more, then left.
- **When a session stops,** its open pull requests are asked about at the next tick, so that a push that mended a trouble is seen within [the minute after work](protocol.md#work) (M20).
- **Commits that are not pushed:** when the head commit of a session's branch is another one than that of its open pull request, the forge is asked whether it has it, and every 5 min for as long as it does not. That it is another one is not enough: somebody else can have pushed, and then the session's is only older. While the forge does not have it, the pull request is [`unpushed`](protocol.md#pull-requests-in-a-session), and is polled every 60 s while the session is at work, since the push can come at any time.
- A branch without an open pull request is looked up again every 5 min, so one made later, or after the last was merged, is found.
- A merged or closed one is polled again when a session begins to wait on it.
- **When it was merged** comes with the other fields, so it costs no request. A merged one that was stored without it gets no poll for that alone. Most were already polled once more and left, and [stay without a time](protocol.md#when-it-was-merged).
- The default branch is read once a day. A pull request found on it is ignored: it is a fork's. On any other branch a fork's counts only when its head is the very commit of the session.
- **A [secondary](one-app.md#when-it-works-and-when-it-is-quiet) asks only while somebody follows it** ([`PUT /following`](protocol.md#following)), or every token would be used twice at home. Quiet, it asks nothing, not even whether a token works, and shows what it knew. When the first one follows, it asks at once. A primary always asks.
- The poller ticks every 15 s on its own, off the main tick, with at most one query per token. Each query runs on a thread of its own, for at most 60 s, and stopping the collector drops it.
- With more to ask than fits in one query, the longest waiting comes first. What was asked in vain goes to the back.
- **Time left:** until the whole run is over, [by earlier runs](#the-time-left-of-a-run).

### The time left of a run

GitHub shows a job that waits for others only once those are done. So the jobs that run say little of how long a run with several steps still takes, such as a release. The collector goes by earlier runs of the repository (`secondsToEnd()` in `src/forge/RunTimes.cpp`):

- **A run** is all checks of a commit. Once all of them passed, or were skipped, the table `check_runs` keeps when each began and ended, for as long as the log goes back. One with a failure is not kept, nor one with a break of over 10 minutes, as something else set off the later jobs then. A commit whose checks go on again loses its run until they are over.
- **The three that are most alike count:** those that have the most of the checks that this one shows so far, and skipped the same ones. Of those alike, the newest. One that lacks over half of them is not used.
- **Each is replayed from where this run is now:** a job that is over counts with its real end, one that runs takes as long as it did then, and one to come begins as long after the job before it as then. That one is taken to be the last that ended before it began. The time left is the middle of the three.
- **Without such a run,** it is the longest of the checks that go on, each by how long it took when it last passed.
- **A check that was never seen before** is left out, so the time is then the least. With nothing else to go by there is none.
- **Overdue:** once the whole run should have been over for a minute, by the times of then, the checks are `overdue`, and `overdue_seconds` is by how much. Until then a job that takes longer than it did moves the end. A job that only waits for a computer does not make the run late. That way a job that hangs does not look like one that is about to end, and no run is overdue for ending a few seconds later.
- **How good it is:** replayed over the runs of this repository, 77% of the guesses for a release or the website were within a quarter of the real time, against 53% by the running jobs alone. For pull requests, whose jobs changed each time here, it was 28% against 24%.

### Tags

A tag that a session pushed is a release, or something else that sets off CI without a pull request ([watcher.md](watcher.md#tags)).

- **Looked up once** when it is pushed: its commit, through an annotated tag too. Again when it is pushed again, as one that was moved. A forge that does not have it yet is asked every minute for its first 15 minutes, then every 5.
- **Its commit's checks** are then polled as a head commit's are, and every minute for its first 15 minutes even with none, since a run can take a while to start. For **6 hours** after the push, then it is left.
- The table `tag_commits` keeps what was found, by repository and name, and is pruned as the commits are.
- **A failing check notifies** (`ci_failed`, below), on the default branch too, since a release that fails is the session's. Once all have passed, and the session has stopped, `tag_passed` does.
- While a check of its tag runs, a repository stays among the session's active ones.

### Tokens and forges

**GitHub and GitLab**, in the UI's collector menu and in the settings of the collector's app, lists the tokens with whether each works, and adds, changes and removes them. A change [goes through the collector](protocol.md#the-tokens-for-github-and-gitlab) and counts at once. They are kept in its config file, readable by its owner only, and never on a command line:

```json
{"forges": [
  {"host": "github.com", "kind": "github", "token": "…"},
  {"host": "github.com", "kind": "github", "owners": ["example-org"], "token": "…"},
  {"host": "gitlab.example", "kind": "gitlab", "owners": ["team/platform"], "token": "…"}
]}
```

- A repository uses the entry of its host with the longest matching owner, by whole segments and whatever the case. An entry without `owners` is the host's fallback.
- It never falls back to another token after a refusal, so a wrong setting shows instead of half working.
- Two fallbacks for a host, or one owner in two entries, are refused at start, as is an entry without a kind or a token. The message names the entry, never the token.
- An entry can give the address of the forge's API with `"api": "https://…"`, when it is not where the kind has it.
- The file can be edited by hand as well, and is read at the next start, or at the next change in the dialog. A change there writes the file again: only `forges` is different, but the keys are in the order of the alphabet.
- At most 16 of them ask at the same time, and the others wait for their turn. The API takes at most 100; the file may have more.
- A redirect to another address is never followed, so a token goes only to the host it is for.
- **An entry that another computer added** never reaches the collector's own computer, or an address that only that one gets to: loopback, unspecified, link-local, or a cloud's for a server's secrets. Such a `host` or `api` is [refused at once](protocol.md#the-tokens-for-github-and-gitlab). A name can stand for another address later, so the collector looks it up before each request, and asks nothing when one of its addresses is such a one: the token then shows as `failed`, and the log says why. A link-local IPv6 address beside others is no reason, as computers of the local network announce theirs like that. A name that is not found is not asked either, except through a proxy, which looks it up itself.
- The database keeps which entries those are, by a digest of each with its token. What is written in the file by hand, or added on the collector's own computer, is its owner's and may go anywhere, `localhost` too.
- When a token is added, changed, saved again, or when the collector starts, the collector tests it at once even without a session (`{ viewer { login } }` on GitHub, `GET /user` on GitLab), and tries again on the next tick when the host did not answer. This checks that the host accepts the token; a missing repository or permission shows as "no access" on a session's line.
- **GitHub:** a fine-grained token, read-only: Actions, Commit statuses, Contents, Pull requests and Metadata. Without Contents, a pushed commit reads as missing. There is no permission for checks, and none was needed on public repositories.
- **GitLab:** `read_api`.

### When it goes wrong

| What | Then |
|---|---|
| under 10% of the rate limit left | that token polls every 5 min until it resets |
| rate limited | it stops until the time the forge gives |
| token rejected (401) | it stops for an hour, or until it is replaced or saved again, and the API says which token |
| the token cannot see the repository | "no access" on its line |
| the forge does not have the commit | "not pushed" |
| network error | again at the next tick, with half as many items per query until one works, in case one of them is the reason |

What was known before stays on the screen meanwhile. Token trouble is in [`GET /forges`](protocol.md#api) and on the stream, by host and owners, never with the token. The UI shows it in a line at the top of the main window until it is dismissed, with a button to the tokens when one is rejected, and in the tooltip of the collector's button.

### GitHub

One GraphQL query per token per tick, with up to 20 items as aliases and the values as variables: per pull request `state`, `mergedAt`, `isDraft`, `title`, `headRefName`, `headRefOid`, `reviewDecision`, `mergeable`, `mergeQueueEntry { position estimatedTimeToMerge }` and the head commit's `statusCheckRollup` with its `contexts`. Of more than 100 checks it reads the first 100, and counts and judges the rest by the `state` and `totalCount` that GitHub gives for all. A `NOT_FOUND` or `FORBIDDEN` on an alias is "no access" for that item alone. Enterprise servers answer at `https://<host>/api/graphql`.

**The steps of a job** (`CheckRun.steps`) are asked for only while the checks go on, from the second poll on, and not in the lookup by branch nor while the quota is low. *Why:* a query for 20 pull requests cost 1 point of the 5,000 per hour without them, and 20 with them. A job lists its steps once it starts, and one or two more can follow at its end.

**Only the newest run of a workflow counts.** GitHub lists the checks of every run on a commit, also of a failed one that a newer run replaced, such as after a label was added. Runs replace each other when their workflow, event, and branch or tag are the same (`checkSuite { branch workflowRun { runNumber event workflow } }`), so a tag's run and a branch's at one commit both count. A check without a run always counts: another app's, or one that the token may not read. Of more than 100 checks, the replaced ones past the first 100 still count.

### GitLab

REST, at most 5 items and 40 requests per call, with the project's path as one escaped segment.

- `merge_requests/:iid`, then its pipeline's jobs. A fork's pipeline is under its own project.
- `merge_requests?source_branch=…` for the lookup by branch, `pipelines?sha=…` for a commit without one. A 404 from `repository/commits/:sha` is "not pushed".
- When it was merged is its `merged_at`.
- A job has no steps there, but a `stage`, which stands for its jobs where they are [too many for a bar](protocol.md#progress).
- Review and mergeability come from `detailed_merge_status` and `has_conflicts`.
- A failed job with `allow_failure` counts as passed. Manual jobs count as skipped.
- A `created` job counts as skipped when its pipeline is `manual`: nothing runs there, and it waits for a manual job that nobody started. In any other pipeline it counts as queued.
- Where GitLab does not merge without the pipeline (`ci_must_pass` or `ci_still_running` in `detailed_merge_status`), one that is `manual` makes `mergeable` `unknown`, so the merge request is not called ready.
- A canceled job counts as failed only when the pipeline itself failed or was canceled, and the job is not `allow_failure`. Else it counts as skipped, as the pipeline went on without it.

### The checks

Both forges give the same summary:

```json
{"state": "running", "total": 12, "passed": 7, "failed": 1, "running": 3, "queued": 1, "skipped": 0,
 "failing": [{"name": "test (windows)", "url": "…"}], "eta_seconds": 180,
 "jobs": [{"name": "build", "state": "running", "started_at": "…", "took_seconds": 600, "steps_done": 4, "steps": 9, "step": "Test"}]}
```

`jobs`, or `stages` in its place, is for [the bar of a session that follows them](protocol.md#pull-requests-in-a-session).

### Notices

- `ci_failed`: once per session and head commit, as soon as one check fails, required or not. Not for a commit on the default branch, which is everybody's, unless it is a [tag](#tags) that the session pushed.
- `pr_merged`: once per session and pull request. `all_merged` waits for the last of them, and for the session to stop.
- Neither for an archived or a stale session, nor for one whose [level](#attention) silences them.
- Seeing something for the first time never notifies, nor does comparing with a poll over 30 minutes old, so a start makes no burst.
- **A secondary that nobody followed** ([quiet](#what-is-polled)) is a collector that was off: a change of what it last polled under 30 minutes before is told when it asks again, once, and one after a longer spell is not. A pull request that it never saw tells nothing, whenever it changed. The notices of [the status](#notifications) go by their own rule, which looks at the session's last event as well.

### Not checked yet

Seen in daily use: checks on public GitHub repositories, merge requests and pipelines of up to 295 jobs on gitlab.com, and commits not pushed. Still to see with real tokens: checks of a private GitHub repository, "no access", a real merge queue's position and time, GitLab's rate-limit headers, paths with capitals, merge trains, and a fork's merge request.

## Discovery

So that a machine whose address changes is still found. Watchers and the UI send a broadcast; a collector answers with its port, its fingerprint and its version, and the address is the answer's source.

- The request is the text `highraven discover v1`, and anything else is ignored. The answer is one JSON object of at most 512 bytes: `{"port", "fingerprint", "version", "name", "pairing"}`, where `pairing` says whether the collector is open for pairing, and a secondary adds `"secondary_of"`, the name of its primary, which is shortened with "…" where the answer would not fit otherwise. An app skips the keys that it does not know, so older ones take a secondary's answer as any other.
- UDP, to `255.255.255.255`, each interface's own broadcast address, and `127.0.0.1`, sent again after a third of a second. Wait the whole second and take every answer. A collector that is reached in two ways answers twice, with two addresses: try each, at most eight side by side. An answer counts only from this computer or a private or link-local address, and at most 8 from one address.
- A collector answers only private or link-local addresses inside the subnet of one of its interfaces, and this machine. Never public ones, so it cannot be used to reflect traffic. At most one answer a second per sender (address and port), 8 per address, and 32 in all.
- One that listens on loopback only answers only this machine, as a secondary does while its switch [for other computers](one-app.md#a-secondary-for-other-computers) is off. One that listens on a single address answers only the subnet of that address, and one on an IPv6 address only cannot be discovered.
- The name and `pairing` are for the list a new machine picks from. An answer with a name that could mislead, such as one with control characters or over 64 characters, is ignored.
- The answer holds no secret. The fingerprint says who it claims to be, and the HTTPS connection proves it. So a false answer costs one failed connection. Anybody on the network can also answer with the fingerprint of another collector. In the list of a new machine that only adds an address, an "open", or a row of its own when its name differs: it never hides the collector or closes it.
- Only when the last address fails. Again after 5 s, as an answer can be lost, then after twice as long each time, down to once a minute while nothing answers.
- Broadcasts do not cross subnets or Tailscale. For those, the address is set by hand.
- Not mDNS: Windows has a responder of its own on that port, and a second one is fragile.
- The collector's machine needs an inbound rule for its UDP and TCP ports, on private networks only. The others need none.
- **On Windows the setup makes no rule,** as it needs no administrator. Windows asks the first time the collector listens on the network, under the name "High Raven Collector", and until somebody answers, other computers get no answer at all ([seen](platforms.md#the-windows-firewall-seen)).
- **On macOS the permission for the local network is the app's,** under its name, since the collector runs inside its bundle. macOS asks at the first answer to discovery, and keeps it over upgrades ([seen](platforms.md#macos-the-local-network-seen)).

## Configuration and commands

`config.json` in the collector's data folder, readable by its owner only:

```json
{"name": "Home", "listen": "*", "port": 47611,
 "rules": {"stuck": "20m", "keep_events": "35d"},
 "notify": {"ci_failed": true, "pr_merged": true},
 "forges": [{"host": "github.com", "kind": "github", "token": "…"}]}
```

- No file is needed. `name` is what people see in lists, and is the computer's name by default.
- `role` is `"primary"`, `"secondary"` or `"off"`. The collector's app reads and writes it itself, so it knows the role while no collector runs, and starts the collector when it is not `"off"`; one started all the same works as a primary. Its first start [writes it](one-app.md#the-first-start). The collector itself takes a file without a role for a primary's, which keeps servers and containers as they are.
- A secondary needs `"primary": {"name": "Home", "fingerprint": "…"}`, the collector that it copies its settings from ([one-app.md](one-app.md#primary-and-secondary)), where the copying adds `"copied_at"`. It refuses every change of what it copies, as [the API](protocol.md#api) says, and sends nothing to ntfy. The collector's app makes a collector a secondary ([one-app.md](one-app.md#becoming-a-secondary)). It [copies](protocol.md#how-a-secondary-copies) `rules`, `notify` and `forges` into this file, and keeps the rules and notices that it does not know there without using them. The database's `settings` table keeps `categories_from`, the primary whose category IDs it has. Archiving a session and giving it a category stay open on a secondary: it [sends them to its primary, and takes the primary's](protocol.md#how-a-secondary-sends-and-takes-them), over the same connection, for the sessions of its computer by the name in the watcher's `config.json`, but never of a session that had an event with another computer's token. `status` says how that went last, in `marks`.
- [**Make This the Primary…**](one-app.md#when-the-primary-is-gone-for-good) makes a secondary the primary: `role` `"primary"`, and `"replaces": {"name", "fingerprint", "since"}`, the one that it copied from, in place of `primary` and `other_computers`. With it the new primary tells the old one when it is back ([stepping down](protocol.md#stepping-down)). A collector that stepped down has `"replaced_by": {"name", "fingerprint", "since", "at"}`, written with its yes, with the role `secondary` and that one as its `primary`, or `off`. The rules and notices that it kept unused go, the copied tokens stay. Where there is no screen, the same change by hand does it. A collector that starts as the primary and still has what a secondary keeps, `categories_from` or the `since` of `GET /marks`, forgets both, and which of its marks the old primary had not taken, once.
- `listen` is `"*"` for every address, which is the default, `"localhost"` for a collector that only serves its own computer, or one address. It always listens on loopback as well, for the programs beside it. A test copy (`--data`) keeps to loopback unless the file says otherwise. A secondary listens on loopback alone whatever it says, and discovery answers only its own computer, until `"other_computers": true` lets [other computers report to it](one-app.md#a-secondary-for-other-computers): then it listens as `listen` says, as a primary does. While it is off, the machines paired with it stay paired and their tokens are refused (503 `others_off`), and nobody else can pair. On or off, it is never copied from, and gives nobody [a secondary's token](protocol.md#a-secondarys-token).
- Its key is in `identity.pem`, readable by its owner only. Losing it makes it another collector, and every machine has to be paired again. `pairing.json` is for [the programs beside it](protocol.md#the-collectors-own-machine).
- `notify` and `ntfy` are described under [Notifications](#notifications).
- `rules` has the limits of [Clocks](#clocks): `stuck`, `background_stuck`, `subagent_quiet`, `silent_tool`, `ci_wait`, `pr_after_work`, `new_badge`, `stale`, `archive_ended`, `archive_idle`, `keep_events`, `keep_sessions`. A wrong value stops the start with a message.
- A name that this version does not know, at the top or in `rules` or `notify`, is not used, and the log says so at the start, with the one that it looks like. So neither a typo nor going back to an older version stops the collector. In `ntfy` and `forges` it does, since what is wrong there can be a token.
- `forges` has the [tokens](#tokens-and-forges) for GitHub and GitLab, which the UI can change.
- `ecapplog` sends the collector's logs to an [ECAppLog](https://github.com/RangelReale/ecapplog) viewer. Off by default (`false`). Accepts `true` (`127.0.0.1:13991`), `"host"` or `"host:port"`, or `{"enabled": true, "address": "127.0.0.1", "port": 13991, "app": "highraven-collector"}`.
- **Settings…** in the menu of the collector's app, under **Role** and on the pages of **All computers**, changes all of it but `ecapplog`, so only that has to be written into the file by hand. It goes through [the API](protocol.md#settings) as the collector's owner, so it works as well with a collector in another process. The collector writes only what was changed and leaves the rest as it is, unknown keys too, and writes nothing into a file that is wrong.
  - `rules`, `notify`, `ntfy` and the tokens count at once, as after a restart.
  - `name`, `listen` and `port` need one, so **OK** becomes **Save and Restart**: the app stops the collector and starts it again. Machines stay paired, keep their events meanwhile, and [find it again](#discovery). One with an address set by hand needs the new port there.
  - It first tries that it could listen on the new port, and that the address is one of this computer's. If not, it says so and changes nothing.
  - A collector that the app does not run, as a service, in a container or on a server, has only the file, which it reads when it starts, its commands, and the UI for the tokens and the names of accounts.
- A file that others can read is made private at the next start, with a warning when it holds a token. The collector does not start when that fails.
- `highraven-collector run storing` serves until it is stopped, `stop storing` stops the running one, and `status storing` says whether it runs, where, and which version. Without the last word they are about the watcher too, [where there is one](one-app.md#the-two-parts). `role` says whether this computer stores the board, and `role primary` or `role off` sets it, for the next start. The app starts it as its role says.
- `highraven-collector pair` opens it for pairing, draws [the QR code for a phone or tablet](protocol.md#the-pairing-link) when it writes to a terminal that is wide enough, shows the number of the machine that asks, and takes a yes or no. Ctrl+C closes it. `machines` lists the paired ones, with "(a viewer)" at [a phone or tablet](protocol.md#a-viewers-token), and `machines remove <number or name>` revokes one. For a machine that asks, the question whether it may work as a secondary comes after the number. `machines allow-secondary <number or name>` lets a paired one work as [a secondary](protocol.md#a-secondarys-token) where there is no screen, and `machines deny-secondary <number or name>` takes that back. `step-down <number or name> [secondary|off|refuse]` answers a secondary that asks this collector to [step down](protocol.md#stepping-down) for it. All of them ask the running collector.
- `highraven-collector categories` lists [the categories](#categories) in their order. `categories add <name> [<#rrggbb>]`, `rename <name> <new name>`, `colour <name> <#rrggbb>`, `move <name> <place>` and `remove <name>` change them, and list them again.
- `highraven-collector service <command>` is for [the Windows service](#the-windows-service), which the commands above do not reach.

## Running as a service

- **Windows service:** [below](#the-windows-service).
- **Container:** not root, with a volume for the data folder. `/healthz` is its health check. Broadcasts do not reach a container's own network, so discovery needs the host's, or an address set by hand.
- **Everywhere:** stopping ends the streams first, waits up to a second for the clients to take it, and closes the database properly, leaving no `-wal` file behind.

### The Windows service

For a computer whose collector has to run with nobody signed in. The setup does not install it, since it works without an administrator. The commands, in a terminal that runs as administrator:

| `highraven-collector service …` | Does |
|---|---|
| `install` | sets it up and starts it, or brings it to this version |
| `install --move-data [<folder>]` | the same, and moves the collector of your home folder into it, or the one of another `.highraven` folder |
| `uninstall` | stops and removes it. Its data stays |
| `start`, `stop` | from the next start of the computer it runs again in any case |
| `status` | also in an ordinary terminal, where it says less |
| `pair`, `machines`, `machines remove …`, `machines allow-secondary …`, `machines deny-secondary …`, `step-down …` | as without `service`, for the collector in it |
| `run` | only Windows gives this one |

Without an administrator's rights a command says that it needs them, and changes nothing. It never asks Windows for them by itself.

**The account.** It runs as `NT SERVICE\HighRavenCollector`, an account that Windows makes for this one service.

- It has no password, so none is typed, stored or on a command line. It can do no more than any user, and has no user's files. It gives up the right to act as a user that connects to it, which every service has by default.
- **Not the user's own account:** that needs the password, in a dialog of the system, and again after each change of it. The service would also have all that its user has.
- **Not `LocalService`:** other services have that account too, and could read the tokens. **Not `LocalSystem`:** it may do everything.

**The files.**

| Where | What | Who may change it |
|---|---|---|
| `C:\Program Files\High Raven Collector` | a copy of the program, with only what it needs | administrators |
| `C:\ProgramData\High Raven` | its data, as in `.highraven`, with `collector\collector.log` | the service and administrators, who alone can read it |

- **It never runs the program of the setup.** That one is in a folder that its user can change, so every program of the user could put another file there and get the rights of the service. `install` makes the copy, after trying that it starts. So give that command only with a program that you trust, as with any other that runs as administrator.
- **So an upgrade or removal of High Raven does not touch the service,** which goes on with its own version. The setup and the uninstaller notice it and say which command brings it up to date or removes it.
- **A data folder that is there already** is used only when it belongs to the service or to administrators, and nobody else can open it. Every user may make folders in `C:\ProgramData`, and could leave one with a key or settings for the service to find.

**This computer's own programs** cannot read the service's `pairing.json`, and that stays so: whoever can read it may do everything. They pair as any other computer does, once, with `service pair` and **Connect to a Collector…**. The UI then has no **Pair a Machine…** for it; that is `service pair` too.

**A collector that was there** goes on in the service with `--move-data`: its key, its database and its settings move, so every computer stays paired, this one as well. It has to be stopped first: choose **Off** under **Role**, or the app starts it again. The old files are put aside in `collector\moved` and not deleted, and the collector no longer starts at sign-in. When the service does not start, nothing is moved. Without the option, the service is a new collector, and `install` refuses while yours runs.

**The collector's app beside it** shows that the service is there, leaves it alone, and starts no collector of its own. A collector started by hand has other files, so its lock does not stop it, but the port does: it says that the service runs, and ends. Only one of the two can be the collector of a computer with the default ports.

**Other computers** reach it once the firewall lets them. Windows does not ask for a service, so `install` prints the command that makes the rule, for private networks only, and leaves it to you.

**Its life:**

- It starts with the computer. After a failure Windows starts it again after 5 s, then 1 min, then every 5 min, and begins anew after a day without one. A start that fails counts, such as with a port in use or a wrong `config.json`, and its log says why.
- `stop` and a shutdown of the computer stop it as everywhere. At a shutdown it has 30 s.
- While it starts and stops, it tells Windows every 2 s that it goes on. A start that takes over 10 minutes, or a stop over one, counts as hung.
- The log has a limit of 1 MB, with one older file beside it. It holds no token.
- With `--data` it is a test copy, under a name, a program folder and ports of its own. `packaging/windows/check-service.ps1` uses that to try all of this.
