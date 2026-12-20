# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

## [0.4.0] - 2026-12-20

### Added

- The session list and the details window show the task list of Antigravity and Codex sessions too, as they do for Claude Code. Codex keeps one only when that is turned on: **Coding Agents** in Reporter's settings offers it, and `install --agent codex --task-list` does it. A step that failed has a red cross.
- Collector, Reporter, and the UI now support sending logs to an ECAppLog viewer via an optional `"ecapplog"` setting in each app's `config.json` (off by default; accepts `true`, `"host:port"`, or `{"enabled": true, "address": "...", "port": 13991, "app": "..."}`).
- A middle click on a session opens it in the agent's own app, in every list: sessions, activity, notifications and hours. It does nothing when the agent has no app for it on this computer. `Shift` and a middle click opens the session's page in the browser.
- A bell in the top bar opens the last notifications in a list under it, in the main window and in every detached dashboard. One click on a notification opens its session.
- A **Notifications** panel lists the last notifications, newest first, with the question that each session asked. A double click opens the session. A new standard dashboard has it as a tab; in a dashboard that you already have, unlock it and add it with **Add panel**.
- Every session has a **status**, made from its state and its pull requests: PR blocked, Ready to merge, Waiting, Merged, Not landed, or Your turn. It stands first in its row, before the state that the agent reported, and the list can be grouped, sorted and filtered by it.
- Notifications when all pull requests of a session are merged, when one is ready to merge, and when a session stopped with a blocked one. Another, for work left on a branch without a pull request, can be turned on.
- The session list shows what each session works on now: the current step of the agent's own task list, how many steps are done, and for how long it has been at it. **Current Steps** in the panel's menu turns it off.
- The details window shows the whole task list of a session.
- When an update of a coding agent changes something that High Raven reads, that part is left out and everything else goes on. The session's details, the menu of Reporter's icon and `highraven-reporter status` say what cannot be read.
- **Settings...** in the menu of the collector's icon: its name, address and port, the paired machines, the tokens for GitHub and GitLab, what notifies and after how long, ntfy, and the time limits. Nobody has to edit `config.json` for them any more, and all but the name, the address and the port count without a restart.
- **Settings...** in the menu of Reporter's icon, also with what was only in `config.json`: the automatic summaries, whose sessions notify here, and how often a working session reports.
- **Pause tracking** in Reporter's menu, or `highraven-reporter pause` and `resume`: the hooks of this computer send nothing and keep nothing until it is turned off.

### Changed

- Accounts are named in the dashboard, for all computers at once: **Name Accounts...** in the menu of the collector. Reporter finds out by itself which account a session belongs to, so the same Claude account is one entry whatever its config folder is called on each computer. Its email address never leaves the computer.
- The account's label is gone from Reporter: from **Coding Agents**, from the `install` and `skill` commands, and `accounts` from its `config.json`. After the update **Coding Agents** in Reporter's settings opens once: press **Update Hooks** for each folder. Update the collector first, then name the accounts again.
- The session list and the details window name each session's agent, such as Antigravity or Claude Code, in a pill beside its machine and account. Before, it was only a small icon.
- Activity has one line for each turn, which says how long the session worked ("Ready after 2 min"), in place of one line when it began and one when it ended.
- Activity and Hours are easier to read: the project is a plain text at the right, and only what needs you stands out in colour. The computer and the account are in the tooltip, or in columns that you turn on in the panel's filter form.
- The filter window has a new look: its choices stand in cards, with round buttons that show the colour of each state and category, and switches for what a list shows.
- The details window has a new look: a header with the session's state and its commands, and cards for the summary, repositories, working time, tokens and facts.
- The timeline in the details window joins its entries with a line, and says how long each state lasted.
- A session that ends its turn with a question while its work goes on, such as a watch over a pull request, now shows as "Background" with the question in grey, and not as "Needs input". Once that work is over, or silent for 20 minutes, it needs input and notifies. A question that the session stops for shows as before.
- A change of a panel's filter, groups, order or switches now lasts until High Raven closes, unless you save it: every start shows the saved ones. **Save** and **Revert to Saved** are in the filter form and in the panel's menu, and the form warns while something is not saved.
- A pull request in a merge queue is asked about every minute, so that its merge shows sooner.
- The menus of both icons are shorter. **Coding Agents...**, **Only when I use this computer** and **Start when I sign in** are now in Reporter's settings, and **Paired Machines...**, **GitHub and GitLab...** and **Start when I sign in** in the collector's.
- The list of sessions no longer shows a repository's main checkout while the session or its
  subagents work in a worktree of the same repository. The session's details still show it.
