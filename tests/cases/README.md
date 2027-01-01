# Shared cases

What the sessions mean, as files that every app runs: the C++ tests, and the unit tests of the [Android and iOS apps](../../docs/mobile.md#one-meaning-three-languages), which have their own versions of the same rules. **A rule changes here first:** change or add the case, see it fail, then change the code of each language.

Everything in them is invented. Never put in a real name, title, path, address or host.

## The files

UTF-8 JSON, one file for each kind:

```json
{
  "about": "what the kind is",
  "cases": [
    {"name": "tokens: 1100", "input": {"text": "tokens", "count": 1100}, "expected": "1.1k"}
  ]
}
```

- `name` is the case's own in its file. A test that fails shows it.
- `why`, which can be missing, says what is not clear from the case. A test ignores it, and `about`.
- `input` is all that the result depends on. Nothing is taken from the machine: not the time, its zone or the language. Its keys are always those below, so a test can refuse others as typing errors.
- `expected` is compared whole: a key more or less is a failure too. `session.json`, `look.json` and `rows.json` are the exceptions.

Sessions, settings, states and the other words are those of the [protocol](../../docs/protocol.md). A key that a session does not have is one that the collector left out. Times are RFC 3339, in UTC.

| File | `input` | `expected` | C++ test |
|---|---|---|---|
| `session.json` | `session`, as the collector sends it | what is read of it | `tst_protocolcases` |
| `status.json` | `session` | `status`, `work` when there is any, `depends_on_me`, and `work_badge` when it has one | `tst_protocolcases` |
| `tasks.json` | `session`, `now` | of its list of tasks: how many are `completed`, the text of the `current` one or null, `may_be_out_of_date`, and `left_ms`, the milliseconds that it may still take, or null | `tst_protocolcases` |
| `progress.json` | `session`, `now` | what its [line of progress](../../docs/protocol.md#progress) shows: the `source`, `tasks`, `report`, `both` or `checks`, `percent` or null, whether it is a `guess`, `done` and `total`, the `step` and whether it is `step_from` the list or the report, whether it is `old`, `left_s`, the seconds that it may still take, or null, whether that is `at_least`, as the checks of a pull request say it, and `steps`, the status of each one when a bar draws them one by one, or null, with the `shares` of those of `checks`, how much of each is done in percent; or null for nothing | `tst_protocolcases` |
| `schedules.json` | `session`, `now` | when the next `progress` report and the next `summary` are `due`, or null for no other, and when they end, `ends` or null; or null for one that comes at no interval any more ([rules](../../docs/protocol.md#progress)) | `tst_protocolcases` |
| `link.json` | `kind`, where the link comes from; `link` | whether it may be opened | `tst_protocolcases` |
| `pairing.json` | the names, and the 32 bytes of the others in hexadecimal | `machine_key`, `commitment`, and `number`, the six digits as a text | `tst_pairingcases` |
| `pairing_link.json` | `link`, the text of a QR code | `hosts`, `port`, `name` and `key`, or `refused` with why ([its rules](../../docs/protocol.md#the-pairing-link)) | `tst_pairinglinkcases` |
| `view.json` | `sessions`, in any order; `settings` of the view; `now`; `categories` in my order, and the `looks` of pills, when they matter | `count` and `needs_input`, over all that show, and the `list` | `tst_viewcases` |
| `counts.json` | as in `view.json`, with the `settings` of a view of the [session counts](../../docs/design.md#session-counts) | the `view` and whether it is `centered`; `count` and `needs_input`, over all that count; the `groups`, each with a `list` of those in it, but the innermost ones; and the `columns` of a table, by their values | `tst_viewcases` |
| `feed.json` | `entries` of the activity, newest first; `utc_offset` of the place | the lines, from the top | `tst_viewcases` |
| `timeline.json` | `entries` of one session's [timeline](../../docs/design.md#the-timeline) with its details, newest first; `now`; `utc_offset` of the place; `is_complete`, whether nothing older can be loaded, which is so when it is missing; `open`, the cursors of the first entries of the turns that are open; `look`, the `seen_until` of the session, when I looked at it before | its rows, from the top ([below](#timelinejson)) | `tst_viewcases` |
| `old_projects.json` | `sessions`, in any order; `now`; the `looks` of pills, when they matter | the [old projects](../../docs/design.md#old-projects), sorted | `tst_viewcases` |
| `old_settings.json` | `settings` of a view or a panel, as [an earlier version](../../docs/design.md#settings-of-earlier-versions) saved them | the settings that they are read as | `tst_viewcases`, only the filters |
| `search.json` | `search`, as it was typed; `session` | whether it is found | `tst_viewcases` |
| `times.json` | `session`, when it was received (`received_at`), `now` | the seconds of its life until now: `worked`, `waiting`, `idle`, and `background`, which is a part of `worked` | `tst_viewcases` |
| `hours_settings.json` | `settings` of a view of the hours | what it asks the collector for: `filter` and `count`, whole; and its `columns` | `tst_viewcases` |
| `hours.json` | `answer`, what the collector gives for a day | `counted_seconds` of the day, and its `hours` | `tst_viewcases` |
| `subagents.json` | `session`; `now` | the `lines` of its subagents, and how many `others` run of which nothing is known | `tst_viewcases` |
| `usage.json` | `usage`, the readings as [`GET /usage`](../../docs/protocol.md#account-usage) gives them; `sessions`, in any order; `settings` of a view of the account usage; `now`; `utc_offset` of the place | the accounts, in order ([below](#usagejson)) | `tst_viewcases` |
| `text.json` | `text`, which one it is; the rest depends on it | the text | `tst_viewcases` |
| `notice.json` | `notice`, as the collector sends it; `shows_status`, whether a picture with the badge of its status is beside the text | the `title`, `subtitle` and `text` of its [notification](../../docs/design.md#what-a-notification-looks-like); with a project also what its picture has without a chosen icon: the `initials`, and their `color` | `tst_noticecases` |
| `unseen.json` | `session`; `now`; `utc_offset` of the place | what its line shows of [news that I have not seen](../../docs/protocol.md#seen-and-unseen) ([below](#unseenjson)) | `tst_unseencases` |
| `look.json` | `choices` of a [session layout](../../docs/design.md#the-file), as a file has them; a `change` of some of them, when it matters | what is `shown`, and what is `written` back | `tst_lookcases` |
| `rows.json` | `rows`, how the [rows of all lists](../../docs/design.md#the-rows-of-all-lists) look, as a file has it; a `change` of some of it, when it matters | what is `shown`, and what is `written` back | `tst_lookcases` |
| `pills.json` | `sessions`, in any order; `settings` of the view; `choices` of its layout; `now`; the `accounts` of the collector, when they matter | the pills of each session that has a row | `tst_lookcases` |
| `branches.json` | `session`; `choices` of the layout, with a limit on the branches; `now` | the `lines` of its branches, how many `more` there are, and how many of those have `problems` | `tst_branchcases` |
| `pulls_summary.json` | `session`, `now` | what [the line of all its pull requests](../../docs/design.md#the-choices) says ([below](#pulls_summaryjson)), or null for no line | `tst_branchcases` |

The files of the folder `attention` are about [what I say of a session by hand](../../docs/protocol.md#attention). The tests of both phone apps read them too, with the file of the same name beside the folder.

| File | `input` | `expected` | C++ test |
|---|---|---|---|
| `attention/view.json` | as in `view.json`, and `attention`, the answer to `GET /attention`; missing with a collector that has none | as in `view.json` | `tst_viewcases` |
| `attention/status.json` | as in `status.json` | as in `status.json` | `tst_protocolcases` |
| `attention/search.json` | as in `search.json` | as in `search.json` | `tst_viewcases` |
| `attention/text.json` | `text`, which one it is; `now`; the rest depends on it | the text | `tst_viewcases` |

The files of the folder `mobile` are for the phone apps alone, so no C++ test runs them:

| File | `input` | `expected` |
|---|---|---|
| `mobile/check_link.json` | `link`, the page of a check | whether it may be opened. The desktop opens none |
| `mobile/failure.json` | `session`, `now`, `utc_offset` of the place | why its last turn failed, or an empty text. The words are the desktop's, whose own tests have them too |
| `mobile/layouts.json` | `rule`, which one of the session layouts; the rest depends on it | depends on it |
| `mobile/rename.json` | `session`, as it is now; `before`, the title that the field began with; `typed` | the `title` that the collector is asked for, null for [the agent's own](../../docs/protocol.md#my-own-titles), or null for no request |

### session.json

`expected` has only the fields that the case is about, so compare those alone. Null is a field that says nothing: no text, no list, no time, `false` or 0. An object inside is whole: what it does not name says nothing either. Times are written with milliseconds, and `state` and `category` always say something. What an app has no use for, such as `capabilities`, its test may leave out.

### status.json

The status is read from the session. Without one, or with a kind that is not known, the state alone says it. The [rules](../../docs/protocol.md#status) are the collector's, and `tst_sessionstatus` tests them.

### view.json

`settings` is that of a [sessions panel](../../docs/design.md#storage): `filter`, `group`, `needs_input_first`, `favorites_first`, `held_last`, `order`, `reversed`, `then_by`, `then_reversed`, `finished`, `archived`, `collapsed` and `pinned`. `list` has, in order, a session's ID, or a group:

| Key | |
|---|---|
| `group`, `value` | its level, and what its sessions have there |
| `label` | what the app writes |
| `path` | its name in `collapsed` and `pinned` |
| `count` | its sessions |
| `needs_input`, `stuck` | how many of them; not there when none |
| `pinned`, `collapsed` | `true`, or not there |
| `list` | what is in it; not there when it is collapsed |

Sessions, categories and settings are read as in `session.json`: with missing and unknown keys.

### attention/view.json

- **The levels and switches** of its list are partly invented: an app must not know any by its ID, but for the switch `favorite`, which `favorites_first` goes by.
- **A group by status** can have the `value` `attention:` and the ID of a level: that of the sessions that are [out of my way](../../docs/protocol.md#attention).

### attention/text.json

| `text` | From | |
|---|---|---|
| `lasting` | `since` (null when not known) | for how long: "for 12 days" |
| `level` | `attention`, as in `attention/view.json`; `session` | the level of the session, for how long, and the note |

### feed.json

A line is a day's heading, `{"day": "2026-12-18"}`, or an entry by its `cursor`, with `worked_seconds` when it ended a spell of work whose start is there. [One line for a turn](../../docs/design.md#a-line-of-activity-notifications-and-hours) is the rule: that a session began to work has no line once a later entry says what became of it.

### hours.json

`answer` is that of [`GET /hours`](../../docs/protocol.md#what-an-hour-counts). Each of the `hours` has, in order, its heading (`start`, `end`, `counted_seconds`, and `current`, `needs_input`, `stuck` and `ended` when they say something) and its `sessions`, one line each: the `summary`, the `state` and `stuck` when its summary changed in the hour, and all of its times, whichever of them count.

### subagents.json

A line has the `name` of what the subagent does, what else is known `about` it, its `depth` under those that started it, `asks` when it waits for my answer, and `over` once it has ended. What says nothing is left out: an empty text, `false` and 0.

### usage.json

| Key | |
|---|---|
| `title` | the account's name, or where it is |
| `agent` | what its agent is called |
| `sessions` | how many it has that neither ended nor are archived |
| `read`, `old` | when it was read; `true` when that is too long ago to rely on, or not there |
| `limits` | each with its `name`, the `text` beside it, and the percentage `used`, which is not there when it is not known now |
| `trouble` | why there are none, in place of `limits` |

### look.json and rows.json

`shown` and `written` have only the keys that the case is about, so compare those alone. A desktop and a phone have other values in Full, and a phone does not offer every choice, so a case names only what both read in the same way.

- **`shown`** is what the app makes of the choices, written as a new layout.
- **`written`** is what it writes over what it has read.
- **`change`** has other values for some keys. They are set after reading and before writing.

### pills.json

`expected` has the ID of each session that has a row, with its pills in their order: `project`, `account`, `agent` and `machine`. One without its name is `icon:project`. What the groups of the list name has no pill, and the account has one only when the `accounts` have more than one name. Those without a name count as one.

### branches.json

Each of the `lines` has, when it has them:

| Key | |
|---|---|
| `name`, `branch` | of the repository, and what is checked out there |
| `faded` | `true` when its name is faded, as the session is not busy with it |
| `pulls`, `tags` | the numbers and the names of those that show, in order |
| `bars` | what has a bar of its checks, in order: a pull request (`#3`), a tag by its name, or the `commit` of the branch |

The desktop has these rules in its drawing, so `tst_branchcases` draws the lines and reads them again. It cannot tell the bar of the commit from that of a pull request before it, so no case has a pull request that shows without a bar together with a commit that has one.

The desktop puts the branches of a repository that show only their names on one line, and the phone apps do not. So no case has two such branches of one repository; `tst_sessionchoices` has them.

### pulls_summary.json

What the line says with room for all of it. How much of it a narrow row leaves out is each app's own.

| Key | |
|---|---|
| `bar` | how many checks `passed`, `failed`, are `running` and `queued`, without those that are 0; or null for no bar |
| `percent` | how many of the checks are done; not there without a bar |
| `left` | the time left, as `checks_left` of `text.json`; not there when it is not known |
| `items` | what comes after them, in order and in the desktop's words. A state that only one pull request has is its number, to which a phone adds the word: "#8 closed" |

### mobile/layouts.json

What the desktop does in another way, or not at all ([M24](../../docs/milestones.md#m24-session-layouts-on-phones-and-tablets)).

| `rule` | From | `expected` |
|---|---|---|
| `choices` | `choices`, as in `look.json` | as there: what is not offered on a phone |
| `rows` | `rows`, as in `rows.json` | as there: how they are at first |
| `project` | `session`, `choices`, the `group` of the list | the project of its `picture`, empty for a place that stays empty and null for no place; the project `at_title`, as a pill, or null; and the other `pills`, as in `pills.json` |
| `one_line` | `session`, `choices`, `now`, as in `branches.json`, for one line or for hidden branches | `name`, `branch`, the number of the `pull` or null, and how many `others`; or null for no line |
| `summary_room` | the `parts` of the line that sums up the pull requests, each with its `width`; the `gap` between them; the `room` for all | those that show, in their order. [The most important ones](../../docs/mobile.md#a-sessions-row) do |
| `built_in` | `id` of a built-in layout | its `name`, and its `choices` |

- **`choices` in `expected`** are only those unlike Full, for `built_in`. The case "nothing is said" has those of Full.
- **The IDs of new layouts** are `new-1`, `new-2` and so on, as the test gives them.

### timeline.json

Each row has the key of its kind first:

| Row | Its other keys |
|---|---|
| `day` | `text` with how many turns it had, or `partial` when more of it can be loaded; `spells`, the strip: each is `spent` in one way, `from` a time `to` another, which is missing while it goes on |
| `turn`, the cursor of its first entry | `text`, `waited` when it did, `open`, and the `lines` of what happened, each with its `kind`, `text` and `link` |
| `entry`, the cursor of one in the open turn above | `seconds` that its state lasted |
| `idle`, the text of a long rest | |
| `look`, the text of the line between what is new and what I have seen | |
| `moment`, the cursor of what is outside of any turn | `text` |

### text.json

The texts are English, in US spelling, with the days and months of US English ("Sep 7"), whatever the language of the system.

| `text` | From | |
|---|---|---|
| `tokens` | `count` | the size of a context |
| `percent` | `part`, `all` | |
| `age` | `then` (null when not known), `now` | how long ago |
| `duration` | `seconds` | how long |
| `silence` | `seconds` | the same, with short ones in seconds |
| `checks_left` | `seconds` | until the checks, or the work that a session reported, end |
| `least_left` | `seconds` | the least until a session's work ends, by the checks of its pull requests. Rounded down |
| `wait_left` | `seconds` | the time of the work that follows a wait whose end nobody knows |
| `max_age` | `seconds` | a filter's age |
| `clock`, `moment` | `time`, `utc_offset` of the place, and `now` for a moment | the time of day, with its day when that is not today |
| `day` | `day`, `today` | a heading |
| `state`, `status` | `state`; `kind` of a status, or `needs_approval`, as a filter has it | |
| `badge` | `session` | its status, that it is a guess, or that it needs an approval |
| `reason` | `status`, the [work](../../docs/protocol.md#work) that a notice is about | why |
| `background` | `subagents`, `wait_pr`, `background`, as in a session | what goes on |
| `activity`, `activity_reason` | `entry` of a timeline | what happened; what there is to say of a change of state besides the two states |
| `notice` | its `kind`, and the `reason` of a wait | the state of a line among the notifications |
| `asked` | `reason` and `question` of a wait | the question, or that there is a plan to approve; else nothing |
| `agent`, `app` | `agent` | its name, and that of its app |
| `unseen` | `since`, the `unseen_since` of a session; `now`; `utc_offset` of the place | the words for the badge "New", with when the news was |
| `model` | `tokens` of a session | the model with its effort |
| `cache` | `session`; `now`; `utc_offset` of the place | until when the cache is warm, or what the next prompt writes again |
| `forge_trouble` | `trouble`, one of those of `GET /forges`; `now`; `utc_offset` of the place | why a token does not work, and what is old by it |
| `counted` | `count` of a view of the hours | what counts as time, before "of all sessions together" |

### unseen.json

| Key | |
|---|---|
| `badge` | the text of the badge after the title, or null for none |
| `tooltip` | what the tooltip of the badge says, and the details in a line, or null. It is the text `unseen` of `text.json` |
| `said` | what a screen reader says of it with the line, or null |

An app without tooltips has the text of `tooltip` in its details alone. The status, the dot of the state, the counts and the order are the same with news and without.

## Adding a case

1. Add it to its file, with a name of its own. Work out `expected` by hand, from the documents: a value copied from what the code says proves nothing.
2. Run the C++ test: `ctest --preset windows -R cases` (or `macos`, `linux`). The files are read when it runs, so there is nothing to build.
3. For a new kind, a new `text` or a new key, change this file and the test of every language in the same change.

In CI a change of a JSON file here runs the C++ tests and those of both apps, in a pull request and in the merge queue: the C++ and the Android app on Linux, and the iOS app on macOS. The folder is in `platforms` of `ci.yml` for that. It must not be in the paths of an app's component, as those build no C++. The one exception is the folder `mobile`, for rules that only the phone apps have, such as the order of the cards on [Now](../../docs/mobile.md#now): no C++ test reads it, so a change there builds no C++. It is in the component of the Android app and, as a file counts for one component only, in the group `phone-cases` for the iOS app. A rule that the desktop gets too moves its cases out of it.
