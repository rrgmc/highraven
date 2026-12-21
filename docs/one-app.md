# One app, and secondary collectors

Status: design, written 2026-12-20. **[M14](milestones.md#m14-one-app) is built** (December 2026): one app, settings through the API, the class that starts the collector, the first start after the upgrade, and the installers. Where the build differs from the plan, this document says so, marked *As built*. Of [M15](milestones.md#m15-secondary-collector) the role is built: `"secondary"` with its primary in `config.json`, the [read-only](#what-is-copied) copied settings (409 `read_only`) and listening on loopback alone; [the third token](#becoming-a-secondary), with the question on the primary; a poller that is [quiet until followed](#when-it-works-and-when-it-is-quiet); [the marks](#sessions-marks) with their times, on the primary's side, and what a secondary keeps of them; [the copying](#copying); [the choice in the app](#becoming-a-secondary); and [**Make This the Primary…**](#when-the-primary-is-gone-for-good), with what a secondary that was taken back keeps; the rest of it is not built. Of [M16](milestones.md#m16-a-secondary-for-other-computers) [the switch](#a-secondary-for-other-computers), the list of collectors to pair with and what the others may change are built; of [M17](milestones.md#m17-moving-to-a-new-primary) what the old primary prepares and [stepping down](#when-the-primary-is-gone-for-good) are built. The other documents describe what there is; each milestone corrects them.

**Why.** A laptop away from home needs [a collector of its own](design.md#several-collectors). That works today, but it is a second app to install, start and set up, with an icon that is seldom used and settings that differ from those at home. So:

- Reporter and the collector become **one app with one icon**, the same on every computer;
- a collector can be a **secondary**: it takes its settings from the primary one, and stands in for it when that one cannot be reached.

## Decisions

| Topic | Decision | |
|---|---|---|
| Apps | One resident app for Reporter and the collector. The UI stays an app of its own | Decided |
| Processes | Two: the app holds Reporter, and starts the headless collector | Decided |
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
| The app's name and program | Reporter's, so its entry at sign-in and its permissions stay | Decided |

## One app

| Program | Becomes |
|---|---|
| `highraven-reporter-tray` | the app: Reporter, the one icon, the settings of both, and the one that starts the collector |
| `highraven-collector-tray` | goes |
| `highraven-collector` | as it is: started by the app, or on a server, in a container or as a service |
| `highraven-reporter`, `highraven-hook`, `highraven` | as they are |

**Why not one process.** Reporter has to answer a hook within 200 ms on every computer. The collector has the database, the web server and the polling. In one process, a collector that hangs or crashes would take Reporter with it, and every change of the port would restart both. The headless collector has to exist anyway.

### The app and the collector

- **The app starts the collector when its role is not Off,** and starts it again when it ends by itself: after 5 s, then 1 min, then every 5 min, as [the Windows service](collector.md#the-windows-service) does. The icon then shows trouble, and the menu the reason.
- **One that runs already is used as it is,** such as one started in a terminal: the lock says so. When the app crashes, the collector goes on, and the next start finds it.
- *As built:* one that the app finds running in its own folder at its first start, as when the 0.4.0 app still ran, is taken over too, and stopped when the app stops.
- **The app speaks to it as any program beside it does:** over the local socket for its state, and over HTTPS with [the owner's token](protocol.md#the-collectors-own-machine) for the rest. It links nothing of the collector.
- **A headless Reporter starts no collector.** When the hook started that one first, the app [takes over](design.md#reporter), and starts the collector then.
- **Stopping the app stops both.** With computers that report to this one, it asks first and says how many.
- **At a sign-out the app stops the collector** before it ends itself. On Windows nothing else tells the collector: it has no window, and is [ended without a word](platforms.md#ending-with-the-app-and-at-a-sign-out-windows). Ended so it loses nothing, but leaves its database to be tidied at the next start.
- *As built:* at the end of the session (`commitDataRequest`), and at any end of the app, it asks the collector to stop again and again until it answers, as one that is still starting does not listen yet, for 5 s at most, and never with a question. Past that, one that the app started is ended the hard way. On macOS an ordinary quit arrives as `commitDataRequest` too ([seen](platforms.md#macos-quitting)), so the app cannot tell the two apart, and does the same for both. When the app still runs a minute later, the sign-out was cancelled, and it starts the collector again.
- **A collector that runs as a service** belongs to administrators. The app shows that it is there, leaves it alone, and starts none of its own.

### The icon and the settings

- One icon, Reporter's. It shows the worse state of the two, and the first lines of the menu tell of each.
- The menu: High Raven, **Connect to a Collector…**, **Pair a Machine…** where others can pair, **Pause tracking**, **Settings…** and **Stop**.
  - *As built:* **Pair a Machine…** shows while the collector runs and listens beyond loopback, which its `status` now says (`local_only`). **Stop** reads **Stop Reporter and Collector** while the role is not Off.
- One settings window. Reporter's pages come first: General, Coding Agents, Summaries. Then **Collector**, with the role and this computer's own settings of it, and while it is not Off: Paired Machines, GitHub and GitLab, Notifications, Time Limits.
  - *As built:* the page **Collector** has the role, Primary, Secondary or Off, the collector's state, and its name, address and port. Changing the role starts or stops the collector at **OK**, and a change that needs a restart restarts it.
- On a secondary the copied pages are shown in grey, with the name of the primary and when they were last copied.

### Settings through the API

The collector's settings window changes the collector in its own process today. From the app they go through the API, which the copying needs as well, and which gives a collector without an icon its settings in the UI.

| Request | What |
|---|---|
| `GET /settings` | the [shared settings](#what-is-copied), with a `revision` that grows with each change; `role`, and for a secondary `primary` (its name and fingerprint) and `copied_at`. Tokens are left out, except [for a secondary](#becoming-a-secondary) |
| `PUT /settings` | changes `rules`, `notify` or `ntfy`. Counts at once. *As built:* `ntfy` only with the owner's token, as where it sends is what leaves the network |
| `GET`, `PUT /settings/own` | this collector's own: name, address, port, role. Only for the owner, as `/pairing`. Answers whether it has to start again |

The categories, the names of accounts and the tokens keep [the requests they have](protocol.md#api). The stream gets an event `settings`, empty: they have changed.

*As built:* `PUT /settings/own` takes only the role there is, or `primary` on a collector that is not a secondary: becoming a secondary or the primary is not done through it. The app does not send the role through it: an Off collector is not running to answer. The role is kept as `role` in the collector's own `config.json`, which the app reads and writes itself, so it knows the role while no collector runs. It changes only that key, and leaves the rest of the file as it is.

### From the two apps of today

At the first start after the upgrade, while the collector's `config.json` has no `role`. *As built,* with two rows more than planned:

| Before | Then |
|---|---|
| the old app's entry at sign-in is on | Primary. Its entry goes, and the app is put at sign-in, unless its own entry is there or was turned off in the system's settings |
| the collector runs, as when the 0.4.0 app still runs | Primary. The one that runs is taken over |
| the entry was turned off in the system's settings | Off. The entry goes |
| it is installed but does not start by itself | Off. Its data stays, and the page **Collector** says that it is there |
| there is a Windows service | Off here, and the service goes on |
| no collector | Off |

The role is then written, and the file made when there is none. When it cannot be written, the role counts for this run only and the entry stays, so the next start tries again. Its folder, its key and its port stay, so every paired computer stays paired. The headless collector takes a `config.json` without a role for a primary's, which keeps servers and containers as they are.

*As built,* the headless collector refuses the 0.4.0 app's request to give way, so that app ends during an upgrade instead of taking the collector over. `highraven-collector autostart on` is refused, and `off` and `status` stay, for the old entry. The installers start Reporter's app where the old collector app ran or started at sign-in, so the first start happens at once.

## Primary and secondary

- **The primary** is the collector of today: every computer reports to it, its settings count, and it is always on.
- **A secondary** gets the events of its own computer all the time, as Reporter [sends to every paired collector](design.md#delivery). So its board is ready at the moment it is needed, with its history. The primary gets later what it missed.
- **On the computer itself** the primary is the main one in the list, and the secondary comes after it. Going over and coming back are [what they are today](design.md#the-main-collector).
- **Offline, only this computer's sessions show.** Those of the others are on the primary.

**One root.** A collector that is a secondary refuses to be copied from, so there can be no chain and no circle. The app cannot see two primaries that know nothing of each other. A computer can still be paired with both, as today, but a secondary has one of them, by its fingerprint, and never changes to another by itself.

**Two homes** need no more than this. When one private network joins them, one primary serves both. When not, a computer that stays in the second home can be a secondary that [takes other computers](#a-secondary-for-other-computers).

### What is copied

| Copied, read-only on a secondary | This computer's own |
|---|---|
| categories with their order and colours, and the projects' defaults | role, and which collector is the primary |
| names of accounts | name, address, port |
| time limits (`rules`) | whether it takes other computers, and the ones paired with it |
| which notifications there are (`notify`) | its key |
| tokens for GitHub and GitLab | `ecapplog` |

- **A change on a secondary is refused** with 409 `read_only` and the name of the primary, whoever asks: the app, the UI, or another computer. The UI turns those commands off and says why.
- **The primary's category IDs are taken over,** so a session's category means the same on both.
- **ntfy is not copied.** Its server is usually on the home network, and two collectors would both send.
- Dashboards are not the collector's. They stay on each computer.

### Copying

- The secondary opens the primary's stream with a token of its own. It asks for the settings at the start of each connection, and again at each `settings` event, and takes over the whole set in one transaction. A set with something wrong in it changes nothing and is named in the log and in the settings window.
- Without the primary it goes on with the last copy, for as long as that takes.
- It is written to the collector's own files, with the tokens readable by the owner only, as today.
- A primary that is too old to know `/settings` answers 404: the secondary says that it needs an upgrade. Keys that the secondary is too old to know are kept and not used.
- *As built* (step 3 of M15), as [protocol.md](protocol.md#how-a-secondary-copies) says: the collector reads its primary's token and addresses in `reporter/collectors.json` itself, as a program of the same user, and finds it with the code that Reporter finds collectors with. The secondary's own categories go at its first copy; a session given one by hand keeps it where the primary has one of the same name, and otherwise follows its project's default again. Taken back, it waits 15 s for a newer token before it deletes the copied tokens for GitHub and GitLab. The page **Collector** of the settings window says how the copying goes, when it copied last, and why not.

### Sessions' marks

Archiving a session or giving it a category is not a setting, and I want to tidy the board on a trip too. So these marks can be changed on a secondary:

- Each mark made by hand has its time. A secondary sends its own when the primary is back, and takes the primary's for the sessions it has. **The latest one counts.**
- Only for sessions of its own computer.
- A mark for a session that the primary does not know yet waits until its events have arrived, 30 days at most.
- What the clocks archive is never sent: each collector does that by itself.

| Request, on the primary, for a secondary only | What |
|---|---|
| `GET /marks?since=…` | the marks of the sessions of its computer that changed since then |
| `POST /marks` | `{"marks": [{"session", "archived", "category", "at"}]}`, answers which sessions it does not know |

*As built* (step 4 of M15): the wire is in [protocol.md](protocol.md#marks). Of each kind of mark the latest counts, and a tie goes to the primary's. "Its own computer" is the sessions whose machine has the name that the computer was paired with. A category given by hand before this version has the time of the session's last event; an archive from before is no mark, as it cannot be told from one of the clocks. The secondary keeps which of its marks the primary has not taken, and the `since` of its next `GET /marks`, and [sends and takes them](protocol.md#how-a-secondary-sends-and-takes-them) over the connection that it copies on: when the stream opens, after the settings, 2 s after a mark made on it, and every 5 minutes. A primary whose mark wins over one that a secondary sent gives its own again, so that both end the same.

### Becoming a secondary

1. The computer is [paired](design.md#pairing-a-machine) with the primary. At the end, **Connect to a Collector…** offers **Work without it too**: a secondary here, with a copy of its settings and tokens. Later it is **Secondary** on the page **Collector**.
2. The primary asks: "Let Laptop work as a secondary? It gets a copy of the settings, with the tokens for GitHub and GitLab." During pairing it is a tick beside **Allow**.
3. The yes gives the computer a third token, for its collector. It opens reading the settings with the tokens, the marks, and a stream of nothing else.

- **The yes is the primary's owner's alone,** as for pairing. The UI's token of a paired machine does everything else, but with it nobody can get the tokens. Where there is no screen, `highraven-collector machines allow-secondary <number or name>` gives it.
- **A collector that was used before** has settings of its own. The question says that the primary's take their place. Sessions keep their category where the primary has one of the same name.
- **Taking it back,** or removing the machine: the secondary is told, deletes the copied tokens, and keeps the rest. **One that is lost or offline keeps them,** so the question on the primary says to revoke them at GitHub and GitLab too.
  - *As built:* it stays a secondary, with its settings read-only, and copies nothing more until its computer has a new token. The page **Collector** says why it copies no more, and that what the user can do is Off or **Make This the Primary…**; the icon's menu says it too. It also deletes [the list of the primary's machines](protocol.md#what-the-old-primary-prepares) (step 1 of M17).

*As built* (step 2 of M15): the wire is in [protocol.md](protocol.md#a-secondarys-token). The machine asks with `"secondary": true` when pairing, or later with `POST /machines/this/secondary`; the primary's tick is off at first and shows only for a machine that asks. The owner also gives it in **Paired Machines…** (**Allow as Secondary…**, **Take Back Secondary…**), or with `machines allow-secondary` and `machines deny-secondary`. The machine keeps the token beside its other two in `reporter/collectors.json`. Taken back, the token gets 401 `revoked` and its stream `revoked`; removed, `removed`, as the machine's other tokens. The copying is [below](#copying).

*As built* (step 7 of M15): **Work without it too** is a tick on the first page of **Connect to a Collector…**, below the list, off at first, as the question goes with the first message of pairing. Ticked, a line says what it means, and that this computer's collector loses its own settings when it ran before. Once paired, a machine that got the token is made a secondary of that collector and its collector started, or started again; one whose owner did not tick it is paired all the same, and the dialog says so and where to ask again. Only Reporter's app offers it, not the UI, and not while the collector runs as a service. On the page **Collector**, **Secondary** shows **Copies from:** with the collectors that this computer is paired with, but its own; each is asked `GET /settings`, and a secondary (which says so with 503 `others_off` while its switch for other computers is off), one too old for `/settings` or one that refuses this computer is greyed with the reason. **OK** asks again: `GET /settings`, then `POST /machines/this/secondary` every 3 s, with the window open and saying that it waits for the yes, until `allowed`; then the token goes into `reporter/collectors.json`, and `config.json` gets `role`, `primary` (`copied_at` only stays for the same primary) and no `other_computers`. Cancel stops asking; the question stays on the primary. On a secondary, **Primary** is not offered here, which is **Make This the Primary…**.

### When it works, and when it is quiet

A secondary always stores events, keeps the states and decides about notices; the UI [shows only those of the collector it follows](design.md#notifications-with-two-collectors). It asks GitHub and GitLab only while somebody follows it, or every token would be used twice at home.

- A program that follows a collector says so: `PUT /following` with `{"following": true}`, which counts for as long as its stream is open. The primary needs no such word.
- When the first one follows, the poller asks at once. What it sees for the first time [never notifies](collector.md#notices).
- *As built:* a follower is a token, which counts while a stream of it is open ([protocol.md](protocol.md#following)). The UI sends it for the collector that it shows, after each `reset`, and `false` to the last one when it moves or is paused. Reporter's app shows no board, so it does not follow. While quiet the poller asks nothing at all, not even whether a token works, so the tokens show as new until somebody follows. What changed meanwhile [follows the rules](collector.md#notices) of a collector that was off.

### When the primary is gone for good

**Make This the Primary…** on a secondary makes the copy its own, and its settings can be changed. It keeps its key and its history. When several computers have a secondary, I choose one.

**The other computers move to it** without pairing again ([M17](milestones.md#m17-moving-to-a-new-primary), the wire and the threats in [protocol.md](protocol.md#moving-to-a-new-primary)), because the old primary prepared it while it was there:

- **Each computer knows the secondaries,** by name and fingerprint, as the primary tells them to every computer that is paired with it. So a stranger cannot call itself the new primary.
- **Each secondary knows the computers:** the names, the hashes of their tokens, and which of them may be a secondary are part of the copy. It accepts nobody by them until it is the primary.
- **A computer asks once:** "Laptop is the new primary, in place of Home. Use it from now on?" With the yes it shows its old tokens, gets new ones, and the new primary takes the place of the old one in its list. A secondary copies from the new one from then on.
- **What waited for the old primary goes to the new one,** so what happened since the old one was lost is not.
- **The history of the other computers before that is lost** with the old primary: a secondary has only the sessions of the computers that report to it. A backup of the old collector's folder brings back everything, with its key, and then nobody has to move.
- A computer that was never told of the secondaries pairs as with any new collector.

*As built* (step 6 of M15), before the other computers can move:

- **Make This the Primary…** is a button under the role on the page **Collector** of a secondary, but not while the collector runs as a service. It asks first, and says what happens: the collector stops copying and keeps what it has, the sessions, the settings, the categories and the copied tokens for GitHub and GitLab, as a primary needs them to poll, and the click was the choice to keep them; its settings are its own from then on; it is reached from the network as its settings say; the other computers are not moved, and pair with it as with any new collector; and while the old primary answers, it is asked first. *As built* (step 5 of M17), see below.
- **The yes** writes `config.json`: `role` `primary`, and `replaces`, the old primary's name and fingerprint with `since`, in place of `primary` and `other_computers`. `replaces` is for [the move](protocol.md#a-computer-moving) of M17, and nothing reads it yet. The rules and notices that the secondary kept unused, as its primary knew more of them, go, as a primary refuses those. The collector then starts again, and the window shows its settings as changeable once it answers.
- **What it kept for the old primary goes** as it first starts as the primary: whose category IDs these are, so the categories are its own; the `since` of its next `GET /marks`; and which of its marks the old primary had not taken, as they would go to no collector now. Its sessions and their marks stay.
- **The list of the primary's machines** that a secondary keeps ([step 1 of M17](protocol.md#what-the-old-primary-prepares)) stays: it is what a new primary accepts the other computers by when they move, and nothing accepts anybody by it before that is built.
- **This computer** uses it as its main collector from then on, so that its own dashboard follows it. The old primary stays in its list, and still gets its events while it is there.
- Without a screen there is no command: `config.json` is changed by hand as above, and the collector does the rest as it starts.

**There is still one root:**

- While the old primary answers, as when the collector moves to a new computer, it is asked to step down first. It becomes a secondary of the new one, and the computers move in the same way.
- When it comes back later, the new primary, which tries its old address and discovery for 30 days, tells it. The old one then takes no changes of its settings, and asks on its own computer whether to be a secondary or Off.

*As built* (step 5 of M17, the wire in [protocol.md](protocol.md#stepping-down)):

- **Make This the Primary…** asks the old primary first, while this computer has a secondary's token there and it answers: the page says that it waits for the yes there. A no leaves this collector a secondary, and the page says so. When the old primary stops answering meanwhile, **Make It the Primary Anyway** does what it did before. One that does not answer at all, or took the token back, is not asked: the collector becomes the primary at once.
- **On the old primary's computer** the icon says which collector asks, and its menu opens **Paired Machines…** at it, where **Step Down…** asks the question: the old one then becomes the new one's secondary, or is turned off, or refuses. One that has no Reporter beside it can only be turned off. Without a screen, `highraven-collector step-down <number or name>` answers.
- **With the yes** its settings cannot be changed any more, and every computer that reports to it is told where it went (`moved`). Its app starts it again as the new one's secondary 30 s later, or stops it. The computers themselves move with [step 3](protocol.md#a-computer-moving), each after a yes on it.
- **One that comes back later** is told by the new primary, once a minute for 30 days, and asks only "secondary, or Off?": it takes no changes of its settings until then, and still takes the events of its computers.

## A secondary for other computers

For a second home, or a trip with two laptops. **Let other computers report to this one** is a switch on the page **Collector** of a secondary, off at first.

| | Off | On |
|---|---|---|
| Listens on | this computer only | the address and port of its settings |
| Answers discovery | no | yes, and the list calls it a secondary of its primary |
| Pairing | its own computer, by itself | others too, [with the number](design.md#pairing-a-machine) |

- **Its list of machines is its own.** Being paired with the primary gives nothing here, and the other way round. Turned off, the list stays and those computers find nobody. Their events wait, 30 days at most, until it is on again.
- **They are ordinary computers:** it is the main collector in their list, or stands in for theirs. They see and mark sessions on it, but its settings are read-only for them too, and they never get its tokens.
- **Their sessions and marks stay there,** and never reach the primary. A computer that should show on both is paired with both.
- **They can have a secondary of their own** only from the primary, so only when they are paired with that one.
- **It works while any of them follows it,** also while its own computer follows the primary.
- When it leaves, they have no board. So the computer that stays is the better one for it.

*As built* (step 1 of M16):

- **The switch** is `"other_computers": true` in the secondary's `config.json`, which the owner changes through [`/settings/own`](protocol.md#its-own-settings), and the page **Collector** while the role is Secondary. It counts after a restart, which **Save and Restart** makes. A primary has no such switch.
- **On,** it listens on the address and port of its settings, discovery answers as a primary's does, with `"secondary_of"` and the primary's name ([collector.md](collector.md#discovery)), and the app shows **Pair a Machine…** where it is reached beyond loopback.
- **Off,** it listens on loopback alone and answers discovery on this computer only. Opening pairing is refused, and so is the token of any computer but its own, with 503 `others_off`, in case something such as a forwarded port still reaches it: not 401 or 403, so the computers stay paired, and their events wait.

*As built* (steps 2 and 3 of M16):

- **The list of collectors to pair with,** in **Connect to a Collector…** of Reporter's app and of the UI, and in `highraven-reporter pair`, names a secondary as "Laptop, secondary of Home". Picked there, **Work without it too** is off and greyed, with a line that says why and to connect to its primary for that; it comes back as it was for any other choice. An address that was typed says nothing before pairing, as discovery alone tells it and the answer to `/healthz` is the same for all: so the tick goes with it, the secondary pairs the computer as any other, shows its owner no tick and gives no token ([protocol.md](protocol.md#a-secondarys-token)), and the dialog then asks it `GET /settings` and says that it is a secondary itself, which is never copied from, and that this computer's collector stays as it was. Asking the address first would need a request that strangers may make, for nothing that pairing does not settle.
- **What the others may change** is what the computer's own UI may: the copied settings nobody (409 `read_only`), ntfy, its own settings and pairing only its owner, on its own computer, and the marks of any session everybody. The UI shows the copied settings in grey with the name of the primary, as it reads `GET /settings` with whatever token it has. On a secondary, **Paired Machines…** has no **Allow as Secondary…**, and the collector refuses to make a secondary of a secondary however it is asked.
- **Its poller** goes by [`/following`](protocol.md#following), which counts each computer's UI as one follower, its own or another's: it asks while any follows, and stops when the last one leaves or sends `false`. `tst_collector` goes through it with two of them.

*As built* (step 4 of M16), the limits:

- **Their sessions never reach the primary:** a secondary sends its primary nothing of sessions, only its own computer's [marks](#sessions-marks). The others' events reach the primary only from their own Reporter, when they are paired with it too.
- **Nor do their marks.** Two computers can have the same name, so the name that the secondary's computer was paired with is not enough: each session keeps whether an event of it came with another computer's token, and a secondary never sends the marks of those sessions, nor takes the primary's for them, whatever their name. One such event is enough, also for a session of this computer.
- **It cannot be copied from:** every request of a secondary's token is answered 409 `read_only`, naming its primary, the stream too, and it gives no such token (above). A collector with a token from before, when it was a primary, says that the copy failed as this is a secondary itself, as one with its switch off does, and the app greys it.
- `tst_secondarylimits` goes through them with the three collectors as the real programs: the primary, a secondary that takes other computers, and the collector of another computer with the name of the secondary's own.

## Security

What changes in [Security and privacy](design.md#security-and-privacy):

- A collector gives its tokens for GitHub and GitLab to one kind of caller, a secondary that its owner has allowed, over the connection that is checked by fingerprint. They are then on that computer too, readable by its owner only.
- From M17 on, a secondary also has the names of the computers that are paired with the primary and the hashes of their tokens. A hash lets it recognise a computer, not act as one.
- From M17 on, every computer that is paired with the primary has the names and fingerprints of its secondaries, and a secondary names its collector's fingerprint to the primary. A computer that moves shows its old tokens to the new primary alone, over the connection that is checked by fingerprint. [protocol.md](protocol.md#moving-to-a-new-primary) has the wire and [what could go wrong](protocol.md#what-could-go-wrong).
- A secondary that takes no other computers listens on loopback alone. Today's collector on a laptop listens on every address.

## To check first

On real machines, before M14 is built, as each could change it. What was seen, and the steps of those still open, are in [platforms.md](platforms.md#one-app-m14): the time and memory on Windows and macOS, what ending does to the collector on Windows, the Windows firewall and the local network on macOS are checked; a real sign-out on Windows and the old entry at sign-in on macOS are not yet.

- **macOS:** whether the question about the local network is asked for a collector that another app started, under which name, and whether it counts after an upgrade. Whether the old collector's entry at sign-in can be taken away by the new app, or only by the old one.
- **Windows:** the firewall asks by program, so the headless collector is a new one for it, and other computers may be shut out until somebody answers. Whether the collector closes its database properly at a sign-out when it has no window and the app ends at the same moment.
- **Both** (checked): the time and memory of a collector beside every Reporter, on a secondary with 35 days of one computer's events.

*As built:*

- **The Windows firewall.** The setup is per user and adds no rule, as that needs an administrator. Windows asks the first time the collector listens on the network, now under the name "High Raven Collector", as the programs carry a description. Until somebody answers, other computers get no answer at all. An upgrade from 0.4.0 asks once more, as its rules are for a program that is gone.
- **The local network on macOS.** The permission is the app's, under its name, as the collector runs inside its bundle. It is asked at the first answer to discovery, and kept over upgrades.
