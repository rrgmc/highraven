# Design

Status: design, written 2026-12-18. What is built, and the order of work, is in [milestones.md](milestones.md).

High Raven shows every AI coding session running across several computers: which ones are working, which are waiting for me, which are done, and what each is about. Its main aim is that I see at a glance which sessions depend on me and which do not ([what each is](milestones.md#depends-on-me-or-not)).

Its second aim is to end notification fatigue: fewer notifications that do not matter, and new ones for events that do, beyond an agent's questions, such as a pull request that is ready to merge. An agent notifies by its own rules, and knows only its own session. High Raven does not pass those notifications on. It takes the agents' events as signs of [what state a session is in](protocol.md#states), and [decides by rules of its own](collector.md#notifications) what to tell, when and where, from all that it knows: the state and how long it has held, the pull requests and their checks, how much I let a session disturb me, and which computer I use. So a new notification needs a reason, a way to turn it off, and must not repeat another one.

It is a set of native C++ apps:

- the main UI is a Qt 6 desktop app, with dashboards made of panels;
- every machine runs one resident app, the collector, which watches the agents there;
- on one or more machines it also stores the sessions of all, and each machine has a main one of these.

This document holds the decisions and the shape of the whole. The details are in their own documents:

| Document | What |
|---|---|
| [protocol.md](protocol.md) | the events, the session states and their rules, the collector's API |
| [watcher.md](watcher.md) | the hook and the watcher: queues, repositories, tokens, summaries |
| [collector.md](collector.md) | the collector: storage, clocks, history, notification rules, GitHub and GitLab |
| [claude-code.md](claude-code.md) | how Claude Code behaves: hooks, their limits, the transcript |
| [codex.md](codex.md), [antigravity.md](antigravity.md) | the same for Codex and Antigravity |
| [platforms.md](platforms.md) | how Windows and macOS behave: notifications, detached processes, starting at logon |
| [other-agents.md](other-agents.md) | Codex, Gemini CLI, Antigravity, Cursor and Grok |
| [mobile.md](mobile.md) | the phone and tablet apps: views instead of dashboards, pairing, what they may change |
| [one-app.md](one-app.md) | the watcher and the collector as one app, secondary collectors, and a secondary that other computers report to |

In the tables and lists, **Decided** was chosen on purpose. **Proposed** is a default taken while writing; change it here before building.

## Decisions

| Topic | Decision | |
|---|---|---|
| Language | All C++ (C++20), with Qt 6 | Decided |
| Qt version | 6.10.3, the one my other Qt apps use. All of them move to a newer one together, never this one alone ([what that needs](platforms.md#qt)) | Decided |
| License | MIT for all of the source code. The built `highraven-collector` is distributed under the GPLv3, because it links Qt HTTP Server ([why](#the-license)) | Decided |
| Main UI | Qt Widgets | Decided |
| Apps | The watcher and the collector are [one app](one-app.md), in two processes. The UI and a small hook are apart | Decided |
| Tray | One icon for the watcher and the collector, on every platform. Both also run without it, in one command-line program | Decided |
| Linux | The headless collector is tested, in a container. The desktop apps are kept building, but nobody tries them on a Linux desktop in M0 to M11 | Decided |
| HTTP server | Qt's own, in the headless collector | Decided |
| Web page | None in the first version; the phone gets ntfy notifications, and the JSON API stays complete | Decided |
| Several collectors | Each has a fixed ID, and each machine has a main one. Another one is used only after a yes, until the main one is back ([how](#the-main-collector)). One is the [primary](one-app.md#primary-and-secondary), and the others can be its secondaries | Decided |
| Phone and tablet | Two native apps that only view, after the first version ([mobile.md](mobile.md)). They have saved views, not dashboards | Decided |
| Categories and archive | A secondary [copies the settings](one-app.md#what-is-copied), the categories among them, from its primary, and the two trade [the marks](one-app.md#sessions-marks) of its own computer's sessions: archived, and the category, the level of attention and the switches given by hand. Other collectors are separate, never synced | Decided |
| Dashboards | Several, as tabs along the top; panels laid out as in Mirante | Decided |
| Dashboard storage | On each computer, with export and import | Decided |
| Collector shown | One for the whole UI | Decided |
| First panel types | Session list, Activity, Notifications, Hours | Decided |
| Queue for an unreachable collector | 30 days, 256 MB | Decided |
| macOS apps | Signed with a Developer ID and notarized | Decided |
| Name | High Raven; `highraven` in executables, package names, the bundle identifier and data folders ([what was checked](#the-name)) | Decided |
| Event format | Agent-neutral from the start ([protocol.md](protocol.md)) | Proposed |
| Collector ID | The fingerprint of its key | Proposed |
| Pairing | Pick a collector from a list, compare a six-digit number, say yes on both sides. No key or token is ever shown, copied or typed | Proposed |
| Collector's key | RSA: Windows' own TLS refuses a server with an elliptic-curve key ([platforms.md](platforms.md#the-http-server)) | Proposed |
| Where every app keeps its files | `.highraven` in the home folder, on every system ([why not AppData](platforms.md#the-desktop-apps-private-folders), [what is in it](#files-and-the-test-mode)) | Proposed |
| When to notify | By [the collector's own rules](collector.md#notifications), never by passing on an agent's notification | Decided |
| How notifications look | Simple in the first version; very customizable later ([M11](milestones.md#m11-custom-notifications)) | Decided |
| Where they show | On the computer in use only, with a setting for all of them and a switch on each ([how](collector.md#the-computer-in-use)) | Decided |
| Default ports | UDP 47610 for discovery, TCP 47611 for the collector, TCP 47612 for the watcher on loopback | Proposed |

## The apps

```
 each computer                                 home machine or server
 ┌───────────────────────────────┐             ┌──────────────────────┐
 │ sessions ─► hook ─► the watcher ─┼── HTTPS ───►│ collector (home)     │
 │                         │     │             └──────────▲───────────┘
 │                         │     │                        │
 │                         │     │                        │ HTTPS
 │                         ▼     │                        │
 │   collector (optional, for    │                        │
 │   when away from home)        │                        │
 │                         ▲     │                        │
 │       notifications ◄── └──── UI ──────────────────────┘
 └───────────────────────────────┘       one collector at a time
```

| App | Runs | Tray | Does |
|---|---|---|---|
| **Hook** | for one event | no | hands the event to the watcher, or to a spool folder, and exits |
| **The watcher** | always, on every machine | yes | turns hook input into events, keeps a queue per collector, writes the summaries |
| **Collector** | always, on the home machine or server; optionally on a laptop | the watcher's | stores events, keeps the states, serves the API, polls GitHub and GitLab, builds the digest |
| **UI** | when opened, and then until Quit | [unless turned off](#hiding-to-the-tray) | dashboards, session details, settings, [notifications](#notifications) |

The app is **the collector** for its users, whatever it does on their computer. In these documents **the watcher** is its part that follows the agents of its own computer, and **the collector** the part that stores the board ([the names](one-app.md#one-app-and-secondary-collectors)). Neither is called "agent": that word already means an AI product here, and a session's helpers are **subagents**.

### Executables

| Executable | Qt parts | |
|---|---|---|
| `highraven` | Widgets | the UI |
| `highraven-collector-tray` | Widgets | the app: the watcher with the one icon, the settings of both, and the one that starts the collector |
| `highraven-collector` | Core, Network, HttpServer, Sql | both parts without an icon, [either or both](one-app.md#the-two-parts), and all commands. Started by the app for the storing part, by a hook, on a server, as a service or in a container |
| `highraven-hook` | none | the hook |

- **The app and the headless watcher share one library.** The app adds the icon, the menu and the settings. A lock file lets only one of the two run for the same user and data folder.
- **The app runs this computer's collector** as a program of its own, when the collector's role is Primary or Secondary ([how](one-app.md#the-app-and-the-collector)). A collector that hangs or crashes then never takes the watcher with it. The collector has no icon of its own.
- **The libraries behind the headless programs never link Qt Gui or Widgets.** A test checks it, since one careless include would bring graphics libraries to the server.
- **The collector does not host the watcher.** On the collector's machine the watcher is an ordinary client over loopback.
- **The apps work without a tray.** GNOME shows tray icons only with an extension. With no tray available, after trying for a minute at sign-in, the app keeps running, and the UI shows the state of the watcher and the collector.
- **Each program with a window or an icon has its own app icon, and the two are a family:** the moon in a night sky, and before it a raven on a summit (the UI) or a raven's head (the collector's app). The second is what its [tray icon](watcher.md#the-tray) shows, which has no background and changes with the state. Up to 32 pixels each is a simpler drawing with larger parts. They are drawn in `src/platform/gui/AppPicture.cpp`, and the target `highraven_icons` makes the `.ico` and `.icns` files in `resources/` from them. On macOS the windows set no icon: it would take the place of the bundle's in the Dock, which has the margin that macOS wants.
- **Every app takes `--data <folder>`**, a test mode that keeps all its state, locks and ports apart from the installed copy ([how](#files-and-the-test-mode)).
- **Versions.** Machines are upgraded at different times. Every request says which protocol version it speaks, and a newer collector accepts older watchers. An app that meets a version it cannot speak to says so by name, and never drops data for it.

### Files and the test mode

Every file of every app hangs from one folder, the **root**: `.highraven` in the home folder, or the folder given with `--data`. So the test mode changes one thing, and nothing can be forgotten. `AppPaths` (in `src/platform/core`) is the only place that knows these names; the hook has a small copy of its own, without Qt, and a test sees that the two agree.

| Below the root | What |
|---|---|
| `watcher/`, `collector/`, `ui/` | each app's own files, readable by the owner only: `config.json`, `instance.lock`, and what it stores |
| `<app>/channel` | the name of the local socket of the app that runs, new at each start |
| `watcher/endpoint.json` | the port and the token of the running watcher, for the hook |
| `watcher/hook.json` | whether [tracking is paused](watcher.md#pausing), for the hook |
| `spool/` | the events that the hook could not hand over |
| `cache/<app>/` | what can be made again |

- **Access.** Whoever makes the root or the spool first, the hook or an app, makes it readable by its owner only. A folder for `--data` that was already there keeps the access it has; only what is made below it is private.
- **Ports.** The installed copy uses the [default ones](#decisions). A test copy gets three of its own between 20000 and 29998, always the same ones for the same folder.
- **Local sockets** are how our programs ask each other something. Each start takes a random name, so that no other user of the computer can take it first, and writes it to `<app>/channel`. Who connects checks that the other end belongs to the same user, or to the system, before it says anything ([how](platforms.md#local-sockets)). A program of 1.0.0 or before has a name made from the root's path: that is tried only when the app runs and does not answer at the new one, with the same check.
- `--data` without a folder is an error, and never means the installed copy. The hook then does nothing, and exits 0.
- The common options come first, before a command: `highraven-collector --data <folder> run`. What follows the command is the command's own.
- A service or a container that wants its files elsewhere moves the home folder, not `--data`, which would change its ports too. The Windows service has [a root of its own](collector.md#the-windows-service), in `C:\ProgramData`.
- On Windows Qt's own file dialog remembers its last folders in the registry, under `QtProject`, also in a test copy. Nothing else of a test copy is outside its folder.

### The hook

The agent runs the hook once per event, so it does as little as it can:

1. Read stdin, and add what only its own process knows (the config folder in `CLAUDE_CONFIG_DIR` or `CODEX_HOME`, the bridge variable, the Desktop app's account), plus a new random ID for the event.
2. Post it to the watcher on loopback, with the local token, within 200 ms. On a `202` it is done.
3. With no answer, write the event to the spool folder as a file of its own (written under another name, then renamed, so no lock is needed), and start the watcher detached, at most once a minute.

The hook knows nothing of any agent but the names of those variables: its command line names the agent, and `--spool-first` swaps steps 2 and 3 for an event whose hooks have little time. Started with `HIGHRAVEN_SUMMARY` set, it does nothing.

The watcher empties the spool folder in order when it starts, and before it handles a newer event of the same session. The ID makes a doubled hand-over harmless: when the watcher took the event but its answer came too late, the spooled copy has the same ID and is dropped.

Five rules follow from how Claude Code and the systems behave ([claude-code.md](claude-code.md), [platforms.md](platforms.md)):

- it never writes to stdout, and always exits 0;
- on Windows it is built without a console, which saves 10 ms of every call;
- it survives the `SIGTERM` that `claude -p` sends its hooks at once on macOS, until the event is handed over or spooled;
- on Windows, the watcher is started with Explorer as its parent, outside the hook's job, or it dies with the session;
- when the watcher was stopped on purpose, the hook does not start it again, and only spools.

The spool holds hook input, which includes prompts and replies. It is readable by its owner only, is limited in size, and each file is deleted once handled.

### The watcher

One resident process per user per machine sees every event of that machine, in order and with no deadline from Claude Code. It keeps one queue per session so events stay in order, waits for a late question when a turn ends, reads token use from the transcript, runs the summaries (two at once, under the session's own account, or the usual one of Claude for another agent's), finds repositories and pull request links, and keeps a queue per collector. Details in [watcher.md](watcher.md).

It shows no [notifications](#notifications): those are the UI's. On macOS the app is the main program of an app bundle marked as a background app (`LSUIElement`), so it has no Dock icon. The bundle holds the headless collector too.

**The app takes over from a headless watcher.** A hook can have started that first. The app finds the lock taken, asks the other over its [local socket](watcher.md#commands) whether it has an icon, and if not, to give way. It tries the lock again until it has it, for 20 s at most. Meanwhile hooks write to the spool. Two apps never take over from each other: the second ends. The storing part never gives way.

### The collector on a server

Qt's HTTP server needs no GUI and runs under `QCoreApplication`, so the same collector runs beside the app, in a container, as a systemd unit and as a Windows service. To plan for:

- the package or container holds the Qt libraries it needs. OpenSSL, for HTTPS on Linux, is the system's, so that its security updates reach the collector ([platforms.md](platforms.md#linux-packages)); the container has one of its own;
- Qt does not turn `SIGTERM` into a clean exit by itself, so the collector handles it: stop accepting, finish the request in hand, close the database;
- Qt's [documentation](https://doc.qt.io/qt-6/qthttpserver-index.html) says the module is for local connections and trusted networks, not the internet. Away from home the way in is Tailscale or a similar private network, never an open port.

The server sits behind a small interface of our own, so it can be replaced without touching the rest.

## Several collectors

**Why.** At home every machine reports to one collector. A laptop away from home cannot reach it, so it can run a collector of its own and still have a live board.

Such a collector is best a [secondary](one-app.md#primary-and-secondary) of the one at home: it copies that one's settings, and trades the marks of its own computer's sessions with it. This section describes what holds for every collector.

### Identity and pairing

- A collector makes a key and a self-signed certificate when it first starts. **Its ID is the key's fingerprint**, so it stays the same when its address changes, and another program cannot claim it.
- **Pairing happens once per machine and collector**, and covers the watcher and the UI of that machine together ([the steps](#pairing-a-machine)). The collector gives each machine two tokens of its own, one for the watcher and one for the UI, which are revoked together when the machine is removed. A machine whose collector is to be [a secondary](one-app.md#becoming-a-secondary) gets a third, for that collector, with the yes of the collector's owner alone ([protocol.md](protocol.md#a-secondarys-token)).
- **All traffic is HTTPS, checked against that fingerprint.** No certificate authority is involved.

Without this, the first program that answers discovery would get the token and the events. That may pass on a home network, but not on a network someone else runs, which is where a laptop's collector is for.

### Pairing a machine

Keys and tokens are the programs' business. Nobody sees one, copies one, or opens a config file to pair.

1. On the collector's computer, **Pair a machine…** in the menu of the app's icon opens pairing for five minutes. Outside them a collector refuses every request, so a stranger on the network cannot make it ask.
2. On the other machine, **Connect to a collector…**, in the collector's tray menu and in the UI, lists by name the collectors that discovery finds open for pairing. The UI offers it by itself when the machine has none.
3. Picking one shows the same six-digit number on both machines. When they match, **Allow** on the collector and **They match** on the machine finish it, in any order.

- **Pairing is opened at the collector only,** by the menu of the app's icon there, its `pair` command, or the UI of the same computer. From the UI of another machine it would let whoever sits there bring in a third one, without the collector's user knowing.
- **The number is compared, never typed.** Both sides compute it from the collector's key, as each of them sees it, from a one-time secret of the machine, and from a random value each, to which they are bound before they see the other's. So a program in between cannot make both machines show the same number. It proves the collector's fingerprint as well, which the machine then keeps. [protocol.md](protocol.md#pairing) has the messages and the reasoning.
- **Both sides have to say yes.** With Allow alone, a false collector on the network could allow the machine itself, and get its events.
- **On the collector's own machine there are no steps:** the watcher and the UI pair over loopback, through a file that only their user can read, whichever comes first. It takes the last place in the list, behind the collectors that were picked by hand. One that the user takes off the list is not paired by itself again.
- **When discovery cannot find it** (Tailscale, another subnet, a container), the list has a field for a name or address. The rest is the same.
- **With no display,** `highraven-collector pair` and `highraven-collector connect` do the same in a terminal: a list, the number, and a yes or no.
- **A phone or tablet pairs in the same way,** with the same number and the same two yeses, as a **viewer**: the collector's question says so, and it gets [a token](protocol.md#a-viewers-token) that shows the board and changes only a session's archive and category, whether it is set aside, and the look of a pill. Its app is in [mobile.md](mobile.md).
- **Paired machines** are listed by name in the collector's settings and in the UI, with when each was last heard from and a **Remove** button. It is disabled for the collector's own computer. Another entry can have the same name, and that computer does not pair again by itself, so only the command `machines remove` takes it off. A removed machine is refused at once, its open connections end, and it is told why. It keeps the collector in its list, with what waits for it, until it is paired again or the user takes it off.
- **The watcher, the UI and the commands share one list** of collectors (`watcher/collectors.json`), so pairing in one of them is pairing for all, and the collector lists the computer once. Pairing again takes the place of the old entry on both sides.

### The main collector

- Each machine keeps a **list** of the collectors it is paired with. For each one it knows the last address that worked, any address set by hand (such as a Tailscale name, which discovery cannot find), and what [LAN discovery](collector.md#discovery) answers.
- Discovery waits for every answer within its second, instead of taking the first, and considers only paired fingerprints, except to list collectors for pairing.
- **The first in the list is the main one.** The UI and its notifications follow it, and stay with it when it does not answer. The other collectors are for being offline, such as a laptop's own one away from home.
- **Another one needs my yes.** When the main one has been silent for 10 s and another one answers, the main window asks, and the collector's menu has the same command. After a minute the UI also says so in a notification, once, since none comes from the other collector before the yes.
- **One yes is for the whole computer, until the main one is back.** It is kept in the list that the watcher and the UI share, so it outlives a restart. Once the main one has answered steadily for a minute, both go back to it by themselves, and the yes is over: the next time they ask again.
- Going back to the main one never needs a yes, and neither does making another one the main one, under **Collectors…**.
- While the main one answers, the UI can show another one after a question. That is for the UI alone, until the program ends, and its notifications come from that one then too: what it shows is what it tells of.
- Nothing waits for a collector that is off: all are asked at the same time. The window always shows which one it is on, and why.
- Events are not part of this: they go to every paired collector.

### Delivery

The watcher keeps **one queue per paired collector** and sends every event to each of them. Away from home, the laptop's own collector gets events at once, and the home one catches up later. Collectors never talk to each other.

- **Event IDs.** Each event's ID comes from the hook's ID, so it is the same on every collector and on every retry. A collector ignores an ID it already has.
- **Pairing decides who reports where.** A collector that runs only on a laptop is normally paired with that laptop alone. Otherwise the other machines would keep a queue for a collector that is usually off.
- **Limits.** Events wait for **30 days**, enough for a long trip, with a limit of **256 MB** per collector as a safety net ([why](watcher.md#sending)). Past either one, the oldest go first. A collector keeps its log for 35 days, so it still knows every ID a queue can repeat, and a long trip leaves [no hole in its history](collector.md#late-events).
- A newly paired collector gets events from then on, not the past.

### What "separate" means in use

Each collector has its own categories, project defaults, archive, history and digests, but for what a [secondary](one-app.md#what-is-copied) copies and trades with its primary.

- A session archived on one collector still shows on the other.
- A new collector has no categories. **Copy…** on the page [Categories](collector.md#categories) of its settings takes them from another collector that its computer is paired with: a copy made once, not a sync.
- The laptop's collector knows only what was reported to it: normally the laptop's own sessions.

### Notifications with two collectors

Both may decide that the same session needs me.

- The UI shows the notices of the collector it currently follows, and no other.
- A notice carries the ID of the event that began the wait. The UI remembers the waits it has shown, so moving to another collector does not repeat one.
- That collector decides [which computer shows it](collector.md#the-computer-in-use): the one in use. After a move, a computer that has shown a wait says so to the next collector, and the others stay quiet.
- Computers that follow different collectors each show a notice. One collector cannot know what another decides.
- Late events update the board and the history, and never notify about a wait that is already over.
- ntfy is sent by the collector itself, so the UI cannot filter it. It is off unless turned on, and only a primary sends it: a [secondary](one-app.md#what-is-copied) keeps its own address unused.

## The UI

### Dashboards

- The window is a **row of tabs**, one per dashboard, right over the current dashboard and under the [toolbar](#the-toolbar). There is no tree on the left.
- The tab row works as Mirante's does: `+` makes an empty dashboard with editing on; tabs are dragged to reorder; a dashboard can have a color, shown as a dot on its tab. Closing a tab asks first, since its button is easily hit by accident. The question has a box **Do not ask again**, and **File > Settings…** turns it on again. Closing a tab does not delete the dashboard: the dashboard list at the end of the row opens it again, and is the only place that deletes one.
- **Tabs that do not all fit** have arrows, and beside them a button that lists all of them, with the current one ticked. The mouse wheel and a touchpad scroll them, a tab for each notch, and never change the current one: left to itself Qt changes it, or on macOS does nothing. The tabs inside a dashboard and those of the settings windows do the same (`TabWheel` and `TabList` of [the library](#the-dashboards-as-a-library)).
- "Detach into Window" moves a dashboard to a window of its own, and closing that window puts it back. Closing the main window ends the program, unless it [hides to the tray](#hiding-to-the-tray); the dashboards that were detached then are detached again at the next start.
- **The bell,** at the end of the row beside the collector's button, opens the last notifications in a list under it: the [Notifications panel](#panel-types) with no filter, for a look without giving it a place. One click on a line goes to the session, [as a click on a notification does](#a-click-on-a-notification), and closes the list. It asks the collector for nothing while it is closed.
- The first start makes one dashboard: sessions on the left, and [Session details](#the-details-in-a-panel), Activity and Hours as tabs on the right, with the details in front. Notifications are a click away under the bell, so it gives them no panel. "New Standard Dashboard", in the Dashboard menu and in the menu of the tab row, makes another one like it, locked as that one is.
- **"Duplicate Dashboard",** in the same two menus and in the dashboard list, makes a copy and opens it in the tab beside the original, locked: "Work 2" after "Work". It has the layout, the filter, the color and the panels' settings, so that it looks the same. Its panels are its own: what changes in one dashboard does not change in the other.

### The toolbar

Over the tabs, every window has a row for the whole program: **Pause Updates** (or Resume), **Accounts**, [**Session Layouts**](#the-window-session-layouts), [**Customize Pills**](pills.md#where-looks-are-kept) and, while the tray is used, **Settings**. The next section has [**Usage**](#account-usage) and the switches of what shows, **Fold Branches**, **Fold Summaries**, **Hide Title Bars** and **Stay on Top**. Then come the [quick filters](#quick-filters), and the search at its end. **View > Toolbar** hides it in every window, and `ui/state.json` keeps the choice. Its buttons have a border and a face, also without the mouse over them, and one with a filter chosen stays down in the highlight color. On macOS they look as the title bar's do, and the commands show only their icons. **A tooltip is the name of the button,** with no explanation: "Session Layouts". It adds only what the icon cannot show, such as a key or the filter that is chosen.

**Each command is in the menu of the main window too:** Settings under **File** (on macOS in the app's own menu), the others under **View**. The quick filters are not, and neither is **Usage**, whose list opens under its button. The menu of a detached dashboard has only Stay on Top.

**Stay on Top**, the pin, keeps its window above those of the other programs. The main window and each detached dashboard have one of their own, also in the menu (**View**, and **File** of a detached one), and `ui/state.json` keeps them.

- **A dialog goes with its window.** A window that belongs to none, such as the [details](#session-details) of a session, stays on top while any other does, as it would open under that one.
- **It is asked of the system, not of Qt** (`setStaysOnTop()` in `Desktop.h`): a change of Qt's window flags hides the window for a moment. On Linux with X11 that is the only way here. Wayland lets no program do it, so there is no button.
- **On macOS a program in full screen** has a Space of its own, and the window does not show there.

**Fold Branches** hides the [lines of the repositories and branches](#a-sessions-line) in every session list, and shows them again. The pull requests then go beside the titles. It changes no panel's settings, and `ui/state.json` keeps it.

**Fold Summaries** does the same for the line of the summary in every session list. My own note goes too, as it takes the place of the summary. What a session asks, its progress and why it failed stay.

**Hide Title Bars** hides the title bar of every panel, in every window, and shows them again. A panel that [hides its own](#panel-settings) keeps it hidden. The bars come back as that one does: with the mouse at the top edge of the panel, while the layout is edited ([unless turned off there](#panel-settings)), and in a maximized panel. While it is on, the menu of a panel does not offer to hide its own. `ui/state.json` keeps it.

### Window color

**File > Settings…** has a color for the frame of the main window and of every detached dashboard, as Mirante Pages does: none at first, eight soft and three muted dark ones, or any other. It is in `ui/config.json` (`windowColor`), so it counts for this computer only.

- **It paints** the title bar, the menu bar on Windows and Linux, the toolbar, the row of the dashboards' tabs, and the gaps between the panels with the tabs of their groups. The panels and the dialogs keep the system's colors, except a panel whose [background](#panel-settings) is **Window**.
- **The title bar** takes it on macOS and Windows 11. On Windows 10 and Linux it stays as the system draws it.
- **What is on the color** is black or white, whichever has more contrast. An icon with a color of its own keeps it while it can be told apart. The search field has a shade of the color.
- **`WindowColor`** paints the windows, and `framecolor` of [the library](#the-dashboards-as-a-library) has the rules. A widget that is marked there, and what is in it, is drawn for the color by `AppStyle`.

### Quick filters

- **A button for each of project, machine, account, category and status** (and agent, once there is more than one) opens the values of that field, as in [a panel's form](#panel-settings): a click goes from "any" to "only this" to "not this", and counts at once. The button then says what is chosen. A value has [the icon of its pill](pills.md#in-filters).
- **Clear Quick Filters,** a funnel with a cross after the last of them, clears them all. It is always there, and disabled while nothing is chosen.
- **"Active now"** is a button too, with a bolt, for the sessions [in which something happens now](protocol.md#active-now). It has one value, so it opens no list: a click goes from "any" to "only this" to "not this".
- **"Marked as"** is a button too, with a star. It has [the switches](#setting-a-session-aside) of the collector's list, so **Favorite** is two clicks away. With a collector that has none it does not show.
- **They narrow every panel of every dashboard,** Activity, Notifications and Hours included, on top of what each panel and its dashboard filter. A session shows only when all of them let it in. The list under the bell always shows everything.
- **They change no panel's settings** and are never saved: like the search they are for the program, show in every window, and end with it.
- **A panel with no filter of its own says so when they empty it,** with their values. One with a filter shows its empty list, as always: a filter such as "needs you" is often empty. The tooltip of a panel's filter button names all the filters that count in it.
- Where the window is narrow the buttons lose their names, those with nothing chosen first, and the search gets shorter. When that is not enough, the commands before them lose theirs too, which can leave room again for what is chosen. On macOS the commands never have names, and the quick filters have theirs by the same rule.

### The filter of a dashboard

- **A dashboard can have a filter of its own,** for all of its panels: the funnel beside the pencil, **Dashboard > Dashboard Filter…**, or the menu of any dashboard's tab, opens the same fields on one page. It is saved with the dashboard at once, and an export has it.
- **It adds to each panel's filter,** as the quick filters do: fields narrow each other, and where both ask for values of one field, only those of both show.
- **A panel can do without it.** While the dashboard has a filter, the panel's form shows it in a highlighted line above the panel's own (`FilterBand`), with small chips in the colors of the form. The switch at its right end is on at first. Off, the line is gray, and only the panel's own filter and the quick filters count (`dashboard_filter`). Without a filter there is no line, and what was chosen is kept.
- The tooltip of a panel's filter button names the panel's own filter and the dashboard's. The tooltip of the funnel names the dashboard's.

### Searching

- **The search narrows every session list,** in every window, to the sessions that have each of its words, in any case: in the title (mine and [the agent's](#renaming-a-session)), project, machine, account, agent, category, status, summary, [my note](#setting-a-session-aside), question, folder, a repository or branch, or a pull request's address, title or branch. It is for the program, as there is one copy of the sessions: what is typed in one window shows in the others.
- **`#123` finds a pull or merge request by its number** (GitLab's `!123` too), and only that. A bare `123` finds the number or any text with it.
- It applies after a panel's filter, and is never saved: it ends with the program. A list that it empties says so, with the words.
- `Ctrl+F` (`Cmd+F`) puts the cursor in it, showing the row first when it is hidden. Escape empties it.
- Activity, Notifications and Hours are left alone: their filter is the collector's, and a search there would need its API.

### One UI

One UI runs per user and data folder. A second start asks the first one to show its window, over a local socket that only the user can open, and ends. A message is one line of JSON, such as `{"do":"show"}`. `{"do":"openSession","id":"..."}` goes to a session, [as a click on a notification does](#a-click-on-a-notification), also while the UI is still connecting: a clicked notification sends it. On Windows the click starts the UI with the session's address, `highraven:session/<id>`, which it hands to the one that runs. On Windows the caller must let the UI's process take the keyboard before it asks, and has its process ID from Windows. The UI speaks first and says its process ID too, for programs of 1.0.0 and before.

### Hiding to the tray

**File > Settings… > General** has three settings for this, beside [a key of its own](#the-next-session-that-needs-you). At first the icon keeps High Raven when its window closes, as [the notifications](#notifications) need the program to run. All but starting at sign-in are kept in `ui/config.json`, and that one is kept by the system (the per-user `Run` key on Windows, a LaunchAgent on macOS, an XDG autostart file on Linux), so changes made in the system's settings show here (`ui/config.json` also takes an optional `"ecapplog"` setting — off by default; `true`, `"host:port"`, or `{"enabled": true, "address": "127.0.0.1", "port": 13991, "app": "highraven"}` — which **Settings…** preserves):

**Keep it in the menu bar** (**in the notification area** on Windows and Linux) is never, when its window closes, or when it closes or is minimized. `ui/config.json` has a key for each of the two, and what it alone can say, only when minimized, is offered while it is so.

- **When its window closes.** The detached dashboards and the details windows hide with it, and come back with it. Quit still ends the program.
- **When it is minimized.** Only that window: a detached dashboard may be there to stay in sight on another monitor. On Windows it hides instead of being minimized ([why](platforms.md#from-the-qt-6-guide)), so minimizing all windows at once (Win+D, Win+M) leaves it in the taskbar.
- **A key that works in every program.** When the user works in High Raven it hides all of it, otherwise it brings it to the front. There is no default, as any key could be one that another program uses. One without Ctrl, Alt or Win (Command, Option or Control), other than a function key, is refused: it could no longer be typed.
- **Start High Raven when I sign in.** Starts High Raven with `--hidden`: when one of the tray options is on it waits in the tray until called (or shows minimized if the desktop has no tray), and otherwise opens its window. Also available in the tray icon's menu and via `highraven autostart on|off|status`. A test copy (`--data`) leaves the system's logon entries alone.

And what follows from them:

- **The icon is there only while one of the three tray options is on,** and while the collector's app shows none ([one icon for both](#one-icon-for-both)). It shows the raven on its summit. A click opens the window, and the menu has the settings, **Show notifications**, **Start when I sign in**, and Quit.
- **Without a place for the icon nothing hides:** closing ends the program, and the notifications with it, and the key minimizes the window.
- **The windows come back where they hid,** on the same monitor if it is there. A monitor switched off or taken by a KVM switch leaves Windows, which pushes a window that no longer overlaps any screen onto the ones left. When the monitor returns, Windows moves back the shown windows but not the hidden ones ([more](platforms.md#from-the-qt-6-guide)). With other monitors than at the hiding, the place kept for those monitors counts instead.
- **A dialog that waits for an answer never hides.** The key and the icon bring it to the front, and Quit in the icon's menu does not end the program under it.
- **On macOS the app leaves the Dock** while everything is hidden. Opening it again from the Finder shows it.
- **On macOS the icon, the key and a notification bring the main window to the Space that the user looks at.** A click on its Dock icon and Cmd+Tab go to the window's Space instead, as for other apps.

### The settings windows

High Raven's and the collector's have the same form (`src/dialogs/PagedDialog`, `SettingsPage`), and so should any that is added:

- **The pages are in a list at the left,** as their names do not fit in a row of tabs. The collector's has two headings, **This computer** and **All computers**, so that each page says whom it is for. On a page the settings that belong together share a card with a heading.
- **What few people change is folded** under **More options**. It says how many of them differ from how they come, so nothing is changed out of sight. A problem with one of them opens it.
- **One question, one setting.** Two switches of which one is of no use without the other are one choice. A state that only a file can have made is offered while it is there, and one that nobody touched is not written.
- **A value for tuning is in `config.json` alone.** A new one goes there first.

### One icon for both

A computer with the UI and the [collector's app](watcher.md#the-tray) shows one icon, the collector's. While it shows, the UI has none of its own, and its entries are in the collector's menu. Each app has its own part there, which starts with the app's name in gray. High Raven's part comes first: its name, what it has to say, **Open High Raven**, **High Raven Settings…**, **Show notifications**, **Start High Raven when I sign in** and **Quit High Raven**. Lines separate what opens a window, the switches and **Quit High Raven**, as in the collector's part. That one follows, as its menu is without the UI but for **Open High Raven**.

- **For the UI it counts as its own icon:** closing or minimizing the window hides it as before.
- **When the collector's icon goes, the UI shows its own at once,** as a hidden window would be lost without one. That is so when the collector is stopped, crashes or is upgraded. The UI asks again every 5 s, and its own icon goes when the other is back. If the desktop has no place for its own icon, a hidden window shows again.
- **The UI adds nothing while no tray option is on.** Then it needs no icon, and the collector's menu is as it is without the UI.
- **How they talk:** the UI asks the collector's app over its [local socket](watcher.md#commands), and the connection stays open (`src/platform/channel/SharedIcon.h`). The end of the connection tells each side that the other is gone. The collector asks for the entries again each time the menu opens, and waits 200 ms at most.
- **Each data folder has its own.** A test copy (`--data`) uses the icon of its own collector, or else one of its own. It never uses the installed collector's, so one icon never has the menus of two UIs.
- A headless watcher refuses, and the UI shows its own icon.

### The Collector menu

The menu bar of the main window has **Collector**, with the menu of the [collector's app](watcher.md#the-tray) of this computer: the app's name with its version, its state in words, **Connect to a Collector…**, **Pair a Machine…**, **Settings…** and **Pause tracking**. It is there with any choice in the settings of the tray, and also where the desktop has no place for icons.

- **It has no Quit Collector,** which only the icon's menu has: in this window it would seem to be about High Raven. Without an icon, `highraven-collector stop` ends the app.
- **The collector's app does the work.** The UI knows none of the entries. It asks for them over the app's [local socket](watcher.md#commands) each time the menu opens, `{"do":"menu"}`, and sends a click back, `{"do":"runEntry","id":2}`. The settings of the UI ask for a page of the app's own in the same way, `{"do":"settings","page":"notifications"}`. A dialog is the app's own, the same as from its icon. An entry that the app gets later is in this menu too, without a change here (`src/tray/MenuHost.h`, `src/ui/CollectorMenu.h`).
- **The menu waits 200 ms at most** for the answer. One that comes later goes into the open menu.
- **Without the app** it says only that the collector's app is not running. That is so with a headless watcher too, which has no dialogs.
- **It is about the app of this computer,** also while the window shows the collector of another one. The button of the collector, at the end of the row of tabs, has the commands for the one that is shown: which one that is, connecting, pairing, and its access to GitHub and GitLab. **Resume Updates** is there only while updates are paused.

### The next session that needs you

**File > Settings…** can also have a key that goes to the next session that needs you, from any program (Windows and macOS). There is no default, and the rules for the key are those of [the one that shows or hides the app](#hiding-to-the-tray). It is kept as `nextKey` in `ui/config.json`.

- **Which:** the sessions that [depend on me](milestones.md#depends-on-me-or-not): those that need input or failed, and possibly stuck ones. Not archived or stale ones, nor one that is [set aside](#setting-a-session-aside) or whose level leaves it out.
- **The order:** the longest wait first. Each press goes to the next one, and after the last it starts again. A session that was answered and asks again comes once more, in its turn. One with [a limit](protocol.md#why-a-turn-failed) that is not over yet comes last, as there is nothing to do there.
- **Where it opens:** as with [a middle click](#opening-a-session-in-its-own-app): in its agent's app, else its terminal, and never the browser. With neither, its details window opens.
- **When none waits** it shows High Raven.
- **It needs no icon in the tray,** as it hides nothing. While the app is hidden, it stays so when the session opens somewhere else.

### Setting a session aside

For a question that I have read and will answer later. **Set Aside** is in the menu of a session that needs me and in its details, and **Take Back** takes its place. [The collector keeps it](collector.md#set-aside), so every computer and phone shows the same.

- **The session stays in its lists** with the status "Set aside", in gray. Its question is still there, in gray too, and can be answered as before. The row has no colored edge.
- **It leaves what counts or lists only what needs me:** the tray, the Dock icon, the key above, the counts of the groups, and a panel whose filter asks only for "Needs you" and "Failed".
- **When it asks something new, it counts again.** So it does when a new question came just before the click: then nothing is set aside, and the list shows the new question.
- **With several sessions selected,** the menu has both commands, each for those that it fits.

Set Aside puts off one question. A **level** is about the session, and lasts: **On Hold** for one that waits for something outside, and **Muted** for one that I want nothing of now. [The collector](collector.md#attention) decides what each does, and ends both at my next prompt.

**Priority** is the level for a session that I wait for. Its questions, errors and silences always notify, also when these are off in the settings. It tells once when [its turn finished](collector.md#a-finished-turn), as "Turn finished: Fix the tray icon", and then the session is Normal again. It changes neither the order nor a count.

**Ongoing** is a switch beside the level, for a session whose work has no end, such as one that coordinates a project. The session [stays on the board](collector.md#ongoing). It changes no notification and no count, and never ends by itself.

**Favorite** is a switch too, for a session that I want to find again. A small star shows beside its title, and the session [stays on the board](collector.md#favorite). It changes nothing else by itself. A panel, a dashboard and [the quick filters](#quick-filters) can show only the favorites, or leave them out, and a session list [can put them first](#panel-types).

**The star is quiet,** gray as the other icons of what I say of a session. Amber is what waits for me, and yellow is the bell of [a notification](#a-sessions-line), so a colored star would read as one of them.

- **In the menu of a session and in its details:** **Attention** has the levels, with a tick at the current one, and **Note…** under them, one line of at most 200 characters on why. The default level has no note. Each switch is a command of its own with a tick. A click counts at once.
- **With several sessions selected** a click counts for all of them. What only some of them have shows no tick. Those that have the level already keep their note and their time. The window for the note is empty when their notes differ, and changes nothing until something is written.
- **All of it is [the collector's list](protocol.md#attention):** the names, the explanations, the icons and the order. The app names no level and no switch itself, so one that a newer collector adds can be chosen, shows and counts with no new app. A plain flag stands for an icon that this version does not have.
- **What is out of my way:** a session that is dimmed and does not count, as a muted one, goes [after the others](#a-sessions-line), and into a group of its own where the groups are by status. The app reads that from the session's `dimmed` and `counts`, not from the level.
- **It leaves what counts or lists only what needs me** while its level leaves out what it waits for, in the same places as a session that is set aside.

### Renaming a session

**Rename…**, in the menu of a session and of the title in its details, gives it a title of my own. An agent's title is often its first prompt, and says little of what the session became.

- **Only High Raven has it.** The agent is told nothing, and goes on with its own title, which can change meanwhile ([collector.md](collector.md#my-own-titles)). Every computer and phone shows mine, also in the notifications.
- **A small pencil in the row** says that a title is mine, beside the icons of what I say of the session. Its tooltip has the agent's title. The details say it in words, and have **Original title** among the facts.
- **Restore Original Title** is beside it in the same menu, for a session that I renamed, and for all of those that are selected. Its tooltip is the title that comes back. An empty title, or the agent's own, does the same.
- **The search finds both titles.** The order by title goes by mine.

### Hiding a session

**Hide**, in the menu of a session in the lists, takes it out of them, and **Unhide** takes its place. The details have only **Unhide**, for a session that is hidden: a button there that hides what I am looking at was confusing. In the code, the settings and [the protocol](protocol.md#api) it is the **archive**.

- **The name is not "Archive",** as Claude's app has an Archive of its own. Hiding sends nothing to the agent. Archiving a session there does not hide it here at once: it [ends the session](watcher.md#a-session-that-was-archived), and an ended one is hidden after an hour.
- **A hidden session has the status "Hidden"** in the filter and in the groups by status, where it comes last. Its row has the badge "hidden" beside its own status, such as "Finished".
- **A line at the top of the main window says what was hidden,** with **Undo**, for 12 seconds. It covers all the sessions that one command hid, and goes when another collector is chosen.
- **[The clocks](collector.md#clocks) hide sessions too:** those that ended, and those that are silent for long. No line tells of these.
- **Anything new in the session brings it back.**
- **An old one is deleted:** by default, 365 days after its last event ([collector.md](collector.md#old-sessions)).
- **Hiding is not [Muted](#setting-a-session-aside):** a muted session stays in the lists, and the clocks do not hide it.

### Old projects

The sessions of a project that was only a test are hidden after some days, but the collector keeps them for a year. So its name would stay as long among the projects to choose from.

- **A project is old** when all of its sessions are hidden and none had an event in the last 14 days (`src/ui/data/OldProjects.h`). A new event, or a session taken out of hiding, brings it back.
- **One with [a look of its own](pills.md) is never old,** as I chose an icon or a short text for it. Neither is "No project".
- **The filters leave it out:** those of the panels, of the dashboards and of the phones, and the quick filters. One that a filter already names stays in its form.
- **[Customize Pills…](pills.md#where-looks-are-kept) leaves it out too,** until I search for it.
- **Only projects:** machines, accounts and agents are few, and one that was away for a month is still mine.
- **Nothing is deleted.** The sessions still show among the hidden ones, and the search finds them.

### The numbers on the Dock icon

On macOS the icon in the Dock can have two numbers, one at each upper corner. **File > Settings… > Appearance** turns each on or off, and gives each a [filter](#panel-settings) of its own.

- **At first there is one:** at the right, in red, the sessions that need input and are neither [set aside](#setting-a-session-aside) nor left out by their level. The left one, in blue, is off, and set to the sessions whose turn [finished](protocol.md#status).
- **A number that is zero does not show,** and one above 99 shows as "99+".
- **They count what their own filter lets in,** whatever the quick filters, the search and the dashboards say. Archived sessions never count. Nor does one that is [out of my way](#setting-a-session-aside), as a muted one, unless the filter asks for a level.
- **With no collector reachable they stay as they were,** as the panels do.
- They are kept in `ui/config.json`, under `dock`. While the app is hidden it has no icon in the Dock, and so no numbers.
- Both are drawn by us, and look like the system's badge ([why](platforms.md#macos-numbers-on-the-dock-icon)).

### Updates

High Raven tells when a newer version is out. It only tells: the user downloads and installs it. The collector asks nothing, so a computer with the collector alone is not told.

- **Each release carries `update.json`,** with its version, its notes and the file for each system. `release.yml` attaches it, and the apps read the one of the latest release from GitHub. Prereleases are never the latest.
- **It asks once a day at most,** at first 10 seconds after the start. A check that fails is silent, and is tried again within 6 hours. **File > Settings… > Check for updates once a day** turns it off.
- **Help > Check for Updates…** asks at once and always answers, also when nothing is newer or the check failed.
- **The notice has Download,** which opens the file for this system in the browser, or else the page of the release. **Skip This Version** ends the notices for that version, and **Later** lets it come again after a day.
- **The notice says what changed** in every version since the one that runs, from `CHANGELOG.md` on the default branch. The app fetches that file from `raw.githubusercontent.com`, which needs no token, and only when it has a newer version to tell of. Where it cannot be read, the notes of the newest version, from `update.json`, stand in for it.
- **Help > Changelog…** shows the whole changelog, with the running version marked. It starts with the newest 10 versions, and **Show Older Versions** adds 10 more each time. It is fetched each time the window opens, so it also has versions that came later. A failure shows, with **Try Again**.
- **The notes come from the network,** so HTML in them shows as text, no picture is loaded, and only links to web pages open (`ReleaseNotesView`).
- **It never interrupts from the tray:** a version found while the window is hidden or minimized waits until the window shows.
- The setting is `checkForUpdates` in `ui/config.json`. The last check and the skipped version are in `ui/updates.json`.
- The desktop's check is `UpdateNotifier` in `src/ui`, over the client `update-check` that the author's apps share (`cmake/HighRavenShared.cmake`), which also reads the changelog. The Android and iOS apps have [their own](mobile.md#updates).

### Panels and layout

A dashboard's layout is a tree of three kinds of node, nested in any combination: **splits**, **tab groups** and **cells**. A cell holds one panel, or is empty. The behavior is Mirante's ([its description](https://github.com/rrgmc/mirante-core/blob/master/docs/ui.md#editing-layouts)):

- **Locked by default.** The pencil or `F2` turns editing on for the current dashboard. A bar in the accent color above it says so, and has the buttons for it: **Add Panel**, the starting layouts, [**Show Hidden Title Bars**](#panel-settings), undo, redo and **Done**. Splits can be resized while locked.
- **One dashboard at a time.** Going to another tab ends editing, and so does starting it in another window. Going to another window does not, as the dashboard stays in sight.
- **Dragging.** A cell is dragged by its header, a tab by its tab, a tab group by the empty part of its bar. Five zones show on the cell under the cursor: an edge splits it on that side, and the center makes a tab, or fills an empty cell. Holding `Ctrl` replaces the cell's content. Dropping on a tab bar inserts a tab there, and holding over a tab opens it; holding over a dashboard's tab opens that dashboard, so a panel can move there. Editing goes with the panel, to a dashboard in a window of its own too.
- **Menus.** Split right, split down, wrap in tabs, add tab, duplicate panel, clear cell and remove cell; on a tab, rename, [show session count](#the-count-on-a-tab), move, delete and ungroup. The menu of a panel also has **Edit Panel…**, for [all its settings](#panel-settings), **[Hide Title Bar](#panel-settings)**, for a session list **[Session Layout](#session-layouts)**, and **Maximize**, locked or not.
- **Maximize** shows one cell over the whole dashboard, and back.
- **Starting layouts:** full, two side by side, two stacked, grid of four, one large with two small, tabs.

Two things differ from Mirante:

- **Adding a panel.** Mirante drags items in from its tree. Here an **Add panel** button lists the panel types: a click adds one, in the first empty cell or else beside the largest one, and a drag places it with the same drop zones. An empty cell shows the same list.
- **The panel belongs to its cell.** In Mirante a cell refers to an item that exists by itself. Here the panel's type, title and settings are saved in the layout, so duplicating a panel makes an independent copy, and removing the cell removes its settings. The confirmation stays, and layout edits can be undone while editing is on. Undo brings back where the panels were, not their settings, and a panel moved between two dashboards goes back in both.

The lock protects only the layout: a panel's filter, grouping and order can be changed while it is on.

#### The count on a tab

**Show Session Count**, in the menu of a tab in a tab group, puts a pill after the tab's title with the number of sessions in its session list. It is off at first, and offered while the dashboard is locked too.

- **The number is the list's own,** as in the header of its panel: what the filters and the search let in, also in closed groups.
- **With several session lists in one tab,** it is that of the first one, in the order of the layout.
- **There is no pill** while the tab has no session list, or its list has no session.
- **A list behind another tab goes on counting for it,** and does nothing else. It stops while the dashboard is out of sight.
- The setting is the tab's: it goes with the tab to another group or dashboard.

### Panel settings

- **One dialog has all of them:** **Edit Panel…** in the panel's menu, or the filter button in its header. **OK** saves them for good. What should last only for a while belongs in the [quick filters](#quick-filters). Which groups are collapsed or pinned is saved as it changes.
- **Title:** optional. It takes the place of the type's name in the header, with the same icon and color, and the tooltip still says the type. Without one, the header shows the type. The tooltip of the filter button names the filter.
- **Color:** optional, to make a panel stand out: its border is drawn wider in it and its header is tinted with it, in light and dark. Focus and edit mode still draw their own border over it.
- **Background:** optional (`background`), of the panel's content, for every kind of panel. The title bar keeps its own. **Window** (`window` in the file) is the color around the panels: it follows the [window color](#window-color), or is the system's while there is none. Else it is one of the window colors or any other. Text, pills and icons are drawn for it as for the window color, and a dark one works in a light system too.
- **Hide the title bar** (`hidesHeader`), also **Hide Title Bar** and **Show Title Bar** in the panel's menu: the panel then has the whole cell. Off at first, and for each panel. [**Hide Title Bars**](#the-toolbar) in the toolbar does it for all of them.
  - The title bar comes back over the top of the panel while the mouse rests at its top edge, or at once with a click there, so its buttons and its menu stay in reach. It goes when the mouse leaves it, but not while a menu is open.
  - It is in its place while the layout is edited, as it is the handle that drags the panel, and in a maximized panel.
  - **Show Hidden Title Bars,** a button of the bar over the dashboard while its layout is edited, keeps them hidden there too when it is off, to see the layout as it will be. It is on at first, and disabled while the dashboard hides no title bar. The one that comes back at the top edge then drags the panel. It is one switch for all dashboards and windows, which `ui/state.json` keeps, and changes no panel's settings.
- **Filter:** a form. State, project, machine, account, category and age, plus the agent kind once there is more than one. Each field can include or exclude values. Values of one field are alternatives, fields narrow each other, and an exclusion always wins.
- **The filter of another panel:** with others on the dashboard, **Filter** above the tabs has their names beside **Its own**. The panel then uses all of that one's filter and follows its changes: the form, the hidden sessions, and whether the dashboard's filter counts. Its own form is off, but kept.
  - In the file it is `filter_from`, with the ID of the other panel. A copy of the dashboard has the new ID.
  - When the other panel is deleted, the panel goes by its own filter again. The ID stays, so Undo brings both back.
  - The other panel can use the filter of a third. A panel whose filter comes from this one is not offered. Panels that go round in a circle, from a file, use their own.
  - A panel takes only what it can filter by: of a session list's filter, the account usage has the account and the agent.
- **The dashboard's filter is shown in words** above the form, to read only, while there is one. The line says whether it counts in this panel or is ignored.
- **Attention and "Marked as"** are for [what I say of a session](#setting-a-session-aside): its level, and the switches that are on. Their values are the collector's list. In the file they are `attention` and `switches`, with the IDs, and an empty text for the default level.
- **"Right now"** has one value, **Active now**: [something happens in the session](protocol.md#active-now), such as a turn, a subagent, or a task in the background that was heard of in the last 10 minutes. The status "Background" alone does not say so. In the file it is `active`, with `now`. A list with this filter follows the clock, as one with an age does.
- **Categories are matched by name,** because each collector has its own. When the current collector has no category of that name, the panel says so instead of looking empty.
- **A value that no longer exists,** such as a project with no sessions left, stays in the filter and is marked in the form. An [old project](#old-projects) is not offered.
- **In the form,** each field shows its values as buttons. A click goes from "any" to "only this" to "not this". They are drawn by us: no native control has three such states, and Qt's check boxes in lists are misplaced on macOS 27. A status and a category have a dot of their color (a square for "Set aside" and a padlock for "Needs approval", as in the rows), which the tick or the cross of a choice replaces.
- **The form has tabs,** under the title and the color, as one page of it all was too much to look through:
  - **Status:** the [status](protocol.md#status), whether the session is active now, attention, the switches, and age. [The dashboard's filter](#the-filter-of-a-dashboard) is above it, and above the next tab too.
  - **Project and machine:** category, project, machine, account and agent.
  - **View:** the groups, whether they are [side by side](#groups-side-by-side) or [in tabs](#groups-in-tabs), the order and the [session layout](#session-layouts), with a button to edit the layouts. The [session counts](#session-counts) have their groups and their view there. Both have a preview, which always shows at the bottom of the tab, with the layout above it: where the window is too low, the other choices scroll. The other panels have their columns there.
  - **Colors:** the [colors of the rows](#the-colors-of-the-rows). Only the session list has it.
  - **Time:** what the hours count, in their panel alone.
- **The row of tabs is a tinted track** as wide as the cards, shared by all tabs (`AppStyle::setFormTabs`). Without it the tabs that are not in front read as plain text. The tab groups in a dashboard have the same. Their tabs keep their own width: the empty part of the bar drags the group. The dashboards' own tabs have none.
- **A tab of the filter is marked** with a funnel while something is chosen in it. **Clear Filter** clears both. The window is as high as its highest tab needs, so it keeps its size from one to the other.
- **The status is one field, one group and one order.** Until December 2026 there were two, **Agent state** (what the agent does) and **Work status** (where its work stands), and a layout had a choice for each. Since the status says only what the session does, both offered nearly the same. For the feed and the hours the filter goes by [the status that the session had then](protocol.md#api).
- **A new session list leaves out ended sessions,** also that of the first dashboard. This is a choice of its filter, so its Status tab is marked, and **Clear Filter** brings them back (`SessionListSettings::ofNewList`).
- **"Hidden" is among the statuses** of a session list, and left out at first. One click shows [hidden sessions](#hiding-a-session) with the others, the next only them and those with the other statuses that are asked for. The collector has no such status: a hidden session keeps the one it has, and the settings have it apart from the filter (`archived`, `archived_only`).
- **Ended sessions have no switch:** "Ended" among the statuses, left out, hides them. A panel saved with the old switch off is read as one with that filter.
- **The tabs are made of cards** (`mirante/look/Card.h`), as the details window is.

### Panel types

| Panel | Shows | Filter | Grouping | Order |
|---|---|---|---|---|
| **Session list** | collapsible groups, one line per session with its badges, and an optional summary line | yes | any of category, project, machine, account, status, state (and agent), in any order, or none | status, finishes soonest, last activity, start, or title; the last three either way (newest or oldest first, A to Z or Z to A). The first two have one of the last three as a second order. With any of them, what needs input first or not, the favorites first or not, and the muted and on hold ones last or not |
| [**Session counts**](#session-counts) | how many sessions each group has, as colored boxes | yes | as the session list | that of the groups |
| [**Session details**](#the-details-in-a-panel) | the details of the session that was selected last in the session lists of the dashboard, or in one of them | that of the lists | none | none |
| **Activity** | the [activity feed](collector.md#activity): questions, failures, finished turns and steps, summaries, pull requests, tags and notices | yes | none | newest first |
| **Notifications** | the last [notices](collector.md#notifications), with their question: what the collector sent, whichever computer showed it, and not what the watcher says by itself | yes | none | newest first |
| **Hours** | the [hourly digests](collector.md#hours-and-the-digest) with each session's time, and a day picker. Its tab **Time** says what it counts and which sessions an hour lists ([M19](milestones.md#hours-settings)) | yes | by hour | newest first |
| [**Account usage**](#account-usage) | how much of each account's plan is used, and when each limit starts again | agent, account | by account | fullest limit first, or by name |
| [**Computers**](#computers) | how busy each computer is: its processor and its memory | machine | none | by name |

- The session list has a [session layout](#session-layouts), which says how its sessions look and which parts they have. It also has its own choice for [hidden sessions](#hiding-a-session), and remembers which groups are collapsed.
- It changes things too: [hide](#hiding-a-session), [set aside](#setting-a-session-aside), set a category, [rename](#renaming-a-session), set a project's default category.
- **A session is dragged** to the group of another category, or to [a panel with the details](#the-details-in-a-panel), which pins it. Where the dashboard has no such panel and the list no such groups, a row cannot be dragged, as nothing would take it.
- **Open … on GitHub** (or GitLab, or the name of another host) opens the home page of the session's project. It is in the menu of a session, of a project's group, and of the pills in the details. The page is that of the repository with the project's name, of the session itself or else of another session of the project. A project without such a repository has none.
- **A row's menu opens a session's links** in the browser. They are in one submenu, **Open Link in the Browser**, because their number varies: first its pull requests, at most five, then the home pages of the repositories it works in and of those of its pull requests. Only a host with plain names after it is opened (`OpenLinks.cpp` is as strict with the agents' links), over `https` unless the repository's pull requests are on plain `http`.
- **Needs input first is a switch beside the order,** on at first. It parts the list, or each innermost group: those that need input, those that may, those that ask something while they work or are [set aside](#setting-a-session-aside), the others, and the ended ones last. The order and its direction hold within each part, so turning it round never puts what is mine to do last. Once it was an order of its own: a list saved with it has the switch on and goes by last activity, and one saved with another order has it off.
- **Favorites first is a switch below it** (`favorites_first`), on in a new list. [Favorites](#setting-a-session-aside) go before the others, whatever the order and its direction, and also when they ended. With "needs input first", they go right after the sessions that it puts first. A favorite that needs input is among those, in the usual order. One that is out of my way stays after the others. The switch does not move groups.
- **Muted and on hold last is a switch below that one** (`held_last`), on in a new list. Sessions with [a level](#setting-a-session-aside) that puts them off go after all others, whatever the order, and also after the ended ones: first those on hold, then the muted ones. A favorite is no exception. One on hold that asks something new goes back to its usual place. Without the switch, one on hold is among the others, and a muted one goes [after them](#a-sessions-line). The switch does not move groups. With a collector from before `held`, it moves only the muted ones.
- **Status goes one way only,** for the same reason. A direction chosen for another order is kept, and counts again with it.
- **A second order** decides between sessions that are alike in one of the two that go one way only, status and finishes soonest: last activity, start or title, either way (`then_by`, `then_reversed`). At first it is last activity, the newest first. The orders that go both ways need none, as hardly two sessions are alike in them. Two that are still alike go by last activity.
- **Finished sessions can go first or last** in the order by status (`finished`: `first` or `last`). They are those with the status Finished, Idle or Ended, and keep the order of their status among themselves. At first each is where its status puts it, after those that work or wait. It holds within each part of "needs input first", whose last part is always the ended ones. Sessions that are out of my way or hidden stay after the others. It does not move groups by status.
- **Finishes soonest** puts first the session with the least time left, as its row shows it: what it [reported](protocol.md#progress), or else what [earlier lists of tasks](protocol.md#when-a-list-of-tasks-may-end) or its checks say, or else its pull request in a [merge queue](collector.md#the-time-left-in-a-merge-queue). An overdue one is before all others, and a range counts with its middle. After them come those whose time only starts after a wait that nobody knows the end of, and then those that show none, by the second order. It goes one way only: the longest first is of no use.
- **A group can be pinned to the top** from its menu (**Pin to Top**): it goes before the others at its level, whatever their order, with a pin beside its name. An inner group is pinned within the group that holds it. Pinned groups keep the level's order among themselves.
- **The groups can be columns or tabs:** **Show groups** has its three choices side by side in one field: **One under the other** at first, [**Side by side**](#groups-side-by-side), where each group of the first level is a column of its own, and [**Each in a tab**](#groups-in-tabs).
- **The groups can have icons:** with **Show the icons of the groups**, off at first, the heading of a project, a machine, an account or an agent has the icon of its [pill](pills.md) before its name. The other groups have no pill: a category has the dot of its color, and a level of attention always has its icon.
- **A line of Notifications has the picture** that [the notification](#what-a-notification-looks-like) had, in place of the dot. It is drawn again from the kind and the project of the notice, so a new icon of the project shows in the old lines too.
- **Panel types are classes behind one interface** (create the widget, read and write settings, describe the filter), listed in a registry, so a new type touches no layout code. Pull requests with CI are the likely next one.
- **A panel of an unknown type,** from a dashboard made by a newer version, shows as unknown and keeps its settings.

### Accounts

**Accounts…**, in the toolbar and under **View**, lists the accounts of the collector's sessions, each with its agent and where it is signed in, to give them names. The names are the collector's, so nothing is set on the machines that run the sessions ([how an account is known](watcher.md#accounts)).

### Account usage

A panel of its own (`UsagePanel`), to stand beside a session list, and a button in the [toolbar](#the-toolbar) for a look without giving it a place. The phone apps have [a view of it](mobile.md#account-usage).

```text
work   Claude Code                  2 sessions · read 4 min ago
  5 hours        ███░░░░░░░░░   24%   starts again at 14:00, in 2 h
  Week           █████░░░░░░░   40%   starts again on Sat 15:00
  Week · Fable   ░░░░░░░░░░░░    3%   starts again on Sat 15:00
```

- **An entry for each account:** its name, or its folder and machine while it has none, the agent, how many of its sessions are neither ended nor archived, and the age of the reading.
- **A line for each limit:** how long it lasts and what it is for, a bar, the percentage, and when it starts again in this computer's zone. A narrow panel has only the time ("14:00"), then none, and a shorter bar. The tooltip always has all of it.
- **From 80% the bar is amber, and from 95% red,** and the percentage is bold then, so that the color alone says nothing.
- **What is not known is said in words, without a bar:** "unknown", or "started again at 14:00, not read since".
- **An old reading,** of more than 30 minutes ago, has its limits dimmed. The heading says how old it is, as always.
- **An account with a trouble** says it in one line: "No plan with limits", "Claude Code's answer cannot be read" or "No answer".
- **Its settings:** the filter by agent and account, the order, and a switch for the limits of single models, on at first. An account that has only such limits, as with Antigravity, shows them either way. The filters of the dashboard and of the toolbar count for the agent and the account alone.
- **Nothing to show** says why, such as that no reading came yet.
- **Usage, in the toolbar,** opens the same list in a window that floats under the button (`UsagePopup`), with every account, the default settings and no filter. It is as high as its lines, also when a reading comes while it is open, and scrolls when there are many. A click outside of it, the button or Escape closes it. The [bell](#dashboards) opens its list the same way (`PanelPopup`).
- **The bar is blue** below 80%. The colors are those that the session lists use for what is at work, what needs attention and what is wrong.

### Groups side by side

With **Show groups: Side by side**, the session list shows each group of its first level as a column, as on a board. Any level can make the columns. The other levels stay as headings inside a column. Without groups the choice is disabled, and the list is as ever.

- **Same rows, another place:** the filter, the order, the pinned groups, the menus, the colors, the session layout and the counts are those of the list. A pinned group goes to the left in place of the top, and its menu says **Pin to the Left**. A category without sessions has no column, as it has no heading in the list.
- **A column keeps its place** when a session starts to need input. The list puts such a group first, but a column that moves sideways is hard to find again, and its heading has the badge. Columns of projects, machines, accounts and agents go by name. The groups inside a column still go as in the list.
- **Each column scrolls down by itself,** and its heading stays at the top. The heading has all that the group's row has in the list: the name, the count, the badges, the color, the icon and the menu.
- **A column is at least 300 pixels wide.** Open columns share the room when there is more. When there is less, the panel scrolls sideways. A column below 600 pixels has the narrow form of [a session's line](#a-sessions-line).
- **A collapsed column is a narrow strip,** with its heading turned on its side. A click on a heading or on a strip closes or opens it, as in the list, and the list and the columns remember the same groups. So a column that matters less takes no room, and still shows its counts and takes a dropped session.
- **There is one selection,** as in one list. `Ctrl` (`Cmd` on macOS) with a click adds a session of any column. `Shift` with a click takes all from the last one clicked to this one, in the order of the list: the rest of the first column, the columns between, and the start of the last.
- **The arrow keys** left and right go to the row at the same height in the next column, or to its last one. With `Shift` they extend the selection. On a heading inside a column they first open or close it. On the heading of a column they only move, and `Return` closes and opens it.
- **A drag to another category** can end anywhere in the column of that category, also in its empty part. It takes all sessions that are selected, from every column. Near the left or the right end of the panel it scrolls the columns.
- **A session that changes its group** goes to the other column with the selection and the keyboard. The panel does not scroll to it, as what the user looks at stays in its place. A click on a notification does scroll to the session, and opens its column.
- **Only on the desktop.** The phone apps have lists of their own.
- **How it is built:** `SessionListModel` makes all rows as ever, and the hidden list keeps the one selection. A `SessionColumnModel` for each column has a copy of its part of the rows, and tells its view what is different in it. `SessionColumns` places the views and passes what is selected both ways.

### Groups in tabs

With **Show groups: Each in a tab**, the session list shows one group of its first level at a time, with a tab for each. The other levels stay as headings in the tab. What is said of [the columns](#groups-side-by-side) holds here too, except for this:

- **A tab is the heading of its group:** the name, the count, the badges, the color, the icon, the pin and the menu. So the group has no heading in the list under it, and a badge says which tabs have a session that needs input.
- **They look like no other tabs.** Those of dashboards and panels are blue and round. These are square, in the gray of a heading, and joined to the list, with an edge along the top. A group that has a color in the list has it in its tab too: strong in front, and pale behind.
- **A tab has no closed form.** A group that is collapsed in the list shows its sessions in its tab, and is collapsed again back in the list. **Collapse All Groups** closes only the headings inside the tabs.
- **The tab in front is saved** with the panel (`group_tab`) when the user goes to it, or does something in it. While its group is gone, the tab that takes its place is in front, and the chosen one comes back with its group.
- **A session that changes its group** leaves the tab, and the tab in front stays. A click on a notification goes to the session's tab.
- **What is selected stays selected** in a tab that is no longer in front, so the details stay too. `Ctrl` or `Shift` with a click in another tab begins a new selection there, so that a command never takes sessions of a tab that is out of sight by accident.
- **The arrow keys** left and right go to the next tab. `Shift` does nothing with them.
- **A drag to another category** ends on its tab.
- **More tabs than fit** scroll with the wheel and two arrows, and a button at the end lists all of them.
- **How it is built:** `SessionColumns` shows one of its columns at a time, whose `SessionColumnModel` leaves out the heading. `GroupTabBar` draws the headings, with the parts that `SessionDelegate` gives.

### Computers

A panel (`ComputersPanel`) with a line for each computer that said [how busy it is](watcher.md#computer-load). The apps for phones do not have it.

```text
build-server   CPU ███████████░  97%   Memory █████████░░░  83%   now
desktop        CPU ░░░░░░░░░░░░   4%   Memory ████░░░░░░░░  38%   now
laptop         CPU █████████░░░  81%   Memory ███████████░  96%   now
```

- **Each share is a chart of the last hour,** from 0% to 100% with now at the right edge. Where the computer told nothing for over two minutes, the chart has a gap. The setting **Show as** has **History**, the default, and **Bars**, as drawn above, which shows only the newest reading (`"view": "bars"`). The rows are as high with both.
- **The history** comes from the [collector](collector.md#computer-load) when the UI connects, and then grows with each reading.
- **The colors are those of [the account usage](#account-usage):** blue, amber from 80%, red from 95%, and a bold percentage from 80%. A chart has the color of its newest reading.
- **A computer that stopped sending** is dimmed after two minutes, with the age of its last reading. It may be off or asleep, or its watcher does not run or [no longer sends this](watcher.md#computer-load). It stays until the machine is removed or the collector restarts.
- **What is not known** is "unknown", without a bar, or "?" where the word has no room.
- **The order** is always that of the names, so that a computer keeps its place while its numbers change.
- **A narrow panel** has the charts below the name, and bars in their place where charts would be too small to read. It has the bars below the name, then shorter ones, then "RAM" in place of "Memory" and none.
- **Its settings** are **Show as**, a filter by machine, and whether the dashboard's filter counts. Of that one and of the quick filters, only the machine counts.
- **A computer that never sent anything** is not in the list. With none, the panel says why.

### Session counts

A panel (`SessionCountsPanel`) that counts the sessions of each group and lists none of them. It has the filter and the groups of a session list. At first it groups by project, then by status.

```text
shop  7
┌───────────────┐ ┌───────────────┐ ┌───────────────┐
│ 2             │ │ 4             │ │ 1             │
│ Needs you     │ │ Working       │ │ Finished      │
└───────────────┘ └───────────────┘ └───────────────┘
```

- **The innermost groups are the boxes.** The groups around them are headings, with their totals. With one level there are only boxes, and without groups one box with all sessions.
- **Show as,** in the settings and in the panel's menu, has four views (`view`):
  - **Large boxes** (`boxes`, the first choice): the boxes are under the name of their group.
  - **Compact lines** (`lines`): small boxes beside the name, or under it in a narrow panel.
  - **Cards** (`cards`): a card for each group, side by side, with its boxes in it.
  - **Table** (`table`): a line for each group and a column for each innermost one. A dot means none. More columns than fit are scrolled to.
- **Every view uses the whole width.** The boxes of a group are as wide as each other. They stay in one line for as long as each name has room for about 8 letters: a name that does not fit ends with "…", and its tooltip has it whole. With less room, the boxes of that group go on more lines, with whole names. Each group decides for itself. `addBoxes`, `linesFor` and `placeIn` in `CountsBoard.cpp` decide it for all views.
- **The text in the boxes** is at the left, or in the middle with **Center the text in the boxes** (`centered`). The numbers of a table always are in the middle.
- **The groups can have icons:** with **Show the icons of the groups** (`group_icons`), off at first, the name of a group has its icon before it, in the boxes, the headings and the columns of a table. It is the icon that was chosen for its [pill](pills.md) or its level of attention, or the logo of an agent. A group without one has its name alone, and not the general icon that a pill has.
- **The settings have a preview** (`CountsPreview`) below these choices. It follows each of them at once, before **OK**. It counts invented sessions, as [the preview of a layout](#the-window-session-layouts) does, with the code of the panel. The filter does not change it. Its groups have the colors that you chose for them, and what is invented gets none among yours.
- **The colors** are those that the groups have in a session list where each has its own, also the one chosen with **Group Color**.
- **A box keeps its place** when one of its sessions needs input. A session list puts such a group first, but here the numbers would jump around.
- **The tooltip** of a box or a heading names its groups, and says how many sessions need input or may be stuck.
- **A click on a box or a name** shows where its sessions are: their rows flash twice in the color of the box, in 1.6 seconds, in every session list that is in sight, also in columns, tabs and other windows. A name or a column's name in a table flashes all of its sessions. In a collapsed group, its heading flashes. Nothing scrolls, opens or is selected. With less motion, the rows have the color for as long, without flashing. A list learns of it from `CollectorData::flashWanted`, and `RowListView::flash` shows it.
- **A group's menu** has its color, the look of its pill, and the default category of a project.

### A session's line

This is the line with the [layout](#session-layouts) Full, which has every part. The first line has the status, the pills, the numbers and the age. The title is under it, after the circle of the status.

- **Always:** the badge of [its status](protocol.md#status), the title, the category's badge in its color (italic when it comes from the project's default), the project, account, agent and machine that its groups don't already name, and the age.
- **The title** is always bold, and nothing else in the row is as bold, so that it is found at a glance also where a compact layout has the status, the pills and the counts beside it.
- **The badge "New"** after the title is news that I have not seen: since I last looked, the session needed me, failed or finished a turn ([collector.md](collector.md#seen-and-unseen)). It is a solid badge, white on blue, as a dot would look like that of the state. Only a status that needs me is solid too, in amber. It is so in every layout and width, and in a session that is muted, dimmed, stale or ended too, as the collector alone decides it. It goes away when I look, or [after a minute](collector.md#clocks), which **Collector Settings > Time Limits** changes. A long title is cut before it. Its tooltip says "New since you last looked (news from 14:02)", with the day when that is another one, and a screen reader says "New since you last looked" with the line. The row is no higher for it, and the status, the dot, the counts, the order and the filters stay as they are. In **Activity**, **Hours** and **Notifications** nothing shows it.
- **The status** is what I look for: one badge of one or two words that says [what the session is doing](protocol.md#status), and nothing of its pull requests, whose chips say how they stand. Until December 2026 it said "PR blocked", "Ready to merge", "Draft PR", "Not landed" or "Merged" as soon as the session stopped, with a second badge beside the work. None of them told whether the session was done, had just begun or waited, so they went. The colors: amber for Needs you, which alone is a solid badge, white on dark amber, red for Failed, blue for Working, teal for Background, purple for Waiting, green for Finished, and gray for Idle, Set aside, Ended and Unknown. The tooltip says since when: "Finished 25 min ago, at 14:02 (worked 40 min)", or "Opened 5 min ago, no prompt yet". When the session left something to do, it says that too, such as "#123 has a conflict", and that the agent offers to archive the session. The state that the agent reported is a circle of the same color before the title. It says something else only for a session that is set aside: then a layout that has labels alone shows both.
- **An approval** ([protocol.md](protocol.md#approvals)) reads "Needs approval", in the same solid amber, with a small padlock before the words. As a symbol it is the padlock in place of the circle. A filter has it as a value of its own, right after "Needs you".
- **As a circle alone,** for shorter lines, or as a circle and a label: a [layout](#the-choices) has the choice. The text of a circle is in its tooltip. "Set aside" is a square, so that it is told apart from the circle beside it, which says what the session asks. Circles go before labels, so that they are in one column. With a circle and a label the words always show: with the circle alone in a row of words, the session looked as if it had no status. A guess is a broken ring. The gray ones share a color, so only the tooltip tells those apart.
- **The title on a line of its own,** so that all titles start in the same place. A [layout](#the-choices) can have it beside the status instead, as the other built-in ones do. The status stays on the first line with the pills, the numbers and the age. The title is under them, with what stands after it: the badges, the category and the pull requests. In a wide panel each session is one line higher. In a narrow one the two lines change places, so the category and the pull requests are on the first, and the height stays.
- **The project, account, agent and machine** are pills, in this order: an outline and a pale tint in the field's color, with its icon, and its name in the tooltip. The tint is half as strong as a badge's fill, because filled badges say how a session is doing, in colors much like these. With no tint and dimmed text, the pills were hard to read. When room is short the longest are cut first, then the last are left out, and at the least the icon of the first stays. The agent's is slate: in the pink that it had before, it looked like an error.
- **The pills are at the left,** after the status, and start at one place in all rows ([the choices](#the-choices)).
- **In a layout with the pills at the right,** they are in columns before the numbers, one for each field that a session of the list has, as wide as its widest pill, so that a machine or an account is found by looking down the list. A field that a session has nothing for leaves its place empty. The status and the title keep room for about 40 letters before them. What says how the session is doing (the badges, the category, the pull requests) stays beside the title.
- **I can give a pill another icon, and a short text or none** ([pills.md](pills.md)), with **Customize Pills…** in the toolbar, the **View** menu, and the menu of a session or of a group. It counts on every computer.
- **The agent's pill** has its name, since an icon alone did not tell one agent from another, and its version in the tooltip. The icon is a small drawing of our own, never its maker's logo. An agent that we have no drawing for gets a robot. The icons are in `src/ui/style/Icons.cpp`, and those that a dashboard needs are in the `LineIcons` of [the library](#the-dashboards-as-a-library).
- **A guessed wait** ([protocol.md](protocol.md#guessed-waits)) reads "May need you", in a broken outline instead of a solid badge, with a paler edge and no amber background. Filters, groups, counts and the order treat it as one that needs input, except that "needs input first" puts it after the certain ones. The state's tooltip says what the guess is made from.
- **What an agent cannot report** is a dash in its column, with the reason in the tooltip, such as "No context window from Antigravity". An empty place means that there is no number yet.
- **Each line under the title starts with an icon** that says what it is about: a "?" in a circle for a question, a list with a tick for the step, a paragraph for the summary, a branch for a repository, and two lines that join into an arrow for [the summary of the pull requests](#the-choices). They are faint, but for the question's, and stand in one column. The line of a narrow panel with the pills and the numbers has none of its own.
- **The question,** under the title, when the session waits on one, then the names of its answers where there is room. "(1 of 3)" says that more are asked at once. The tooltip and the details list every answer. A plan reads "Plan to approve", and an approval says [what it is for](watcher.md#what-an-approval-is-for): "Run git push?".
- **Why it failed,** in the same place, with a "!" in a red circle, when [the agent says](protocol.md#why-a-turn-failed): "5-hour limit, resets at 07:00", and "over since 07:00" once it can go on.
- **How far it is,** under the title, while it works and its agent keeps a [list of tasks](protocol.md#fields-by-type): a bar with a piece for each step, how many are done ("4/6"), the step in progress, and for how long. A piece is blue when its step is done, paler for the one that goes on, gray for one to do and red for one that failed. A list of [more than 12 steps](protocol.md#progress) has a whole bar and the percentage ("66%"). The whole list is in the tooltip, with how long ago the agent last changed it, and last sent it again unchanged ("Updated 3 h ago, confirmed 20 min ago"): the line has no room for it, and the step's own time says much the same. It takes the place of the summary, since it says more of a session at work. One that stopped before its list was done, or with steps that failed, has "2/4" beside its title instead. When the list changed after [a report](protocol.md#progress) that still shows, the "2/4" is there only if the line of the report has another count, so that no count shows twice. A layout can also have [the bar and the numbers in a column](#the-choices), without the step.
- **What it says of its progress,** in the same place, when it was asked with [`/highraven-progress`](watcher.md#on-demand), or what High Raven [had written about it](watcher.md#how-far-it-is-automatically): the bar, the count, the time left ("~45 min"), what it works on and how old the report is, each only when the session said it. The percentage and the time left are semibold, as they are what I look for. [The time left](protocol.md#progress) goes down as the checks' does. Without one, [earlier lists](protocol.md#when-a-list-of-tasks-may-end) give a range for a list of tasks, "~20–60 min", and its tooltip and the details say so: "Its steps may end in about 20–60 min, going by earlier lists". **Once it has run out** it says by how much it is late, "+5 min", and is dark pink. *Why a color:* an overdue session is one to look at. It is not the amber of what waits for me, nor the red of what failed. The tooltip and the details have it in words, "Overdue by 5 min", as the color alone says nothing. While the session waits for something that nobody knows the end of, it stands still, and reads "∞ + 45 min after !123 merges": a wait without a known end, then the work that follows. The "∞" shows also where a layout has no room for what it waits for, as a plain "~45 min" that never goes down looks stuck. Without one, the session's checks that still run, of a pull request, a tag or a branch, give [the least time left](protocol.md#progress), ">28 min". With a list of tasks too, [one line has both](protocol.md#progress): the steps of the list, and the time left of the report. "~60%" is the agent's own guess. With a list it has a bar of its own, and the pieces are thin under it, so that the line is no higher. In the details both are higher and further apart, and the pieces have the colors of the checklist: green when done, pale blue for the one that goes on. So they are on the page of a session on Android and iOS. The tooltip has the goal, the next step, the checklist, and when the next report is due and the reports end, for a session that reports at an interval. The tooltip of the summary says the same of the summaries. The summary stays under it. A report from before my last prompt is grayed, unless the next one is about to come.
- **How far its checks are,** in the same place, for a session with [neither a list nor a report](protocol.md#progress) while they go on: a piece for each job, in the colors of the bar of its checks. Blue passed, red failed, gray waits, and orange runs and fills up. Then how many jobs are done ("4/7") and the least time left. The orange tells it apart from a list of tasks. The tooltip has a line for each job, with the step that goes on: "Build, step 12 of 20". Its details have no such bar, as the checks are with the repositories there.
- **A list that [may be out of date](protocol.md#how-old-a-list-of-tasks-is),** as the context was compacted after the agent last sent it, has the bar, the count and the step grayed, and "out of date?" in place of how long the step goes on, with the reason in the tooltip. Beside [a report that still counts](protocol.md#progress) only the pieces and the count are grayed, and the rest of the line is the report's. The "2/4" beside the title says it in its tooltip. The list is not hidden: most of it is still true, and the agent may go on with it.
- **What I said of it by hand** is in small dim icons beside the title: [its level](#setting-a-session-aside), unless that is the default one, and each switch that is on. The tooltip of a level says how long I have held it so, so that a hold is not forgotten, and what the level does: "On Hold for 12 days: waits for the design team". One that is dimmed is faded as an ended one is. While its level leaves out what it waits for, the row has no edge for that, and the badge and the question are gray, as in one that is set aside.
- **A session that sent a notification** has a yellow bell right after its title for 5 minutes, so that I find the one that a notification was from. The tooltip says when it was sent and what it said. The bell goes by what the collector sent, so it also shows when another computer or a phone showed the notification, or when notifications are off here. The last notice counts when there are several.
  - **It goes earlier** once I [acted on the notification](collector.md#handled-on-one-device) on any device, by closing it or by opening the session, and once [its matter is settled](#notifications), as when the question was answered. The rule is that of the notifications (`isMatterOver()` in `src/protocol/NoticeMatter.h`), also for [a notice that comes before its session does](#notifications).
  - **After a restart** the bells of the last 5 minutes are there again: the UI asks for them with `GET /notices`. While the collector does not answer they stay, as the time of the list stands still.
- **My note** has the place of the summary, dim, with a sheet as its icon and the age of the level behind it. It shows where the layout shows summaries.
- **The summary,** under the title, [as one line](protocol.md#a-summary) and cut to the row's width, with the full text in the tooltip, then its age and a **manual** badge for an on-demand one. A summary older than the session's last prompt is dimmed: the session has moved on.
- **Context size** as a small pie with the share of the window that is full ("46%"): gray, amber from 80%, red from 90%. Where the window is not known it is a number ("252k"). The tooltip has the tokens, the totals and the model.
- **Working time** beside the age, with the waiting and idle times in its tooltip.
- **One line per active repository,** [the most important first](#the-order-of-repositories). Active are those that the session worked in since its last prompt, else the one that it worked in last, and any with a pull request that is not merged or closed. One that it only looked at is left out while it changes another, unless it has such a pull request. A repository's main checkout is left out while the session or its subagents work in a worktree of the same repository: it is only where the work starts from. The [details window](#session-details) has them all. The line: `shop · fix-login`, the pull request's chip (`#123` in its state's color, with "approved" or "changes requested", "conflict", "queue 2, ~8 min"), and for an open one a thin bar of its checks, sized by count (passed, failed, running, queued). Checks that passed are blue while others run or wait, and green once none does, so a bar with green in it is done. The bar has "~3 min" when the time left is known. Skipped checks get no segment. Pull requests that do not fit are counted at the end ("+2"), with their names in the tooltip.
- **Many pull requests that say the same share a chip,** from three on: "9 merged" in the color of the state, with all of them in the tooltip. It has the place of the first of them. One that says something of its own keeps its chip: with a problem, with checks that run, or with a word such as "approved". Open ones with checks and open ones without are two groups, and those with checks keep a bar. The chip has no link: the [details window](#session-details) has a line for each. The chips beside a title are not grouped, as there only those that are not over show. The phone apps show one pull request in a row, and count the others.
- **What runs now comes first in a line:** a pull request, a tag or the branch itself, while its checks run. So a release that goes on is before the pull requests that are done, and a narrow row does not leave it out. Then come the other pull requests, the tags, and the checks of the branch. The [details window](#session-details), the chips beside a title and the phone apps have the same order. A pull request with a problem is before what runs, in a layout that [puts those first](#the-choices). A layout that hides the checks does not move what runs.
- **Branches with nothing to say share a line,** one for each repository: `highraven · 6 branches`, then "not pushed", or "4 not pushed" when that is not true of all. A session with subagents has a worktree for each, and their lines said the same six times. A branch has nothing to say when its line would have only its name: no pull request, tag or checks that the layout shows, and no problem. A single one keeps its name. The shared line has the place of the first of them, and reads `highraven · 5 more branches` below one with a line of its own. Its tooltip names them all, and the [details window](#session-details) has a line for each. The phone apps do not do this.
- **Old pull requests leave the list,** or a session that goes on for weeks would fill its row with them: a merged or closed one a day after the session last linked it, and one that no forge told of after three days, as it can still be open. An open one always stays, and the [details window](#session-details) has them all. Without the repositories and branches the same ones are left out.
- **Without the repositories and branches,** the pull requests and checks are a choice of their own, and go beside the title, before the pills, so that a session can still be one line: the chips of those that are not over, or else of one that is, with "+2" for the others. A tag or a branch with no pull request shows only while its checks run or when one failed. With the repositories but without the pull requests, the lines have only the names.
- **The badge "ready to merge"** beside the title is on a session that finished and [left](protocol.md#work) a pull request that only has to be merged: its checks passed, it has no conflict, and no review is missing. So it does not show in the first minute after a turn, as the session may still merge it. It is green, and goes when the session goes on or the pull request is merged. It shows in every layout, as no chip of a pull request says it. The details window has it in words in its place: "#38 is ready to merge."
- **The badge "merged"** beside the title is on a session that finished with all its pull requests merged and none open. It tells it from one that finished only for now, such as one that waits for more commits, as the status says "Finished" for both. It goes by [the work](protocol.md#work) alone, so it says that nothing is left open, and not that the whole job is done. It goes when the session goes on, and shows in every layout. The one exception is a layout that has the pull requests beside the title: their chips say it there. *Why no status "Done":* the status says only what the session does, and "Done" beside "Finished" would be a guess. In ten days on one Mac in December 2026, 7% of such sessions got another prompt.
- **The badges "v1.4.0 passed" and "pushed to main"** stand in the same place for work that [landed with no pull request](protocol.md#work): every check of the tag that the session pushed last passed, or it pushed to the default branch. The first is green, and says "passed" and not "released", as the checks do not prove that a release was published. The second has the color of "merged". Of a name with folders only the last part shows, cut after 20 letters, and the tooltip has all of it. *Why:* a release, or a merge on the session's own computer, looked like a session that finished only for now.
- **Attention:** a blocked pull request gives the row the same edge as an error, and a failing check on an open one also a "checks failing" badge, without changing the state. Neither shows for a pull request that is blocked before the session [left it so](protocol.md#work), as the session may still see to it. The exception is a head commit on the default branch: that failure is the branch's, and would mark every session whose checkout sits on it. A tag that the session pushed, such as a release, counts on any branch, and shows as a chip with its own checks.
- **Possibly stuck** and **stale** badges; stale and ended rows are faded.
- **When room is short** the numbers go before the pills are cut: first the context's pie, then its number, then the working time. The age always stays. From 80% of the window the context's number stays too, and the working time goes in its place. In a wide panel all rows leave out the same ones, so that the columns line up, and one such context keeps the number in all of them.
- **In a narrow panel** (below 600 pixels) the category, the pills and the numbers go to a line of their own, so that the title keeps its room. There the pills are at the side that [the layout](#the-choices) says, and each row leaves out the numbers that it has no room for. Pills at the right end before the numbers, each row for itself and not in columns, as each has other numbers.

Default grouping: by project alone. Groups holding a session that needs input come first, except as [columns](#groups-side-by-side), then by name; status groups go needs you, failed, working, background, waiting, finished, idle, set aside, ended; state groups go in the same order; category groups follow my own order, with Uncategorized last. Groups by attention are in the order of the collector's list. Group headers count their sessions, and those needing input or possibly stuck, without the ones that are set aside or that their level leaves out.

A session that is [out of my way](#setting-a-session-aside) comes after the others of its group in any order, and before the ended ones where what needs input is first. By status, it is in a group with the name of its level, after "Set aside", whatever its status is.

#### The order of repositories

The list, the details window and the phone apps have the same order:

1. those whose checks run or wait in a queue: of an open pull request, a pushed tag or the branch itself;
2. those that the session works in: since its last prompt, or else the last one it worked in;
3. those with an open pull request;
4. the rest, such as the main checkout while the session works in a worktree of it.

Within each, the one that the session changed last comes first, then those that it only looked at, the last one first. To change is to edit a file with a tool or to commit or push there (`changed_at`, [watcher.md](watcher.md#repositories)). So a look at another repository does not move it above the one that the work is in. A layout with "at most" a number of branches still puts those with a problem before all others.

**The name is faded** when the session is not busy with the repository: it was not worked in since the last prompt, or it was only looked at while another was changed. When none was changed, as in a session that only answers questions, none of those worked in is faded. The tooltip says why, and when it was last changed. What the forges say of it, such as a failed check, is never faded. The list has a faded one only for a pull request that is not over, or a tag whose checks run. The details have them all.

### Session layouts

A **session layout** says how [a session's line](#a-sessions-line) looks in a list: which parts it has, and how each one shows ([M23](milestones.md#m23-session-layouts)). Layouts have names and belong to the program, not to a panel.

- **Each session list chooses one,** in the tab **View** of its settings, or under **Session Layout** in the panel's menu. A change of a layout shows at once in every list that uses it.
- **No layout hides** the title, a question, why a session failed, the badges such as "possibly stuck", or the edge of a row, which only [the settings of all lists](#the-rows-of-all-lists) can leave out. What a layout hides is still in the [details window](#session-details).
- **Four layouts are built in.** Their choices can be changed, and **Reset** puts them back as they came. They cannot be renamed or deleted, as a list falls back to Full. [What they choose](#the-built-in-layouts) is below.
- **One layout is the default,** at first Full. A list that has chosen none follows it, as a new one does, and so does a list whose layout is gone.
- **[Fold Branches and Fold Summaries](#the-toolbar)** stay on top of any layout. The filter, groups, order, group colors and archived sessions are the panel's own.
- **One list of lines** (`SessionLines`) says which lines a row has, for the layout and the width. Both the height of the row and its drawing come from it. The delegate keeps it until the session, the layout or the time changes.

#### The window Session Layouts

It opens from **Edit Layouts…** in the panel's menu, with the layout of that panel selected, and from **Session Layouts** in the toolbar and **View > Session Layouts…**, with the default selected. It opens only once. **Edit…** beside the choice in a panel's settings opens the dialog of the layout that is chosen there, without this window.

- **At the left** are the layouts, and at the right the preview of the selected one. A toolbar above them has the commands: add, edit, duplicate, delete, reset and make default. Each counts at once, and deleting and resetting ask first.
- **Adding, editing and duplicating open a dialog of their own** for one layout, with its name, every choice at the left, and the preview at the right. The choices are on one page in four groups: the status and title, the pills, the work, and the rows. On a small screen the choices scroll, and the preview stays in sight. **OK** applies the changes to every list that uses the layout, and **Cancel** drops them.
- **Both say how many panels use the layout:** those of all dashboards of this computer, open, closed or in windows of their own. Panels that follow the default count for the default, as do those whose layout is gone.
- **A built-in layout** can be edited but for its name, and not deleted. **Reset…** is for one that was changed. The window says which layouts are built in, and whether you changed them.
- **The preview** has the rows of the real list, drawn by the same code, and follows each choice at once, before **OK**. The tab **View** of a panel's settings has it too, for the layout chosen there. A switch shows its wide or its narrow form. The wide form is at least 600 pixels wide, or as wide as the layout needs for the column of the progress. The dialog opens wider then. Where it has no room for that, the preview scrolls sideways.
- **The sessions of the preview are invented** and are part of the program (`PreviewSessions.cpp`), so that every part shows: one asks something, one works through a list of tasks with three quiet branches, one has seven branches, four of them with a problem, and one failed. They differ in project and machine, and agree in account and agent. The pill of the account shows, as if the collector had several. The pills have the looks that you chose for the agent. Nothing in the preview can be clicked, and its times stand still.
- **It needs no collector.** The delegate takes the time, whether it is live, the looks of the pills and the colors of the groups from a `SessionContext`. `CollectorData` is one for the real lists, and the preview has its own.

#### The choices

| Part | Choices |
|---|---|
| Status | a label, a colored circle, or a circle and a label |
| Title | beside the status, or on a line of its own |
| Project, account, agent, machine | for each: with its name, as an icon, or hidden |
| Place of the pills | at the right, or at the left |
| Place of the project | with the other pills, also as a picture at the left, or after the title |
| Progress | on a line of its own, the bar and the numbers in the first line, only the count beside the title, or hidden |
| Without text (the progress) | on or off, off at first |
| Wide progress bars | on or off, off at first |
| Branches | all, up to 1, 2, 3 or 5, or hidden |
| Pull requests | with their checks, with checks unless all passed, only with a problem, summed up in one line, or hidden |
| Context size | always, only from 80%, or hidden |
| Summary, last activity, and working time | shown or hidden, for each |
| Same height for all sessions | on or off, off at first |

How the rows are colored and how far apart they are is [one setting for all lists](#the-rows-of-all-lists), and no part of a layout.

- **Fewer choices than before** (December 2026): there were 22, in three tabs, and some had an effect only with others. What nobody used, or what differed little from another one, is gone, and those that belong together are one. So every choice has an effect, and none is disabled. The exceptions are **Without text** and **Wide progress bars**, which are disabled while nothing has a bar.
- **Without text** the progress is only the bar, the count or the percentage, and the time left, on a line of its own as well as in the first line. The step, for how long it goes on, the age of a report and what the time left waits for are in the tooltip. The summary shows again, as the step no longer says what the session does. A report that has only text shows nothing here.
- **The bar and numbers in the first line** are in a column at its right in a wide list, before the pills or the numbers there. The text has a line of its own under the title. Without it a session needs no second line. The bars and the numbers of all rows start at one place. So does each of the numbers: the percentage, the count and the time left have a place of their own, which stays empty in a row that lacks one. The bars get shorter for that, but nothing else does: where a title or a pill would lose room, the numbers of a row follow each other. On a line without the text they have such places too, where it is wide enough. A narrow list has no room for that, and shows all of it on a line under the title. So does a wider one that has the title beside the status, until the title keeps enough room: from 600 to 1060 pixels, by the pills and the numbers that the layout shows.
  - **The titles go before the bars.** The bars of the column get shorter, all alike, until no title beside one is cut, from 100 pixels down to 56. A session whose title has no room beside the shortest bar has a small ring in its place, right before the numbers, and the other bars do not count that title. A title that has no room beside the ring either is cut, and its tooltip has all of it. What stands after a title counts as part of it. *Why:* the progress of such a session was on a line under the title before, so that a title that changed made the row higher or lower, and the list jumped. A session with nothing in the column has its room for the title.
  - **A session that stopped before its list was done** has a gray bar with its count in the column, in place of the "2/4" beside its title.
  - **Beside a gray bar** is [the time left of the checks](protocol.md#progress) of an open pull request, a tag or a branch without a pull request, ">28 min", while they run: "<1 min" in the last minute, and "+5 min" when they are late by so much. Work in the background goes on with the list, so there it can be the range of [earlier lists](protocol.md#when-a-list-of-tasks-may-end) too. *Why:* a session that follows CI in the background does not work on its list, but the checks still say how long it takes at least.
- **Wide progress bars** are all as wide as each other in a list, as bars that differ from row to row could not be compared. In the column they are up to 200 pixels, leave half of the room above 100 to the titles, and get shorter for a long title as the usual ones do. On a line, with the text, each takes half of it, since one long step would otherwise make all of them short. On a line without it they use what the widest numbers of the list leave. No bar is wider than 400 pixels, as a longer one crosses a wide list like a rule, and its numbers end up far from the title. A row with wider numbers makes all of them shorter, and they do not grow back while the list is open. A session that begins later then does not move them each time.
- **With the title on a line of its own,** the first line always has something of the status at its left. Of a circle and a label, the circle is before the title and the label is above it. A label alone or a circle alone is above the title. A panel too narrow for a label has only the circle, also above. *Why:* there was a third place, on a line of its own after the status. With a label or a circle alone, it left the first line empty but for the pills at the right.
- **With a limit on the branches,** those with a problem come first, then the usual order. In a line with several pull requests, too, also before [what runs](#a-sessions-line). [Branches that share a line](#a-sessions-line) count as one for the limit. The last line ends with "+5 more", which counts every branch, with their names in the tooltip. When some of those have a problem it is red and says "+7 more, 1 with a problem", and the tooltip says which. Where room is short, only "+7 more" or "+7" is left, still in red.
- **A problem** is an open pull request with a conflict, a request for changes or a failed check, or a failed check of a tag or of a branch with no pull request. The default branch does not count, as for the badge "checks failing".
- **Only with a problem:** the other pull requests and tags have no chip. The repositories that the session works in keep their lines. The checks show unless all passed.
- **Checks unless all passed** shows those that run or failed.
- **The summary in one line** is for a session with many pull requests: one bar with `85%` and the time left, then `4 open`, `2 in conflict`, `1 failing`, and `2 merged`. The bar is always first, so that the bars of all rows are at one place, under those of the progress. It is a line of its own above the branches, also when those are hidden, and the branches show nothing of their pull requests. A state that only one pull request has shows its number, which opens it. The tooltip of each count names its pull requests.
  - **The bar and the percentage** are of the checks of all open pull requests together, and of tags and branches whose checks run or failed. Every check counts the same, so a pull request with many checks weighs more. The percentage is of the checks that are done, passed or failed, and is 100 only when all are. Red in the bar tells of the failed ones.
  - **Where room is short,** the merged and closed ones go first, then what the open ones wait for, problems last. The bar stays.
  - **The phone apps** have it too, but [leave out other parts first](mobile.md#a-sessions-row), as their rows are narrower.
- **A pill is left out when the list is grouped by it,** at any level, as the heading says it already. It does not go by the sessions: a pill shows also when all of them have the same one.
- **The account's pill also goes by the accounts that the collector has:** it shows only when there are several. So it shows while a single one of them is at work. Accounts with one name count as one, and so do all those without a name.
- **Pills at the left** follow the status, or the title when that is beside the status. The numbers stay at the right.
- **With the title on a line of its own,** pills at the left start at one place in all rows. It is the width of the widest usual label of a status, so that it is known before a session has it. A wider one moves the place for all rows, and it does not move back while the list is open. It is never past half of the row. A narrow panel has this common start too.
- **As an icon,** a pill has no name. Its tooltip has it.
- **The project beside the title** (December 2026) is for lists whose pills are at the right: the title and its project were too far apart to read together, and all pills at the left were too much there. Both ways stay as choices, and every built-in layout has the project with the other pills. A list that is grouped by project has neither.
  - **The picture** is [the one of its notifications](#what-a-notification-looks-like) without the badge: the icon chosen for its pill, or its initials on a color. It is a square before the status, at one place in all rows, as a label of a status has another width in each. It is as high as the first line, or the first two where the title is on its own line, so that no row is higher for it. In a narrow panel the lines below it begin under it, in all rows, as they need the width more; in a wide one all lines stay to the right of it. A session without a project leaves its place empty. The pill stays, and can be hidden: then the picture is alone, with the name in its tooltip.
  - **After the title** the project has no pill. Its icon and its name, or the icon alone, are right after the title and before the badge "New", without an outline, so that the title still stands out. A name that needs more than 160 pixels is cut.
- **Only the count** is the "4/6" beside the title that a session with an unfinished list has anyway, or "~60%". The summary then shows, unless it is hidden too.
- **Same height for all sessions** makes every session as high as the highest one of its list, or of its column. The lines start at the top, so a title stays where it is when a line comes or goes. The lines of branches do not count for that height, as a session can have any number of them: one with more than fit is higher than the others. Nor does the line of a question: few sessions ask at a time, and one of them would leave an empty line in all others. The phone apps do not have this choice, as they measure only the rows that are on the screen.
- **A hidden column takes no room.** With "only from 80%" the context has a column only while a session of the list is that full.
- **A narrow panel** has the line of the pills and the numbers only when it has something to show there. Otherwise the category, and a context that is nearly full, stand beside the title.

#### The rows of all lists

**File > Settings… > Appearance** has a part for every list of the program. [The layouts](#session-layouts) and the pills have windows of their own, under **View**. These are about my taste and my screen, not about what a list is for:

| Setting | Choices | At first |
|---|---|---|
| Highlight the last active session | off, for 15 seconds, or always | for 15 seconds |
| Space between sessions | small, medium, or large | small |
| Shade every other session | on or off | on |
| Color sessions that need you | on or off | on |
| Animate sessions at work | on or off | on |

[The colors of the rows](#the-colors-of-the-rows) says what the highlight, the shade, the bar and the amber background do. The animation is [what is at work](#a-line-of-activity-notifications-and-hours) in the lists and in the details, and is in `ui/config.json` as `animatesWork`. An exported dashboard has none of these.

#### The built-in layouts

- **None has the working time.** That is in the [details window](#session-details).
- **Full** has every other part. The status is a circle and a label: the title has a line of its own, after the circle, and the label is above it, with the pills at the left. The pills show unless the list is grouped by them, and the account's when there are also several. A new layout begins with the same choices.
- **The other three** have the title beside the status and the pills at the right, so that the title takes no line of its own.
- **Compact** has the most in the fewest lines. The status is a circle alone. The progress is a count beside the title, and the context a percentage. The pills are those of Full. There is no summary of the session, and no line for a branch. The pull requests are summed up in one line, so a session with nine branches takes two lines.
- **Calm** is a dot, the status in words and the title, the last activity at the right, and one dim line with the summary. The status is in words. The branches and pull requests are hidden. The context shows from 80%.
- **Pull requests** is for following branches and checks: at most five branches, those with a problem first, with all their pull requests and checks. There are no pills but the project, no progress, summary or context.

#### The file

The layouts are in `ui/layouts.json`, one file for the program. Choices are saved as texts, so that they can get more values. A value or a key that a version does not know shows as in Full, or as the rows are at first, and is written back. A file that cannot be read, or that a newer version made in a way this one could damage, is left alone, and every list then looks as in Full.

The choices that earlier versions saved are [converted](#settings-of-earlier-versions).

```jsonc
{
  "version": 1, "default": "…", // the ID of a layout; built in are "full", "compact", "calm" and "pull_requests"
  "rows": { // of all lists
    "highlight": "fades", // or "stays", "off"
    "spacing": "tight", // or "medium", "wide"
    "stripes": true,
    "edges": true }, // the colored bar at the left, and the amber background
  "layouts": [ // with the built-in ones only when they were changed
    { "id": "…", "name": "Mine", "choices": {
        "status": "symbol_and_label", // or "label", "symbol"
        "title": "beside", // or "below"
        "project": "name", "account": "name", "agent": "icon", "machine": "hidden", // each: one of these
        "pills": "right", // or "left"
        "project_place": "pills", // or "picture" (and the pill), "after_title" (and no pill)
        "progress": "line", // or "numbers" (the bar and numbers in the first line), "count", "hidden"
        "progress_without_text": false,
        "wide_bars": false,
        "branches": "up_to_3", // or "all", "up_to_1", "up_to_2", "up_to_5", "hidden"
        "pulls": "all", // with their checks; or "checks_unless_passed", "problems", "summary", "hidden"
        "context": "pie", // or "from_80", "hidden"
        "summary": false, "last_activity": true, "working_time": false,
        "equal_heights": false } }
  ]
}
```

- **A built-in layout that was not changed** is not in the file, so a new version can improve it. One that was changed stays as it is.
- **Names are unique.** A layout of mine that is named like a built-in one, as a "Calm" that a file brings, becomes "Calm 2" when it is read or imported. Its ID stays, so the lists keep it. An imported layout that has the name and the choices of a built-in one is that one.
- **An exported dashboard** has the layouts that its lists use, under `layouts`. A list that follows the default names it there, so that it looks the same on the other computer. An import adds the layouts that are missing, and uses the one that is there when it has the same choices, and the same ID or name. When only the ID is the same, both stay.
- **A built-in layout in an export** has `"built_in": true`, and `"changed": true` when it was changed. Where neither computer changed it, the import uses the one that is there, whatever the versions choose. Otherwise a difference brings it as a copy, such as "Full 2".

### A line of Activity, Notifications and Hours

Activity tells what the sessions asked, finished and brought about. *Why:* it had a line for every change of state, and "Background" and "Waiting" hid the lines that say something.

- **It has** what the [timeline](#the-timeline) has, without starts, ends and compactions, and "Finished after 2 min": how long the session worked, without the time that it was possibly stuck. The time is missing while the start of that work is on a page that is not loaded yet.
- **The same again is one line** when nothing else of the session is in between, on each day: "Finished 5 times", and all the steps that it finished.
- **A question** is in a badge with the question under it, and once it is over says how long it waited, without the badge. Only what asks for me is in one: a question, an error, possibly stuck, and among the notifications a failed check and a pull request that is blocked or ready to merge.
- **The collector sends every change**, and [the details](protocol.md#the-details-of-a-timeline) on request, and the UI folds them. A filter can leave the end of a wait or of work out, so an entry ends one only when it says itself what was before it. An older collector sends no details: then the changes of state that need me are told instead, and no steps, pull requests and tags.
- **The project** is [its pill](pills.md), in a column at the right. The machine and the account are in the title's tooltip, and have a column when the panel's settings say so (**Show the machine**, **Show the account**; the digest behind Hours has no account). Each column is as wide as its widest pill.
- **The time of a notification** is how long ago it came, "now", "40 min" or "3 h", for 6 hours, and then the time of day: later, several in a row would say the same. Its tooltip has the date and the time. Activity has the time of day.
- **One line high at every width**, and one more for a summary, the steps, a question or the reason of a notice. A narrow panel leaves out the last column first and the project last, then how long the turn took, and then cuts the title.

- **What is at work fades down and up.** While a session works, the color of its state's dot fades to pale and back, and so does the dot of the step it works on, in the list of steps in its details. The bar of its progress has a light band that glides along it, in the list and in its details. So has a bar of checks or of their jobs while one of them runs, whatever the session does: not while they only wait in a queue, nor when the last poll was over 10 minutes ago. Down and up takes 2.4 s and the band 1.8 s. Both begin together and then rest for 5 s, in which nothing is painted (`kRest` in `src/ui/rows/BusyMotion.cpp`). All dots and bars of all windows do it at the same time, so that several are as calm as one; the icon before the bar stays still, since a second dot under the state's was confusing. A bar whose numbers may be out of date does not move, nor do the bars of the context and of the usage, which show an amount and no work. Nothing turns: a turning ring distracted. The dot of a session that may be stuck, or that nothing was heard of for long, does not fade, and neither does any while the collector does not answer. Where the system is set to less motion, or **Animate sessions at work** is off in [the settings](#the-rows-of-all-lists), the dots keep their full color and the bars stay still. A step paints only the dots and bars that are in sight, 10 times a second, or 17 times where a bar moves. It takes them from the last painting of the row: to arrange a row again costs many times more than its dot. A window that nobody sees paints nothing.

### The colors of the rows

All but the edge are backgrounds, faint enough for the text and the badges on them:

- **The last active session of each group** has a pale cyan background, unless [the settings](#the-rows-of-all-lists) leave it out. It shows only in a list that is not sorted by last activity, where it would always be the first, and in groups of two or more. The tooltip of its age says what the color means. It fades within 2 s once the session's last event is 15 s old, and comes back with the next one. Where the system is set to less motion, it goes at once. The settings can keep it. The preview of a layout shows it whenever the lists do, and there it does not fade.
- **Stripes** shade every other session, unless [the settings](#the-rows-of-all-lists) leave them out. They start again in each group. The highlight goes before them.
- **A session that needs input** has a pale amber background, which goes before the highlight and the stripes. With the pale badge and the bar alone it was missed at a quick glance. A guess has none, nor has a session that is [out of my way](#setting-a-session-aside). It goes with the edge in the settings.
- **The count of a group,** "1 needs input", is a solid badge in the color of the status, so that several groups that need me are seen at once, also when they are closed. It is pale while all that it counts are guesses. In **Hours** it is always pale, as that tells of the past.
- **The edge of a session** is a colored bar at its left: red for an error and for [a blocked pull request](#a-sessions-line), amber for one that needs input, and paler for a guess. [The settings](#the-rows-of-all-lists) can leave it out in all lists, as the badges say the same. The bar of a group is its own color, and stays.
- **Group rows** have no color at first. A list can give all of them one, or another one to each. A category, a status and a state then have their own color. The other groups get the one of twelve that the fewest have, and keep it.
- **A group's own color** is in its menu, under **Group Color**. It goes before what the list says, and shows in every list of this computer. Both kinds are in `ui/config.json`, not in the dashboard and not on the collector, so an exported dashboard has none of them.

### The details in a panel

A panel **Session details** shows [the details](#session-details) of the session that is selected in a session list of the same dashboard. One click there is enough, and the arrow keys do it too.

- **Which list:** a panel goes by all session lists of the dashboard, and shows the session that was selected last. A click on a session that is selected already counts too. **Edit Panel…** can choose one list in place of **All session lists**. Lists without a title are numbered in the order of the layout: "Sessions (1)". The choice is the ID of the list's panel, in the settings of the details panel. A copy or an import of the dashboard links the copies.
- **Nothing selected, nothing shown:** when a list has no session selected any more, the panel goes back to the list where one was selected before that. When no list has one, it is empty. A selection ends with a click on the empty part of the list or on a group, and when the session leaves the list. While several are selected in a list, the one that was selected before them counts.
- **The timeline:** **Edit Panel…** can leave it out with **Show the timeline**, and keep it under the other sections with **Timeline at the right when there is room**. Both are on at first, and hold for this panel alone: the details window always has the timeline.
- **Pinned, it keeps its session,** whatever is selected in the lists. The pin is a button in its header, which stays pressed, and **Pin This Session** in the panel's menu. It holds also when the session leaves the list, and after a restart (`pinned` in the panel's settings). Unpinning shows the session that is selected then. It ends by itself only when the collector does not have the session any more. Each panel has a pin of its own, so a second one can follow the selection beside it. An exported dashboard leaves the pin out, as another collector does not know the session.
- **A bar at the top of a pinned panel** says **Pinned to this session**, in the highlight color, with **Unpin** at its end. So it shows also where the title bar is hidden, and a panel that does not follow the selection does not look broken.
- **A session dropped on the panel is pinned there,** in place of the one that was. While one is over it, the panel says so. Several at once are not taken.
- **The other button in its header** opens the same details in a window.
- **A session has been seen** ([collector.md](collector.md#seen-and-unseen)) once the panel showed it for a second after I selected it: the collector is told as when its window opens, and its notices are handled too (`SelectionSeen`). Sessions that the arrow keys pass by within the second are not. Neither is one that was selected before the panel was in sight, one that is selected because the rows changed, or one with news while it stays there, as an open panel does not say that somebody looks. A click on the session that is selected already counts.
- **When the chosen list is removed,** the panel goes by all the others. Undo brings the choice back.

### A click on a notification

It selects the session in a session list, and brings that list to the front. It looks in the dashboard in front first, then in the dashboards in windows of their own. It never goes to another tab, so the main window keeps the dashboard that it shows. In a dashboard it goes before the others to a list that is in sight, opens the tab that the list is in, and opens the session's group when it is closed. [A panel that goes by the list](#the-details-in-a-panel) shows its details. When none of these lists lets the session in, its details window opens, also when a list in another tab has it. A double click on a line of the panels Activity and Notifications does the same. A click that starts the program waits up to 5 s for the sessions first.

### Session details

A double click on a session opens its **details window**: the timeline, the list of tasks, the summary, repositories, pull requests and checks, tokens, and working time. There is one window per session; opening it again brings it to the front. No dashboard changes.

- **The header** has the title, the status with its reason, the state and since when, the category, the project, machine and account as pills, and the commands: open it, set its category, set its [level of attention, its note and its switches](#setting-a-session-aside), [set it aside](#setting-a-session-aside), archive it. The level and the switches show in words in a line of their own, and the whole note is among the facts at the end.
- **News that I have not seen** is at the end of the line with the state, and in the last line of the facts: "New since you last looked (news from 14:02)". Opening the details marks the session as seen, so it goes a moment later, and nothing else moves. News that comes while they are open stays there until I open the session again, as an open window does not say that somebody looks.
- **Under it** are cards on the left, and the timeline on the right. A section with nothing to say is left out. In a narrow window or panel the timeline is the last section, and all of it scrolls together, as in the phone apps: the timeline matters less than what is above it. Beside the cards it scrolls by itself. Either way its next page is loaded when its end is near.
- **The repositories** have a heading each, `shop · fix-login`, with the checks of the branch. Under it, each pull request has a line with its number, its title, how it goes, and its state in words. So has each tag. One that the session has unpushed commits for says "unpushed commits" before its checks, which are of an older commit then. The list says it only in the tooltip, since work that goes on has such commits most of the time. What runs is first, as [in the list](#a-sessions-line). Of the pull requests that are not open, the newest five of each repository show, and a button brings the others: "Show 12 Older Pull Requests".
- **The summary** has [its lines and bullets](protocol.md#a-summary) as they were written.
- **The timeline** is newest first, by day and by turn ([below](#the-timeline)).
- **The progress** is all that the session [reported last](protocol.md#progress): the percentage and the time left in large numbers, a bar, the count in the heading, what the time left waits for ("The time left starts after !123 merges."), the goal, what it works on, what comes next and its checklist, with how old it is, whether it was asked something else since, when the next report is due, and when the reports end. Once I asked something else, a report of 100% is [dropped](protocol.md#progress) at once, and any other after three of its intervals, or after an hour without one. A count that differs from that of the tasks is not in the heading but in the note below, "It counted 5 of 5 done", as two counts with no word of what they count look like a mistake.
- **The tasks** are those that the agent lists itself, as they stand: a tick for each that is done, a dot in the color of "working" for the step in progress, which [fades down and up](#a-sessions-line) while the session works, with how long it goes on, a red cross for one that failed, and a ring for what is still to do. Above them is the bar that the lists show for them, gray for a session that stopped before its list was done, unless a report has its own bar in the section above. The phone apps have it too. Under them is how long ago the agent last changed the list, "Updated 3 h ago", with the moment in the tooltip. When the agent [sent the same list again](protocol.md#how-old-a-list-of-tasks-is) since, it reads "Updated 3 h ago, confirmed 20 min ago", so that a long step does not look like a list that nobody keeps. The second part is left out when both ages read the same. A list that [may be out of date](protocol.md#how-old-a-list-of-tasks-is) is grayed, ticks and dots too, and the line under it says why: "Out of date? It was not updated after the context was compacted at 14:02. Updated 3 h ago." The heading has the word too: "Tasks: 5 of 10 done, out of date?". It stays so for a session that ended.
- **The subagents** are those that run, and for 5 minutes those that ended, grayed. Each stands under the one that started it, with its task, its type, its effort and how long it worked. One that waits for an answer has an amber dot. Without [the mod](watcher.md#the-mod) the type takes the place of the task, and all stand on one level. The phone apps have the same rules (`src/ui/data/Subagents.h`, `tests/cases/subagents.json`).
- **The cache** is a line under the tokens, while no turn runs: until when it is warm, or since when it is cold and how many tokens the next prompt writes again. It needs the mod, and is in the tooltip of the context size too. There is no notification: a warm cache is no reason to send a prompt.
- **The effort** stands after the model, among the facts and in the tooltip of the context size.
- **Cannot be read** names what the agent writes in another way than the watcher knows ([watcher.md](watcher.md#when-a-format-changes)), such as "the task list". What is missing then is explained, and not just gone.

For a guessed wait it says what the guess is made from: "PreToolUse run_command at 14:02, and nothing after it for 20 s". The names are the agent's own, and only shown. **Not reported** lists what the agent's [capabilities](protocol.md#capabilities) lack. Neither is there for an agent that never said them, which counts as reporting everything.

#### The timeline

The timeline is one list, the newest first, of what happened. It leaves out what tells nothing. *Why:* first it repeated three states without end, and then it had a row for each turn that opened into them, so what mattered was a click away.

- **It has** what the session asked me, why a turn failed, that it was possibly stuck, the steps it finished, its summaries, its pull requests and tags, that the context was compacted, the notices that say something new, and each start, resume and end.
- **It leaves out** that the session worked, went on in the background, finished or was idle: the strip of the day shows that. So are a notice of what the session says itself, and every summary but the newest one of a turn. That it needs me, or failed, is there only where no question or reason says so.
- **A question says how long it waited** for me, at the right, once that is over. One that is followed by another waited until that one.
- **Steps that follow one another** are one line, unless midnight or my last look is between them.
- **A turn** goes from a prompt of mine until the session rests, or until my next prompt. It has no row; the heading of the day counts the turns, and how often they waited for me.
- **Each day has a strip** under its heading: when the session worked, waited for me and was idle, from its first work of the day to its last. A rest of 5 minutes or more is cut out, and only its length stands there, or a gap where there is no room for that. The colors are explained above the newest day.
- **You last looked here** is a line between what is new and what I have seen: all above it came after [my look before this one](protocol.md#since-i-last-looked), or after my last prompt. It is there only when there is something on both sides. It stays until the details are closed, and says no time, as the app knows how far the session had come then, not when I looked.
- **The oldest day** that is loaded says nothing of how many turns it had while more of it can be loaded.

The phones have the same timeline ([mobile.md](mobile.md#a-session)), and the rules of all three are shared cases (`tests/cases/timeline.json`).

When the current collector does not know the session, as with a notification from before a switch, the window says so and names the collector. It does not ask the others; another collector can be chosen by hand.

### Notifications

**Only the UI shows notifications,** while it runs, with or without its window, as the desktop apps of the agents do. The watcher and the collector show none, so a machine that runs all three never shows one twice, and a computer without the watcher has them too. Closing the window keeps the program in the tray, and it can start there [at sign-in](#hiding-to-the-tray). The code is in `src/notices`.

It follows the live stream of one collector ([which one](#the-main-collector)) and shows its notices natively ([platforms.md](platforms.md#notifications)). A click [goes to the session](#a-click-on-a-notification).

- **Open in Claude** goes to the session in its agent's own app, without a stop at High Raven. It opens [what the button in the details opens](#opening-a-session-in-its-own-app), the [custom link](#another-program-for-an-accounts-links) of an account too. A notification is large enough, so the action takes no room of its own where the system has a place for it: on macOS it shows while the pointer is on the notification, and on Windows it is in the menu of a right click. On Linux the desktop decides how it shows.
  - It is there when the UI knows the session and a link that opens on this computer, at the moment when the notification shows.
  - It counts as opening the session, so the notification goes, on the other devices too. Not on Windows, which opens the link itself and does not tell the UI: there it goes once its matter is settled.
- It shows what it receives and decides nothing, except to skip a wait it has already shown, and a notice that is over 10 minutes old: after a sleep the collector tells of the last hour, and by then most waits are over.
- **Only the computer in use shows it.** When a notice says so, the UI asks the collector first, and says how long ago this computer was used ([how it is decided](collector.md#the-computer-in-use)). That takes about 1.5 s. Without an answer within 5 s, or with an error, it shows the notice: better twice than never. With `"computers": "all"` in the collector's `notify`, every computer shows it at once.
- **Only when I use this computer**, in its settings, is on at first. Off, this computer shows every notice at once, also while another computer is in use. It sends no claim and does not tell the collector that it showed it, so the choice among the others stays as it was. It is for one computer, while `"computers": "all"` is for all of them.
- A computer that would not show a notice does not ask for it, so another one can: its notifications are off, here or in the system's settings, or they are only for the sessions of other machines.
- A wait that another computer got counts as shown here too, so it does not show after a move. When a collector tells again of a wait that was shown, the UI tells it so, and the other computers stay quiet.
- A notice that is not decided yet when the UI ends is asked for again after the restart.
- **How long ago a computer was used** comes from the system ([platforms.md](platforms.md#the-last-input)), only at that moment. On Linux it cannot be told, so a Linux desktop always shows the notice too.
- **Sounds**, in its settings, has a choice for each of three groups: questions, failed turns and stuck sessions, and everything else. Each has none, the usual sound of the system, or one of a few others. At first the first two have the usual one, and the rest none. **Try** shows an example with the sound, so that the system's own settings count too.
  - The choice is for one computer; the phones have the settings of their system.
  - The other sounds are those that the system has a name for (`SystemSounds.h`), such as the alert sounds of macOS. The app brings none of its own. A name from another system is the usual sound.
- **Only of sessions on** limits them to some machines, by their names, and **Show notifications**, in the settings and in the menu of the icon, turns all of them off. Notifications that are turned on again start from then on.
- **It listens to every paired collector, and shows what the followed one says.** So after a move nothing has to be connected first. What the next one said in the 2 minutes before the move is shown then, unless it was shown already.
- **It says once that the main collector is away,** when another one has been on offer for a minute. A restart, or a network that comes back after a sleep, takes less. A click brings the window, which asks. It goes when the main one is back, or the user has agreed to the other one. This notice is the UI's own (`main_away`), and no collector sends it.
- **A notification goes once its matter is settled:** the question was answered (a [report](collector.md#notifications) is no answer), the error or the stuck spell is over, the session was [set aside](#setting-a-session-aside), the pull request can go on or is merged, or the session is archived or gone. One that only tells of something that happened, such as `pr_merged`, `tag_passed` or `turn_finished`, stays. It is the rule of [the phones](mobile.md#notifications) (`ShownNotice::isSettled`).
  - **The sessions of the windows say so,** since the notices' streams do not. So it takes about a second, and only the collector that told of a notice can settle it: while the windows show another one, or it does not answer, its notifications stay.
  - **A notice can come before its session does,** as each has a stream of its own. What the windows know of the session is then too old to settle anything, so the notification stays until their own stream has told of that notice too. The collector sends the sessions that changed before the notices (`CollectorData::upToNotice()`).
  - **A second question of a session** takes the place of its first one. Other kinds stay beside each other.
  - **Failed checks that no status told of,** such as those of a tag, stay until the session is archived: no status says when they pass.
  - **After a restart too:** `ui/notices.json` keeps which ones may still show. Not on Linux, whose notifications have numbers that only count while the program runs.
- **It also goes once I acted on it at another device,** and a click, a close or an opened session here [does the same there](collector.md#handled-on-one-device). An open window is none of these.
- The streams go over the same connections as the rest, with the paired key and the UI's token, and the same `CollectorWatch` says which one is followed. A collector that is paired, removed or put in another order counts at once, with no restart.
- `ui/notices.json` keeps the switches and the sounds, the last 1,000 waits shown, the notifications that may still show, and the last notice of each collector, by its fingerprint. So a restart repeats nothing, and loses nothing of the last 10 minutes. Without it, what the watcher kept up to version 0.3, when it showed the notifications, is taken over once.
- **A test copy shows none,** and registers nothing with the system.
- Notices go through a short queue to one thread, so a slow system call never holds the stream.

The first version shows simple notifications, in one fixed look for each system. Later they become very customizable ([M11](milestones.md#m11-custom-notifications)). Two things keep that open, and nothing more is built for it now:

- a notice stays data (kind, session, reason, project, question, times) until the code that shows it, and is never passed around as finished text;
- each system's native code sits behind one small interface.

#### What a notification looks like

The same on every computer and on the phones: three lines and a small picture (`noticeLines()`, `NoticePicture`):

> **shop**<br>
> **Fix the tray icon**<br>
> Should I merge it?

- **The project comes first,** without its owner, as it is what I look for. Then the session's title. The computer is left out.
- **The picture is the project's too:** [the icon chosen for its pill](pills.md), or else its initials on a color. That color is made of the project's full name, so it is always the same, on every device. Twelve colors are few, so two projects can have the same one.
- **The status is a badge** at a corner of the picture, 39% as wide as the project's icon. At 52%, as it was until December 2026, it hid too much of the icon. A question goes without "Needs input", and an approval, whose badge is a padlock, without "Needs approval", as the badge says it. Everything else begins with its status in words: "CI failed: #8: a check failed", "Turn finished", "May need input". So does a question when there is no picture.
- **Without a project,** as when the main collector is away, the title is the status and the session's title: "Needs input: Fix the tray icon". The picture is the status alone.
- **The three languages have the same rules,** and the [shared cases](../tests/cases/README.md) `notice.json` check the lines, the initials and the colors. Each draws the picture itself, with the same measures.

Where the systems differ:

| | Picture | Lines |
|---|---|---|
| **macOS** | at the right | A title, a subtitle and a text. The notifications of one session are one stack, where the system groups them |
| **Windows** | at the left | three texts |
| **Linux** | where the desktop puts it | The session's title is the first line of the body |
| **iOS** | at the right, and large when opened | as on macOS |
| **Android** | at the right | The session's title is bold in the text. Until the notification is opened, both share one line: "**Fix the tray icon** · Should I merge it?" |
| **[ntfy](collector.md#ntfy)** | none | The status in words, and never the question |

*Why no pills on Windows:* it had [a row of them](platforms.md#windows) below the text until December 2026, which would now say the status and the project twice.

### Opening a session in its own app

Built in the desktop UI. On phones it comes with [M12](milestones.md#m12-phone-and-tablet-apps).

**Open in Claude**, in the details and in the menu of a session's row, opens the running session in the agent's own app or web page. There its question can be answered, so High Raven itself still only watches. The button names the agent, and the account when there is more than one, since the page is expected to open only for the account that owns the session ([to be checked](mobile.md#steps)).

- **It shows only while the session has an address.** For Claude that is while [Remote Control](claude-code.md#remote-control) is on, and on the session's own computer also without it when the session runs in Claude's desktop app. Without one there is no button, and the details say why.
- **The address comes from the watcher,** as a neutral field of the event, `open`: the hook passes on the IDs that it sees, and Claude's adapter makes the addresses. Claude's [Desktop sessions](claude-code.md#remote-control) give their hooks no ID of Remote Control, so the watcher takes it from the last `bridge-session` line of the transcript, which it reads for the tokens at the end of a turn, and here also at a question. That line is not documented: when it is missing or looks different, there is no address. Every event says it, and an empty one says that there is none any more, so a button does not outlive the connection. An ended session keeps only its local link.
- **There are three kinds** ([protocol.md](protocol.md#links)): the page, for any computer or phone; a link to the agent's app, for any computer that has it; and a link that works only on the session's own computer. For Claude the first two need Remote Control. The third is there for every session of Claude's desktop app, also an ended one, which the app still has.
- **The desktop UI takes the best one:** the local link on the session's own computer, else the app's link, else the page. A link to the app is used only when the system knows a program for it. Beside it, **Open in the Browser** opens the page, for when the app is signed in to another account.
- **A middle click on a row** of any list opens the app too, but never the page in its place: it does nothing when the session has no link to an app, or this computer has no program for it. **With Shift** it always opens the page in the browser, when there is one. So a middle click does nothing for an agent without such an app. **Option-click** (Alt+click on Windows and Linux) does the same, for a touchpad with no middle button. Not Command-click or Ctrl+click, which add a row to the selection.
- **Only known forms are opened,** and only on a click. They come from other computers, and an app's link can do more than show a session. So the page is `https`, and an app's link must look exactly like one of those in `OpenLinks.cpp`.
- **Never Claude's `resume` link:** it takes a session away from the terminal that [still has it open](claude-code.md#links-to-a-session-in-the-desktop-app). For a terminal session without Remote Control there is [its terminal](#showing-the-terminal).
- The app's links are not documented by Anthropic. When one stops working, the page still does.

### Another program for an account's links

An agent's app is signed in to one account. A program such as [AI Account Switch](https://github.com/rrgmc/ai-account-switch) runs a copy of the app for each account, and passes a link on to the right one. High Raven knows no such program: **Settings > Opening Sessions** has an address for each account (`ui/AppLinksPage.h`), which is opened in place of the link to the app.

| Placeholder | Becomes | Example |
|---|---|---|
| `{link}` | the link as it is | `ai-account-switch://open/work/{link}` |
| `{link_encoded}` | the link as a part of a query | `program://open?url={link_encoded}` |

- **It counts wherever a link to the app is opened:** the button, the menus, the middle click and the key for the next session. Pages in the browser stay as they are.
- **The link itself stays within reach.** For an account with an address the menus have two items, **Open in Claude with the Custom Link** and **Open in Claude**, for the link itself. The button, which then says so too, takes the custom one, and its arrow has the other. There is only one item when the computer has a program for only one of them.
- **A middle click and the key** take the custom one. Without the check at **A middle click opens the custom link**, on the same page of the settings, they take the link itself (`middleClickCustomLink`).
- **It goes by [the account's ID](watcher.md#accounts),** which is the same on every computer for a Claude account. So one address serves the sessions of all computers, and accounts without a name can have one. The config folder would not do: a session of the desktop app can have another account than its folder.
- **Without an address, or without a program for it,** the link itself is opened, as before. On Linux High Raven does not know which programs there are, so there it opens only the page.
- **Each computer has its own addresses,** in `ui/config.json` as `linkTemplates`. They are never sent and never come from the collector: which programs there are differs, and an address from elsewhere could start any of them.
- **The link is checked first,** as [above](#opening-a-session-in-its-own-app), so what another computer sends can only fill the placeholder. An address has to begin with the name of a program's links and have a placeholder, or OK refuses it.

### The page in a tab

**Open in the Built-in Browser**, in the same menus, shows the session's page in a tab of the main window, with Qt WebEngine (`src/web`). It is there whenever the session has a page, on Windows and macOS.

- **The tabs come after the dashboards',** behind a thin line, as the temporary tabs of Mirante Pages do. They can be dragged among themselves. Each has the title and the icon of its page.
- **A session has one tab.** Opening it again goes to that tab, also from a details window or a detached dashboard: then the main window comes to the front.
- **Close Tab** and a middle click close a page without a question. The next page is shown, or the one before it, or the dashboard that was shown last.
- **They are not kept.** The next start has the dashboards only.
- **Only one page stays loaded,** as each can hold a few hundred MB, and to browse is not what High Raven is for. With more, the one not looked at for longest is unloaded: its tab stays, and it loads again, where it was, when the user goes to it. There is no limit on the tabs.
- **It is unloaded when no page was looked at for a minute:** a dashboard is shown, or the window is minimized or hidden. It loads again when the user goes back to it. Text that was typed and not sent is lost with an unloaded page.
- **Settings > Opening Sessions > More options** changes both numbers. They are in `ui/config.json`, as `pagesKeptLoaded` and `unloadUnseenPagesAfter`, in minutes, where 0 is never.
- **Each account has its own web folder,** so the page is signed in to the account that owns the session, whatever the browser is signed in to. The user signs in once for each account, on each computer. The page's toolbar names the account.
- **Where they are:** `ui/web/<name>` in the app's own folder, with the cookies, the site data and the answers about the clipboard, and `cache/ui/web/<name>`, which can be deleted. The name is a hash of the agent and [the account's ID](watcher.md#accounts), as both come from other computers. Sessions without an account share one folder for each agent. The folders are readable by their owner only.
- **Signing in:** the window of a site that signs in for another opens beside it, in the same web folder. Google's sign-in pages refuse a browser that looks like Chrome and is not, so they alone are told that this is Qt WebEngine ([why](platforms.md#qt-webengine)). At Google's passkey step on macOS, the user chooses "Try another way". Google can change its check at any time. Then the code that Claude sends by email works in its place, and so does **Open in the Browser**.
- **What a page may do:** other links open in the browser. A page never starts another program. A download asks where to save it, and is marked as one from the internet, so that the system checks it before it runs. The clipboard is asked about once for each site. The camera, the microphone, the location and notifications are refused.
- **The toolbar shows the host of the page,** since the address came from another computer. So does the window of a sign-in, on a line of its own, where a long name is cut off at its start: its end says whose it is. A name with letters of other alphabets shows in its encoded form (`xn--…`), as some of them look like Latin ones.
- **High Raven reads nothing of the page.** What is typed there goes to its site, as in a browser.
- **Nothing of it runs before the first page is opened.** Closing the tab ends its page and Chromium's processes for it. About 70 MB stay in High Raven's own process until it ends, as Chromium does not give them back. Its web folder stays open too: Chromium writes the cookies of a sign-in only after that is closed, so a page opened soon after would find none.
- **There is no switch for it.** The library is linked, but before the first page that costs no memory that could be measured (macOS 27.3, Qt 6.10.3).
- **What it costs:** Qt WebEngine holds Chromium, and makes the installed app about 500 MB larger on macOS.
- **No copy-protected video.** On macOS Qt WebEngine would look for the module for it in Google Chrome's folders, and macOS would [say that High Raven was blocked](platforms.md#qt-webengine).
- **Not on Linux.** Chromium's sandbox needs a right that Ubuntu 24.04 and others give only to programs that an administrator allowed, and the archives are installed without one. There is only the browser. `HIGHRAVEN_WEB` builds it there too, untested.

The tabs and the web folders follow [Mirante Pages](https://github.com/rrgmc/mirantepages), which has a folder for each of its profiles.

### Showing the terminal

**Show the Terminal**, in the details and in the menu of a session's row, brings the terminal window of a running session to the front, with its tab. Built for Windows, with Windows Terminal and the classic console. iTerm2 and Terminal on macOS are to follow, behind the same function, `showTerminal()` (`src/platform/terminal`). How another app does it there is in [platforms.md](platforms.md#on-macos-as-tokometer-does-it).

- **It shows only on the session's own computer,** while the session runs, and when the watcher knows of a terminal by [the programs above its process](watcher.md#when-the-process-ends). Without one there is no button. An editor's own terminal, such as VS Code's, is not one: nothing leads from it to a window.
- **It is beside Open in Claude, not in its place.** A middle click still opens the agent's app first, and shows the terminal when there is no app to open, where it did nothing before. With Shift it opens the page, as ever.
- **The process stays on its computer.** An event says only [that there is a terminal](protocol.md#links). The UI starts [`highraven-collector terminal`](watcher.md#commands) with the session's ID, and that asks the watcher beside it for the process.
- **In a process of its own,** which ends right after: it has to join the session's console for a moment, and asks other programs that can hang. The UI gives it 10 s. The session does not notice.
- **Only a tab that is sure is selected** ([how it is found](platforms.md#the-terminal-of-a-process)): by its title, or as the one where the title told it before. Else the window comes to the front with the tab it has, and High Raven says that it may be the wrong one, and why.
- **It only looks, moves windows and selects tabs.** It types nothing, and does not change the terminal's title, though a mark there for a moment would find a tab also among equal titles: the session's terminal is not ours to write to.

### Data in the UI

- One live connection and one copy of the sessions serve every panel. Panels filter, group and order that copy themselves, so ten panels cost the collector the same as one.
- Activity and Notifications are loaded in pages, so their filter is applied by the collector, through the API. It is sent as one, made of the panel's, the dashboard's and the quick filters (`SessionFilter::narrowedBy()`).
- With no collector reachable, the panels keep what they last showed, marked with its time. What would change something is disabled until it answers.
- **Pause Updates**, in the toolbar and under View, is for a time without a network. The UI closes its connection, tries none, searches for no collector and asks about none, and the panels say that they are paused and since when. **Resume Updates** loads everything again, and which collectors answer is found out anew, as after a start. A pause ends with the program. No notification shows meanwhile; afterwards those of the last 10 minutes do. It is the UI's alone: the watcher goes on, and keeps the events for later.
- **Hidden panels do no work.** A panel in another tab, or on another dashboard, is brought up to date when it is shown. A session list only counts its sessions while [its tab shows the number](#the-count-on-a-tab).
- **What the user looks at stays in its place** when sessions come, go or move, and so does the selection.
- **A change shows when the collector tells it,** never before, so every window and every computer shows the same.
- **Archived sessions** are in the copy only while a panel shows them. The details window asks the collector for a session that the copy does not have.
- **Which collector** comes through `CollectorChoice` (in `src/ui/data`): `PairedChoice` gives the paired ones. With none, the panels offer **Connect to a collector…**. The button in the window has the choice, the list with its order and addresses, the machines, the tokens for GitHub and GitLab, and on the collector's own computer **Pair a machine…**. The dialogs are in `src/dialogs`, which the tray menus use too.

### The dashboards as a library

The layout, its editor, the interface of a panel and the files know nothing of sessions, so other apps can use them. They were separated here ([M28](milestones.md#m28-the-dashboard-as-a-library)), and since January 2027 they are in a repository of their own, [mirante-dashboard](https://github.com/rrgmc/mirante-dashboard), with their tests. `cmake/HighRavenDashboard.cmake` fetches a release of it, which is compiled with our Qt and options.

- **`Mirante::Look`** has the style, the general widgets and the icons of a dashboard. It needs only Qt.
- **`Mirante::Dashboard`** has the dashboards. It needs only Qt and the look.
- **Its names** are in the namespace `mirante`. Our code writes it out (`mirante::DashboardStore`), so it is always clear what comes from the library.
- **The app owns the rest:** its `main`, its windows, its data and its settings. It gives the library:
  - its panel types, in a `PanelRegistry`;
  - its `DashboardRules`, which convert what an earlier version saved, and change the IDs of other panels in a copy. High Raven's are `SessionDashboardRules`;
  - the folder of the files, and the function that makes it. So the app decides who can read it;
  - a `DashboardDisplay`, with the filter around all panels, the switches for title bars, and the key of **Maximize Panel**, which the button of a panel names;
  - the text of the command that shows a count on a tab, as only the app knows what its lists hold;
  - the commands for a dashboard. The menu of a tab offers only those that the app has connected.
- **Its [example](https://github.com/rrgmc/mirante-dashboard/tree/master/examples/dashboard)** is a small app that does all this. Start there to learn how the library is used.
- **A drag of a panel** is only accepted from the same program, as two apps with the library share its format.

### Storage

Each dashboard is a JSON file in the app's own folder, `ui/dashboards/<id>.json`: ID, name, color, order, filter and layout. Open tabs, detached dashboards, window positions (one set per monitor setup) and the current dashboard are kept apart from it, in `ui/state.json`, so an exported dashboard is only the dashboard, and the [session layouts](#session-layouts) that its lists use. Importing gives it new IDs. Panel settings that are not saved are in neither file, nor in an export. Keys that a version does not know are written back, and a file that it cannot read is left alone and mentioned in the window.

```jsonc
{
  "version": 1, "id": "…", "name": "Work", "colour": "#4a7bd0", "order": 0,
  "filter": { "account": { "include": ["office"] } }, // of all its panels; left out when empty
  "layout": {
    "type": "split", "dir": "h", "sizes": [2, 1, 1],
    "children": [
      { "type": "cell", "panel": {
          "id": "…", "type": "sessions", "title": "", "colour": "#ec4899",
          "hidesHeader": true, // only when on
          "background": "window", // or a color; left out for the usual one
          "settings": {
            "filter": { "status": { "exclude": ["ended"] }, "category": { "include": ["Work"] } },
            "dashboard_filter": false, // only in a panel that does without the dashboard's
            "layout": "…", // the ID of a session layout; left out when it follows the default
            "group_view": "columns", // the groups side by side, or "tabs"; only when not one under the other
            "group_tab": "project=example%2Fshop", // the tab that was chosen last
            "group_icons": true, // only when on
            "group_colouring": "one", "group_colour": "#3b82f6", // or "each", without a color; only when not as at first, as all below
            "group": ["project"], "order": "needs_input" } } },
      { "type": "cell", "panel": { "id": "…", "type": "details", "settings": {
          "list": "…", // the ID of a session list's panel
          "timeline": false, "timeline_beside": false } } }, // only when off
      { "type": "tabs", "current": 0, "tabs": [ // a tab that shows its session count also has "count": true
          { "title": "Activity", "node": { "type": "cell", "panel": { "id": "…", "type": "activity", "settings": {} } } },
          { "title": "Hours", "node": { "type": "cell", "panel": { "id": "…", "type": "hours", "settings": {} } } }
      ] }
    ]
  }
}
```

### Settings of earlier versions

What an earlier version saved is read as what it meant then. It is converted as it is read, and written in the new form with the next change. This holds for the numbers on the Dock icon, for the session layouts, and for the views and layouts of the phone apps.

**Dashboards of version 1.15 or earlier are no longer converted,** also imported ones, since the version after 1.19.0. The user decided this on 2026-12-31, as nobody has old ones. The place for conversions stays: `SessionDashboardRules::convert()`, through which every dashboard goes that is loaded or imported, has nothing to do at present. A later change that saved dashboards do not fit converts them there, as the rule on migrations in `AGENTS.md` says. A dashboard with old keys opens, and the keys stay in its file, but they do nothing. So a filter or a group by the `state` (up to version 1.14) no longer applies, and a filter with nothing else lets every session in. The details beside a list (up to version 1.15) do not show. Versions 1.16 to 1.19 convert both, and save the new form with the next change of that dashboard.

**One status, after version 1.14.** Until then a filter had the agent's `state` beside the `status`, and a list could be grouped by either (`OldSettings` in each app, with the cases of `tests/cases/old_settings.json`). The desktop converts only the filters of the numbers on the Dock icon and the session layouts.

| `state` | `status` |
|---|---|
| `needs_input` | `needs_you` |
| `error` | `failed` |
| `finished` or `idle` | both, as the state took them as one |
| `background` | `background` and `waiting`, as a wait on CI alone was in the background |
| any other | the same name |

- **A status beside the state stays,** and the state goes. It may have been chosen with a version that no longer read the state.
- **A status that is gone,** such as `pr_blocked`, has no new one. Where the status names only such ones, the state takes its place. Without a state it stays as it is, and the filter lets nothing in, rather than everything.
- **The left number on the Dock icon** gets its new standard filter when it had the old one.
- **Groups by the state** of a view are by the status, on the phones.
- **A session layout** chose a symbol or a label for each of the two. On the desktop, two alike become that one, and two that differ become `symbol_and_label`. The phones do not offer that, so there it is a label unless both were symbols. The title could be on a line of its own with the state before it (`below_with_state`). It is now on a line of its own. Where the status is only a label or only a circle, and no pills are at the left, it is beside the status, as the line above it would be empty at the left.

**The text of the progress, after version 1.14.** `numbers` had no text until `progress_without_text` came. A layout on the desktop with the first and without the second reads as without text, so it looks as before.

### The license

- **All of the source code is under the MIT License** (`LICENSE`), since December 2026. Versions up to 1.4.0 were released under the GPLv3.
- **Qt HTTP Server is under the GPLv3 or a commercial license,** unlike the rest of Qt that we ship, which is also under the LGPLv3 (Qt 6.10.3). A program that links it can only be distributed under the GPLv3 as a whole. The MIT License allows that.
- **Only `highraven-collector` links it.** `tests/links` checks that the UI, the collector's app and the hook do not. The phone and tablet apps have no Qt.
- **With another HTTP server** behind `src/collector/HttpServer.h`, the built collector could be under the MIT License too. Boost.Beast would fit, but Boost was too large a dependency (December 2026).
- `licenses/` goes into every package. `highraven-collector.txt` in it says which program is under which license.

### What is copied from Mirante

The code is in [`mirante-core`](https://github.com/rrgmc/mirante-core), under the MIT license. Each copied file starts with a comment naming its source. The layout, its editor, the tab row and the style are now in [the library of the dashboards](#the-dashboards-as-a-library), and the rest is here.

| Mirante | Here |
|---|---|
| `src/core/LayoutTree.*`, `LayoutTreeJson.cpp`, `LayoutNormalise.cpp` | copied; `CellRef` becomes the panel (ID, type, title, color, settings) |
| `src/layout/LayoutView.*`, `DropOverlay.*`, `LockState.*`, `Presets.*` | copied |
| `src/layout/LayoutEditor.*`, `DragMime.*` | adapted: they edit through Mirante's model and item types |
| `src/layout/CellFrame.*`, `HeaderPill.*` | adapted: the header shows the panel type, or the panel's name in its place with the same icon and color, counts and the menu, and the panel's color tints the header and the border |
| `src/layout/CellFactory.h` | copied; the app's factory makes panels from the registry |
| `src/ui/AppStyle.*`, which the collector app has too, `RootTabBar.*`, `RootDashboardsDialog.*`, `DetachedWindow.*`, `ColourChooser.*` | adapted, for the same look and the same tab row |
| their tests in `tests/core/` and `tests/layout/` | copied with them, and passing before the first panel is written |
| `TaskCell`, task dashboards, the preview slot, workspace sync, modules | left out |
| web views | left out; [the pages of sessions](#the-page-in-a-tab) follow Mirante Pages |

- **Why not all of it.** Mirante was retired because it became too complex and hard to use. What is left out is what depends on its groups, projects and tasks; the layout itself does not.
- **Comparing trees.** `sameShape()` decides whether an edit needs the widgets rebuilt. It must compare panel IDs, not settings, or every change of a filter would rebuild the panel.
- **Undo.** A layout tree is a plain value that edits copy, so undo is a list of earlier trees.

## The parts that need the most care

| Part | Why |
|---|---|
| The watcher's concurrency: a queue per session, limits on every wait, cancellation | **The hardest part.** Design it around Qt's event loop from the start |
| The live stream to several clients | Qt's HTTP server held it for four hours in M0, with the [care it needs](platforms.md#the-http-server) |
| Builds | one per system, and Qt ships with each package |
| Notifications | `QSystemTrayIcon`'s messages do not say which one was clicked, so each system gets native code |
| Data races | the address and thread sanitizers run in a Linux container: in CI on a pull request into `master` with the label `ci:sanitizers` or `ci:full`. Nothing runs them by itself, so a race can stay until someone asks for them |

## Security and privacy

- **What leaves a machine:** titles, states, project and machine names, [an ID for the account](watcher.md#accounts) that is a hash of its email address and not the address, with the name of its config folder, the session's folder, repository names, branches, the tags and branches a session pushes, commits and pull request links, short summaries, [why a turn failed](protocol.md#why-a-turn-failed) as one of a few words with the time when a limit is over, the question a session asks with the names of the answers it offers (not what they mean), that it has a plan to approve (not the plan), [what an approval is for](watcher.md#what-an-approval-is-for) (the names of the programs that would run, of a file or of a web page's host, and not the command), the steps of the task list that an agent keeps, what a session replies when it is asked for its progress, or what is written of it automatically (the goal, the steps, a percentage, the time left and how often it reports), token counts, the model and its effort, the type of each subagent with its start and end, and the [address](#opening-a-session-in-its-own-app) of a session that can be opened remotely, which should be of use only to someone signed in to its account, or that it runs [in a terminal](#showing-the-terminal), without which or its process. From Claude Code, through [the mod](watcher.md#the-mod), also when a session's cache goes cold, and what each subagent was started for: the few words that the agent wrote as its task, not its prompt. Also that a session was [seen](protocol.md#seen-and-unseen) in the agent's own app, and up to which of its events, but not when I selected it there. The collector still learns roughly when, as that event arrives soon after. Also how long ago the computer was used, only while [a notice is being decided](collector.md#the-computer-in-use), and only to the user's own collector, which neither stores nor logs it. Never a transcript, a prompt beyond the title taken from the first one, a reply, or tool output. In every text of a session, [what looks like a key or a password](watcher.md#what-is-hidden-in-a-text) is hidden before it leaves.
- **An image that I choose** as [the icon of a pill](pills.md#an-icon-from-a-file) goes to the collector, small and without its name or folder. From there it goes to every program that shows the board.
- **[Account usage](watcher.md#account-usage):** how much of its plan each account in use has used leaves the machine too. That is a percentage for each limit, how long the limit lasts, the model or group of models that it is for, when it starts again, and when that was read ([the reading](protocol.md#account-usage)). Not the plan's name, no address, and nothing of what used it: Claude Code's answer also names skills, subagents, plugins and MCP servers, and those stay. The watcher runs the agents' own programs for it, which ask their own servers. High Raven neither reads nor uses their saved sign-ins.
- **[Computer load](watcher.md#computer-load):** two percentages leave the machine every 30 s, how much of its processor and of its memory is in use. Nothing says what uses them: no program, no process and no size. The collector keeps the last ones in memory alone. A switch in the watcher's settings turns it off.
- **What goes between a primary and its secondaries** ([one-app.md](one-app.md#primary-and-secondary)), over the connection that is checked by fingerprint, with the token of a secondary that the primary's owner allowed. A secondary gets the primary's settings: the categories with their order and colors, the projects' defaults, the names of accounts, the time limits and which notifications there are, and the tokens for GitHub and GitLab (below). The two trade the marks of the secondary's own computer's sessions: the session's ID, whether it is archived, the category given by hand, [the level of attention](protocol.md#a-level-as-a-mark) with the note that I wrote for it and the ID of the event that it waited for, the switches, [how far I have seen it](protocol.md#a-look-as-a-mark), and when. A secondary names its collector's name and fingerprint to the primary. For [moving to a new primary](protocol.md#what-the-old-primary-prepares), the primary tells every computer paired with it the names and fingerprints of its secondaries, and gives each secondary the names of the computers, the hashes of their tokens, which may be secondaries, and the names and fingerprints of their collectors. Sessions and events never go between collectors, and nothing of prompts, replies, transcripts or tool output does: those never leave the computer at all.
- **What leaves the network:** what the collector asks GitHub and GitLab about repositories they already hold, and ntfy notices when turned on, which also hold a link with the session's ID while a phone or tablet is paired. A question never goes to ntfy. High Raven and the apps for phones and tablets also ask GitHub once a day for the [latest version](#updates), unless that is turned off, and name only their own version. The desktop app also asks it for the changelog, when there is a newer version or the user opens **Help > Changelog…**.
- **Tokens:** a forge's token is read-only and stays in the collector's config file. The UI of a paired machine can add, replace and remove one, and gets them itself, to ask the forges directly ([protocol.md](protocol.md#the-tokens-for-a-paired-computer)): it keeps them in memory alone, and pairing says so. A phone or tablet does not get them. Up to version 1.12 it could ask for them, though its app never did. The collector of [a secondary](one-app.md#becoming-a-secondary) that the collector's owner has allowed gets a copy, over the connection that is checked by fingerprint, in `GET /settings` alone. A lost or offline secondary keeps that copy when it is taken back, so the forges' tokens are then revoked there too. A machine's tokens open one collector and are revoked when it is removed. The watcher's sends events, and reads and claims notices, the UI's does everything, and a secondary's, the third, reads only what a secondary copies ([the table](protocol.md#a-secondarys-token)). A phone or tablet has one token of another kind, which reads the board, archives a session, sets it aside, sets its level, switches and category, and nothing else is open to it ([its table](protocol.md#a-viewers-token)). The collector keeps only their hashes.
- **Moving to a new primary** ([M17](protocol.md#moving-to-a-new-primary)): a hash of a computer's token lets a secondary recognize that computer, not act as one. A computer that moves shows its old tokens to the new primary alone, once, over the connection that is checked by fingerprint, and gets new ones.
- **A secondary listens on loopback alone** until it is let [take other computers](one-app.md#a-secondary-for-other-computers), and refuses their tokens while that is off.
- **The watcher listens on loopback only,** and asks for a local token that is readable by its owner. That keeps other users of the machine out, not the same user's own programs.
- **Files that hold prompts, replies or tokens** are readable by their owner only: mode 600, or a protected access list on Windows, from the moment they are made. The collector's key and the tokens of pairing are never read or written [through a link](platforms.md#files) on macOS and Linux. On Windows a folder of another account of the computer is refused, and one from a backup or an older Windows is [made the user's](platforms.md#files).
- **The web folders** hold the sign-ins of [the pages that High Raven shows](#the-page-in-a-tab), in folders that only their owner can read. They never leave the computer. Whoever can read them can act as that account on its site.
- **Local sockets** are for programs of the same user only, [on both ends](#files-and-the-test-mode).

## The name

The name stays High Raven, decided on 2026-12-19, before the first release: the bundle identifier and the data folders are hard to change once installed. What was checked before that:

- **The web.** On 2026-12-18 a search found no product or trademark called High Raven, and `highraven.app`, `highraven.dev` and the npm and PyPI packages were free. `highraven.com` and the GitHub account `highraven` are taken; the account `high-raven` was free.
- **The trademark databases,** on 2026-12-19. The US one (USPTO) has no mark "High Raven" or "Highraven", live or dead, and TMview, which covers the EU, WIPO and most national offices, has one with that name, `highraven`, registered in the Benelux (1504324) for food bars and drinks, not software.
- **The risk that is left** is in the word "Raven": many live marks for software are called that alone (USPTO, classes 9 and 42).

This was a search for the name, not legal advice.

## Not in the first version

- A web page.
- The [phone and tablet apps](mobile.md), which come after it.
- Syncing dashboards, or anything between collectors that are not a primary and its secondary.
- Importing data from another tool: a collector starts empty.
- Panels from different collectors side by side.
- Controlling sessions: the apps only watch.
- Cloud sessions, which do not read the machine's hook settings. [M21](milestones.md#m21-sessions-elsewhere) says what could be shown of them.
