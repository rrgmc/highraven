# Milestones

The order of work for the first version of [the design](design.md). Tick a milestone in the change that finishes it, and add a short **As built** note where the result differs from the documents; then correct the documents themselves.

| | Milestone | Needs |
|---|---|---|
| [x] | [M0 Checks](#m0-checks) | real machines, and a person at each |
| [x] | [M1 Skeleton](#m1-skeleton) | |
| [x] | [M2 Protocol and collector](#m2-protocol-and-collector) | M0 (live stream), M1 |
| [x] | [M3 Hook and the watcher](#m3-hook-and-the-watcher) | M0 (hook), M2 |
| [x] | [M4 Pairing and several collectors](#m4-pairing-and-several-collectors) | M3 |
| [x] | [M5 UI: dashboards and layout](#m5-ui-dashboards-and-layout) | M1 |
| [x] | [M6 UI: panels](#m6-ui-panels) | M2, M5 |
| [x] | [M7 Trays and notifications](#m7-trays-and-notifications) | M0 (tray), M3, M4, M6 |
| [x] | [M8 GitHub and GitLab](#m8-github-and-gitlab) | M3, M6 |
| [ ] | [M9 Packages](#m9-packages) | M7 |
| [ ] | [M10 Other agents](#m10-other-agents) | M3, M6 |
| [ ] | [M11 Custom notifications](#m11-custom-notifications) | M7 |
| [ ] | [M12 Phone and tablet apps](#m12-phone-and-tablet-apps) | M4, M6, M7 |
| [ ] | [M13 Account usage](#m13-account-usage) | M3, M6 |
| [x] | [M14 One app](#m14-one-app) | M7, M9 (the installers) |
| [x] | [M15 Secondary collector](#m15-secondary-collector) | M8, M14 |
| [x] | [M16 A secondary for other computers](#m16-a-secondary-for-other-computers) | M15 |
| [x] | [M17 Moving to a new primary](#m17-moving-to-a-new-primary) | M15 |
| [x] | [M18 Stale task lists](#m18-stale-task-lists) | M6 (M10 is not needed) |
| [x] | [M19 Hours settings and idle](#m19-hours-settings-and-idle) | M6 |
| [x] | [M20 A second status, and work after a turn](#m20-a-second-status-and-work-after-a-turn) | M19 |
| [ ] | [M21 Sessions elsewhere](#m21-sessions-elsewhere) | M3, M6; optional, not planned |
| [ ] | [M22 Keeping the screen on](#m22-keeping-the-screen-on) | M5 |
| [x] | [M23 Session layouts](#m23-session-layouts) | M6 |
| [x] | [M24 Session layouts on phones and tablets](#m24-session-layouts-on-phones-and-tablets) | M12 (V3, V4), M23 |
| [x] | [M25 Attention and ongoing sessions](#m25-attention-and-ongoing-sessions) | M15, M19, M20; M12 (V3, V4) for the phones |
| [x] | [M26 Seen and unseen](#m26-seen-and-unseen) | M15, M25; M12 (V3, V4) for the phones |
| [ ] | [M27 A session list under an icon](#m27-a-session-list-under-an-icon) | M7, M23; only the probe, not decided |
| [x] | [M28 The dashboard as a library](#m28-the-dashboard-as-a-library) | M5, M6 |
| [ ] | [M29 Muting a project](#m29-muting-a-project) | M15, M25; M12 (V3, V4) for the phones |

No milestone is tested on a Linux desktop ([decision](design.md#decisions)): there, code only has to build. The headless collector is tested on Linux, in a container.

M0 comes first, because each of its checks could change the design. M5 depends only on M1, so it can run beside M2 to M4.

## M0 Checks

Small throwaway programs, run on real machines.

- **Hook:** its time from process start to the event's arrival, on Windows and macOS. The mark to meet is p50 35 ms and p99 60 ms on Windows, which a small native program reached ([claude-code.md](claude-code.md#forwarding-time)). No event is lost with the watcher stopped, during `claude -p` on macOS, or when a session closes on Windows.
- **Live stream:** Qt's HTTP server in a container with no display, over HTTPS with the key checked by fingerprint, with several clients connected for hours, some of them dropped without closing.
- **Tray and notifications:** on Windows and macOS: the icon, its menu, and a click on one of several notifications opening the right session. On macOS, also what a headless watcher can show.

| Check | Windows | macOS | Linux |
|---|---|---|---|
| Hook: time | [done](claude-code.md#forwarding-time) | [done](claude-code.md#forwarding-time) | not asked for |
| Hook: nothing lost | [done](claude-code.md#how-hooks-are-killed) | [done](claude-code.md#how-hooks-are-killed) | not asked for |
| Live stream | short run [done](platforms.md#the-http-server) | not asked for | [done](platforms.md#the-http-server) in a container, over four hours |
| Tray and notifications | [done](platforms.md#windows) | [done](platforms.md#macos): the tray version notifies, a headless one does not | not tested; the probe builds |

The programs are in `probes/m0`, each with its driver.

Done when each check has its answer written down, in [claude-code.md](claude-code.md), [platforms.md](platforms.md) or here, and the design is changed where an answer calls for it.

## M1 Skeleton

- The repository: CMake with presets, the Qt setup scripts, the `LICENSE` (the GPLv3 then, [now MIT](design.md#the-license)), formatting, and the commands in `AGENTS.md`.
- The libraries, split so that headless code never sees the GUI: the protocol, the watcher, the collector, the UI, and the platform code behind its own headers.
- All six executables, each starting and printing its version, with the `--data <folder>` test mode.
- Qt pinned at 6.10.3, as in the other apps.
- No CI at first: every check runs locally, on Windows, on the Mac, and for Linux in a container (`task linux`). The address and thread sanitizers run in that container and on the Mac. Since M9, CI tests each change (`.github/workflows/ci.yml`).
- The check that the headless programs link no Qt Gui or Widgets, and that the hook links no Qt at all.

**As built** (checked on Windows 11, on macOS 27.3 with Apple silicon, and in a Debian 13 container; the Intel half of the macOS programs is built but has not been run):

- The libraries are `hook` (no Qt), `protocol`, `platform/core`, `platform/gui`, `watcher`, `collector` and `ui`, each with its tests in a folder of its own.
- [The test mode](design.md#files-and-the-test-mode) moves one folder that everything hangs from. All apps keep their files there, not only the watcher and the hook.
- The watcher and the collector start, take their lock, and stop cleanly when asked. The tray programs do the same with no icon yet (M7). A second UI is not stopped yet: that comes with the message that shows the first one's window (M5).
- A program that finds its twin running says so and exits 0. Taking over from a headless watcher comes with M7.
- The hook does nothing but `--version` until M3.
- The link check reads the imports of the built programs and of the Qt libraries they load. Two tests see that it fails when it should.
- The thread sanitizer runs with [a Qt built for it](platforms.md#the-thread-sanitizer).

## M2 Protocol and collector

Headless, spoken to with test clients.

- The neutral events with IDs, the states and their rules ([protocol.md](protocol.md)).
- Storage with numbered migrations, the clocks (stuck, stale, archive, pruning), categories, the feed, the working time, and the hourly digest, which the Hours panel of M6 shows ([collector.md](collector.md)).
- The API and the live stream.

Done when a recorded log of several days of real sessions replays into the states, times and feed expected for it, whatever order late events arrive in, and when sending every event twice changes nothing.

**Not tried:** the same replay with a real log of several days. The one at hand held 34.5 hours (7,201 events, 166 sessions). It gave the expected board in order, late, shuffled, twice and across restarts, and so does an invented log of four days, which is a test for good (`tst_replay`). `HIGHRAVEN_REPLAY_LOG` gives that test a real log from outside the repository.

**As built** (checked on Windows 11, on macOS 27.3 and in a Debian 13 container):

- [A session is worked out, not stored](collector.md#storage): one function of its events in the order of their time, and of the clock. That is what makes the order of arrival not matter.
- [The digests are not stored either](collector.md#hours-and-the-digest), so a late event corrects its hour.
- The log is kept 35 days, longer than a queue can wait ([late events](collector.md#late-events)).
- `AccessList::accessOf` is the one place that says what a token may do.
- Left for their milestones: HTTPS, pairing and `/machines` (M4), deciding and sending notices (M7; their store, route and stream event are there), the forges (M8; `Board::endCiWait` is what the poller calls).
- The server is behind an interface of our own (`src/collector/HttpServer.h`), so Qt's can be replaced.

## M3 Hook and the watcher

Headless.

- The hook, the hand-over and the spool.
- Claude's adapter, with `install`, `uninstall` and `status` for its hooks ([watcher.md](watcher.md#commands)).
- The session queues, the session cache, the throttle, projects, repositories, pull request links, CI waits, tokens and summaries.
- The offline queue to one collector.

**As built, the first part** (what needs neither the neutral events nor a collector):

- The hook, the hand-over, the spool and the watcher's receiving side work together: 830 real hooks, 300 at once, with the watcher running, stopped, restarted, absent, slow and busy, and each event arrives exactly once (`tst_nothinglost`). The [times](claude-code.md#forwarding-time) are well under M0's.
- The receiving side gives each event to a `HandOverSink`, which the session queues are.
- `ClaudeHooks` installs, removes and checks the hooks in a config folder. It was only tried on scratch folders.

**As built, the second part:**

- A scripted day runs through the real hook, the watcher and collector (`tst_scriptedday`, about 5 s): 30 sessions with subagents, questions, a CI wait, an error and ends; the collector stopped and started; the watcher started by a hook, killed, stopped on purpose, and frozen while hooks call; events from nine hours earlier, as after a night's sleep. Every event arrives once, and every session ends in the right state.
- It found one fault: a watcher killed while it held a turn's end lost it, and the session stayed "working". What takes longer than 20 ms is now in the spool meanwhile. Only what was answered in the last 20 ms before such an end can still be lost.
- The hook sends only while the watcher holds its lock, so a program that takes the port after a crash gets nothing.
- The queue on disk is a class for one collector, and the watcher makes one for each in its config. M4 adds how they are found and paired.
- Real sessions of `claude -p` on Windows gave the right events, tokens, an automatic summary, and a summary and a link sent from inside the session ([claude-code.md](claude-code.md#seen-with-the-watcher)).
- Left for M7: `autostart`, and starting the watcher through its logon entry or the tray version. Until then a hook starts the headless one, and nothing shows notifications.
- On macOS the same day runs through, and besides it was tried that the watcher outlives its terminal, that a summary's `claude` ends with all it started, at its limit and when the watcher stops, and that `claude` is found with the short `PATH` that launchd gives. That last one was an imitation, not a real launchd job.
- Not tried: a real sleep of the machine, an interactive session, the Desktop app, and the skill inside a real session.

**Trying it for a day** (Windows; on macOS the same without `.exe`):

1. Build, and copy the programs out of the build folder, with the Qt files beside them, to a folder of their own: `<programs>`. The hooks point there, and a build cannot replace programs that run.
2. Start `highraven-collector run` in a terminal, and leave it open. Without a `config.json` it listens on every address, so Windows may ask about the network; `{"listen": "localhost"}` in `~/.highraven/collector/config.json` keeps it to this computer.
3. The watcher pairs with a collector on the same computer by itself. To try automatic summaries, which use the account's allowance, write `{"summaries": {"automatic": true}}` to `~/.highraven/watcher/config.json`.
4. For each Claude account, **Coding Agents** in the settings of the collector's icon, or: `highraven-collector install --dir <config folder>`. Other hooks in the file stay, and the old file is kept beside it.
5. `highraven-collector start`, then work in new sessions. `highraven-collector status --dir <config folder>` shows the queue, the last error and the hooks.
6. See the states in the UI, `highraven`. Stop and start each program now and then, and let the machine sleep.
7. To undo it: `highraven-collector uninstall --dir <config folder>` for each account, then `highraven-collector stop`, and delete `highraven-summary` and `highraven-progress` in `<config folder>/skills`.

Done when a day of normal work on Windows and macOS shows the right states, with no event lost across a restart of the watcher, a restart of the collector and a machine going to sleep.

## M4 Pairing and several collectors

- Keys, the certificate, [pairing](design.md#pairing-a-machine) by comparing a number, revoking, and HTTPS checked by fingerprint.
- The list, discovery, a main collector for each computer, and a yes before another one is used.
- A queue per collector, with the 30 days and the size limit.

**As built, the first part** (what stands alone, in `src/secure` and `src/discovery`; checked on Windows 11, on macOS 27.3 and in a Debian 13 container):

- The collector's key and certificate (`CollectorIdentity`), made by each system's own cryptography. A missing or damaged part is an error, never silently a new collector.
- `PinnedClient` sends nothing before it has checked the server's fingerprint. A test server that keeps every decrypted byte got none from a client that expected another key.
- [Pairing](protocol.md#pairing) as pure logic for both sides, `MachinePairer` that runs the machine's side over HTTPS, and the way for the collector's own machine. The tests put a program in between, one that passes everything on and one with values of its own, and replay, change and delay messages.
- **Both users have to say yes,** not only the collector's ([why](protocol.md#why-it-is-like-this)).
- [Two tokens](protocol.md#tokens) for each machine, kept as hashes.
- [Discovery](collector.md#discovery): the responder and `CollectorSeeker`. Only tried on loopback and with invented networks, never with a real broadcast.
- What the systems' TLS does is in [platforms.md](platforms.md#tls). On Windows, Schannel leaves a copy of the key, which the collector has to delete (`removeStoredKey`).

**As built, the second part** (checked on Windows 11, on macOS 27.3 and in a Debian 13 container, and not yet between two computers):

- The collector speaks HTTPS on every address, or only on the one that [`listen`](collector.md#configuration-and-commands) names, and has the `machines` table, `/machines`, `/pairing`, discovery, and the `pair` and `machines` commands. Plain HTTP and the token set by hand are gone.
- [A guard in front of Qt's server](protocol.md#what-a-stranger-can-make-it-hold) limits what a stranger can make it hold.
- `src/paired` is what the watcher and the UI share: the list of collectors, the connection to each, the ranking, and pairing from the machine's side. `CollectorWatch::currentChanged` tells that another collector is followed, and [M7's notifications](design.md#notifications) go by it. The UI has the same in `CollectorChoice::currentChanged`.
- `src/dialogs` has the dialogs, which the UI and the menus of the trays open: `ConnectDialog`, `CollectorsDialog`, `MachinesDialog` and `PairMachineDialog`.
- `tst_severalcollectors` runs two collectors and a watcher as the real programs on loopback: paired by the commands, the preferred one stopped and back with nothing doubled, a collector with another key at a known address, a machine removed and paired again, and a changed port found by discovery.
- Measured on macOS with the real programs on loopback: when the preferred collector stopped or was killed, the UI showed the other one after 1 s. The watcher took 15 s there, as a test copy has no notifications and so no stream whose end it notices. With them on it moves at once too (`tst_shownnotices`). Both left a frozen one after 21 s. The way back took 61 to 80 s, the steady minute included.
- **[The main collector](design.md#the-main-collector)** replaced moving to the next one by itself. `CollectorWatch::offered` says whom to ask about, `useInstead` is the yes, and `OfferBanner` asks in the main window. The times above are from before: the yes takes the place of the move, and the way back is the same.
- The notices of M7 come over the paired connections, a collector and a watcher on one computer pair by themselves, and the menus of both icons have the pairing dialogs.

**To try it between two computers** (nothing here was done on a real network):

1. On the collector's computer (A), start `highraven-collector run`. Windows asks whether it may use the network: allow **private** networks only. Without the question, add an inbound rule for the program, for UDP 47610 and TCP 47611, on private networks only. On macOS, allow incoming connections if it asks. The other computer needs no rule, and the network must be set as private in Windows.
2. On A, run `highraven-collector pair`, or choose **Pair a machine…** in the UI or in the menu of the collector's icon there.
3. On the other computer (B), choose **Connect to a collector…** in the UI or in the menu of the collector's icon. A must be in the list as open: that is the real broadcast, which has never been tried. If it is not, type A's address, which tells a blocked broadcast from a blocked port.
4. Compare the numbers, and say yes on both. A lists B, and B's UI shows A's sessions.
5. Give B a collector of its own (`highraven-collector run`). It pairs by itself, and takes the second place under **Collectors…**.
6. Take B off the network and work there for a while. After 10 s B's window says that A does not answer, and offers B's own collector. After a minute a notification says it too. Say yes in the window, and see that notifications come again. Back on the network, A gets what it missed, with nothing doubled, and B returns to it after about a minute. The next time it asks again: use **Use … Until … Is Back** in the menu of the collector's icon then.
7. Give A another address, such as with another network, and see that B finds it again within a minute or so.
8. On A, remove B under **Paired machines…**. B's UI says so at once. Pair it again, and see that A lists it once.
9. On B, in the settings of the app's icon, choose **Categories**, then **Copy…**.

Done when a laptop with its own collector is taken off the network, keeps a live board, and the home collector catches up on return with nothing doubled; and when a new machine is paired without copying or typing a key.

## M5 UI: dashboards and layout

- [Mirante's layout code](design.md#what-is-copied-from-mirante) with its tests, passing before the first panel is written.
- The dashboard tabs, the dashboard list, detached windows, storage, export and import, undo.
- A placeholder panel, and the unknown panel.
- One UI per user and data folder: a second start shows the first one's window.
- Window positions per monitor setup, and the macOS look ([the Qt 6 guide](platforms.md#from-the-qt-6-guide)).

**As built** (checked on Windows 11, on macOS 27.3 and in a Debian 13 container):

- A new panel kind is a `PanelType` and a `PanelWidget` (`mirante/dashboard/panels/PanelType.h` of [the library](design.md#the-dashboards-as-a-library) describes both), added to the `PanelRegistry` in `apps/highraven/main.cpp`. The Sessions, Activity and Hours panels are placeholders under the IDs they will have, so M6 replaces them without touching a dashboard's file.
- Dashboards are changed only through `DashboardStore`, which saves them and keeps the undo steps; the windows follow its signals. A panel's widget lives as long as it is shown: a filter, an edit of the layout, maximizing and detaching never make it again.
- [The channel to the running UI](design.md#one-ui) is in `src/platform/channel`, with no Gui, so the watcher can use it for a clicked notification (M7).
- Closing the main window ends the program, with its detached windows, which come back at the next start.
- The target `highraven_pictures` draws the windows to files, in both themes, without showing them: `cmake --build --preset <preset> --target highraven_pictures`, then run it with a folder.
- Dragging was tested with made-up drag events, not with a mouse, and bringing a window over from another virtual desktop or Space was not tried.
- On macOS these were checked in the real windows: the toolbar as one area with the title bar, About and Quit in the app's menu, Cmd+Q with a detached dashboard, light and dark changing while it runs, and a second start with the first window behind another app or in the Dock.

## M6 UI: panels

- The connection to the collector, one copy of the sessions for every panel, and the choice of collector.
- The session list with its filter form, grouping, categories and archive.
- Activity, Hours and the details window.

**As built** (checked on Windows 11, on macOS 27.3 and in a Debian 13 container):

- Everything that needs no widget is in `src/ui/data`, a library of its own (`highraven_ui_data`): the connection, the copy of the sessions, and the models of the lists. The widgets are in `src/ui/rows`, `src/ui/sessions` and `src/ui/panels`.
- [`CollectorChoice`](design.md#data-in-the-ui) gives the collectors and the one in use. M4 wrote the one that uses the paired collectors. The button in the window, its menu and the panels work with any.
- [Pull requests in a session](protocol.md#pull-requests-in-a-session) have their format in `src/protocol` and their place in the rows. M8 only has to fill them in.
- `{"do":"openSession","id":"…"}` opens the details window, for the notifications of M7.
- With 600 sessions in ten panels on the Windows PC, a change of one session costs each panel about 1 ms, and 5 to 6 ms to paint it. Filling all ten takes 55 to 80 ms (`tst_manysessions` prints them).
- `highraven_seed <folder>` fills the collector of a scratch data folder with invented sessions in every state. `highraven_pictures` draws the panels, the forms and the details window with the same ones.
- macOS has a Window menu in every window (Minimize, Zoom, Bring All to Front), which the others do not.
- On macOS the programs themselves were tried with a scratch folder: the panels fill, a collector that ends or is killed is shown at once and found again, and `openSession` brings the details window to the front, also with every window in the Dock and another app in front.
- Dragging a session was tested with made-up drag events, not with a mouse.

## M7 Trays and notifications

- Both tray apps, and starting at logon, with the native icon on macOS, and the tray tried again while the taskbar starts.
- A window that a click opens comes to the current virtual desktop or Space.
- The [notification rules](collector.md#notifications) on the collector, and the watcher's native notifications, with a click opening the session in the UI, also when the UI is already running (M0 only tried opening another app, not handing it a session on macOS). On macOS from the tray version only. One simple look; custom ones are M11.
- ntfy.

Done when a question left unanswered for a minute shows one notification on the machine in use, on Windows and macOS, also right after moving to another collector.

**As built** (tests, and on macOS 27 both icons for a moment with a scratch folder: no notification, registry value or logon entry was made for real):

- [The rules](collector.md#notifications) are decided from the events and a clock that is passed in. [ntfy](collector.md#ntfy) was tested against a fake server only.
- **Only the machine in use shows the notification** ([how it is chosen](collector.md#the-computer-in-use)), and each wait shows once. A setting makes every machine show it. Tested with two watchers on one real collector in one process. How long ago a machine was used was passed in by the tests; the real time was not tried on two machines.
- A notice stayed when its wait ended. Since December 2026 [it goes](design.md#notifications).
- [After a move](design.md#notifications) nothing has to be connected first, since the UI listens to every collector. Tested between two real collectors in one process, over the paired connections of M4.
- [The tray version takes over](design.md#the-watcher) from a headless one while hooks call, and loses no event (`tst_scriptedday`). On macOS it was also tried with the real programs, while 1,519 hooks ran: both changes took under a second, and no event was lost.
- [Starting at logon](platforms.md#starting-at-logon) uses a LaunchAgent on macOS, not `SMAppService`, which needs a signed app.
- `highraven:session/<id>` opens a session from a click on Windows.
- Every test runs with `HIGHRAVEN_NO_SYSTEM` set, which keeps our programs off the notifications, the registry and the logon entries. So does `--data`.
- **Not tried:** a hook on a Mac in a session with no desktop, such as over SSH. It starts the tray version there too, which may not be able to run; the events then wait in the spool.

**Since then** (December 2026) [the UI shows the notifications](design.md#notifications), not the watcher: only while it runs, as the desktop apps of the agents do, and it stays in the tray when its window is closed. The same code, moved to `src/notices`. The steps below are for that. On macOS High Raven itself has to be allowed to notify, which was not tried.

**What you must try.** Notifications and starting at logon are off in a test copy, so this needs programs run without `--data`. They keep their files in `~/.highraven` (on Windows `%USERPROFILE%\.highraven`). Steps 3 and 8 write to the registry, or to `~/Library/LaunchAgents`; step 14 takes that out again.

1. Start `highraven-collector run` in a terminal and `highraven-collector-tray` after it. The terminal one ends, and one icon shows. Choose **Primary** on the page **Role** of its settings, if it is not: the app starts the collector (since [M14](#m14-one-app), which took the collector's own icon away). On macOS the app is a bundle, started with `open <folder>/highraven-collector-tray.app`.
2. Look at the icon in a light and a dark taskbar or menu bar, and open its menu. Choose **Off** on the page **Role**: the icon gets a dot within some seconds, and its menu says why. Then **Primary** again.
3. Start High Raven, on macOS allow its notifications, and close its window: its icon stays. With the hooks installed, let a session ask something and leave it for a minute. One notification shows, named "High Raven".
4. Click it with the window closed, then one with the window open, one with it minimized, and one with it on another virtual desktop or Space. The session's window comes to the front where you are.
5. Let three wait, and click the middle one: it opens its own session.
6. Answer a question within 5 seconds: nothing shows.
7. Turn the app's notifications off in the system's settings: the menu of High Raven's icon says so. Quit High Raven, and let a session ask: nothing shows. Click an old notification: it starts High Raven at that session.
8. Tick **Start when I sign in** in the settings of both, and sign out and in: the icons come, High Raven's without its window, also when a session started before them. On Windows look for them under Startup apps in Task Manager, turn one off there, and see that its settings have no tick. On macOS do that under Login Items in the System Settings.
9. End the collector's tray version by force, then use a session: the hook starts the tray version again. On macOS use Activity Monitor, as an app without a Dock icon is not in the Force Quit window; launchd starts it again by itself, if it had started it at sign-in.
10. macOS: with no logon entry, end the collector's tray version by force and use a session, so that a hook starts it. Check that its icon shows and that the session is on the dashboard.
11. Set an `ntfy` address of your own server, and see the notice on the phone, without the question.
12. With two computers that follow the same collector, and High Raven on both: let a session ask something, use one computer, and leave the other alone for a minute. The notification shows on the one in use only, about two seconds after it is due. Then use the other one, and let a session ask again: now it shows there.
13. Set `"notify": {"computers": "all"}` in the collector's `config.json` and start it again. The next notification shows on both. Take it out again afterwards.
14. Untick both, and stop the programs from their menus. On Windows the keys `AppUserModelId\RangelReale.HighRaven` and `highraven` stay under `HKEY_CURRENT_USER\Software\Classes`; delete them to leave nothing.

## M8 GitHub and GitLab

The [poller](collector.md#pull-requests-and-ci), the pull request chips and checks in the panels and the details window, the end of a CI wait, and the `ci_failed` and `pr_merged` notices. Tested against fake servers first, then with real tokens.

**As built** (tested against fake servers on Windows 11, on macOS 27 and in a Debian 13 container; no real forge was asked):

- `src/forge` asks the forges, with no Qt beyond Core and Network, and knows nothing of sessions. In `src/collector`, `ForgePoller` decides what to ask and when, `ForgeStore` keeps the answers, and `ForgeNews` finds the notices and the ends of waits.
- The board only holds a `ForgeView`, so the sessions carry what the forges say wherever they go, and everything works without a poller.
- `NoticeRules` reads `notify` in `config.json`, for these kinds and those of M7.
- The panels show the pull requests and checks with no change. A line at the top of the main window names each token that is rejected or rate limited, and when it is tried again.
- `ForgeSettings` changes the tokens in `config.json` for the dialogs in `src/dialogs`, and `ForgePoller` goes on with them without a restart.

To try it with real tokens:

1. Make the tokens. GitHub: a fine-grained one, read-only, with Actions, Commit statuses, Contents, Pull requests and Metadata, for the repositories to watch. GitLab: one with `read_api`.
2. Add them under **GitHub and GitLab…** in the UI or in the settings of the collector's icon on the collector's computer. The list says when one works or is rejected, once a session has a repository that it is for.
3. In a session with an open pull request, see its number, title and checks in the panels within a minute, for a public and a private GitHub repository and for GitLab. Compare the counts and the review with the web page, once for a pull request with over 100 checks.
4. Open a session in a repository that the token cannot see ("no access"), and in one with a commit that is not pushed ("not pushed").
5. Put a wrong token in: the log names its host, the sessions say that the token fails, the main window names the host at its top, and the collector goes on.
6. Turn on `notify`, let a check fail and merge a pull request: one notice each in `GET /notices`, and none after a restart.
7. Let a session turn on auto-merge and end its turn: it stays in the background, and is ready within a minute after the merge.
8. As they come by: a place in a real merge queue, a GitLab merge train, a merge request and a pull request from a fork, a path with capitals, and GitLab's rate limit headers.

## M9 Packages

- An installer per system, with the apps as options.
- On Linux, a `.desktop` file for each program with a window, and the app icon: Wayland shows a window's icon only from there.
- A package and a container for the headless collector, and the Windows service.
- **A headless watcher for Linux,** with the hook and no UI, for WSL and for servers where sessions run. Built from source it works in WSL 2 (Ubuntu 24.04, December 2026), as a computer of its own that is paired with the collector on Windows.
  - An archive with the Qt libraries it needs, made by the release workflow and unpacked in the home folder, with no administrator. Not a container: the watcher and the hook need the sessions' own transcripts and repositories.
  - In a folder whose name has no version, since the hooks hold its path.
  - Built on an older distribution than the Debian 13 of `task linux`: a program may not start where glibc is older than where it was built.
  - Its install steps say to set `machine` in WSL, which has the host name of its Windows.
- The macOS apps signed with a Developer ID and notarized.
- Upgrading in place while the apps run.
- Install steps for each system, and the [trademark search](design.md#the-name) before the first release.

**Built so far:** the Windows setup, the macOS installer, the [archives for Linux](install.md#linux-and-wsl) (the desktop apps, the headless collector and the headless watcher), the [collector's container](install.md#the-collector-in-a-container), the [install steps](install.md), upgrading in place, and a [workflow](../.github/workflows/release.yml) that makes a GitHub release of them from a version tag, with the macOS installer signed and notarized, and then publishes the container. The Windows setup is not signed. The first full release, 0.3.0, was made with it on 2026-12-19, with every job passing. The archives for Linux have not been tried in WSL, on a real desktop or with systemd. The [Windows service](collector.md#the-windows-service) works on Windows 11: `packaging/windows/check-service.ps1` passed there as administrator (December 2026). A computer with it still has to be shut down and started with nobody signed in. The [name](design.md#the-name) stays.

## M10 Other agents

The adapters and their own steps are in [other-agents.md](other-agents.md#steps).

## M11 Custom notifications

Looks and behavior of my own, beyond what M7 shows, on code made to be customized. A proposal, to design when its turn comes:

- **Styles** turn a notice into what to show: lines, icon, color, image, sound, buttons, how long it stays, what it replaces. Rules on the notice's fields (kind, project, category, machine) choose one. Both are settings, not code, with an editor in the UI.
- **Presenters** show it, one per system behind M7's interface, and leave out what that system cannot do. Windows of our own, drawn with Qt, can be one more.
- **Buttons** name an action from one list (open the session, snooze, mute the session). A snooze would be an end time for [setting a session aside](collector.md#set-aside), which has none now.
- A notice is replaced when its session moves on. That it goes when the question is answered is [built](design.md#notifications).

## M12 Phone and tablet apps

Native viewers for Android and iOS. The design and its steps, V0 to V5, are in [mobile.md](mobile.md#steps). Most of V0, the checks on real devices, is done. V1, the collector's part, is built: a phone or tablet pairs as [a viewer](protocol.md#a-viewers-token). V2, the first Android APK for daily use, is built too, with the sessions, their details and the notifications. V3, the rest of the phone app, is built: changing a session, views of one's own, and a view of each type that the desktop has. Pairing worked on a real phone, with the question for the local network that Android 17 asks. The rest has yet to be tried on one. Of V4, the app for iPhone and iPad, the project, the meaning, the connection with pairing, the first screens, the notifications, changing a session, views of one's own, a view of each type that the desktop has, and the board of an iPad are built. The app pairs with a collector, follows it, and shows Now, "By project" and the details of a session, side by side in a wide window. While it is open it shows the collector's notices, and it opens the link in ntfy's message. It archives a session, sets its category, and changes the look of its pills. Its views are one's own, of every type, with every setting of the desktop's panels. Its rules pass every shared case. Pairing by scanning the code worked on a real iPad. A release makes its file, unsigned, first in 1.4.0.

## M13 Account usage

How much of each account's plan is used, and when each limit starts again, beside the sessions that use it. All steps are built, on 2026-12-24. **Left:** a day of use on a Mac with real accounts, and the checks that are open below. Decided that day: Codex is asked through its app server, reading is on from the start with 10 minutes between two calls, and the phone apps come later. They have it since 2026-12-29. The parts:

| Part | Where |
|---|---|
| The reading, the requests and the stream | [protocol.md](protocol.md#account-usage) |
| Asking the agents, and when | [watcher.md](watcher.md#account-usage) |
| What is kept, and one account on several machines | [collector.md](collector.md#account-usage) |
| The panel | [design.md](design.md#account-usage) |
| The view of the phone apps | [mobile.md](mobile.md#account-usage) |
| What leaves the machine | [design.md](design.md#security-and-privacy) |

What it rests on:

- **Neutral, like the events.** Agents and plans differ in how many limits they have and how long those last, so none is built in.
- **An old reading is never shown as the present one,** and what cannot be read is unknown, never 0 or the last value. The rules for age are those of [Coral](https://github.com/subgentic/coral/blob/main/coral-go/internal/quota/agy.go), which reads the same limits.
- **Not the saved login.** Asking Anthropic directly with Claude Code's own token is ruled out: its [terms](https://code.claude.com/docs/en/legal-and-compliance) do not let other programs handle those credentials. The watcher runs the agents' own programs.
- **Codex is asked through its app server,** and not read from the transcript as first proposed. The transcript is as old as the last reply, and a Mac that is signed in had none at all. The app server answers in 1.4 s, without a session or tokens, and the watcher asks it about hooks already.

### What was checked

On macOS 27.3, on 2026-12-24. The answers are in the agents' documents:

| Check | |
|---|---|
| what `agy usage --json` answers | [done](antigravity.md#the-plans-limits) |
| an account with a 5-hour limit | [done](claude-code.md#the-plans-limits) with nothing used. Open: how the line reads when some of it is used. It shows by itself once that account works, so step 3 looks at it |
| a second config folder | [done](claude-code.md#accounts): each has its own account, and the usual folder must not be named |
| macOS | done for all three agents |
| the system's language | [done](claude-code.md#the-plans-limits) with the variables and Claude Code's own setting, which change nothing. Open: a Windows in another language |
| that no session is left behind | [done](claude-code.md#the-plans-limits), in Claude's own files and by which hooks run |
| an API key instead of a plan | open. A folder that nobody is signed in to has no line of a limit, and a key is expected to read the same. To check it, sign in a new config folder with a key (`CLAUDE_CONFIG_DIR=<new folder> claude`, then `/login`) and run the call for that folder |
| a paid plan of Codex, with two limits | open: it needs such an account |
| Windows, for Codex and Antigravity | open: it needs a Windows computer |

### Steps

Each is a pull request into `next`, and the apps work after each.

1. [x] **The reading:** `src/protocol/Usage`, with the rules for what is shown. Its cases are in the C++ test, since the phone apps have to run every file of `tests/cases`. Tests: a round trip, wrong and unknown fields, a limit whose time has passed, a reading that is old, one without a percentage, and each trouble.
2. [x] **The collector:** the table, `POST` and `GET /usage`, and `usage` on the stream. Tests: a database of before is upgraded, each token gets what it may, the newest reading of two machines counts, a trouble does not hide a fresh reading of another machine, a clock that is ahead, a removed machine, and the limits on sizes.
3. [x] **The watcher:** the call and the reader of each agent, the timer, the sender, the setting with its place in the window, and `status`. Tests with invented answers: both wordings of Claude's time, with and without a year around New Year, minutes, a zone, a line that is not known, no plan, an answer that is another command's, and that nothing after the limits is sent or logged. With a stand-in for the programs and [time that the test moves](../AGENTS.md): only accounts in use are asked, one call at a time, one that hangs is ended, the pause after a failure doubles, an account that changed gets no reading of the one before, and an older collector's 404. A day by hand is still left.
4. [x] **The panel,** with its settings, its samples for `highraven_pictures`, and the changelog. Tests: wide and narrow, light and dark, an old reading, one whose time has passed while the panel is open, each trouble, an older collector, and the filters.
5. [x] **The documents** say what there is, without "planned", and `untested.d/` what Windows and Linux should look at.
6. [x] **The phone apps:** a view of this type on both, with its settings. The cases of what is shown moved from `tst_usage` to `tests/cases/usage.json`, which all three programs run.

Done when the panel shows the accounts of the sessions that work now with the same numbers as the agents' own programs, no session comes of it on the board or in Claude Code's list, and a computer that nobody uses starts no agent's program.

### Later

- **A notice** when a limit is nearly used up, and [one when it is over](ideas.md#a-notice-when-a-limit-is-over).
- **One entry for a Codex or Antigravity account on several machines.** Codex's answer has an account ID that could say so.

## M14 One app

The watcher and the collector in [one app with one icon](one-app.md#one-app), still in two processes. Nothing changes yet in what a collector does. Each step is a pull request of its own, and the apps work after each.

1. **The checks** [on real machines](one-app.md#to-check-first), with a small program in `probes/m14`, on Windows and macOS. Write the answers in [platforms.md](platforms.md), and change the design where one calls for it.
2. **Settings through the API:** [`/settings` and `/settings/own`](one-app.md#settings-through-the-api), with the `settings` event. `CollectorSettingsDialog` uses them in place of the `Collector` object, while the collector still has its own icon. Its tests run against a collector in another process.
3. **Starting the collector:** a class in `src/tray` that starts the headless one, finds one that runs, starts it again with the growing pauses, and stops it. Tested with the real programs: a collector that is killed, one with a wrong `config.json`, one that ran before, and an app that is killed.
4. **One icon, menu and settings window,** with the page **Role** (Primary or Off, until M15) and the worse state of the two.
5. **The old app goes:** `highraven-collector-tray`, its icon and its entry at sign-in, with [what the first start makes of it](one-app.md#the-first-start).
6. **The installers:** the collector is always installed and the choice moves into the app, on Windows, macOS and the Linux desktop. The archives of the headless programs and the container stay. Then `check-setup.ps1`, `check-package.sh` and `check-linux-package`, each with an upgrade from 0.4.0.
7. **The documents:** the design, [collector.md](collector.md), [watcher.md](watcher.md) and [install.md](install.md) say what there is now.

Done when a computer with both apps of 0.4.0 is upgraded on Windows and on macOS, shows one icon, and its paired computers go on without pairing again; and when killing the collector loses no event and delays no hook.

**Built:** all seven steps (December 2026): the checks, [settings through the API](protocol.md#settings), the class that starts the collector, one icon, menu and settings window, the first start that gives the collector its [role](one-app.md#the-first-start) and takes the old app's entry at sign-in away, the installers, and these documents. [one-app.md](one-app.md) says where the build differs from the plan. `check-setup.ps1` and `check-linux-package` upgrade a stand-in for 0.4.0, and a real 0.4.0 setup was upgraded as a test copy on Windows. On macOS 27.3, `check-package.sh` passed with an unsigned package (63 checks, the upgrades from 0.4.0 among them), and `ctest --preset macos` 136 of 136. Killing the collector was checked by `m14.py kill` (2,047 events accepted, all in the database afterwards, started again in 0.08 s) and by `tst_collectorstarter` (a killed collector is started again; a killed app leaves it running). The hook speaks only to the watcher, a process of its own, but no hook was timed while the collector was killed. Left for a person:

- A real upgrade of a computer with both apps of 0.4.0, on Windows and on macOS: one icon, and the paired computers go on without pairing again.
- A real sign-out on Windows with the app running, as `probes/m14` does it ([steps](platforms.md#ending-with-the-app-and-at-a-sign-out-windows)).
- On a Mac whose collector started at sign-in with 0.4.0: that the first start takes the old entry away ([steps](platforms.md#macos-the-old-collectors-entry-at-sign-in)).

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The checks on real machines above (the upgrade from 0.4.0 on Windows and macOS, a real sign-out on Windows, the old sign-in entry on a Mac, a hook timed while the collector is killed) were not done as checks: the user tests in daily use instead. Seen: v0.5.0 installed over the earlier version on a Windows PC and a Mac, the PC the primary and the Mac a secondary, and the Mac went on reporting to the PC, its sessions on the PC's dashboard, without pairing again.

## M15 Secondary collector

A collector that [copies the primary's settings](one-app.md#primary-and-secondary) and stands in for it on its own computer.

1. **The role:** `role` and the primary's fingerprint in `config.json`. A secondary refuses changes of the copied settings, for every caller, and the UI and the settings window turn them off and say why. It listens on loopback alone.
2. **The third token:** the question on the primary, `machines allow-secondary`, the tick when pairing, and taking it back. A test goes through every request with each kind of token, and sees that only this one gets the tokens for GitHub and GitLab, and only there.
3. **Copying:** the stream, the whole set in one transaction, the category IDs, an older primary or secondary, and a set with a mistake in it.
4. **Marks:** a migration that gives each mark its time, then `/marks` in both directions.
5. **Quiet until followed:** `/following`, and the poller that goes by it.
6. **Make This the Primary…**, after which the other computers pair with it as with any new collector until M17, and what a removed secondary deletes.
7. **The choice in the app:** **Work without it too** after pairing, and **Secondary** on the page **Role**.
8. **The documents,** with the [list of what leaves a machine](design.md#security-and-privacy).

A test like `tst_severalcollectors` runs two collectors and a watcher as the real programs: a change on the primary arrives, one on the secondary is refused, the primary is stopped, a session is archived and given a category, the primary comes back and has both, with nothing doubled.

Done when a laptop that is a secondary is taken off the network, shows the same categories and the checks of its pull requests with the copied tokens, and after its return the primary has what was archived meanwhile, with no setting made twice by hand.

**Built:** all eight steps (December 2026), as [one-app.md](one-app.md#primary-and-secondary) and [protocol.md](protocol.md#a-secondarys-token) describe them: the role, read-only copied settings and loopback alone; [the third token](protocol.md#a-secondarys-token), with its table of who may ask what, which the router goes by and `tst_api` goes through with each kind of token; [the copying](protocol.md#how-a-secondary-copies) in one transaction with the primary's category IDs; migration 7 and [the marks](protocol.md#marks) both ways; [`/following`](protocol.md#following) and the quiet poller; **Make This the Primary…**, and what a secondary that was taken back or removed keeps; **Work without it too** and **Secondary** on the page **Role**; and the documents, with [what goes between collectors](design.md#security-and-privacy) and the steps in [install.md](install.md#a-laptop-away-from-home). The tests: `tst_settingscopy`, `tst_marks`, `tst_primarycopy` (a primary in the test's process and fake ones), `tst_forgepoller` and `tst_collector` (quiet until followed, with a fake forge), `tst_collectordialogs`, `tst_programtrays`, `tst_owncollector`, and `tst_laptopaway`, the test that the milestone names, with the real programs, the laptop's watcher too, fed from the hook: it sends to the primary and, paired by itself, to the secondary beside it; the primary stopped, the secondary goes on with the copied categories and tokens and takes marks, one of them of a session that began meanwhile; back, the primary has the events that waited in the watcher's queue and the marks, with nothing doubled; at last the primary takes the token back. `tst_movecomputer` makes a secondary the primary with the real programs. Left:

- Done when, on real machines: a laptop that is a secondary taken off the network, with the same categories and the checks of its pull requests from the copied tokens, and the primary with what was archived meanwhile after its return.

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The check on real machines of "Done when" (a laptop that is a secondary, off the network and back) was not done as a check: the user tests in daily use instead.

## M16 A secondary for other computers

The [switch](one-app.md#a-secondary-for-other-computers) that lets other computers report to a secondary.

1. **The switch:** the address and the port, discovery, pairing, and refusing the others again when it is off, with the list kept.
2. **In the list of collectors to pair with,** it is marked as a secondary of its primary, and **Work without it too** is not offered for it.
3. **For the others:** settings that they cannot change, in the UI and in the API, and a poller that works while any of them follows it.
4. **The limits:** their sessions and marks never reach the primary, and a secondary cannot be copied from. Tested with three collectors as the real programs.
5. **The documents,** with the steps for a second home in [install.md](install.md).

Done when a second computer is paired with a secondary only, shows its sessions there with the primary's categories, cannot change them, and goes on after the switch was off for a while, with its events caught up.

**Built:** all five steps (December 2026), as [one-app.md](one-app.md#a-secondary-for-other-computers) describes them: [the switch](protocol.md#its-own-settings) `other_computers`, with `secondary_of` in discovery, pairing only while it is on, and 503 `others_off` for other computers' tokens while it is off, with the list kept; a secondary named "Laptop, secondary of Home" in the list of collectors, with **Work without it too** grayed for it, and the dialog that says so after pairing at a typed address; settings that the others cannot change, and a poller that works while any computer follows; the limits, among them migration 9, which keeps whether a session had an event with another computer's token, so that a secondary never sends or takes the marks of those whatever their name; and the steps for [a second home](install.md#a-second-home). The tests: `tst_api` (what another computer's UI, the computer's own UI and the owner may change, and no secondary of a secondary), `tst_collector` (the switch on, off and on again with the same list and tokens, on a second loopback address, and the poller with two followers), `tst_discoveryrules`, `tst_collectordialogs`, `tst_programtrays`, and `tst_othersoff`, the "done when" end to end: a computer paired with a secondary alone, with its watcher as the real program, fed from the hook, sees its sessions there with the primary's categories and cannot change them; the switch off through `/settings/own` and a restart, the watcher is answered 503 `others_off` and keeps its events; on again, they arrive once and in order, with the same tokens, and none of it reaches the primary, nor do the marks of its sessions, though it has the laptop's name. Left:

- Done when, on real machines: a second computer paired with a secondary only, through the switch off for a while and on again.
- On real machines: the firewall's and the local network's question for a secondary that turns the switch on.

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The checks on real machines above (a computer paired with a secondary only, through the switch off and on, and the firewall's and the local network's question) were not done as checks: the user tests in daily use instead.

## M17 Moving to a new primary

When the [primary is gone for good](one-app.md#when-the-primary-is-gone-for-good), or the collector moves to another computer, every computer goes over without pairing again. It helps only with a primary that had this version before it was lost, so it comes soon after M15, and can come before M16.

1. **Preparing:** the primary tells its computers which secondaries there are, and gives the secondaries the list of computers with the hashes of their tokens. Both are renewed with every change.
2. **The threats, written down** in [protocol.md](protocol.md) before the code: a secondary that was taken back, two secondaries that both became the primary, an old token used again, and a stranger that names itself the new primary. Written in [Moving to a new primary](protocol.md#moving-to-a-new-primary), with the requests for steps 1, 3, 4 and 5.
3. **Moving a computer:** the question, the new tokens, its place in the list, and the events that waited for the old primary.
4. **Moving the secondaries** to copy from the new primary.
5. **Stepping down:** an old primary that still answers, and one that comes back later.
6. **The documents,** with the steps for a lost primary, and for a backup, in [install.md](install.md).

Done when, with a primary, a secondary and a third computer as the real programs, the primary is stopped for good, the secondary becomes the primary, and the third one goes over after one yes, with the events of the time between, nothing doubled, and no pairing; and when the old primary comes back and does not stay a second root.

**Built:** all six steps (December 2026). Step 1, [preparing](protocol.md#what-the-old-primary-prepares): a secondary names its collector with `PUT /machines/this/collector` as each stream to its primary opens; the primary gives `GET /successors` to the tokens of its computers, with the revision in `/healthz`, and `GET /successors/machines` to a secondary's token alone, which `tst_api` goes through with each kind of token; both lists have one revision, kept with migration 8, and the stream says `successors` to a secondary at each. The watcher keeps the successors of each collector in `watcher/collectors.json`, and a secondary its primary's machines in its database, each of a greater revision only. Step 3, [a computer moving](protocol.md#a-computer-moving): a collector whose `config.json` has `replaces` answers it in `/healthz` and takes `POST /move` with no token, with the checks, the key's same answer for two minutes and `paired_already`; **Paired Machines…** shows those that have not moved yet, with **Remove** (migration 10). The watcher looks for the successors of a collector that is silent or says `moved`, by their keys alone, asks on its icon or with `highraven-collector move [<address>]`, moves after the yes with new tokens, keeps the old one aside for 30 days and sends the new one what waited for the old one; **Make This the Primary…** moves its own computer at once. `tst_api` goes through each answer of `POST /move`, `tst_collectormover` through a silent primary, `moved`, a stranger with a successor's name, a secondary taken back and two new primaries against collectors in the test, and `tst_movecomputer` through the whole move with the real programs. Step 4, [the secondaries move](protocol.md#the-secondaries-move): a secondary's collector sees in `watcher/collectors.json` that its computer moved from its primary to one with a token for it, and copies from that one from then on, with no restart, or at its next start; it writes the new primary into its `config.json` itself, the categories of the old one count as the new one's, so a session keeps its category by ID, the `since` of `GET /marks` starts again, the marks that waited for the old one go to the new one, and the old one's machines go. One whose computer has not moved keeps its copy. `tst_primarycopy` goes through it in the process, and `tst_movecomputer` with the real programs.

Step 5 is built, [stepping down](protocol.md#stepping-down): `POST /machines/this/primary` from a secondary's token and `PUT /machines/{id}/primary` from the owner's, the question in **Paired Machines…** and the icon's menu, and `highraven-collector step-down`. With the yes the revision grows a last time, `config.json` gets `replaced_by` with the role chosen, settings changes get 409 `read_only`, the machines' tokens 401 `moved` with `/healthz` and their streams `moved`; the app then starts the collector again as the new one's secondary, or stops it. **Make This the Primary…** asks the old primary first and waits for the last list, and a new primary tells an old one that comes back, once a minute for 30 days, which then answers only secondary or Off. No migration: the questions are kept in memory. `tst_stepdown` goes through each answer, the first yes, `moved` to each kind of token, two that took the place and an old primary started again; `tst_replacedprimary` through telling one that comes back; `tst_collectordialogs` and `tst_programtrays` through the question, the asking page and the app that follows; and `tst_steppingdown` through both collectors as the real programs, the yes given with the command. Home's own computer moves with step 3, with no question, and its collector then copies from the new one with step 4; `tst_steppingdown` also moves a third computer that Home told.

Step 6, the documents: [A new primary](install.md#a-new-primary) in install.md has the user's steps, with the words that the programs show, for moving while the old primary runs, for a primary lost for good, for a computer that was off, what cannot be undone, and a secondary kept as a backup. The "done when": `tst_movecomputer` runs Home, the laptop's secondary and the desk as the real programs, stops Home for good, makes the secondary the primary, and moves the desk after one yes with `highraven-collector move`, with the event that waited for Home and the next one, each once, and no pairing; then it starts Home again from its folder, which the new primary tells, so that Home takes no change of its settings, steps down with `highraven-collector step-down`, answers the desk's old token with 401 `moved`, and gets none of the desk's events. `tst_replacedprimary` and `tst_stepdown` go through the same in the test's process, and `tst_steppingdown` through stepping down while the old primary runs. Left for a person, on real machines:

- A primary, a secondary and a third computer: the primary turned off for good, the secondary made the primary, the third one moved after the question on its icon, with the events of the time between.
- Stepping down while the old primary answers, with **Step Down…** in its **Paired Machines…**, and the firewall's and the local network's question for the new primary.
- An old primary that comes back within 30 days and asks "secondary, or Off?".

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The checks on real machines above (a primary lost for good with a secondary and a third computer, stepping down, an old primary that comes back) were not done as checks: the user tests in daily use instead.

## M18 Stale task lists

An agent can stop keeping its [list of tasks](protocol.md#fields-by-type), most often after its context was compacted: it no longer knows the list, which then shows a step in progress for hours after it was done. A limit of time would be wrong, since a step can wait an hour on CI, and hiding the list would hide what is still true of it. So the list shows its age, and is marked as possibly out of date after a compaction, until the agent sends a list again ([the rules](protocol.md#how-old-a-list-of-tasks-is)).

1. **The documents:** the fields and the rule in [protocol.md](protocol.md#how-old-a-list-of-tasks-is), and what the session's line and the details window show in [design.md](design.md#a-sessions-line).
2. **The collector:** `tasks_at` and `compacted_at` in a session, from the events that it has already. They are kept in the session's base, so nothing new is stored, and no migration is needed. The watcher sends nothing new.
3. **The rule** in `src/protocol`, which every app uses: `Session::tasksMayBeOutOfDate()`.
4. **The UI:** in the session's line the age in the tooltip, and the count and the step grayed with "out of date?" when the list may be out of date; the same in the tooltip of the "2/4" beside the title; in the details window "Updated 3 h ago" under the list, and the list grayed with the reason.
5. **The tests:** the timeline (a compaction of the agent and of a subagent, a list after it, a base kept across a restart), the API's answer, the rule, the session's line and the details window offscreen, and `highraven_pictures` with a list that is fresh, old and out of date, in both themes.

Done when a session whose context was compacted while a step was in progress shows its list as possibly out of date, in the panel and in the details window, with how old it is; when it is shown as before once the agent changes the list again; and when a collector that is started again says the same.

**Built** (December 2026, Windows 11): all five steps. The ages are drawn again at the UI's tick, twice a minute, with no timer of their own. `tst_sessiontimeline` goes through a compaction of the agent and of a subagent, a list after it, a list that is over, an ended session and the base, `tst_board` through a restart, `tst_api` through the answer, `tst_session` through the rule, `tst_sessionrows` through the session's line and its tooltips, and `tst_sessionwindows` through the details window, from a compaction to the next list. `highraven_pictures` has `details-tasks-fresh`, `-old`, `-out-of-date` and `-out-of-date-ended`, and `sessions-tasks-out-of-date`. Not seen yet with a real session whose context was compacted.

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The check with a real session whose context was compacted was not done as a check: the user tests in daily use instead.

## M19 Hours settings and idle

**Replaced in December 2026:** the status says only [what the session is doing](protocol.md#status), and there is no second one. A finished turn reads "Finished", not "Idle", and an error "Failed".

The main aim of the tool is to see at a glance which sessions depend on me and which do not. Today a finished turn reads "Your turn", though it asked nothing and may never get another prompt, and the Hours panel counts it as waiting on me. M19 makes a finished turn idle, in its words and in its time, then gives the Hours panel settings for what it counts as time and which sessions it lists in an hour. It follows M18.

**Every text that M19 adds or changes says what I see and decide, never the name of a state.** That holds for the tooltips below and for the labels and tooltips of the Hours settings.

### Depends on me, or not

Every session reads as one or the other: in the list, the panels, the counts of the tray and its menu, and the notifications.

| Depends on me | Does not |
|---|---|
| a question or a permission prompt (`needs_input`, and a guessed wait) | working, `background` included |
| an error | a turn that ended waiting on CI, and `waiting`: a merge queue, running checks, the forge still working it out |
| possibly stuck: only I can look | a missing review (`waiting`, `review`): mostly someone else's, and the tool cannot tell that it is mine |
| | one of these three that I [set aside](design.md#setting-a-session-aside), until it asks something new |
| | `merged`, and an ended session |
| | a finished turn with none of the above (`ready`): it asked nothing |
| | a session open with no prompt yet (`idle`) |
| | an offer to archive the session (`ready_to_archive`): nothing is left to do there |
| | a draft, or an open one with no check that passed (`your_turn`): it says how the pull request stands, and nothing has to be done now. It counted until December 2026 |
| | a pull request that is blocked (`pr_blocked`) or ready to merge (`ready_to_merge`), and work left on a branch without one (`not_landed`): they ask for no decision, and can wait for as long as I like. They counted until December 2026. The lists have them under their status |

**Only what waits for a decision of mine depends on me.** The status still says how a pull request or a branch stands, and its notices, colors, filters and groups are not changed by this. The rest of M19 and M20 was written while such a trouble still counted.

### Idle

The state that is called `ready` here is `finished` since 2026-12-25.

1. **The status:** a finished turn with nothing more to say is `idle`, as an open session with no turn yet. `your_turn` keeps only its pull requests (`draft`, `open`). The status is never stored, so only its rule changes, and an older UI shows "Idle" too. The states `ready` and `idle` do not change.
2. **The words:** the UI shows "Idle" for both, in the status and in the state's badge, and the state's filter and groups take them as one. "Ready" and "Your turn" are no longer said of a finished turn. "Your turn" stays for a pull request, as do "Needs you", "PR blocked" and "Ready to merge".
3. **The tooltip** says what matters: "Idle for 25 min, since its last reply at 14:02 (worked 40 min)", or "Opened 5 min ago, no prompt yet".
4. **The tray** counts the sessions that depend on me, as the table says, where today it counts only those that need input.
5. **Working time** follows: `ready` is idle, not waiting on me, everywhere it is shown: the session list's tooltip, the details window and the Hours panel. Waiting on me keeps only a question, a permission prompt and an error (`needs_input`, `error`).

No notice tells of a finished turn today, and none is added.

### Hours settings

Today the Hours panel counts working time alone, `background` included, and lists a session whose summary changed in the hour even when it barely worked, with an empty time. Three settings, each of the panel, saved with the dashboard like its filter, so two Hours panels can differ:

1. **What counts:** **Working** (the default, as today) or **Working and waiting for my answer**, which adds the time that a session waited on a question, a permission prompt or an error: closer to the time that a session was in use. A finished turn is idle either way. A wait counts for 30 minutes at most (a setting beside it). Without a finished turn such a wait is rarer, but a question left unanswered overnight would still add the night.
2. **Background:** whether the time while only subagents or the session's own tasks run counts as working. On by default, as today. Off, it counts as idle, and a session that mostly coordinates subagents and waits on CI shows much less.
3. **Which sessions an hour lists:** **Those that worked in it** (the new default), whose counted time in the hour is at least a minimum (1 minute, a setting), or **Those whose summary changed, and those that worked** (today's). A listed session still shows its newest summary of the hour. Panels saved before M19 take the new default, as they have no such setting.

**The collector computes them,** since working time is worked out there from the replay. `GET /hours` takes `count`, JSON like the filter: `{"waiting": true, "background": false, "longest_wait_seconds": 1800, "least_seconds": 60, "list": "worked"}`. Without it the answer is today's list and count, with `ready` idle.

- `background_seconds` joins `worked_seconds`, `waiting_seconds` and `idle_seconds`, as the part of `worked_seconds` spent in `background`. The collector's timeline keeps it as a stretch of its own.
- Each session of an hour, and the hour, gain `counted_seconds`: what the settings count. The hour's total is the sum over its listed sessions, and still passes the hour when sessions work at once, more often with waiting counted.
- **The day's total** at the top is the sum of its hours' `counted_seconds`, and its tooltip says what it counts ("Working and waiting for my answer, of all sessions together").
- **An hour is shown** when it is the current one, or lists a session. With **Those that worked in it**, an hour whose sessions only changed a summary is left out.
- The counts of the heading (waiting on me, possibly stuck, ended) cover all sessions that match the filter, whichever are listed.
- **The tooltip of a session's time** gives working (with background), waiting for my answer and idle, and says which of them were counted, whatever the settings, so a setting never hides a number.

The settings are the Hours panel's alone: the session list, the details window and the digest's lines change only by `ready` being idle. Nothing new leaves a machine: the times are of the same states.

Steps:

1. **The collector:** the status of a finished turn, `ready` as idle in working time and the tray's count; then the `background` stretch, `background_seconds`, the wait's limit, `count` on `GET /hours` and `counted_seconds`. `tst_sessionstatus` goes through the status, and `tst_board` through each setting on one invented day (a finished turn left overnight, background off, waiting on with a question left overnight, the minimum, and no `count`), and `tst_api` through the parameter.
2. **The words:** "Idle" for both states, the merged filter and groups, the tooltips and the tray's line. `tst_sessionlist` goes through the status, the filter and the groups, and `tst_programtrays` through the count.
3. **The panel:** a card **Time** in its form with the three settings, the request, the totals and the tooltips, and the text of the day's total. `tst_panels` goes through each setting and two Hours panels that differ, `tst_panelsettings` through a dashboard saved before M19.
4. **The documents:** [protocol.md](protocol.md#status) (the status table), [collector.md](collector.md#working-time) and [its hours](collector.md#hours-and-the-digest), and in [design.md](design.md) the status of [a session's line](design.md#a-sessions-line), its groups and the Hours row of [the panel types](design.md#panel-types).

Done when a session whose turn finished reads "Idle" with a tooltip that says since when and how long it worked, its waiting time does not grow, and the tray does not count it; and when two Hours panels side by side, one with today's settings and one with waiting counted and background off, show the same day with the totals that each says it counts, and a session that only changed its summary is listed only in the first.

**Built** (December 2026, Windows 11): all four steps.

- **The status:** a finished turn is `idle`, or `ended`; `your_turn` is said only of a pull request. `dependsOnMe()` in `src/protocol/SessionStatus` holds the table, and the collector's status gives `depend_on_you` in place of `waiting`, which the tray's line shows as "1 session depends on you" or "2 sessions depend on you", only while there is one.
- **The words:** the state `ready` reads "Idle", in a neutral color, the filter has no "Ready", and the state's groups take both as one; a filter saved with `ready` still lets in a finished turn. The tooltip leaves out "(worked …)" when the session never worked.
- **The time:** a wait is a run of waiting stretches one after the other, and counts from its start, also across the hours; a wait limit of 0 is no limit. Without `count` the collector answers as before M19 (`least` 0, and the summaries listed), so an older UI sees what it saw.
- **The card Time:** "Count", "Longest wait" (only with waiting), the switch of the background, "An hour lists" and "Least time". A panel saved before M19 has no `count`, takes the default, and stays as saved until one of these changes. The tooltip of a session's time leaves out a time that is not there.
- `tst_sessionstatus`, `tst_sessiontimeline`, `tst_board` (`countsWhatAnHoursPanelAsks`), `tst_api` (`countsHours`), `tst_session`, `tst_sessionlist`, `tst_collectordata`, `tst_tray`, `tst_programtrays` (`countsWhatDependsOnMe`, through the real collector), `tst_panels` (`hoursCountAsTheySay`: each setting, and two panels of the same day) and `tst_panelsettings` (`hoursSavedBeforeM19`, `timeCard`). `highraven_pictures` has `hours-two`, `filter-form-hours` and `tooltips-idle-and-hours`, and the "Idle" badges in `sessions`. Not seen yet with real sessions.

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. The checks with real sessions ("Idle" and its tooltip, two Hours panels side by side) were not done as checks: the user tests in daily use instead.

## M20 A second status, and work after a turn

**Replaced in December 2026:** the status says only [what the session is doing](protocol.md#status), and there is no second one. What is said below of pull requests as a status is now the session's [work](protocol.md#work), by which only the notifications go.

One session's line said the wrong thing twice about whose move it was. The session coordinated subagents, and one of its pull requests had a merge conflict, which it was already resolving. Yet its line said "PR blocked", in red, and the tray counted it as depending on me. At another time the same line said "Ready" while its subagents, and waits that it had left running in the background, still ran after its turn. M20 lets a pull request's trouble wait beside the work while the session is at it, and keeps a session at work until what it left running ends. It follows M19, and is built after M17.

**Every text that M20 adds or changes says what I see and decide, never the name of a state,** as in M19.

### What is known of work after a turn

From [claude-code.md](claude-code.md#work-in-the-background) and Claude's adapter, as of Claude Code 2.1.353:

- **A subagent has hooks of its own:** `SubagentStart` and `SubagentStop`, with its `agent_id`, which every hook inside it carries too. The collector keeps those that run, so a turn that ends while one runs is `background` until the last one ends. One whose end is lost is dropped after an hour without a word from it, at the session's end, or when a new process starts.
- **Other work has no hooks:** a command run in the background, a monitor, a workflow. `Stop` lists it in `background_tasks`, with its `type` and `status`, and the agent goes on by itself when it ends. Seen only with `claude -p` on Windows: a `sleep` was in the first `Stop`, and the list was empty in the second.
- **The watcher sends that as `background` only with a question that can wait** (`src/watcher/SessionQueues.cpp`), so that a server left running does not keep a session at work for good. So a turn that leaves only a CI watch or a wait running reads as finished: that is why the line read "Ready" while those waits ran.
- **Not known,** and so step 1: whether the Desktop app sends the same for subagents and commands run in the background; whether `background_tasks` lists subagents too, and with which ID; what the session sends when such work ends and it goes on by itself, and how long after; and whether a subagent in a worktree of its own reports under its parent's session. Why the subagents of that session did not count is one of these, or a subagent dropped after its hour of silence.

### The second status

A session is **at work** while its state is `working`, or `background` with a subagent, with a task of its own within its limit ([below](#work-that-goes-on-after-the-turn)), or with a CI wait that it armed itself.

**A trouble of its pull requests depends on me only when the session is not at work.** While it is, the status says what the session does, and the trouble is a second status beside it, which does not depend on me. When the session stops and leaves the trouble, the trouble becomes the status a minute later, and depends on me.

| What its pull requests or branch say | While at work, and for a minute after | Then |
|---|---|---|
| blocked: a failed check, a conflict, changes requested (`pr_blocked`) | the second status | the status |
| ready to merge (`ready_to_merge`) | the second status | the status |
| a draft, or open with no check that passed (`your_turn`) | the second status | the status |
| work on a branch without a pull request (`not_landed`) | the second status | the status |
| ready to merge, with a merge that the session armed itself | none: the forge merges it, and the session waits for that (`waiting`, as today) | the same |
| `waiting` or `merged` | none: the repository's chip says it | the status, as today |

- **Beside a question or an error** the second status shows too, so I see both.
- **The grace** is one minute from the start of the state that ended the work (`pr_after_work` in the [rules](collector.md#clocks), `0` for none). The agent often goes on within it, by itself. A push that mended the trouble also needs a poll to be seen, so **when a session stops, the poller asks about its open pull requests at its next tick**, not after its usual 1 or 5 minutes.
- A trouble that comes up long after the session stopped is the status at once, as today. An ended session has no grace.
- **A CI wait also ends at a conflict, or at requested changes,** seen in a poll since the wait began, as it ends at a failed check now: nothing that the session armed will move it then. So a merge that it armed never hides a trouble for the wait's 2 hours.
- The status is still worked out for each answer, from the session and the clock. The tick that reads stuck spells from the clock also ends the grace, and sends the session on the stream.
- **On the wire** a session has `status_after_work`, `{"kind", "reason", "pull", "branch"}`, beside `status`, and left out when there is none. An older UI ignores it and shows what the session does. An older collector sends the trouble as the status, as today, and no second one.

**The look:**

- **The second badge** follows the status's badge, with the same words ("PR blocked", "Ready to merge", "Your turn", "Not landed"): smaller, with an outline in their color and no fill. Its outline is whole, as a broken one is "May need you". In a narrow panel it is a ring in its color beside the state's dot.
- **Its tooltip** says what it is and why it waits: "#123 has a conflict. The session is still at work and may fix it. If it is still there a minute after the session stops, it becomes the session's status."
- **Once it is the status,** the tooltip says since when: "#123 has a conflict. The session stopped 3 min ago and left it."
- **The red edge** of a blocked pull request is drawn only when it is the status. The "checks failing" badge is left out while the second badge says the same.
- **The filter, the groups, the order and the tray** go by the status, not by the second one, since they say whose move it is. A session at work with a blocked pull request is in the group "Working". `dependsOnMe()` in `src/protocol/SessionStatus` goes by the status and stays as M19 built it, so the collector's `depend_on_you` and the tray's line ("2 sessions depend on you") do not count it.
- The details window shows both, with the same tooltips.

**Notifications** go by the status, as now, so `pr_blocked`, `ready_to_merge` and `not_landed` wait by themselves while the session is at work and during the grace. Their wait begins when the trouble becomes the status, and they tell once it has held for the time in `after` (a minute then; now [each has its own](collector.md#how-long-a-wait-is-left-alone)), as before, once. Why: a notice asks me to act, and while the session works on the trouble, my acting would cross it. If the session mends it, nothing was worth telling. `all_merged` waits for the session already. `ci_failed` and `pr_merged` stay as they are: they are news that I turned on, not my move.

### Work that goes on after the turn

- **The watcher says, at every turn's end, what the agent says still runs,** not only with a question that can wait:
  - `background: true` when a task that is not a subagent is `running`, as before.
  - `running_subagents`: how many subagents are `running`, when the agent gives `background_tasks`. Left out when it does not, and by other agents.
  - Nothing else of the list leaves the machine: no command, and no description.
- **A turn that leaves only such tasks** is `background`, and at work, until the session's own next event that says what it does, as today. **After 20 minutes without a word** (`background_stuck`, [45 minutes](protocol.md#background) since 2026-12-26) it is idle from then, not possibly stuck: a server that was left running never ends, and a wait that lasts longer wakes the session by itself. Possibly stuck would say that it needs me, which is not so. The feed says that its work in the background went quiet, as it says that a CI wait reached its cap.
- **With a subagent,** 20 minutes of silence still make it possibly stuck, as today. So does a question that can wait still become `needs_input` after them.
- **`running_subagents` corrects the collector's list** at the turn's end, the one moment that the agent says what runs. When the collector knows more than the agent says, those silent longest are dropped: their ends were lost. When it knows fewer, the rest count as subagents whose start was not seen, and keep the session `background`. A `subagent.end` of one that it does not know takes one of them away. The session's next turn, a turn's end that says fewer, its end, or a new process ends them all.
- **When the work ends and the agent goes on by itself,** its next event makes it `working`. If step 1 shows that this comes as a prompt, the watcher tells it from mine by how it begins: it is no title, and it clears no CI wait.
- Working time follows: the time in the background, up to the 20 minutes, is background time ([M19](#hours-settings)).

Steps:

1. **The check on real sessions,** on Windows, in the Desktop app and in a terminal, with a small probe in `probes/m20` that logs for each hook only its time, `hook_event_name`, `session_id`, `agent_id`, `agent_type` and `source`, a prompt's first tag (such as `<task-notification>`) and nothing more of it, and the `background_tasks` of a `Stop` without `command` and `description`. It writes to a scratch folder, never to the repository. Look at:
   1. A turn that starts two subagents in the background and ends while they run: whether both `SubagentStart` come before the `Stop`, whether the `Stop` lists them as `subagent`, and whether their `id` is the `agent_id` of their hooks.
   2. When each ends: its `SubagentStop`, then what the session sends when it goes on by itself, how long after, how its prompt begins if it has one, and the list in the next `Stop`.
   3. The same for a command run in the background (`sleep 300`) and for a monitor that ends after the turn.
   4. A subagent with a worktree of its own: the `session_id` and the folder of its hooks.
   5. Breaking off the turn while a subagent runs in the background: whether it goes on, and whether its `SubagentStop` comes.
   6. An hour of real work by a session that coordinates subagents, with today's collector beside the probe: whether it ever shows idle or possibly stuck while one of them runs, and why.

   Write what is seen in [claude-code.md](claude-code.md#work-in-the-background), with the versions of Claude Code and of the app. Change the steps below where it calls for it: the subagents' IDs in place of their count when they match, and how a prompt of the agent's own is told from mine.
2. **The watcher:** `background` at every turn's end, `running_subagents`, and the agent's own prompt. `tst_claudeadapter` goes through a `Stop` with a command running, a monitor, two subagents, a list that is empty and none at all; `tst_sessionqueues` through `background` without a question; `tst_sessioncache` through a turn that the agent goes on with by itself.
3. **The collector, work after a turn:** the 20 minutes to idle, the feed's entry, and the correction of the subagents. `tst_staterules` and `tst_sessiontimeline` go through a turn that leaves a command (background, then idle after 20 minutes with no stuck spell), one that goes on by itself after 15 minutes, more and fewer subagents than known, and a `subagent.end` of one that was not known; `tst_scriptedday` through a turn that leaves a subagent and a command running, as the real programs; `tst_replay`'s expected board where it changes.
4. **The collector, the second status:** at work and `status_after_work` in `src/protocol/SessionStatus`, the grace and its rule, the end of a CI wait at a conflict and at requested changes, and the poll after a stop. `tst_sessionstatus` goes through each row of the table and `dependsOnMe()` for it, beside a question, an ended session, both edges of the grace and an older collector; `tst_forgenews` through the ends of a wait; `tst_forgepoller` through the poll at the next tick after a stop; `tst_statusnews` through a trouble mended while at work (nothing told), one left (told once, a minute after it became the status) and a restart (nothing repeated); `tst_board` through the grace ended by the clock and sent on the stream; `tst_api` through the field; and the collector's settings window through the new rule.
5. **The UI:** the second badge and its tooltips, the edge, the details window, and the status's tooltip after work. `tst_sessionrows` and `tst_sessionwindows` go through both badges and the tooltips; `tst_sessionlist` through the filter and the groups by the status; `tst_programtrays` (`countsWhatDependsOnMe`) through the tray's line, with no count while the session is at work and one after the grace. `highraven_pictures` has `sessions-second-status`, in both themes and in a narrow panel.
6. **The documents:** in [protocol.md](protocol.md) the status with at work and `status_after_work`, the event's fields, [Background](protocol.md#background) and [Waiting on CI](protocol.md#waiting-on-ci); in [collector.md](collector.md) the clocks, the notifications and the poller; in [design.md](design.md) [a session's line](design.md#a-sessions-line); in [watcher.md](watcher.md) a turn's end; and what depends on me, in M19's [table](#depends-on-me-or-not) and in protocol.md's status, whose pull requests count only once the session stopped.

Done when a session that coordinates subagents while it resolves a conflict on its pull request reads "Working", with a quiet "PR blocked" beside it, is not counted by the tray, and notifies nothing; when the same session, stopped with the conflict left, reads "PR blocked" a minute later and notifies once; and when a turn that ends with a subagent and a command running in the background reads as at work until both have ended and the session goes on, and one that left only a server running reads "Idle", not possibly stuck, 20 minutes after its last word.

**Built** (December 2026, Windows 11): steps 2 to 6. Step 1 needs real sessions with [`probes/m20`](../probes/m20/README.md) and was not run (see the note at the end): what Claude Code sends for subagents in the background and when they end decides the third part of "Done when".

- **Until step 1, the watcher follows Claude Code's documents:** a `subagent` in `background_tasks` whose `status` is not over counts towards `running_subagents`, and any other `running` task is `background` (`kStopCountsSubagents` in `src/watcher/ClaudeAdapter.cpp` turns the count off, if `Stop` does not list subagents). A prompt that begins with `<task-notification>` is the agent's own (`kOwnPromptTags`). The count, not the IDs, corrects the collector's list; with IDs that match, M20 says to send those instead.
- **At work** is `isAtWork()` and the second status `statusesOf()` in `src/protocol/SessionStatus`; `statusOf()` is the status alone with no grace, for an older collector's sessions. With only a CI wait it armed and a blocked pull request, the status is `waiting` (`checks`) with the trouble beside it, until the poll that ends the wait.
- **The collector:** the tick that sees a grace end sends only the sessions that left a trouble. The minute after work also sets how often the board ticks (at least every 15 s by default). After 20 minutes with only tasks of its own, the session is `ready` from then, and its feed entry has the reason `quiet`; with a CI wait too, the wait goes on alone. A turn's end that says fewer subagents drops those silent longest; a subagent's event that the collector does not know takes over one that was counted but not seen.
- **The UI:** the second badge and ring are `SessionParts::addAfterWork()`; the edge goes by `SessionParts::isBlocked()`. The collector's settings window has "A pull request needs you, after its session stops".
- `tst_sessionstatus` (`waitsBesideTheWork`: each row of the table, at work in each way, beside a question, both edges of the grace, an ended session; `aMergeItArmedHidesNothing`, `goesOverTheWire`), `tst_event`, `tst_claudeadapter` (`whatRunsAfterTheTurn`, `theAgentsOwnPrompt`), `tst_sessionqueues` (`saysWhatRunsWithoutAQuestion`), `tst_sessioncache` (`theAgentGoesOnByItself`), `tst_staterules` (`followsWorkAfterTheTurn`), `tst_sessiontimeline` (`otherWorkGoesQuiet`, `otherWorkWakesItBeforeTheLimit`, `otherWorkWithASubagentCanBeStuck`, `theAgentCountsItsSubagents`), `tst_forgenews` (`endsAWait`), `tst_forgepoller` (`pollsAtTheNextTickAfterAStop`), `tst_statusnews` (`tellsNothingOfATroubleMendedAtWork`, `tellsOfATroubleLeftOnce`), `tst_board` (`endsTheGraceByTheClock`), `tst_notices`, `tst_api` (`givesTheStatusAfterWork`), `tst_scriptedday` (a turn that leaves a subagent and a command, through the real programs), `tst_sessionrows` (`secondStatus`), `tst_sessionwindows` (`detailsOfASecondStatus`), `tst_sessionlist` (`goByTheStatusAlone`) and `tst_programtrays` (`countsWhatDependsOnMe` with a fake GitHub, and the settings window). `tst_replay`'s board did not change. `highraven_pictures` has `sessions-second-status`, `sessions-second-status-narrow` and `details-second-status`, and the samples work out the second status as the collector does.

**Not checked, 2026-12-21 (v0.5.0):** built and released in v0.5.0. Step 1, the probe in `probes/m20` on a real Claude Code session, was not run, and neither were the checks of "Done when" with real sessions: the user tests in daily use instead. So the watcher keeps the fallback built in step 2: `Stop` counts running subagents (`kStopCountsSubagents`), and a prompt with the `task-notification` tag is the agent waking itself (`kOwnPromptTags`), both switches in `src/watcher/ClaudeAdapter.cpp`, to revisit if real sessions show them wrong. Since then the tag was seen in the transcripts of real sessions ([M25](#m25-attention-and-ongoing-sessions), step 1); the count of subagents was not.

## M21 Sessions elsewhere

A list of the Claude sessions that no hook of ours reports: those in the cloud, and those with Remote Control on a machine without High Raven. **Optional, and not planned:** what can be had today is little, and on a machine of my own the hooks give far more. It is worth building when I often use such sessions, or when Anthropic offers a supported way to read them. A proposal, to design when its turn comes:

- **The source is the watcher,** as what is Claude's own belongs there. It runs `claude`, signed in as the user left it, keeps it connected to Remote Control, and asks it `/list-agents` on a timer ([what that takes and answers](claude-code.md#sessions-on-other-machines-and-in-the-cloud)).
- **Off by default,** and turned on for one computer per Claude account: the helper is a Remote Control session of its own while it runs. The computer needs `claude` installed and signed in, and no session of mine open.
- **A list of its own,** "Also running elsewhere", with a name and idle or busy, and not sessions on the board. With no ID there is nothing to hang events, a category or an archive on, and one that the hooks report too can only be told by its name.
- **What cannot be read is shown as unknown,** never as an empty list: the answer is text for people, and the request that connects is not documented.
- **What leaves the machine** is each session's name and whether it is busy. The list in [Security and privacy](design.md#security-and-privacy) changes with it.
- **Not the saved login.** The private API has all that this list lacks, and is [ruled out](claude-code.md#sessions-on-other-machines-and-in-the-cloud), as for [M13](#m13-account-usage). With a supported API these would become sessions of the board, matched to those of the hooks by the ID of Remote Control.

To check first: a cloud session, one that waits for an answer, a helper that stays connected for a day, a second config folder, and whether the helper is in the way in Claude's apps.

## M22 Keeping the screen on

A setting in the desktop UI on macOS that keeps the screen on, so that a board stays in view on a Mac that nobody touches. **Off by default.** The iPad app gets a setting of its own for its [board](mobile.md#tablet-board).

- It is a switch in **File > Settings…**, beside the other choices for the window.
- While it is on, macOS neither dims the screen nor turns it off for being idle. Without it, the system's own settings hold.

To decide when its turn comes: whether it counts only while the main window shows, and whether it also counts on battery. To check first: what it does to the screen saver and to the lock after idle time.

## M23 Session layouts

A **session layout** says how a session looks in a list: which parts it has, and how each one shows. Layouts have names and belong to the program, not to a panel. Each session list chooses one. This replaces the switches that every panel, **File > Settings…** and the tab **View** have for it today.

[A session's line](design.md#a-sessions-line) holds much, and today's switches cannot make it calm:

- **The lines of the branches have no limit.** A session with nine branches takes eleven lines, and the only choices are all of them or none.
- **What is well takes as much room as what is not.** Checks that all passed have the same bar as those that failed, so a conflict is hard to find among them.
- **Some pills say the same on every row,** such as the agent and the machine, and go only when the list is grouped by them.
- **The choices are in three places,** and each panel has to be set by itself. Their effect shows only after **OK**.

ClaudeSessionMonitor shows how little can be enough: a dot and the title, the state and the time at the right, and one dim line under them.

### What a layout says

| Part | Choices | In **Full** |
|---|---|---|
| State, and status | a label or a symbol, for each | labels |
| Title | beside the status, or on a line of its own | beside |
| Project, account, agent, machine | for each: always, only when the sessions differ in it, as an icon, or hidden | always |
| Working time, and last activity | shown or hidden, for each | shown |
| Context size | number and bar, number, only from 80%, or hidden | number and bar |
| Progress | bar and step, only the count beside the title, or hidden | bar and step |
| Summary | shown or hidden | shown |
| Repositories and branches | all, at most a number of them, or hidden | all |
| Pull requests | all, only those with a problem, or hidden | all |
| Checks | always, unless all passed, or hidden | always |
| Rows | the space between them, stripes, and the highlight of the last active session | tight, no stripes, highlight |

- **Always there:** the title, a question that waits for me, why a session failed, the badges such as "possibly stuck", and the colored edge of a row. No layout can hide what needs me. The state must not be told by its color alone, so a symbol keeps its shape and its tooltip.
- **With a limit on the branches,** those with a problem come first, then the order of today. The last line ends with "+5 more", which has their names in its tooltip, and says so when one of them has a problem.
- **A problem** of a pull request is a conflict, a request for changes, or a failed check.
- **"Only when the sessions differ"** looks at all sessions of the list, also those in collapsed groups, so that a pill does not come and go with a click. A field that the list is grouped by stays hidden, as today. Changed since: the choice is now "Unless grouped by it" ([the design](design.md#session-layouts)).
- **What a layout hides** is still in the [details window](design.md#session-details).
- **Narrow panels keep their own form** of the line, with the same layout.
- **The order of the parts is fixed.** The columns and the narrow form depend on it, so parts cannot be dragged to other places.

### Layouts and panels

- **Built-in layouts** cannot be changed or deleted, only duplicated: **Full**, which looks as the list does before this milestone, **Compact**, **Calm** and **Pull requests**. What the last three choose was decided on pictures, in step 2: [the built-in layouts](design.md#the-built-in-layouts).
- **One layout is the default.** New lists follow it, and so does a list whose layout is gone. At first it is **Full**.
- **A list keeps** its filter, groups, order, group colors, archived sessions, and the details beside the list. In its settings, one choice **Layout** with a button **Edit…** takes the place of the switches. Its menu has the layouts too, to change them without a dialog.
- **Fold Branches** stays, on top of every layout.
- **The window Session Layouts…** has the list of layouts, a preview, and the choices of the one that is selected. It can add, duplicate, rename and delete, and set the default. It says how many panels use a layout, as a change shows in all of them. **Cancel** drops every change.
- **The preview** is drawn by the code of the real list, wide or narrow, and follows each choice at once. Its sessions are invented, so that every part shows: one that asks something, one at work with a list of tasks, one with many branches and a conflict, and one that failed.

### Where they are kept

- **On each computer,** in `ui/layouts.json`, as the dashboards are. A list refers to a layout by its ID. What a newer version wrote is kept.
- **An exported dashboard has the layouts that its lists use.** An import adds those that this computer lacks, and uses the one that is there when both are the same.
- **What was chosen before** was converted once, by the versions up to 1.7.0.
- **The phone apps do not change.** They have switches of their own.

### How it is built

- **One list of lines for a row.** `SessionDelegate` works out the height and the drawing of a row apart from each other. With more choices the two could disagree, so both have to come from one list of the lines that the row has. This comes before any new choice, and changes no picture.
- **The preview needs no collector.** `rowsOf()` already makes rows from any sessions. The delegate takes little from `CollectorData`: the time, whether it is live, the looks of the pills, and the colors of the groups. It gets these through a small interface, which the preview fills by itself. The sessions in `tests/samples` are not part of the program, so the preview brings its own few.
- **The speed test holds.** The limit and the check for sessions that differ are worked out once for a list, not for each drawing.

### Steps

1. [x] **Layouts, with today's look:** the one list of lines, the layouts and their file, the conversion, export and import, and the choice in the panel's settings and menu. The switches that exist today are the only choices, in a plain form.
2. [x] **The new choices:** the limit on branches, problems first, checks unless all passed, pull requests with a problem, pills when the sessions differ or as icons, the parts of the times and the context, and the space between rows. Then the built-in layouts, decided on pictures (`highraven_pictures`).
3. [x] **The window with the preview:** [the window Session Layouts](design.md#the-window-session-layouts).

Each step brings [the design](design.md#a-sessions-line) up to date, and its tests: the conversion of every old choice, a round trip of the file with keys of a newer version, export and import, and that the height of a row is that of its lines for each choice, wide and narrow.

Done when the lists look the same after the update as before it, one change of a layout shows in every list that uses it, and a session with nine branches can take three lines without hiding a question or a conflict.

Decided: the preview shows only invented sessions, with no switch for my own.

Changed in December 2026: [fewer choices](design.md#the-choices) on one page, and the rows look the same in [all lists](design.md#the-rows-of-all-lists). Full has the title on a line of its own with the state as a symbol, and the pills at the left ([the built-in layouts](design.md#the-built-in-layouts)). On the phones only its state changed to a symbol, as the title and the pills are there already.

Changed after trying it: one layout is edited in a dialog of its own, the state and the status can be hidden, new and built-in layouts have stripes, and a panel's settings show the preview. [The design](design.md#session-layouts) has how it is now.

## M24 Session layouts on phones and tablets

The Android and iOS apps get [session layouts](design.md#session-layouts) too: named ones, in the desktop's format, which the views of the sessions share. They replace the switches in each view's form and the page **Agent state and work status**.

Replaced in December 2026: the state and the status are [one choice and one filter](design.md#panel-settings), **Status**. What follows says how it was built.

Today a view can only switch parts on or off: the progress, the summary, the repository, the pull requests with their checks, the context size and the last activity. The state and the status can be symbols. The pills have no choice at all, and each view has to be set by itself.

### What a layout says there

The keys and values are [the desktop's](design.md#the-file), with one value more, `one_line`. Some choices do not fit a small screen. A layout keeps them in its file as they were, and its page does not offer them.

| Part | Choices | In **Full** |
|---|---|---|
| Agent state, and work status | a label, a symbol, or hidden, for each | labels |
| Project, account, machine | for each: always, only when the sessions differ in it, as an icon, or hidden | when the sessions differ |
| Agent | the same; its pill is new in the apps | hidden |
| Progress | bar and step, only the count, or hidden | bar and step |
| Summary | shown or hidden | shown |
| Branches | one line, at most a number of them (1 to 5), or hidden | one line |
| Pull requests | all, only those with a problem, or hidden | all |
| Checks | always, unless all passed, or hidden | always |
| Context size | number, only from 80%, or hidden | number |
| Last activity | shown or hidden | shown |
| Rows | the space between them, shading of every other row, and the highlight of the last active session | small, no shading, no highlight |

- **One line** is the line of today: one repository with one pull request, and "+2" for the others. It is saved as `"repositories": "one_line"`, which the desktop does not know and shows as in its Full.
- **With "at most",** those with a problem come first, and the last line says how many more there are, as on the desktop.
- **Not offered:** the place of the title, which always has a line of its own; the place of the state, as a row has one mark for the state and the status; the place of the pills, which are at the left; the working time, which is in the details; the bar of the context size; and all branches, as one session could then fill the screen. A layout of a file that has them shows what comes nearest: the context as a number, and at most five branches for "all" or for a larger number.
  - Changed in December 2026: [the title can be beside the status](mobile.md#session-layouts), when that is a circle.
- **Always there,** as on the desktop: the title, a question that waits for me, why a session failed, the badges such as "possibly stuck", and the colored edge of a row.
- **A symbol, an icon and what is hidden** have no tooltip here. TalkBack and VoiceOver say the full name of a symbol or an icon, and the details have everything.
- **Without the state and the status,** what is left of the first line stays there. When nothing is left, the line goes.
- **A tablet** has the same choices, as its columns are about as wide as a phone.

### Layouts and views

- **Built-in layouts** are the desktop's four, with the same IDs, names and purposes: **Full**, **Compact**, **Calm** and **Pull requests**. Their values suit a small screen. Full looks as the row did before this milestone, so it differs from the desktop's. The values of the other three [were decided on pictures](mobile.md#what-the-built-in-layouts-show), in step 4.
- **One layout is the default,** at first Full. A view that has chosen none follows it, and so does one whose layout is gone.
- **A view chooses its layout** in its form, where one row **Layout** takes the place of the switches, and in the menu of its tab.
- **The page Session layouts** takes the place of **Agent state and work status** in the settings. It adds, duplicates, renames and deletes layouts, and sets the default. Deleting asks first.
- **A layout has a page of its own,** with its name, a preview and every choice. The preview stays at the top, in about a third of the height, and the choices scroll below it. In a wide window of the iPad they are side by side. With large text, or on a phone held sideways, the preview scrolls with the choices.
- **The preview** has the rows of the real list, drawn by the same code, with invented sessions alone: one that asks something, one at work with a list of tasks, one with many branches and a conflict, and one that failed.
- **A change counts at once,** as everywhere in the apps. The page says how many views use the layout. A built-in one cannot be changed, and offers to be duplicated.

### Where they are kept

- **On each device,** in `layouts.json` beside `views.json`, with no sync. A view names its layout under `layout`, as the desktop's lists do.
- **What was chosen before** was converted once, by the versions up to 1.7.0.
- **A value or a key of a newer version** shows as in Full and is written back. A file that cannot be read, or that a newer version made, is not written over, and the lists then look as in Full.
- **Not from the desktop.** A layout made for a wide window seldom suits a phone. The collector does not know the layouts, so sending them would need a new request, and a new right for [viewers](mobile.md#what-a-viewer-may-do). If it is wanted later, the first way to try is the file of an exported dashboard, from which the app takes only the layouts.

### Steps

Each step is a pull request. Steps 2 to 6 wait until the desktop has its changes after M23 in `next`, which touch the same format and the same tests: "Hidden" for the state and the status, shading that is on at first, and the archived sessions as a choice in the filter of the state.

1. [x] **Why a session failed,** in the row and in the details, in both apps: the [`failure`](protocol.md#why-a-turn-failed) of a session. Tests: new cases in `tests/cases/session.json`, and the row.
2. [x] **The desktop's names and archived sessions,** in both apps: "Agent state" and "Work status" in place of "State" and "Status", and **Archived** among the states of the filter in place of its switch, with "only the archived ones" (`archived_only`). Tests: new cases in `tests/cases/view.json`, and the form.
3. [x] **The rules, without any screen,** in both apps: reading and writing a layout, the conversion of the old switches, when the sessions differ in a field, and which branches show. Tests: `look.json`, `pills.json` and `branches.json` in `tests/cases` for what the desktop does in the same way, which the C++ tests run too, and `mobile/layouts.json` for the rest.
4. [x] **The row from a layout,** in both apps, worked out from the old switches, so that every list looks as before. The agent's pill comes here too. Then the values of Compact, Calm and Pull requests, on pictures. Tests: the row for each choice, pictures from before and after, and how smoothly a long list scrolls.
5. [x] **Android:** the file, the conversion, the choice in a view, the page of the layouts and that of one, with the preview. Tests: the conversion of every old choice, a file that is damaged or newer, a round trip with keys of a newer version, the pages, and TalkBack by hand.
6. [x] **iOS:** the same, with the wide form on the iPad. Tests: the same, on a phone and an iPad in the simulator, and VoiceOver by hand.

Each step brings [mobile.md](mobile.md#views) up to date.

Changed in December 2026: [fewer choices](mobile.md#session-layouts), as on the desktop, and one setting for the rows of all views.

Done when every view looks the same after the update as before it, one change of a layout shows in every view that uses it, and no layout can hide a question, a failure or its reason.

## M25 Attention and ongoing sessions

**Replaced in December 2026:** the status says only [what the session is doing](protocol.md#status), and there is no second one. So "Merged" is no status any more, and Ongoing only keeps the session on the board.

The app works out [a session's status](protocol.md#status) from what the agent and the forges say. Some things only I know: that a session waits for something outside, that I want nothing of it now, that I wait for it, or that its work has no end. M25 lets me say so by hand.

**What I say never changes a fact.** The status and the state stay what they are. Only what the app does with them changes: what notifies, what counts, how the line looks, and when the session leaves the board.

**Why not statuses that I define with conditions:** they would need AND, OR and an order in which they win, and a wrong rule could hide a session that needs me. The app cannot know these things anyway, so no condition would find them.

### What I can say

**Attention** says how much a session may disturb me. Each session has exactly one level.

| Level | What it says |
|---|---|
| **Priority** | I am waiting for this one |
| **Normal** | nothing: as before M25 |
| **On Hold** | it is stuck on something outside, and I know |
| **Muted** | not now |

**Ongoing** is on or off, beside any level. It says that the work has no end, as in a session that coordinates a project, so a merge does not finish it.

A level other than Normal can have a **note**, one line of at most 200 characters, such as "waits for the design team".

[Set Aside](design.md#setting-a-session-aside) stays as it is. It puts off one question. On Hold and Muted are about the session, and last.

### What each level does

| | Priority | Normal | On Hold | Muted |
|---|---|---|---|---|
| A question (`needs_input`, `may_need_input`) | always notifies | as set | as set | silent |
| A failed turn (`error`) | always notifies | as set | as set | silent |
| Possibly stuck (`stuck`) | always notifies | as set | silent | silent |
| Trouble (`pr_blocked`, `ci_failed`, `not_landed`) | as set | as set | silent | silent |
| Good news (`ready_to_merge`, `pr_merged`, `all_merged`) | as set | as set | as set | silent |
| The turn finished (`turn_finished`, new) | always notifies | never | never | never |
| What it already waits for when I set the level | counts | counts | is set aside | does not count |
| [Depends on me](#depends-on-me-or-not) | as today | as today | only with a new question or error | never |
| Its line | the level's icon | as today | the level's icon and the note | the same, dimmed, after the active ones |
| Kept on the board | no | no | yes | yes |
| Ends by itself | when it has told that a turn finished | | at my next prompt | at my next prompt |

- **"As set"** is what the settings of the notifications say. "Always" also counts for a kind that is off there. [Phones only when away](collector.md#phones-only-when-away) and [the computer in use](collector.md#the-computer-in-use) go on as before.
- **On Hold lets good news through,** as it may be what I was waiting for, such as someone else's review.
- **Kept on the board:** the clocks do not archive the session, also after it ended, and it does not go stale while it is idle or waits for my answer. One that was working and went silent still goes stale, as it has probably crashed. I can archive any of them by hand.
- **When I set a level,** the notifications that it silences go away on every device, as when a session is [set aside](collector.md#handled-on-one-device).
- **When On Hold or Muted ends,** nothing from before notifies. A question that is still open counts again at once.
- **My next prompt** is a prompt of mine from after I set the level. The agent's own prompt is none, nor is one that only asks for a summary or for the progress. An answer to a question or to a permission prompt does not end a level.
- **A finished turn** is one after which nothing goes on (`ready`), or the session's end, that I did not know of yet when I set the level. It notifies when it has held for the usual 15 seconds. A turn that only gave a summary or the progress does not count, nor does one that I broke off, as I was there ([each case](collector.md#a-finished-turn)).

### What Ongoing does

- **The session is kept on the board,** as above.
- **"Merged" is news, not its last word.** It shows until my next prompt, and then the session reads "Idle", until another pull request is merged. For all other sessions "Merged" stays as it is: a last prompt such as "clean up the worktree" would otherwise turn a finished session into an idle one.
- **It changes no notification and no count.** It never ends by itself.

### Made for more

More levels and more switches like Ongoing will come. So the collector has **one table** of them, in which each row says what it does, and no other code asks for a level by its name.

- **A level is a row** of the effects above: what each group of notifications does (`as_set`, `always` or `silent`), what counts (`all`, `new` or `none`), what happens to a question that is already open, whether the line is dimmed, whether the session is kept, and what ends it (`never`, `prompt` or `finished`). A switch is a row of the effects that it adds. Where a level and a switch say different things of keeping, the session is kept.
- **The collector works out the effects** and sends them with the session. So an app that does not know a level still counts and draws the session rightly.
- **The apps make their menus from the collector's list.** For a level that an app does not know, it shows the name, the explanation and the icon that the collector sent, and a plain icon when it does not have that one.
- **A new level with these effects** is one row, its texts, its icon and its cases in the tests. It needs no migration, no new request and no new app. **A new kind of effect,** such as an end at a date, does need code.
- **Levels of my own** could later be rows that I make, with a name and these few effects. They would have no conditions, as I say by hand when they apply. Not part of M25.

### On the wire

- **`GET /attention`** gives what there is: `{"levels": [{"id": "on_hold", "name": "On Hold", "about": "…", "icon": "…"}, …], "switches": [{"id": "ongoing", …}]}`, in the order of the menu. The level of a session without `attention` has `"default": true`, so that no app needs to know Normal by its ID.
- **`PUT /sessions/{id}/attention`** takes `{"level": "on_hold", "note": "…"}`, and `{"level": "normal"}` takes it back. **`PUT /sessions/{id}/switches`** takes `{"ongoing": true}`, and leaves those that are not named. Both answer 204, and 400 for one that the collector does not have. [A viewer](protocol.md#a-viewers-token) may send all three requests.
- **A session** has `"attention": {"level", "note", "since", "counts", "dimmed"}`, left out for Normal, and `"switches": ["ongoing"]`, left out when there is none. `counts` says whether what it waits for now depends on me.
- **`turn.start` has `own`,** `true` when the prompt is the agent's own, such as the one with which Claude Code goes on after work in the background. Without the field, as from an older watcher, the prompt counts as mine: a level then ends too early, which hides nothing.
- **A pull request has `merged_at`,** the forge's time of the merge, so that a merge from before my last prompt can be told from a new one. Its `merge_seen_at` is when the collector found the merge, as I can prompt between the two without having seen it ([the rule](collector.md#ongoing)).
- **An older collector** answers 404 to `GET /attention`, and then the apps offer none of this. An older app ignores the new fields: it still shows and counts the session as before, but gets no notification that the collector silences. What On Hold sets aside it does not count, as it knows that status. It shows a `turn_finished` notification with the session's title alone.

### In the collector

- **Stored** in a table of its own, with a row for each session and level or switch: the value, the note and when I set it. So a new one needs no migration. Whether a level has ended is worked out from the session's events after that time, as other things are. The time of my last prompt (`my_prompt_at`) goes into the session's base, as the log is deleted after 35 days.
- **They are [marks](protocol.md#marks),** which a secondary trades with its primary. Today a collector refuses a whole `POST /marks` with a mark that it does not know. So `GET /marks` says which kinds the primary takes, a secondary asks before it sends, and it keeps the others until the primary is updated. The secondary says the same of itself, as an older one refuses a whole answer in the same way. A level that a collector does not have is kept and passed on, and counts as Normal there. That a level ended is no mark, as each collector works it out.
- **The poller goes on for a session that is kept,** every 15 minutes from an hour after its end, while a pull request of it is open. Today it stops an hour after a session ends, and the merge that an ended session on hold waits for would never be seen.

### In the apps

- **The menu of a session and its details** have a submenu **Attention** with the levels, a tick at the current one, and **Note…** under them. A level counts at once, with no question. **Ongoing** is a command of its own with a tick. With several sessions selected they count for all.
- **The line** has the level's icon beside the title, with its name, the note and its age in the tooltip: "On Hold for 12 days: waits for the design team". The age is there so that a hold is not forgotten. The note is also in the line, dim, in place of the summary. Ongoing has a small icon of its own.
- **The filter** gets the fields **Attention** and **Ongoing**, and **Attention** is also a choice for the groups. A panel that asks only for what needs me leaves out what does not count, as with Set Aside.
- **Grouped by status,** the muted sessions have a group of their own, after "Set aside". On Hold stays in the group of its status.
- **The search** finds the note.
- **On a phone or tablet** the same is in the session's menu and page, without tooltips: the page says it in words.

### Steps

Each step is a pull request with its tests, and brings the documents that it changes up to date.

1. [x] **My prompts and the agent's own:** `own` on `turn.start`, and the time of my last prompt with the session (`my_prompt_at`), also in its base. Tests: `tst_claudeadapter`, `tst_event`, and a base made after the log was deleted.
2. [x] **The table, On Hold and Muted, in the collector:** the table of effects, storage, the requests, the count, the notifications, the clocks and the poller. Tests: every row against every kind of notification, each end, an open question when the level is set and when it ends, a late event, a restart, a viewer, and a row that only the test has, which must work with no other change.
3. [x] **On Hold and Muted on the desktop:** the submenu, the note, the line, the filter, the groups and the search. Tests: new cases in `tests/cases` for the filter, the order and the count, a level that the app does not know, an older collector, and pictures in both themes.
4. [x] **Between a primary and its secondary.** Tests: the later of two counts, a primary that does not know the marks, and a level that only one of them has.
5. [x] **Ongoing,** in the collector and on the desktop, with `merged_at` from GitHub and GitLab. Tests: a merge before and after my prompt, the agent's own prompt after a merge, and a week without an event.
6. [x] **Priority,** in the collector and on the desktop, with `turn_finished`. Tests: a turn that ends with work in the background, one that asks something, one that only gives a summary, a kind that is turned off in the settings, and its own end.
7. [x] **Android:** all of it, from the same cases, which are in `tests/cases/attention`. Tests: the menu and the page, and TalkBack by hand.
8. [x] **iOS:** the same, from the same cases. Tests: the same, and VoiceOver by hand.

**To see on real sessions:** whether every prompt with which an agent goes on by itself is told from mine. Known from Claude Code's transcripts are the end of work in the background, messages of other sessions and agents, and the Desktop app's word of CI ([claude-code.md](claude-code.md#prompts-that-nobody-typed)). It was not checked, also not with [the probe of M20](#what-is-known-of-work-after-a-turn), whether the hook gets each of them with the same text. A prompt that comes at an interval and Claude Code's `auto-continuation` have nothing that tells them, so they count as mine and end a level.

**Left out:** an end at a date, as the age already shows a forgotten hold; "Done", as archiving does that; and a session pinned to the top, which is about the order.

Done when a session on hold with a blocked pull request notifies nothing, and tells once when that pull request is ready to merge; when a muted one that asks something is in no count and on no phone until I prompt it; when an ongoing one is still on the board after a quiet week and reads "Idle" after my next prompt; when a priority one tells once that its turn finished and is Normal again; and when a level that only the collector has shows, counts and can be chosen in an app that does not know it.

## M26 Seen and unseen

What is new since I last looked? A session is **unseen** from the moment it needs me, fails or finishes a turn, until I look at it. Its line shows that, on every device. Decided on 2026-12-26.

In the events of one Mac from 19 to 26 December 2026, 598 of 2,378 finished turns (25%) had no new prompt within 15 minutes. For those the board cannot say whether I have looked. Whether a notice was [handled](collector.md#handled-on-one-device) does not tell: a finished turn has no notice, unless the session has the level Priority.

**It says what is new, and never whose move it is.** The status, the state, the counts, the order and the notifications do not change with it.

### What makes a session unseen

| What happens | Unseen? |
|---|---|
| It needs me (`needs_input`, `may_need_input`) | yes, as long as it waits. Once the wait is over, that is no news any more |
| A turn failed (`error`) | yes |
| A turn finished, by [the rules of `turn_finished`](collector.md#a-finished-turn), and stays so for 15 seconds | yes. It stays unseen when the agent goes on by itself |
| I broke the turn off | no, I was there |
| The turn only gave a summary or the progress (`for_report`) | no |
| The session is possibly stuck, or a pull request of it changed | no: the first is a guess from the clock, and the second has its own notifications |

A session that is Muted or archived shows no mark. One that was on the board before the update counts as seen.

### What makes it seen

| What I do | Seen? |
|---|---|
| I prompt it, answer it or break it off | yes |
| I click or tap its notification | yes |
| I open its details, its page or its terminal | yes |
| I select it in a list that a panel **Session details** goes by, or that shows the details beside it | yes, once they have shown it for a second. Its notices are handled then too |
| I select it in any other list | no |
| I close its notification | no |
| I select it in Claude's desktop app | yes, for what happened before that |
| It is selected there already while something new happens, or when I come back to the app | no: [nothing tells it](claude-code.md#when-the-desktop-app-had-a-session-in-front) |
| Its details are open already while something new happens | no: an open window does not say that somebody looks |

### How it looks

The title is bold, as in a mail program, in every session layout and on the phones. (Changed on 2026-12-28: a plain title was hard to find in the compact layouts, so every title is bold, and the badge "New" after it marks the news: [design.md](design.md#a-sessions-line).) The tooltip, the details and the screen readers say it in words: "New since you last looked". The state's dot stays as it is, since a second dot beside it would say two things in one form.

### On the wire

- **A session has `unseen_since`,** the time of the oldest news that I have not seen, and none when there is nothing new. The collector works it out, so that all apps agree.
- **Opening a session needs no new request.** The apps send `POST /notices/handled` with the session [already](protocol.md#handling-a-notice), also when it has no notice. A viewer may send it too.
- **A new event `seen`** comes from the watcher, for what I read in Claude's app. It has `until`, the time of the last event of the session that I have seen. As with `details`, it is no sign of life and changes no state.
- **A new kind of mark,** `seen` with `until`, goes between a primary and its secondary. The later `until` counts.

### In the collector

It keeps one time for each session, `seen_until`: how far the session had come when I last looked, by the clock of the session's computer, as `known_until` of [a level](protocol.md#a-level-as-a-mark) does. News from after it is unseen. It only ever moves forward. So a late event, a restart or a clock that is wrong brings no old news back.

### In the watcher

Claude's desktop app keeps a file for each session with the time `lastFocusedAt`, when I last selected it ([what is known](claude-code.md#when-the-desktop-app-had-a-session-in-front)). What happened before that time is seen, and `until` is the session's last event before it. The watcher looks at it only while a session of that app has news that was not seen, with growing pauses and an end. It reads that time and the session's ID, and nothing else of the file.

**What leaves the machine:** that a session was seen, up to which of its events. Not when I selected it. The collector still learns roughly when, as the event arrives soon after. The list in [Security and privacy](design.md#security-and-privacy) gets this.

The file is not documented. When it is missing, or has no such time, the session just stays unseen until I do one of the other things. Sessions in a terminal, in VS Code and of other agents have only those.

### Steps of M26

Each step is a pull request with its tests, and brings the documents that it changes up to date.

1. [x] **When `lastFocusedAt` changes.** Tried on 2026-12-26: only when I select the session ([the table](claude-code.md#when-the-desktop-app-had-a-session-in-front)). So a selection after the news shows that I have seen it. A turn that ends while its session is selected cannot be told, whether I watch or am away, and neither can coming back to it. Not tried: a second window, a prompt from a phone, and the ID after a `/clear`.
2. [x] **The collector:** `seen_until`, `unseen_since`, the event `seen`, and the request that marks a session as seen. Tests: each row of the two tables, news that comes at the same moment as the look, a late event, a clock that is ahead, a restart, a viewer, and a database from before. As built ([collector.md](collector.md#seen-and-unseen)): setting a session aside, and On Hold while it waits for me, count as seen too, as they say that I have read the question. An answer counts until the question, since the events do not say when I gave it. The event `seen` is not kept in the log.
3. [x] **The desktop app:** the bold title, the words, and the panel **Session details**. Tests: every built-in layout, narrow and wide, a session that is seen on another device, going through a list quickly with the arrow keys, and pictures in both themes. As built ([design.md](design.md#a-sessions-line)): all titles were semi-bold before, so those of seen sessions are plain now. The words give the time of the news too. The details beside a list go by the same second as the panel. The cases for all apps are in `tests/cases`: `unseen.json`, `unseen` in `text.json`, and `unseen_since` in `session.json`.
4. [x] **Between a primary and its secondary.** Tests: the later of two looks, and a look at a session that the primary does not know yet. As built ([protocol.md](protocol.md#a-look-as-a-mark)): only looks made by hand on a collector are marks, since my prompts and the event `seen` reach both by themselves. Looks go together, 10 s after the first. What I have seen also goes to a new primary, and one that steps down still gives the marks made on it.
5. [x] **The watcher,** for Claude's desktop app. Tests with invented files: no file, no time, a time from before the news, news on both sides of the time, a file that is being written, two sessions in the app with one ID, and that nothing is read once all is seen. As built ([watcher.md](watcher.md#a-session-that-i-read-in-the-desktop-app)): a file is found by the app's ID, which is its name, and not by the ID inside, as hundreds of files of half a megabyte would have to be read for that. So two files with one ID count only when they have the same name, in two folders. It looks for 7 days at most.
6. [x] **Android,** from cases in `tests/cases`. Tests: the row, the page, and what TalkBack is given to say. As built ([mobile.md](mobile.md#a-sessions-row)): titles had a medium weight before, so those of seen sessions are plain now. A bold title never gets a line more than a plain one. **Open in Claude** counts as a look too, for news that came while the page was open.
7. [x] **iOS:** the same, with VoiceOver. As built ([mobile.md](mobile.md#a-sessions-row)): the titles were semi-bold here too, so those of seen sessions are plain now. A bold title is cut where it would need one more line than a plain one. **Open in Claude** counts as a look here too. The other ways to open a session told the collector already.

**To see on real sessions:** whether bold titles are still rare enough to help. If most of the board is bold after a day, finished turns are too much news.

**Left out, decided on 2026-12-26:** to count the selected session as seen while Claude's app is in front and I use the keyboard or mouse. It would cover the cases that the app's file does not tell, but it needs code for each system that looks at which app is in front. Until then such a title stays bold until I select the session again, prompt it or open it here: too much is marked, and never too little.

**Later, if I miss them:** a filter and a quick filter for what is unseen, and a command that makes a session unseen again.

Done when a turn that finished while I was away is bold on the computer and on the phone, and opening it on one of them makes it plain on both; when a session that I select in Claude's app after its turn ended is plain too, without a prompt; and when no notification, count or order is another one than before. On 2026-12-26 the tests of each part show this. Nobody had yet seen it with real sessions, a real phone and Claude's app together.

## M27 A session list under an icon

A second icon of High Raven, in the menu bar on macOS and in the notification area on Windows, that opens one session list for a quick look. The list is live, has the rows of every other list, and uses any [session layout](design.md#session-layouts). **Off by default.**

**Not decided:** only the probe of step 1 is done. What follows is how it would be.

A widget of macOS was looked at first (2026-12-28) and dropped: the system limits how often a widget is refreshed, to [about 40 to 70 times a day](https://developer.apple.com/documentation/widgetkit/keeping-a-widget-up-to-date) while its app is not in front, so it would say too late that a session needs me. It would also need its rows drawn a second time in SwiftUI, and a third time for Windows.

### The icon

- **A card of its own in File > Settings… > General** has all that can be chosen, as the numbers on the Dock icon have theirs, and is kept in `ui/config.json`:
  - **Show an icon for the session list**, the switch. The other two show only while it is on.
  - **Layout:** one of the [session layouts](design.md#session-layouts), or the default one. At first it is Compact.
  - **Sessions:** the filter in words, and **Choose Sessions…**, which opens the same form as for a number on the Dock icon (`FilterDialog`). At first it leaves out the ended ones.
- **It is High Raven's own,** also while [the collector's icon has High Raven's menu](design.md#one-icon-for-both). That icon and its clicks stay as they are, and the two programs have nothing new to say to each other.
- **It is there while High Raven runs,** also hidden. It is no place to hide to: with no tray option on, closing the window still ends the program, and this icon with it.
- **It looks different from the other icon,** as both can be beside each other.
- **A click shows the list at once,** with that layout and filter, and another one closes it. So do a click outside of it and Esc.
- **A right-click has a short menu:** Open High Raven, Settings…, which opens that card, and Remove This Icon, which turns the switch off.
- **Not on Linux.** Many desktops there do not say where an icon is, and Wayland lets no program place its windows.

### The list

- **It has only the rows,** drawn as those of a session list on a dashboard (`SessionListPanel`): no title, no buttons, and nothing to set up. What it shows is chosen in the settings.
- **Drawn by Qt, not by the iPad app's SwiftUI rows** (decided on 2026-12-28). Those would work only on the Mac, and the built-in layouts have other values there, so the same layout would look different here and on a dashboard.
- **No groups,** and the sessions that need input first, then by last activity. Neither can be chosen at first.
- **The quick filters and the filters of dashboards** do not count here.
- **A click on a session goes to it,** as [the key for the next session](design.md#the-next-session-that-needs-you) does: in its agent's app, else its terminal, else its details window. Enter does the same for the row that the arrow keys chose. A right-click has the menu of every session list.
- **What opens a dialog closes the list first,** so that the dialog does not go with it.
- **Size:** about 440 pixels wide, so the rows have their narrow form, and as high as the rows need, up to two thirds of the screen. Then it scrolls.
- **The window Session Layouts counts it** among the lists that use a layout, while the icon is there.

### Steps

Each step after the first is a pull request with its tests, and brings the design up to date.

1. [x] **A probe on macOS** (`probes/m27`), as the window was the risk: High Raven's main window comes to the Space that I look at whenever the app is activated, so the list must take clicks and keys without activating the app. It can ([what was seen](platforms.md#macos-a-list-under-an-icon-in-the-menu-bar)), as a tool window with some native code. Qt's own popup, which `PanelPopup` is, gets no keys there. A click on the icon that has just closed the list must not open it again. Two monitors were not tried.
2. [ ] **The icon:** `TrayIcon` tells of a left click with the place of the icon, on macOS too, and shows its menu at a right click. Its card in the settings. Tests: the card, a layout that is gone, both icons at once, and the collector's icon that comes and goes.
3. [ ] **The list:** a window of its own kind on macOS beside a place instead of a button, the height that a session list needs, a click that goes to a session. Tests, with `InMemoryPanels`: a change of the layout or the filter, the place at each edge of a screen, the height as sessions come and go, a second click on the icon, a dialog from the menu, and pictures in both themes.

There is no Windows machine for this now, so Windows is tried by me in daily use, and its tests run in CI.

Done when a click on the icon shows what needs me while another app is in front, a click on a row goes to that session, and High Raven's own windows have not moved.

## M28 The dashboard as a library

On 2026-12-31 the user decided to build all four steps. The plan comes from a reading of the code on that day.

The dashboards of High Raven could serve other apps: the layout, its editor, the interface of a panel and the files. Another app would bring its own panels and data. Mirante was meant to be that, with modules that filled places in one app. Here it is the other way round: each app owns its `main`, its data, its settings and its windows, and calls the library.

This milestone only separates the code inside this repository. A repository of its own waits until a second app needs it, as High Raven is the only one that has dashboards now, and this code still changes often. The separation is useful without that too: the layout can then not come to depend on sessions.

**Since then:** on 2027-01-01 the two libraries, their tests and the example moved to a repository of their own, [mirante-dashboard](https://github.com/rrgmc/mirante-dashboard), and High Raven uses its release 1.1.1 ([the design](design.md#the-dashboards-as-a-library)). They are now `Mirante::Look` and `Mirante::Dashboard`, in the namespace `mirante`. `src/look`, `src/dashboard`, `tests/look`, `tests/dashboard`, `examples/dashboard` and the checks `links_*` and `includes_*` for them, which the rest of this milestone names, are gone from here.

Users see no difference, but for dashboards of version 1.15 or earlier: they are no longer converted (below, "What needs care").

### The libraries

| Library | Has | May use |
|---|---|---|
| `highraven_look` (`src/look`) | the general widgets of `src/dialogs`: `AppStyle`, `Card`, `ColorChooser`, `ColorDot`, `Colors`, `FrameColor`, `PaintedIconEngine`, `PlainText`, `SwitchBox`, `TabList`, `TabWheel`; `MessageView` and `PopupFrame` of `src/ui/style`; `LineIcons`, with the icons of a dashboard; and `MacLook` | Qt |
| `highraven_dashboard` (`src/dashboard`) | all of `src/ui/layout`; `PanelType`, `PanelRegistry`, `PanelLook`, `PanelLookForm`, `PanelDialog`, `MessagePanel` and `UnknownPanel`; `Dashboard`, `DashboardRules`, `DashboardDisplay`, `DashboardStore`, `DashboardPage`, `DashboardTabBar`, `DashboardDialog`, `LayoutEditor`, `PanelCellFactory`, `PanelTypeList` and `EditBar` | Qt, `highraven_look` |
| `highraven_ui`, as now | the panels of High Raven, `SessionDashboardRules`, `DashboardActions`, `DashboardsDialog`, `DetachedWindow`, `UiState`, `PageTabs`, import and export, the session layouts, the form of a dashboard's filter | all of them |

The namespace stays `highraven` until the code has a repository of its own.

### What ties it to High Raven

| Now | Then |
|---|---|
| `Dashboard.cpp` converts the filters and the details of earlier versions, and knows which settings of a panel hold the ID of another | the app gives a `DashboardRules` with two functions: one converts a dashboard that was read, one changes the IDs in a copy. An import takes those of the store. That of High Raven converts nothing at present (below, "What needs care") |
| `DashboardPage` and `PanelCellFactory` read the quick filters and the two switches for title bars from `CollectorData` | a `DashboardDisplay` holds them, the filter as JSON that only the panels understand. The switches moved there. The quick filters stay in `CollectorData` for the toolbar, and the main window passes them on. `DashboardActions` gets `CollectorData` by itself, for its buttons |
| `DashboardStore` calls `ensurePrivateFolder()` | the app gives the function that makes the folder |
| `hasSession()` and `showSession()` of a panel and a page | `hasItem()` and `showItem()` |
| "Show Session Count" in the menu of a tab | the app gives the text |
| The menu of a dashboard's tab has commands that an app may not have: a standard dashboard, detaching, export and the list. Found in step 4 | it offers only those whose signal the app has connected, so `setFilterable()` is gone. High Raven connects all, and the filter only with a collector, as before |
| `HeaderPill` knows the colors of four panel types | a `PanelType` can name its hue. By itself it has one that comes from its ID, as before |
| "A newer version of High Raven made it." | the name that the app shows. In a test copy that has its folder too |
| "This version of High Raven has no panel of the type…" in `UnknownPanel` | the same name |
| `DashboardTabBar` takes `colorDot()` through `ui/style/Icons.h` | it includes `ColorDot.h` |
| Five icons (add a panel, menu, maximize, restore, unknown) come from `ui/style/Icons`, which needs `protocol` | they are in `highraven_look` (`LineIcons`), with what draws a line icon, and `Icons` takes both from there |
| `AppStyle` and `DashboardTabBar` ask `desktop::macLook()` | it is in `highraven_look` (`MacLook.h`), which `highraven_platform_gui` then links |

### Steps

Each step is a pull request with its tests, and changes nothing that a user sees, but for the old conversions in step 3.

1. [x] **Cut the ties,** with every file in its place: one commit for each line of the table but the last two, and the one found in step 4.
2. [x] **`highraven_look`,** with the last two. Nearly all of it is moved files and changed includes: 101 files include one of these headers. The tests of `PlainText`, `TabList` and `TabWheel` went to `tests/look`. `tst_appstyle` stayed in `tests/ui` until step 3, as it needs the tabs of the dashboards.
3. [x] **`highraven_dashboard`.** Moved files again: 98 files include one of its headers. It keeps the folders `layout` and `panels` of `src/ui`, with the rest beside them. The tests that need no more than the library went to `tests/dashboard`, also `tst_appstyle`. They have rules and a folder of their own. `tests/links` has two checks, each with a case that must fail: what the two libraries link (`links_*`), and what their files include (`includes_*`). The second is needed because all libraries have `src/` as their include folder, so a wrong include compiles. Before the move, this step removed the old conversions (below).
4. [x] **An example,** a small app in `examples/dashboard` that links only `highraven_dashboard`, with two panels: a note, and a list with a count. Its test, `tst_dashboardexample`, adds a panel of each type, changes both, saves, reads the files with another store and compares. It also opens the window and sees the count on the tab of the list. `tests/CMakeLists.txt` adds the example, so it is built with the tests and never without them, and no install rule names it. `tests/links` checks what it links and includes. `AGENTS.md`, [the design](design.md#the-dashboards-as-a-library) and the comments of the library followed.

Steps 2 and 3 touch many files, so they go in while no other work changes the UI.

### What needs care

- **Saved dashboards.** A store without the rules would read an old dashboard and not convert it, and nobody would notice. So `DashboardStore` and import cannot be used without them, and the app makes them in one place. Tests with rules of their own see that both convert.
- **The old conversions are gone.** They were for dashboards of version 1.15 and earlier. On 2026-12-31 the user decided that this milestone need not care for them: only they use High Raven, and their dashboards have no old form. An old dashboard still opens, and its old keys do nothing ([the design](design.md#settings-of-earlier-versions)). The rule on migrations in `AGENTS.md` holds for later changes, which convert in `SessionDashboardRules`.
- **The folder stays private.** The function that makes it has no default, and `tst_mainwindow` looks at the folder that the app makes.
- **The quick filters** reach the panels through one more object. `tst_outerfilters` covers what they then show.

### To decide

- What the second app is, and what it needs that High Raven does not. The example of step 4 cannot tell that.

Done when the example passes its test, both checks pass, and High Raven opens the dashboards of version 1.19.0 as before. Dashboards of versions before that were part of this line until the user's decision of 2026-12-31.

**What shows it:**

- **The example:** `tst_dashboardexample`.
- **The checks:** `links_look`, `links_dashboard`, `includes_look` and `includes_dashboard`, and for the example `links_dashboard_example` and `includes_dashboard_example`.
- **The dashboards of version 1.19.0:** what reads and writes a file, `Dashboard.cpp` and `LayoutTreeJson.cpp`, differs from that version only in the old conversions, the rules and the name of the app in one message. `tst_dashboardstore` covers the files, and `tst_mainwindow` the window over them.

## M29 Muting a project

"Mute Project" mutes all sessions of a project, also those that start later, until I take it back. It suits a folder of experiments, whose sessions never need me at once. Decided on 2027-01-02. Seen in [OpenBar](https://github.com/wrr-studio/OpenBar), which [mutes or hides a folder](https://github.com/wrr-studio/OpenBar/blob/main/docs/session-quiet.md).

**A project is the same everywhere:** its name comes from [the git remote](watcher.md#project), so one rule covers its worktrees and its clones on every computer. Nothing new leaves a machine.

### What was decided

| Question | Decision |
|---|---|
| Which levels a project can have | only Muted. The requests name the level, so that another one can come later |
| My prompt in one of its sessions | the session stays muted. The rule ends only when I take it back |
| The board | the sessions are archived as usual. One that I muted by hand stays on the board |
| Where I can set it | on the computers and on the phones |

### Which level counts

For each session, the first of these that is there:

1. **A level of its own that has not ended:** Priority, On Hold or Muted.
2. **Normal, chosen by hand after the project was muted.** It lasts, so this is how I hear from one session of a muted project.
3. **Muted, from its project.**
4. **Normal.**

- **When a level of its own ends,** the session goes back to its project's. So one with Priority tells once that its turn finished, and is muted again.
- **Normal from before the rule does not count.** The collector stores it today when I take a level back, so without this an old choice would keep a session out of the rule. Muting the project again also starts anew. No stored data has to change.
- **Back to the project's level:** choosing Muted for such a session. That is a level of its own until my next prompt, and then the project's counts.
- **A session with no project** has no rule to follow.

### What it does

- **All that [Muted](collector.md#attention) does,** but for two things: my prompt does not end it, and it does not keep a session on the board. Ongoing and Favorite still do.
- **Muting** takes away the open notifications of all these sessions, on every device, as for one session.
- **Taking it back** tells nothing from before. A question that is still open counts again at once.
- **The agents, the activity feed and the hours** do not know of it.

### On the wire

- **`PUT /projects/{project}/attention`** takes `{"level": "muted"}`, and `{"level": null}` takes it back. It answers 204, and 400 for a level that a project cannot have. The same level again changes nothing. [A viewer](protocol.md#a-viewers-token) may send it, which is a new right of its token.
- **`GET /attention`** also has `"projects": {"example/shop": {"level": "muted", "since": "…"}}`, and `"for_projects": true` on each level that a project can have. With an older collector no level has it, so the apps leave the commands out.
- **The stream** has a new event `attention`, with the same data as `GET /attention`, when a rule changes. The sessions come as `session`, as after any change.
- **A session's `attention`** has `"source": "project"` when its level comes from the project, and `since` is then the time of the rule. An older app ignores `source`: it shows the session as muted, and can still set it to Normal.
- **A secondary copies the rules** with [the other settings](one-app.md#what-is-copied), and answers 409 `read_only` to a change, as for a project's default category. `GET /settings` gets them under a key of its own, `project_levels`, which an older secondary does not use: there the sessions are not muted until it is updated.

### In the collector

- **A table of its own,** `project_levels`, with the project, the level and when I set it. A database from before gets it empty.
- **The table of levels** says which ones a project can have, so that no other code asks for Muted by its name.
- **Each session of the project changes as if I had changed its level:** what is told, what counts as told, and the open notifications, all in one transaction. Archived sessions follow the rule too.

### In the apps

- **On the desktop, Mute Project** is under the levels in the submenu **Attention** of a session, and in the menu of a group by project. It becomes **Unmute Project** for a muted one. With several sessions selected it is there only when all are of one project.
- **On a phone** it is in the session's menu, under the levels.
- **Nobody should forget a rule,** as a question could go unseen for months. So:
  - The tooltip and the details of a session say where its level comes from: "Muted with its project for 12 days".
  - The details of a session that I set to Normal say that its project is muted.
  - A group by project has the icon of Muted beside its name.
  - **Muted projects** lists them all, each with its age and **Unmute**: on the page **Notifications** of File > Settings…, and in the settings of the phone apps. It is the only way to a muted project that has no session on the board.
- **Filters, groups and counts** take such a session as any muted one, by `attention`. They need no change.
- **On a secondary** the commands are off and say why, as those for the default category do.

### Steps

Each step is a pull request with its tests, and brings the documents that it changes up to date.

1. [ ] **The collector:** the table, the request, the event, which level counts, and what changes when a rule is set or taken back. Tests: each line of "Which level counts" and each change from one to another, my prompt, a session that starts later, one that learns its project late, a session with an open question and an open notification at both ends of a rule, the clocks of the archive, a restart, a viewer, and a database from before.
2. [ ] **Between a primary and its secondary.** Tests: a rule that is copied and one that goes, a session set to Normal on the secondary, a primary and a secondary from before, and a change that is refused.
3. [ ] **The desktop.** Tests: cases in `tests/cases/attention` for the texts of all apps, the menus of a session, of several and of a group, an older collector, a secondary, the list in the settings, and pictures in both themes.
4. [ ] **Android,** from the same cases. Tests: the menu, the page, the list, and what TalkBack is given to say.
5. [ ] **iOS,** the same, with VoiceOver.

### What needs care

- **Two clocks:** a session set to Normal on a secondary is compared with a rule from the primary. When the secondary's clock is behind, a choice made right after the rule can seem older, and then does not count.
- **Two repositories with one name:** a project is known by the last two parts of its remote, so two such repositories on different forges share a rule, as they share a default category.

**Left out:** On Hold and Priority for a project, an end at a date, a note on the rule, and folders, since a project covers its worktrees already.

Done when a session that starts in a muted project and asks something notifies no device and is in no count, also after my prompt; when one session of it that I set to Normal notifies; when an ended one leaves the board as usual; and when I can take the rule back on a phone.