- High Raven itself shows the notifications now, no longer Reporter, and only while it runs. So a computer without coding agents has them too. After an upgrade, turn on **Start High Raven when I sign in** in its settings; a new installation offers it. What you had set for notifications is kept.
- Closing the window keeps High Raven in the tray, until you choose **Quit** there. It can be turned off in the settings, and stays off where you had turned it off.
- The choices for notifications are in High Raven's settings, under **Notifications**, and no longer in Reporter's. **Pause Updates** pauses the notifications too.

### Fixed

- On Windows, minimising High Raven to the tray no longer risks leaving a picture of its window on the screen, above all other windows.
- The lines of a list no longer lie over each other after its panel was made narrower or wider.
- On Windows, an upgrade opens High Raven's window again only when you press **Finish** with **Start High Raven** ticked, and no longer before the setup is done.
- The pull requests of a session in a worktree no longer show twice, on the line of the worktree and
  on the one of the main checkout.
- A session no longer lists a branch and its pull request because it looked into another worktree of
  the same repository. It lists one that it started in, moved to, edited files in or committed from.

## [0.3.0] - 2026-12-19

### Added

- Each session shows the icon of its agent, and its details say what that agent cannot report, instead of leaving a blank.
- A session whose agent does not announce that it waits shows as **May need you** when it has been silent for too long in the middle of something. It notifies after 3 minutes, as "May need input: …", and the collector's settings can change that time or turn it off.
- Reporter follows Google Antigravity too, its desktop app and its command line: sessions show with their state, questions, plans to review, subagents, repositories, pull requests and tokens. **Coding Agents...** installs its hooks, and so does `highraven-reporter install --agent antigravity`.
- Antigravity does not say when it waits for an approval, so a tool that stays silent shows as "May need you" after a while. A turn that ends while a command goes on shows as working in the background, not as ready.
- High Raven, Reporter and the collector each have an icon of their own, on their programs and their windows.
- Reporter's menu has a window that installs the Claude Code hooks and the command `/highraven-summary` for each account, and puts them right after an update. It opens by itself the first time.
- Reporter follows OpenAI Codex too: its sessions show with their state, approvals, questions, repositories, pull requests, waits on CI and tokens, and notify like Claude Code's.
- **Claude Code...** in Reporter's menu is now **Coding Agents...**, and installs the hooks for the accounts of both agents. `highraven-reporter install --agent codex` does the same, and `status --agent codex` says when Codex still has to be told to trust them.
- High Raven for a Linux desktop, and the collector alone for a server: archives that are unpacked in the home folder and need no administrator.
- The collector as a container image, `ghcr.io/rrgmc/highraven-collector`.
- Reporter for Linux without a window, for WSL and for servers where sessions run: an archive that is unpacked in the home folder and needs no administrator.
- A session whose agent was killed, crashed or closed without a word is now shown as ended, for Claude Code and for Codex's app. Its details say that its process is gone, and when it was last heard of if that happened while Reporter was not running. Resuming the session opens it again.
- Reporter follows Claude Code's sessions through its hooks and reports their state, questions, repositories, pull requests, waits on CI and tokens to a collector, also after it was away for days.
- One-line summaries of sessions: automatic ones, off unless turned on, and the skill `/highraven-summary`.
- `highraven-reporter` has commands to install the hooks and the skill, to start, stop and check Reporter, and to send a summary or link a pull request.
- A computer can be paired with several collectors, by comparing a six-digit number on both sides: in the UI, or with the `pair` commands. Nobody has to copy a token.
- Each collector gets every session of the computer. One of them is the main one, which the window and the notifications follow. While it is away, you are asked before another one is used, and it catches up when it is back.
- The collector can be reached over the network, always over HTTPS, and is found by itself when its address changes.
- The paired machines can be listed and removed, and categories can be copied from another collector.
- Dashboards as tabs along the top of the window, each with panels side by side, stacked or in tabs.
- Editing a layout (`F2`): drag panels and tabs, split cells, start from a ready layout, undo and redo.
- Dashboards can have a colour, be closed and opened again, be detached into windows of their own, and be exported and imported.
- Session lists with a filter, groups in any order, and a line for each session: its state, question, summary, context size, working time, repositories and branches.
- Categories with colours for sessions and projects, set from the menu or by dragging, and an archive.
- An activity feed, and the hours of any day with what was done in each.
- A details window for each session, with its timeline.
- A button in the window says which collector it shows and whether it answers.
- Reporter and the collector have an icon in the notification area or the menu bar, which shows their state, and a menu to open High Raven, start them at sign-in, and stop them.
- A session that waits for you longer than a minute shows a notification, and a click on it opens the session. Errors and sessions that may be stuck can notify too.
- The collector can send the same notices to a phone through an ntfy server of your own.
- `highraven-reporter autostart on` and `highraven-collector autostart on` start the programs at sign-in.
- The pull request, review and checks of each session's repositories, from GitHub and GitLab, with the time left and the failed checks by name. Add read-only tokens under **GitHub and GitLab...**, in the collector's menu in the window or in the menu of the collector's icon. They count at once, and the window says which one does not work.
- A session that waits on CI is ready as soon as its pull request is merged, closed or fails a check.
- Optional notices when a check fails and when a pull request is merged, off by default.
- **Only when I use this computer**, in the menu of Reporter's icon, can be turned off on a computer that is to show every notification, also while you use another one.
- **Open in Claude**, in the menu of a session and in its details, shows the session in Claude's desktop app, where its question can be answered. It is there for sessions of the desktop app on the same computer, and for every session with Remote Control on, also in a terminal or on another computer. Without the app it opens the session's page in the browser.
- A turn of Codex or Antigravity that ends with a question in its reply shows as "May need you", and notifies after a while.
- Installers for Windows and macOS, with the dashboards, Reporter, and the collector as an option. An upgrade keeps your choices and starts again what was running.
- Removing High Raven, on Windows in the settings and on macOS with **Uninstall High Raven**, also takes its hooks out of Claude Code's settings. `highraven-reporter uninstall` does it for every config folder at once.
- `highraven-collector stop` and `highraven quit` stop the collector and the dashboards.
- **New Standard Dashboard**, in the Dashboard menu and in the menu of the tabs, makes a dashboard like the one High Raven starts with: sessions, Activity and Hours.
- **File > Settings...** (and High Raven's tray menu) now has **Start High Raven when I sign in**. When one of the tray options is on, High Raven starts hidden in the notification area or the menu bar until called.
- The window can be paused when you expect no network: **Pause Updates**, in the collector's menu and under View. It keeps what it last showed and tries nothing until you choose **Resume Updates**. The sessions are still recorded meanwhile.
- The dashboards can stay at hand without a place among the open windows. **File > Settings...** has a switch to keep High Raven in the notification area or the menu bar when its window is closed, one for when it is minimised, and a key that shows or hides it from any program. All three are off at first.
- The collector can run as a Windows service, with nobody signed in: `highraven-collector service install`, in an administrator's terminal. `--move-data` moves the collector that you use already into it, and the computers stay paired.

### Changed

- The session list shows only the repositories that a session works in now, and those with an open pull request. Its details window still has them all.
- The Windows setup and the macOS installer start a new collector only when **Start the collector when I sign in** is ticked. An upgrade still starts again what ran.
- The project, machine and account of a session show as pills with an icon each, in the session list, in Activity and in Hours. The session list leaves out those that it is grouped by, and Hours has no account.
- GitHub and GitLab tokens are now tested as soon as they are saved or when the collector starts, even without any active sessions, so **GitHub and GitLab...** shows right away whether a token works, is rejected, or gets no answer.

### Fixed

- A session no longer lists worktrees and repositories that were deleted.
- On Windows, a collector that was just paired or removed could be missed until Reporter or High Raven started again, when another program had the list open at that moment.
- On Windows, a change to the list of collectors was sometimes refused, as if the list was in use, when Reporter and High Raven changed it at the same moment.
