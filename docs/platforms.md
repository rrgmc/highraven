# How the systems behave

Findings about Windows and macOS that the apps depend on, seen on Windows 11 and macOS 27.3 in December 2026. Linux is still to check in [M0](milestones.md#m0-checks).

## Processes that outlive the hook

**Windows.** Claude Code runs a hook in a job that kills its members when it closes, and also kills children that were started detached or that left the job.

- Start the process with the desktop shell, Explorer, as its parent (`PROC_THREAD_ATTRIBUTE_PARENT_PROCESS`), with no console and no standard handles. It then survives the session.
- A job that kills its members when closed is also the right tool for our own children: `claude` and everything it starts end together on a timeout.
- Start `git` and `claude` with `CREATE_NO_WINDOW`. A program without a console of its own otherwise opens a console window for each.

**macOS and Linux.** A process in a session of its own (`setsid`) gets neither the `SIGTERM` nor the `SIGKILL` that `claude -p` sends its hooks' process group. Give our own children a process group, and end the group on a timeout.

## Notifications

### Windows

Toasts through WinRT.

- **The app ID** needs only a registry key, `HKCU\Software\Classes\AppUserModelId\<id>` with `DisplayName` and optionally `IconUri`. No Start menu shortcut is needed.
- **Register it before the first toast.** Windows remembers an ID's name from its first toast, and keeps showing the old one.
- **A click** can open a URL (protocol activation) with no COM activator in the program. A `highraven:` address would open the UI at a session this way; that is to check in M0.
- Notices of one app are grouped in the notification centre.
- `Show` succeeds even when nothing appears. Only `IToastNotifier.Setting` tells that the user turned the app's notifications off, which the tray menu should say.
- With the screen locked, or under Do Not Disturb, notices wait in the notification centre.

### macOS

- A signed app bundle can use the system's notification framework and handle the click itself. That is the plan, and it is to check in M0, along with what a headless Reporter can show.
- **`osascript`** shows a notification under Script Editor's name, and a click opens Script Editor. It is only a last resort.
- **`terminal-notifier`** opens a URL on a click, and replaces older notices of the same group. Homebrew's build is signed ad hoc, so macOS refuses its notices until the app is registered with `lsregister -f`, opened once, and allowed in the settings.
- With the screen locked, the content is hidden by the preview setting. Under Focus, notices are held and shown afterwards.
- The first connection of a new background program to the local network can fail once, most likely while macOS asks about or checks the access. Try again before reporting an error.

## Starting at logon

### Windows

- A value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` needs no elevation. It starts a program at sign-in and never restarts it.
- It can take minutes: 3.5 minutes after a boot was seen. Hooks run before that, so they may start Reporter first. The tray app must then take over from a headless Reporter: ask it to stop, wait for its lock, and go on.
- A console program started this way shows a window. Build the tray apps without a console, and start a headless one with none.

### macOS

- A LaunchAgent, or `SMAppService` from a signed app.
- `KeepAlive` with `SuccessfulExit: false` restarts after a crash but not after a normal exit, so stopping on purpose lasts. Exit 0 when another copy already runs, or launchd starts it again every 10 s.
- `launchctl bootout` returns before a running job is gone, and a `bootstrap` right after it fails with error 5. Wait until `launchctl print` no longer finds the job.
- launchd creates the log file itself, readable by everyone. Set its mode when the program starts.
- A LaunchAgent's `PATH` is short: it has neither Homebrew's folders nor `~/.local/bin`.

## Files

- **Owner-only** is mode 600, or on Windows a protected access list with the user, SYSTEM and Administrators.
- **Locks** taken from the system (`flock`, `LockFileEx`) go away when a process dies, which lock files by name do not.
- **Replace a file** by writing another and renaming it, so a reader never sees half of it.
- Paths in hook input on Windows have backslashes.

## Qt

- Qt's tray icon on Windows needs a window and a message loop, not a console.
- `QSystemTrayIcon::messageClicked` does not say which message it was.
- Check again after every Qt upgrade whatever needed a workaround.
