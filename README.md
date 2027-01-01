# High Raven

See every AI coding session on all your computers in one window: which ones are waiting for you, which are working and about how long they still need, which are done, and what each is about.

![The High Raven window: five sessions in a short list, one of them marked as needing input, with the details of the selected session beside it](docs/images/dashboard.png)

If you run several sessions of Claude Code, OpenAI Codex or Google Antigravity at once, on one computer or on many, High Raven tells you where you are needed, so you do not have to go from terminal to terminal to find out.

High Raven is not an agent orchestrator. It does not start your agents, give them work or make decisions for them. You keep using them as you do now, and High Raven shows how far each one is and which one needs you.

It also tells you [about how long each session still needs](#how-long-it-still-takes), so you can do something else meanwhile, without looking again and again.

It is made against notification fatigue too. It does not repeat the notifications of your agents, but [decides by rules of its own](#notifications-that-matter): fewer notifications that do not matter, and new ones for events that do, such as a pull request that is ready to merge.

The [website](https://rrgmc.github.io/highraven/) gives a short tour.

## What it does

- **Shows what depends on you.** A session that asks a question, waits for an approval or failed stands out from the others.
- **Says how long it still takes.** A session at work shows [an estimate of the time left](#how-long-it-still-takes), its CI included.
- **Notifies you when it matters,** [by rules of its own](#notifications-that-matter): on the computer that you are using, or on your phone through its app or [ntfy](docs/collector.md#ntfy).
- **Follows pull requests and checks.** With a read-only token for GitHub or GitLab, each session shows its pull requests, their reviews and their CI.
- **Keeps the story of each session:** its summaries, its task list, its timeline, the tokens it used, and the hours it worked.
- **Shows as much or as little as you want.** You choose [what each session shows](#as-much-or-as-little-as-you-want), from a title and one line to every branch and check.
- **Fits the way you work.** Dashboards are made of panels that you arrange, with filters, groups and categories of your own.
- **Is light, and native everywhere.** Every app is native code for its system, also on [Android and iOS](#light-and-native), and needs little memory and almost no processor time.
- **Stays on your computers.** There is no account and no cloud service. Prompts, replies, transcripts and tool output never leave the computer where the session runs. [What does](docs/design.md#security-and-privacy) goes to your own collector: titles, states, short summaries, the questions that sessions ask, and the like.

## How long it still takes

Waiting is easier when you know for how long. High Raven shows the time left in the row of each session, wherever it has something to go by, and the way it is written says what kind of estimate it is:

| In the row | What it means | Where it comes from |
|---|---|---|
| `~45 min` | The work takes about that long | The session itself, when you ask it with [`/highraven-progress`](docs/install.md#the-hooks) |
| `~20–60 min` | The list of tasks may end within that range | How long your earlier lists took, once about 15 are finished |
| `>28 min` | CI needs at least that long, and more work can follow | Earlier runs of the same repository, with the jobs that have not started yet |
| `queue 2, ~8 min` | The pull request is second in the merge queue | GitHub's own estimate, or how long the last ones took on GitLab |
| `∞ + 45 min` | The work that is left, after a wait that nobody knows the end of, such as a review | The session itself |
| `+5 min` | It should have been done 5 minutes ago | Any time left of a session or its CI that has run out |

- **The time of the work goes down while the session works,** and stands still while it waits for you, as the work that is left stays as much.
- **The order "Finishes soonest"** puts the session that is done first at the top of a list.
- **It is the same on your phone,** in the apps for Android and iOS.

The ranges and the times of CI need no report from the session, so they cost no tokens. Those of CI and of a merge queue need [a token](docs/install.md#pull-requests-and-checks) for GitHub or GitLab. For what the reports of a session cost, see [Token use](#token-use).

All of these are estimates, and some are wrong. Tried on 12 days of one user's lists, the real end was within the range half of the time. The documents say how [the ranges](docs/collector.md#when-a-list-of-tasks-may-end) and [the times of CI](docs/collector.md#the-time-left-of-a-run) are worked out.

## Notifications that matter

An agent notifies for its own session alone. With many sessions, you get too many notifications, and still miss events that matter. High Raven sees all your sessions and their pull requests, so it can decide better.

**Fewer that do not matter:**

- **It waits a moment first.** What you or the session settle within that time does not notify.
- **It tells you once** for each wait, on the computer that you are using. Phones can be told only when you are away from your computers.
- **It takes a notification away** when its matter is settled or you acted on it, also on your other devices.
- **You can quiet a session.** On Hold tells you less of it, and Muted nothing.

**More that do:**

- **Pull requests:** one is blocked or ready to merge, or all of a session's are merged. This needs a token for GitHub or GitLab.
- **Trouble, if you turn it on:** a session failed or may be stuck, or a check failed.
- **A session that you wait for:** give it Priority, and you are told when its turn finishes.

[The rules](docs/collector.md#notifications) are written down in full. Your agents' own notifications stay as they are: turn them off in each agent if you want only those of High Raven.

## As much or as little as you want

The picture at the top is a dashboard with few panels and a short list: one line for each session, and the rest in the details beside it. High Raven starts with the layout **Full**, which shows [almost every part of a session at once](#with-everything-shown). You do not have to keep it. This is a list with the layout **Calm**:

![A session list with the layout Calm: each session has a colored dot, its status, its title and at most a line or two](docs/images/layout-calm.png)

To change it, open the menu of the session list (**⋮**), and choose another one under **Session Layout**:

| Layout | Shows |
|---|---|
| **Full** | almost every part |
| **Compact** | the most in the fewest lines |
| **Calm** | the status, the title and one line with the summary |
| **Pull requests** | the branches and checks, those with a problem first |

You can also change these four, or make layouts of your own, in **View > Session Layouts…**. Each part of a session can be shown, shortened or hidden, and a preview follows each choice:

![The settings of a session layout, with the choices at the left and a preview of four sessions at the right](docs/images/layout-settings.png)

Every session list can have a different layout. The highlight, the space and the shade of the rows are the same in all lists, in **File > Settings… > Appearance**. A question that waits for you, and the reason why a session failed, show in all of them.

## Screenshots

The dashboard at the top, in the dark theme:

![The same dashboard in the dark theme](docs/images/dashboard-dark.png)

### With everything shown

These show what is there when you want to see more. A dashboard with the layout **Full**, more sessions, and the activity feed beside them:

![A dashboard with the layout Full: sessions by project, with their questions, tasks, branches, pull requests and checks, and the activity feed beside them](docs/images/dashboard-full.png)

The details of a session, with its pull requests, tasks and timeline:

![The details window of one session](docs/images/details.png)

The sessions in these pictures are invented.

## Install

Download the file for your system from the [latest release](https://github.com/rrgmc/highraven/releases/latest):

| System | File |
|---|---|
| Windows 10 (1809) or newer, 64 bits | `highraven-<version>-windows-x64.exe` |
| macOS 13 or newer, Apple silicon or Intel | `highraven-<version>-macos.pkg` |
| Linux with a desktop, x86-64 | `highraven-<version>-linux-x86_64.tar.gz` |
| Linux server or WSL, x86-64 | `highraven-collector-<version>-linux-x86_64.tar.gz`, or the [container](docs/install.md#the-collector-in-a-container) |
| Android 14 or newer | `highraven-<version>-android.apk` |
| iPhone or iPad, iOS 17 or newer | `highraven-<version>-ios-unsigned.ipa`, which [you sign yourself](docs/install.md#iphone-and-ipad) |

The Windows installer is not signed yet, so SmartScreen warns about it: choose **More info**, then **Run anyway**.

The [installation guide](docs/install.md) has every step for each system, and how to upgrade and remove it.

## Get started

High Raven has two apps: **High Raven**, the window with the dashboards, and **High Raven Collector**, which runs beside the clock or in the menu bar and follows the sessions.

1. **Choose where the sessions are kept.** On the computer that is always on, or your only one, open **Settings…** in the menu of the collector's icon and choose **Primary** under **Role**.
2. **Connect your agents.** On the page **Coding Agents** of the same window, pick the folder of each agent and press **Install Hooks**. Codex then asks you to [trust them once](docs/install.md#the-hooks). Sessions that already run take part from their next start.
3. **Open High Raven.** Your sessions show as they start.
4. **Add your other computers.** Install it there too, and leave **Sends only** as their role. Choose **Pair a Machine…** on the first computer and **Connect to a Collector…** on the other, and confirm on both that they show the same number.
5. **Add pull requests and checks**, if you want them: [give the collector a token](docs/install.md#pull-requests-and-checks) for GitHub or GitLab.

For a laptop that leaves home, a second home, or a move to another computer, see [the guide](docs/install.md#a-laptop-away-from-home).

## Light and native

High Raven runs all day beside your agents, so it is made to stay out of their way. No app is a web page in a window: each is native code, written for its system.

| System | Made with |
|---|---|
| Windows, macOS, Linux | C++ and Qt, for the window and the collector |
| Android | Kotlin and Jetpack Compose |
| iPhone and iPad | Swift and SwiftUI |

The hook that your agents call is a small C++ program of its own, without Qt.

Measured on a Mac with an M2 Pro, in December 2026:

| | Processor, of one core | Memory |
|---|---|---|
| The window, in sight, with sessions at work | 1.3% | 82 MB |
| The window, hidden | less than 0.1% | 82 MB |
| The collector | 0.4% | 36 MB |
| The collector's icon in the menu bar | 0.6% | 61 MB |

The window had a small set of invented sessions, and needs more memory with many: 192 MB in one real case, with version 1.12.0. The collector and its icon are those of 1.12.0, following real sessions. The other systems and the phone apps were not measured.

On Windows and macOS, the window can also show [a session's page in a tab](docs/design.md#the-page-in-a-tab). Only that uses a browser engine, Chromium. It makes the installed app about 500 MB larger on macOS, but does not run before you open a page, and a page is unloaded a minute after you leave it. About 70 MB of memory then stay in use until you quit High Raven.

To save a little more, turn off **Animate sessions at work** in **File > Settings… > Appearance**.

## Token use

**Following your sessions costs next to nothing.** The hooks add no tokens. Only the short descriptions of High Raven's three commands do, about 200 in the context of each session. That is all that most sessions ever get: **about 0.06% more tokens**.

**The commands cost more, and only in the sessions where you use them.** Each report of `/highraven-progress` or `/highraven-summary` reads the whole conversation again, nearly all of it from the cache.

Measured in Claude Code on one Mac, in December 2026:

| Sessions | Added tokens | Added cost, at API prices |
|---|---|---|
| 255 that used no command | 0.06% | 0.05% |
| 9 that used the commands, mostly `/highraven-progress` every 10 minutes | 2.8% | 1.5% |

Among those nine, the added cost went from 0.1% in long, busy sessions to 19% in a short one that mostly waited.

To use less, choose a longer interval, such as `/highraven-progress every 30 minutes`. Or have the collector write the reports, with a short call to a small model outside the session: in its **Settings…**, on the page **Summaries**, turn on **How far it is, and the time left**. It knows less about the session than the command does.

These figures were read from the transcripts of the sessions, and the size of the descriptions is an estimate. Codex and Antigravity were not measured.

## What works today

High Raven is young, and still changes from release to release.

| | |
|---|---|
| Claude Code | works on Windows and macOS |
| OpenAI Codex, Google Antigravity | new, tried on Windows only |
| Linux desktop | new, not yet tried on a real one |
| Gemini CLI, Cursor | planned |

The [changelog](CHANGELOG.md) says what each release brought. Found a problem, or miss something? [Open an issue](https://github.com/rrgmc/highraven/issues). For a vulnerability, follow the [security policy](SECURITY.md) instead.

## For developers

[Building High Raven](docs/building.md) says how to build and test it, and the [documents](docs/README.md) describe its design.

## License

The source code is under the [MIT License](LICENSE). One of the programs, `highraven-collector`, is linked with Qt HTTP Server, which is under the GPLv3. So that program, as built, is [distributed under the GPLv3](licenses/highraven-collector.txt).

## Author

Rangel Reale (realerangel@gmail.com)
