# One app, and secondary collectors

Status: written 2026-12-20, and built in December 2026: [M14](milestones.md#m14-one-app), one app; [M15](milestones.md#m15-secondary-collector), the secondary collector; and [M16](milestones.md#m16-a-secondary-for-other-computers), a secondary that other computers report to. What is left of those three, mostly checks on real machines, is listed in [milestones.md](milestones.md). Of [M17](milestones.md#m17-moving-to-a-new-primary) what the old primary [prepares](protocol.md#what-the-old-primary-prepares), [a computer moving](#when-the-primary-is-gone-for-good) with its secondary, and [stepping down](#when-the-primary-is-gone-for-good) are built: all of it. This document says what there is, and marks *As built* where the build departs from the plan. The wire is in [protocol.md](protocol.md).

**Why.** A laptop away from home needs [a collector of its own](design.md#several-collectors). That works today, but it is a second app to install, start and set up, with an icon that is seldom used and settings that differ from those at home. So:

- The watcher and the collector become **one app with one icon**, the same on every computer;
- a collector can be a **secondary**: it takes its settings from the primary one, and stands in for it when that one cannot be reached.

**The names.** Users see one name, the collector, for the whole of it, and three roles for the storing part: Primary, Secondary and Sends only. These documents and the code need two more words, for its two parts:

- **the watcher** follows this computer's agents: `src/watcher`, the folder `watcher/`;
- **the collector**, beside the watcher, is the part that stores the board: `src/collector`, the folder `collector/`. The role **Sends only**, `off` in its file, is written Off here.

Up to version 0.5 the watcher was called Reporter, also for users, with programs of that name ([what an upgrade does](#from-before-060)).

## Decisions

| Topic | Decision | |
|---|---|---|
| Apps | One resident app for the watcher and the collector. The UI stays an app of its own | Decided |
| Processes | Two: the app holds the watcher, and starts the headless collector | Decided |
| Collector of a computer | **Primary**, **Secondary** or **Off**. One role, the same wherever the computer is. No profiles | Decided |
| Primary | One single root for all computers. Secondaries copy from it alone, never from each other | Decided |
| Settings of a secondary | Read-only there, whoever asks. They come only from the primary | Decided |
| Tokens for GitHub and GitLab | Copied to the secondaries too | Decided |
| Going over to a secondary | By my yes, and back by itself, [as today](design.md#the-main-collector) | Decided |
| Who reports to a secondary | Its own computer. Others only with a switch, off at first, and paired with it separately | Decided |
| Sessions of those others | They stay on that secondary. Collectors never send each other sessions | Decided |
| Archiving, and a session's category | Can be changed on a secondary, and reach the primary later | Decided |
| ntfy | Only the primary sends it | Decided |
| When the primary is gone for good | A secondary that I choose becomes the primary, and the other computers move to it after a yes on each, without pairing again | Decided |
| The app's name and program | High Raven Collector, `highraven-collector-tray`. It was Reporter's at first, to keep the entry at sign-in and the permissions; two names for one app confused more than asking again does | Decided |
| Command line | One program too, `highraven-collector`, for both parts, each of which can run without the other ([how](#the-two-parts)) | Decided |

## One app

| Program | What |
|---|---|
| `highraven-collector-tray` | the app: the watcher, the one icon, the settings of both parts, and the one that starts the storing part |
| `highraven-collector` | both parts without an icon, and all commands. The app starts it for the storing part (`run storing`); a hook, a server, a container or the Windows service starts it too |
| `highraven-hook`, `highraven` | as they are |

**Why not one process.** The watcher has to answer a hook within 200 ms on every computer. The collector has the database, the web server and the polling. In one process, a collector that hangs or crashes would take the watcher with it, and every change of the port would restart both. The headless collector has to exist anyway.

### The two parts

A server that stores the board may have no agents, and a computer with agents may leave the storing to another one. So `highraven-collector run` begins the parts that the computer needs (`src/headless/CollectorParts`):

| | Runs when |
|---|---|
| Storing | the role is Primary or Secondary. With no role stated: when there is data of a board, or no agents |
| Watching | there are agents and tracking is not [paused](watcher.md#pausing), or nothing is stored, as then it is all there is to do |

- **"There are agents"** means that hooks were installed, a collector was paired, an event was spooled, or the watcher has a `config.json`. A server or a container has none of these, so nothing for agents runs there or is written.
- **`role`** says what runs. `role primary` and `role off` set the storing, as the page **Role** does. `pause` and `resume` set the watching.
- **`run`, `start`, `stop` and `status` take a part,** `watching` or `storing`, and then mean only that one, whatever the role says.
- **With both,** `run` watches in its own process and keeps a second one for the storing, as the app does.
- **No role stated** keeps a server and a container of before as they are: `run` stores there.

### The app and the collector

- **The app starts the collector when its role is not Off,** and starts it again when it ends by itself: after 5 s, then 1 min, then every 5 min, as [the Windows service](collector.md#the-windows-service) does. The icon then shows trouble, and the menu the reason.
- **One that runs already is used as it is,** such as one started in a terminal: the lock says so. When the app crashes, the collector goes on, and the next start finds it. One that the app finds running in its own folder at its first start, as when the 0.4.0 app still ran, is taken over, and stopped when the app stops.
- **The app speaks to it as any program beside it does:** over the local socket for its state, and over HTTPS with [the owner's token](protocol.md#the-collectors-own-machine) for the rest. It links nothing of the collector.
- **A headless watcher starts the storing part too,** when [both are wanted](#the-two-parts). When the hook started it first, the app [takes over](design.md#the-watcher), and starts the collector then.
- **Stopping the app stops both.** With computers that report to this one, it asks first and says how many.
- **At a sign-out the app stops the collector** before it ends itself. On Windows nothing else tells the collector: it has no window, and is [ended without a word](platforms.md#ending-with-the-app-and-at-a-sign-out-windows). Ended so it loses nothing, but leaves its database to be tidied at the next start.
  - At the end of the session (`commitDataRequest`), and at any end of the app, it asks the collector to stop again and again until it answers, as one that is still starting does not listen yet, for 5 s at most, and never with a question. Past that, one that the app started is ended the hard way. On macOS an ordinary quit arrives as `commitDataRequest` too ([seen](platforms.md#macos-quitting)), so the app cannot tell the two apart, and does the same for both. When the app still runs a minute later, the sign-out was cancelled, and it starts the collector again.
- **A collector that runs as a service** belongs to administrators. The app shows that it is there, leaves it alone, and starts none of its own.

### The icon and the settings

- One icon, the watcher's, with a server under the raven while the collector's role is not Off. It shows the worse state of the two, and the first lines of the menu tell of each.
- The menu: the app's name and version, those lines, High Raven, **Connect to a Collector…**, **Pair a Machine…** while the collector runs and listens beyond loopback (its `status` says `local_only`), **Pause tracking**, **Settings…** and **Stop Collector**, which stops both parts. While the UI runs, [its part](design.md#one-icon-for-both) comes first, with High Raven in it.
- One settings window, **Collector Settings**. The watcher's pages come first: General, Coding Agents, Summaries, Account Usage. Then **Role**, and while it is not Off: Paired Machines, Categories, GitHub and GitLab, Notifications, Time Limits.
- The page **Role** has the role, Primary, Secondary or Sends only, the collector's state, and its name, address and port. On a secondary also the primary it copies from and how the copying goes, the switch [for other computers](#a-secondary-for-other-computers), and [**Make This the Primary…**](#when-the-primary-is-gone-for-good). Changing the role starts or stops the collector at **OK**, and a change that needs a restart restarts it.
- On a secondary the copied pages are shown in grey, with the name of the primary and when they were last copied.

### Settings through the API

The collector's settings window changes the collector in its own process today. From the app they go through the API, which the copying needs as well, and which gives a collector without an icon its settings in the UI.

| Request | What |
|---|---|
| `GET /settings` | the [shared settings](#what-is-copied), with a `revision` that grows with each change; `role`, and for a secondary `primary` (its name and fingerprint) and `copied_at`. Tokens are left out, except [for a secondary](#becoming-a-secondary) |
| `PUT /settings` | changes `rules`, `notify` or `ntfy`. Counts at once. `ntfy` only with the owner's token, as where it sends is what leaves the network |
| `GET`, `PUT /settings/own` | this collector's own: name, address, port, role, and on a secondary whether it takes other computers. Only for the owner, as `/pairing`. Answers whether it has to start again |

The categories, the names of accounts and the tokens keep [the requests they have](protocol.md#api). The stream gets an event `settings`, empty: they have changed.

*As built:* the role does not go through the API. An Off collector is not running to answer, so the role is kept as `role` in the collector's own `config.json`, which the app reads and writes itself, and it knows the role while no collector runs. It changes only the keys of the role, and leaves the rest of the file as it is. `PUT /settings/own` takes only the role there is, or `primary` on a collector that is not a secondary.

### From the two apps of today

At the first start after the upgrade, while the collector's `config.json` has no `role`. *As built,* with two rows more than planned:

| Before | Then |
|---|---|
| the old app's entry at sign-in is on | Primary. Its entry goes, and the app is put at sign-in, unless its own entry is there or was turned off in the system's settings |
| the collector runs, as when the 0.4.0 app still runs | Primary. The one that runs is taken over |
| the entry was turned off in the system's settings | Off. The entry goes |
| it is installed but does not start by itself | Off. Its data stays, and the page **Role** says that it is there |
| there is a Windows service | Off here, and the service goes on |
| no collector | Off |

The role is then written, and the file made when there is none. When it cannot be written, the role counts for this run only and the entry stays, so the next start tries again. Its folder, its key and its port stay, so every paired computer stays paired. The headless collector takes a `config.json` without a role for a primary's, which keeps servers and containers as they are.

*As built,* the headless collector refuses the 0.4.0 app's request to give way, so that app ends during an upgrade instead of taking the collector over. The installers start today's app where the old collector app ran or started at sign-in, so the first start happens at once.

### From before 0.6.0

The watcher was Reporter: `highraven-reporter`, `highraven-reporter-tray`, "High Raven Reporter", the folder `reporter/`. Whichever program of ours starts first puts it right (`src/platform/core/OldNames`):

- **The folder** `reporter/` becomes `watcher/`, and so does the one of the cache. While a program of the old version still runs it waits, 15 s at most, and then says so and ends: two versions must not write one list of collectors. The hook reads the old folder until the new one is there.
- **The hooks and the skill** of every folder that has them name the new program. This happens once, when the watcher starts, or by `highraven-collector renew`, which the installers run, so that no session shows an error for a hook whose program is gone. On macOS the hook was inside the old app.
- **The entry at sign-in** is made anew under the new name, unless the user had turned it off in the system's settings: then there is none.
- **The app of 0.4.0 has today's name.** "High Raven Collector" at sign-in, beside data of a collector and no role, is that app's, and counts as [above](#from-the-two-apps-of-today). An installer knows it by the Reporter beside it.
- **What stays:** the token's name in the protocol, `reporter_token`, and its beginning, `hrr_`, so versions can be mixed.

## Primary and secondary

- **The primary** is the collector of today: every computer reports to it, its settings count, and it is always on.
- **A secondary** gets the events of its own computer all the time, as the watcher [sends to every paired collector](design.md#delivery). So its board is ready at the moment it is needed, with its history. The primary gets later what it missed.
- **On the computer itself** the primary is the main one in the list, and the secondary comes after it. Going over and coming back are [what they are today](design.md#the-main-collector).
- **Offline, only this computer's sessions show.** Those of the others are on the primary.

**One root.** A collector that is a secondary refuses to be copied from, so there can be no chain and no circle. The app cannot see two primaries that know nothing of each other. A computer can still be paired with both, as today, but a secondary has one of them, by its fingerprint, and never changes to another by itself.

**Two homes** need no more than this. When one private network joins them, one primary serves both. When not, a computer that stays in the second home can be a secondary that [takes other computers](#a-secondary-for-other-computers).

### What is copied

| Copied, read-only on a secondary | This computer's own |
|---|---|
| categories with their order and colours, and the projects' defaults | role, and which collector is the primary |
| names of accounts, and the looks of pills | name, address, port |
| time limits (`rules`) | whether it takes other computers, and the ones paired with it |
| which notifications there are, and when phones get them (`notify`) | its key |
| tokens for GitHub and GitLab | `ecapplog` |

- **A change on a secondary is refused** with 409 `read_only` and the name of the primary, whoever asks: the app, the UI, or another computer. The UI turns those commands off and says why.
- **The primary's category IDs are taken over,** so a session's category means the same on both.
- **When phones get a notice is copied,** and each collector [decides it](collector.md#phones-only-when-away) for its own viewers, by the claims of the computers that follow it.
- **ntfy is not copied.** Its server is usually on the home network, and two collectors would both send.
- Dashboards are not the collector's. They stay on each computer.

### Copying

The wire is in [protocol.md](protocol.md#how-a-secondary-copies).

- The secondary opens the primary's stream with a token of its own. It reads that token, and the primary's addresses, in its computer's list of collectors (`watcher/collectors.json`) itself, as a program of the same user, and finds the primary as the watcher does.
- It asks for the settings at the start of each connection, and again at each `settings` event, and takes over the whole set in one transaction. A set with something wrong in it changes nothing and is named in the log and on the page **Role**, which also says when it copied last.
- Its own categories go at its first copy. A session given one by hand keeps it where the primary has one of the same name, and otherwise follows its project's default again.
- Without the primary it goes on with the last copy, for as long as that takes.
- It is written to the collector's own files, with the tokens readable by the owner only, as today.
- A primary that is too old to know `/settings` answers 404: the secondary says that it needs an upgrade. Keys that the secondary is too old to know are kept and not used.

### Sessions' marks

Archiving a session, giving it a category, or saying [how much it may disturb me](protocol.md#attention) is not a setting, and I want to tidy the board on a trip too. So these marks can be changed on a secondary:

- Each mark made by hand has its time. A secondary sends its own when the primary is back, and takes the primary's for the sessions it has. **The latest one counts,** of each kind for itself, and a tie goes to the primary's. A primary whose mark wins over one that a secondary sent gives its own again, so that both end the same.
- Only for sessions of its own computer: those whose machine has the name that the computer was paired with, and never one that had an event with another computer's token ([why](#a-secondary-for-other-computers)).
- A mark for a session that the primary does not know yet waits until its events have arrived, 30 days at most.
- What the clocks archive is never sent: each collector does that by itself. Nor is it sent that a level ended, which each works out from the session's prompts.
- A level does on the other collector what it does where I set it: [what it silences goes away there too](protocol.md#a-level-as-a-mark).
- An older primary takes fewer kinds of marks. The others wait on the secondary [until it is updated](protocol.md#which-kinds-of-marks-a-collector-takes).
- They go over the connection that it copies on: when the stream opens, after the settings, 2 s after a mark made on the secondary, and every 5 minutes.
- A category given by hand before there were marks has the time of the session's last event. An archive from before is no mark, as it cannot be told from one of the clocks.

| Request, on the primary, for a secondary only | What |
|---|---|
| `GET /marks?since=…` | the marks of the sessions of its computer that changed since then |
| `POST /marks` | `{"marks": [{"session", "at", "archived", "category", "attention", "switch"}]}`, answers which sessions it does not know |

The wire, and what a secondary keeps for it, are in [protocol.md](protocol.md#marks).

### Becoming a secondary

1. The computer asks, in one of two ways. When it [pairs](design.md#pairing-a-machine) with the primary, **Connect to a Collector…** has the tick **Work without it too** on its first page, below the list, off at first; it is there and not at the end, as the question goes with the first message of pairing. Later, it is **Secondary** on the page **Role**, which shows **Copies from:** with the collectors that this computer is paired with, but its own. Only the collector's app offers either, not the UI, and not while the collector runs as a service.
2. The primary asks: "Let Laptop work as a secondary? It gets a copy of the settings, with the tokens for GitHub and GitLab." During pairing it is a tick beside **Allow**, shown only for a machine that asks; later it is **Allow as Secondary…** in **Paired Machines…**.
3. The yes gives the computer a third token, for its collector. It opens reading the settings with the tokens, the marks, and a stream of nothing else. The computer keeps it beside its other two in `watcher/collectors.json`, makes its collector a secondary of that primary, and starts it, or starts it again.

- **The yes is the primary's owner's alone,** as for pairing. The UI's token of a paired machine does everything else, and gets the tokens for GitHub and GitLab from a primary, but not from a secondary. Where there is no screen, `highraven-collector machines allow-secondary <number or name>` gives it.
- **Without the yes,** a computer that asked when pairing is paired all the same, and the dialog says so and where to ask again. From the page **Role**, **OK** asks every 3 s, with the window open and saying that it waits for the yes; Cancel stops asking, and the question stays on the primary.
- **What cannot be copied from is greyed:** **Copies from:** asks each collector `GET /settings`, and greys a secondary, one too old for `/settings`, and one that refuses this computer, with the reason.
- **A collector that was used before** has settings of its own. The question says that the primary's take their place. Sessions keep their category where the primary has one of the same name.
- **Taking it back,** or removing the machine: the owner of the primary chooses **Take Back Secondary…** in **Paired Machines…**, or gives `machines deny-secondary`. The secondary is told, deletes the copied tokens, and keeps the rest. **One that is lost or offline keeps them,** so the question on the primary says to revoke them at GitHub and GitLab too.
- **Taken back, it stays a secondary,** with its settings read-only, and copies nothing more until its computer has a new token. The page **Collector** and the icon's menu say why, and that Off or **Make This the Primary…** is what can be done. It also deletes [the list of the primary's machines](protocol.md#what-the-old-primary-prepares).

The wire is in [protocol.md](protocol.md#a-secondarys-token).

### When it works, and when it is quiet

A secondary always stores events, keeps the states and decides about notices; the UI [shows only those of the collector it follows](design.md#notifications-with-two-collectors). It asks GitHub and GitLab only while somebody follows it, or every token would be used twice at home.

- A program that follows a collector says so: [`PUT /following`](protocol.md#following) with `{"following": true}`, which counts for as long as a stream of its token is open. One token is one follower. The primary needs no such word.
- The UI sends it to the collector that it shows, after each `reset`, and `false` to the last one when it moves or is paused. The collector's app shows no board, so it does not follow.
- When the first one follows, the poller asks at once. What it sees for the first time [never notifies](collector.md#notices).
- While quiet the poller asks nothing at all, not even whether a token works, so the tokens show as new until somebody follows. What changed meanwhile [follows the rules](collector.md#notices) of a collector that was off.

### When the primary is gone for good

**Make This the Primary…** on a secondary makes the copy its own, and its settings can be changed. It keeps its key and its history. When several computers have a secondary, I choose one.

**The other computers move to it** without pairing again ([M17](milestones.md#m17-moving-to-a-new-primary), the wire and the threats in [protocol.md](protocol.md#moving-to-a-new-primary)), because the old primary prepared it while it was there:

- **Each computer knows the secondaries,** by name and fingerprint, as the primary tells them to every computer that is paired with it. So a stranger cannot call itself the new primary.
- **Each secondary knows the computers:** the names, the hashes of their tokens, and which of them may be a secondary are part of the copy. It accepts nobody by them until it is the primary.
- **A computer asks once:** "Laptop is the new primary, in place of Home. Use it from now on?" With the yes it shows its old tokens, gets new ones, and the new primary takes the place of the old one in its list. A secondary copies from the new one from then on.
- **What waited for the old primary goes to the new one,** so what happened since the old one was lost is not.
- **The history of the other computers before that is lost** with the old primary: a secondary has only the sessions of the computers that report to it. A backup of the old collector's folder brings back everything, with its key, and then nobody has to move.
- A computer that was never told of the secondaries pairs as with any new collector.

*As built* (step 3 of M17): the watcher asks, on its icon and with `highraven-collector move`, while the old primary is silent; the UI follows the list that the watcher changes. A computer whose collector was a secondary of the old primary gets a token for it at the new one, and the collector, which sees the move in `watcher/collectors.json`, copies from the new one from then on, at once or at its next start: the categories by their IDs, and the marks that waited for the old one go to the new one (step 4). One whose computer has not moved keeps its last copy, read-only. [protocol.md](protocol.md#a-computer-moving) says what is built how, and [install.md](install.md#a-new-primary) the user's steps.

*As built* (step 6 of M15):

- **Make This the Primary…** is a button under the role on the page **Role** of a secondary, but not while the collector runs as a service. It asks first, and says what happens: the collector stops copying and keeps what it has, the sessions, the settings, the categories and the copied tokens for GitHub and GitLab, as a primary needs them to poll, and the click was the choice to keep them; its settings are its own from then on; it is reached from the network as its settings say; this computer moves to it at once, and each of the other computers that the old primary told of it asks its user once, while the old primary is silent; and while the old primary answers, it is asked first ([step 5 of M17](#when-the-primary-is-gone-for-good)).
- **The yes** writes `config.json`: `role` `primary`, and `replaces`, the old primary's name and fingerprint with `since`, in place of `primary` and `other_computers`. `replaces` is what [the move](protocol.md#a-computer-moving) of M17 goes by: `GET /healthz` answers it, and `POST /move` takes only the computers of that collector. The rules and notices that the secondary kept unused, as its primary knew more of them, go, as a primary refuses those. The collector then starts again, and the window shows its settings as changeable once it answers.
- **What it kept for the old primary goes** as it first starts as the primary: whose category IDs these are, so the categories are its own; the `since` of its next `GET /marks`; and which of its marks the old primary had not taken, as they would go to no collector now. Its sessions and their marks stay.
- **The list of the primary's machines** that a secondary keeps ([protocol.md](protocol.md#what-the-old-primary-prepares)) stays: it is what a new primary accepts the other computers by when they move, and it keeps when each one moved.
- **This computer** uses it as its main collector from then on, so that its own dashboard follows it, and moves to it from the old primary as soon as it answers as the primary: the old primary is then kept aside, and gets nothing more.
- Without a screen there is no command: `config.json` is changed by hand as above, and the collector does the rest as it starts.

**There is still one root:**

- While the old primary answers, as when the collector moves to a new computer, it is asked to step down first. It becomes a secondary of the new one, and the computers move in the same way.
- When it comes back later, the new primary, which tries its old address and discovery for 30 days, tells it. The old one then takes no changes of its settings, and asks on its own computer whether to be a secondary or Off.

*As built* (step 5 of M17, the wire in [protocol.md](protocol.md#stepping-down)):

- **Make This the Primary…** asks the old primary first, while this computer has a secondary's token there and it answers: the page says that it waits for the yes there. A no leaves this collector a secondary, and the page says so. When the old primary stops answering meanwhile, **Make It the Primary Anyway** does what it did before. One that does not answer at all, or took the token back, is not asked: the collector becomes the primary at once.
- **On the old primary's computer** the icon says which collector asks, and its menu opens **Paired Machines…** at it, where **Step Down…** asks the question: the old one then becomes the new one's secondary, or is turned off, or refuses. One that has no watcher beside it can only be turned off. Without a screen, `highraven-collector step-down <number or name>` answers.
- **With the yes** its settings cannot be changed any more, and every computer that reports to it is told where it went (`moved`). Its app starts it again as the new one's secondary 30 s later, or stops it. The computers move as in [step 3](protocol.md#a-computer-moving), each after a yes on it; its own computer with no question, as the yes there was its owner's.
- **One that comes back later** is told by the new primary, once a minute for 30 days, and asks only "secondary, or Off?": it takes no changes of its settings until then, and still takes the events of its computers.

## A secondary for other computers

For a second home, or a trip with two laptops. **Let other computers report to this one** is a switch on the page **Role** of a secondary, off at first. It is `"other_computers"` in the secondary's `config.json`, which the owner changes through [`/settings/own`](protocol.md#its-own-settings), and counts after a restart, which **Save and Restart** makes. A primary has no such switch: it takes other computers wherever it listens.

| | Off | On |
|---|---|---|
| Listens on | this computer only | the address and port of its settings |
| Answers discovery | on this computer only | as a primary does, with `"secondary_of"` and the name of its primary ([collector.md](collector.md#discovery)) |
| Pairing | its own computer, by itself | others too, [with the number](design.md#pairing-a-machine), and the app shows **Pair a Machine…** |
| Other computers' tokens | refused with 503 `others_off` | as on a primary |

- **Its list of machines is its own.** Being paired with the primary gives nothing here, and the other way round. Turned off, the list stays and those computers find nobody. 503 `others_off` is for something that still reaches it, such as a forwarded port: it is not 401 or 403, so they stay paired, and their events wait, 30 days at most, until it is on again.
- **The list of collectors to pair with** names it "Laptop, secondary of Home", in **Connect to a Collector…** of the collector's app and of the UI, and in `highraven-collector connect`. Picked there, **Work without it too** is off and greyed, with a line that says why and to connect to its primary for that.
- **They are ordinary computers:** it is the main collector in their list, or stands in for theirs. They see and mark sessions on it, but its settings are read-only for them too, and they never get its tokens. What they may change is what the computer's own UI may: the copied settings nobody (409 `read_only`), ntfy, its own settings and pairing only its owner, on its own computer, and the marks of any session everybody. The UI shows the copied settings in grey with the name of the primary.
- **Their sessions and marks stay there,** and never reach the primary. A secondary sends its primary nothing of sessions, only its own computer's [marks](#sessions-marks), so the others' events reach the primary only from their own watcher, when they are paired with it too. A computer that should show on both is paired with both.
- **Two computers can have the same name,** so the name that the secondary's computer was paired with is not enough to keep their marks apart: each session keeps whether an event of it came with another computer's token, and a secondary never sends the marks of those sessions, nor takes the primary's for them, whatever their name. One such event is enough, also for a session of this computer.
- **It cannot be copied from,** and gives no secondary's token, however it is asked. So **Paired Machines…** has no **Allow as Secondary…** on it. **They can have a secondary of their own** only from the primary, so only when they are paired with that one.
- **It works while any of them follows it,** also while its own computer follows the primary: [`/following`](protocol.md#following) counts each computer's UI as one follower, its own or another's.
- When it leaves, they have no board. So the computer that stays is the better one for it.

*As built:* an address that was typed in **Connect to a Collector…** says nothing before pairing, as discovery alone tells that a collector is a secondary, and the answer to `/healthz` is the same for all. So the tick goes with it, the secondary pairs the computer as any other, shows its owner no tick and gives no token ([protocol.md](protocol.md#a-secondarys-token)), and the dialog then asks it `GET /settings` and says that it is a secondary itself, which is never copied from, and that this computer's collector stays as it was. Asking the address first would need a request that strangers may make, for nothing that pairing does not settle.

## Security

What leaves a machine for secondaries is listed in [Security and privacy](design.md#security-and-privacy). What else changes:

- A collector gives its tokens for GitHub and GitLab to one kind of caller, a secondary that its owner has allowed, over the connection that is checked by fingerprint. They are then on that computer too, readable by its owner only.
- A secondary has the names of the computers that are paired with the primary and the hashes of their tokens. A hash lets it recognise a computer, not act as one.
- A computer that moves ([M17](milestones.md#m17-moving-to-a-new-primary)) shows its old tokens to the new primary alone, over the connection that is checked by fingerprint. [protocol.md](protocol.md#moving-to-a-new-primary) has the wire and [what could go wrong](protocol.md#what-could-go-wrong).
- A secondary that takes no other computers listens on loopback alone. A collector that is not a secondary listens on every address, unless its `listen` says otherwise.

## To check first

On real machines, before M14 is built, as each could change it. What was seen, and the steps of those still open, are in [platforms.md](platforms.md#one-app-m14): the time and memory on Windows and macOS, what ending does to the collector on Windows, the Windows firewall and the local network on macOS are checked; a real sign-out on Windows and the old entry at sign-in on macOS are not yet.

- **macOS:** whether the question about the local network is asked for a collector that another app started, under which name, and whether it counts after an upgrade. Whether the old collector's entry at sign-in can be taken away by the new app, or only by the old one.
- **Windows:** the firewall asks by program, so the headless collector is a new one for it, and other computers may be shut out until somebody answers. Whether the collector closes its database properly at a sign-out when it has no window and the app ends at the same moment.
- **Both** (checked): the time and memory of a collector beside every watcher, on a secondary with 35 days of one computer's events.

*As built:*

- **The Windows firewall.** The setup is per user and adds no rule, as that needs an administrator. Windows asks the first time the collector listens on the network, now under the name "High Raven Collector", as the programs carry a description. Until somebody answers, other computers get no answer at all. An upgrade from 0.4.0 asks once more, as its rules are for a program that is gone.
- **The local network on macOS.** The permission is the app's, under its name, as the collector runs inside its bundle. It is asked at the first answer to discovery, and kept over upgrades.
