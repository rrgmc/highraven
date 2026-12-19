# Changelog

All notable changes to this project are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow
[Semantic Versioning](https://semver.org/).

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
