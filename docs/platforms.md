# How the systems behave

Findings about Windows and macOS that the apps depend on, seen on Windows 11 and macOS 27.3 in December 2026. The Linux desktop is not tested ([decision](design.md#decisions)); what is said about it comes from documentation, or from code that only was built.

## Processes that outlive the hook

**Windows.** Claude Code runs a hook in a job that kills its members when it closes, and also kills children that were started detached or that left the job.

- Start the process with the desktop shell, Explorer, as its parent (`PROC_THREAD_ATTRIBUTE_PARENT_PROCESS`), with no console and no standard handles. It then survives the session.
- A job that kills its members when closed is also the right tool for our own children: `claude` and everything it starts end together on a timeout.
- Start `git` and `claude` with `CREATE_NO_WINDOW`. A program without a console of its own otherwise opens a console window for each.

**macOS and Linux.** A process in a session of its own (`setsid`) gets neither the `SIGTERM` nor the `SIGKILL` that `claude -p` sends its hooks' process group. `QProcess::startDetached` makes one. On macOS the watcher, started by a hook or by `highraven-collector start`, went on after its terminal and that terminal's process group were gone (M3). Give our own children a process group, and end the group on a timeout. A program among them that starts a session of its own leaves the group and is not ended; on Windows the job has no such way out.

**Output lost at exit, on Windows.** A program can end with its usual exit code and without what `stdout` had buffered. The C runtime is a DLL, and flushes only as `ExitProcess` unloads it, after the other threads were ended. If one of them was still starting then, the flush did not always happen: in 17% of the runs of a small program with a busy machine, and in none once the thread ran or after an `fflush(stdout)` before `exit` (Windows 11, December 2026). Flush before the end of a program that has threads, or write with `WriteFile` as `Console_windows.cpp` does.

## The end of another program's process

How the hook and the watcher know the process of an agent, and notice its end (`src/hook/HookAncestors*`, `src/platform/core/ProcessWatch*`). An ID alone is not enough: the systems use it again.

| | Windows | Linux | macOS |
|---|---|---|---|
| the parent | `NtQueryInformationProcess` | `/proc/<id>/stat` | `proc_pidinfo` |
| its start | `GetProcessTimes` | field 22 of `stat`, with the boot's ID, since it counts from the boot | `proc_pidinfo` |
| its end | a wait on its handle, which also says when it was | a `pidfd` (Linux 5.3) | a look every 5 s |

- **On Windows a parent's ID can belong to another process** by now: the system keeps the number and not the process. One that started after its child is not its parent. On macOS and Linux a process whose parent ends gets another, `init` or the like.
- **A process that has ended can still be there:** on Windows while a program holds its handle, on Linux and macOS until its parent asks how it ended. Its exit code or state says so.
- **Where nothing tells of the end,** as on Linux where a container forbids `pidfd_open`, the watcher looks every 5 s.
- **The environment that a process was started with tells what started it,** also once its parent has gone: `/proc/<id>/environ` on Linux, `sysctl` with `KERN_PROCARGS2` on macOS (seen on 27.3). Both give it for the user's own processes. The guard of the tests finds what a killed test left that way (`tests/support/TestGuard.h`).
- **In a container the IDs are others.** The hook sends the machine's ID and the PID namespace, and a watcher elsewhere takes the process for one that it cannot see.

## The load of a computer

How the watcher reads [how busy its computer is](watcher.md#computer-load) (`src/platform/core/SystemLoad*`). Every system counts the processor's time since the start, over all cores, so a share needs two readings. The macOS calls were run on 27.3. Those of Windows and Linux are as documented: not run yet.

| | macOS | Windows | Linux |
|---|---|---|---|
| the processor | `host_statistics` with `HOST_CPU_LOAD_INFO` | `GetSystemTimes` | the line `cpu` of `/proc/stat` |
| the memory in use | `host_statistics64` with `HOST_VM_INFO64`, of `hw.memsize` | `ullTotalPhys` less `ullAvailPhys` of `GlobalMemoryStatusEx` | `MemTotal` less `MemAvailable` of `/proc/meminfo` |

- **It costs next to nothing:** the processor and the memory together took 2.3 µs on an Apple silicon Mac, the mean of 1000 readings on a busy computer (Release build).
- **On macOS free memory says little,** as the system fills it with files that it can drop. Activity Monitor's "Memory Used" is near the internal pages less the purgeable ones, plus the wired ones, plus those of the compressor.
- **The counters of macOS have 32 bits** and count 100 times a second for each core, so with 10 cores one starts again after about 50 days. A counter that goes back gives no share for one reading.
- **`mach_host_self()` takes another reference** to the port at each call, so it is called once and kept.
- **On Windows the kernel's time has the idle time in it,** so the busy time is kernel plus user less idle.
- **On Linux the waiting time (`iowait`) counts as idle** and can go back a little. The time of guests is in `user` and `nice` already.
- **In a Linux container** both files are usually those of the whole computer and not of the container.

## The Desktop app's private folders

On Windows the Claude Desktop app is a packaged (MSIX) app, and every program that its sessions start, hooks included, sees a private version of some places. Seen in M0 with the app 19.39161, by writing from such a program and reading from one started with Explorer as its parent:

| Written by a program of the app | Seen outside |
|---|---|
| a new folder in `%LOCALAPPDATA%` | **no** |
| a file in a `%LOCALAPPDATA%` folder that was first made outside | yes, both ways |
| a folder in the home folder (`%USERPROFILE%`) | yes |
| a new key under `HKCU\Software` | **no** |

- So what the hook and the watcher share is in the home folder, never in `%LOCALAPPDATA%` or `%APPDATA%`, or the spool of a Desktop session would be where the watcher cannot see it.
- The registry entries (starting at logon, the notifications' app ID, the `highraven:` address) are written by the installer, or by a watcher or a UI that runs outside. `highraven-collector install` or `autostart on`, run by a session of the app, must hand that to the running watcher.
- `GetCurrentPackageFullName` does not give it away: such a program has no package of its own.
- A program started with Explorer as its parent is outside, so a watcher that the hook starts is too.

## Notifications

### Windows

Toasts through WinRT.

- **The app ID** needs only a registry key, `HKCU\Software\Classes\AppUserModelId\<id>` with `DisplayName` and optionally `IconUri`. No Start menu shortcut is needed.
- **Register it before the first toast.** Windows remembers an ID's name from its first toast, and keeps showing the old one.
- **A click** can open a URL (protocol activation) with no COM activator in the program. An address of our own works the same way (M0): Windows starts the program registered for it under `HKCU\Software\Classes`, which hands the session to the UI already running over a local socket. The window comes to the front when the new process first calls `AllowSetForegroundWindow` for the running one.
- **A click names its notification** (M0): with three showing, a click on the middle one opened its own session, with the window in front.
- Notices of one app are grouped in the notification center.
- `Show` succeeds even when nothing appears. Only `IToastNotifier.Setting` tells that the user turned the app's notifications off, which the UI's tray menu should say.
- Until an ID's first toast, `Setting` fails with "element not found". That means "not known yet", not "off".
- With the screen locked, or under Do Not Disturb, notices wait in the notification center.
- **An action in the menu of a right click** is an `<action>` with `placement="contextMenu"`, which adds no row of buttons. With `activationType="protocol"` Windows opens its `arguments` as an address. As documented; not tried yet.
- **Taking one away:** `ToastNotificationManager::History().Remove(tag, group, app ID)`, on the screen and in the notification center, also after a restart of the program. A toast needs a tag for it, of 16 characters at most before Windows 10 1703. As documented; not tried yet.
- **Closing one** raises the toast's `Dismissed` with `UserCanceled`, and a banner that ends by itself with `TimedOut`. The documentation says nothing of a clear in the notification center, and the object of a toast is gone after a restart of the program. As documented; not tried yet.
- **A toast makes a sound** unless it has `<audio silent="true"/>`. `<audio src="ms-winsoundevent:Notification.IM"/>` chooses another one of a fixed list. Files of our own need a packaged app. As documented; not tried yet.
- **A toast cannot style its text**: no colors, fills or rounded labels. What should look like the app is drawn as a picture. An `<image>` with no `placement`, given as a `file:///` path, shows below the text as wide as the toast; drawn as wide as the toast with the parts at its left, the badge and pills of the session rows kept their size (Windows 11 build 26300, dark notifications, seen in December 2026). The toasts had that until the end of December 2026. Now they have the picture of the project with `placement="appLogoOverride"`, at the left of the text, as on macOS. Windows alone decides how large it is: a status sign there was once judged too big. The new one has not been looked at yet.
- **Toasts follow the Windows mode, not the app mode**: `SystemUsesLightTheme` under `HKCU\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize`. Qt's color scheme follows the apps' one, so a picture that needs the color of a toast has to ask the registry. That of the project needs none: what is around it is see-through.

### The last input

How long ago a computer was used, for [the choice of the computer that shows a notice](collector.md#the-computer-in-use). The Windows call was run on Windows 11 (10.0.26300), and the one of macOS on 27.3. Both went on counting while nobody used the computer:

- **Windows:** `GetLastInputInfo`, for the session that the program runs in. It gives a 32-bit count of milliseconds that starts again after 49.7 days, so take the difference in 32 bits.
- **macOS:** `HIDIdleTime` of `IOHIDSystem`, from IOKit. It needs no permission and no desktop, and takes under 1 ms. It counts every user's input, so `CGSessionCopyCurrentDictionary` has to say first that the program's user has the screen.
  - **Do not use `CGEventSourceSecondsSinceLastEventType`.** It gives the same number, but in a process that could not reach the window server it never came back: it waits for a lock that its own thread holds.
  - Not tried: a real SSH session, and two users signed in at once. A process without the window server was made with `sandbox-exec`.
- **Linux:** each desktop has a way of its own, and Wayland has none that all of them share. So it cannot be told.

### macOS

Through the system's UserNotifications framework, from an app bundle. Seen in M0 on macOS 27.3 with Qt 6.10.3 and a bundle signed ad hoc:

- **Ad hoc signing is enough** for a locally built app. macOS asked once for permission, and did not ask again after a rebuild. A Developer ID was not tried.
- **Sign the bundle, not only its program.** The linker signs the program by itself, under its file name and without the `Info.plist`. The build then signs each bundle ad hoc, as M0 did by hand, so the signature has the bundle's identifier (M7). Whether notifications work without that was not tried.
- **The name and icon are the bundle's.** Without an icon of its own the app gets a blank placeholder.
- **A click names its notification.** With three showing, a click on the middle one brought the window to the front at the right session: with the window open, from Notification Center with the window closed, and with the window on another Space, where macOS switched to the window's Space.
- **A click on a notification of an app that has ended starts the app,** and the new process gets the click. Set the delegate at the start, before the event loop runs, or the click is lost. macOS starts it as a plain launch of the bundle, not with the arguments of the process that ended.
- **A headless program inside the bundle** (`QCoreApplication`, no icon) shows notifications too, under the bundle's name, and gets the click. It was the same started from a terminal and from a LaunchAgent. The permission had been given to the bundle before; asking for it headless was not tried.
- **But each click on a headless program's notification also shows an error,** "The application … is not open anymore", although the click arrives. Marking the bundle as a background app (`LSUIElement`) did not help, and neither did creating an `NSApplication` with no icon while Qt kept its own event loop. Running `NSApplication`'s own loop was not tried. So on macOS they have to come from a program with a window or an icon: the UI.
- **Set `LSUIElement` in the bundle.** The tray version then has its icon, menu, notifications and clicks as before, its window still comes to the front, and no Dock icon shows. Without it macOS lists even a headless program as an ordinary foreground app, and a Dock icon was seen once during the headless checks.
- **A click can open another app.** From the tray version with `LSUIElement`, a click that opened a file in TextEdit through `NSWorkspace` (Qt's `QDesktopServices::openUrl`) brought TextEdit to the front each time: not running before, behind other windows, from Notification Center, and clicked from another Space. So the watcher opens the UI this way. All of this was seen with the tray version of the watcher, which showed the notifications up to 0.3; the app High Raven, which shows them now, has the same code and was not tried yet.
- A headless program needs `QT_EVENT_DISPATCHER_CORE_FOUNDATION=1`, set before `QCoreApplication`, because the framework's callbacks use the system's run loop.
- **Callbacks run later and on another thread.** An Objective-C block keeps a C++ reference as a reference, so copy a `const QString &` into a local before the block uses it. The probe crashed on this.
- **`osascript`** shows a notification under Script Editor's name, and a click opens Script Editor. It is only a last resort.
- **`terminal-notifier`** opens a URL on a click, and replaces older notices of the same group. Homebrew's build is signed ad hoc, so macOS refuses its notices until the app is registered with `lsregister -f`, opened once, and allowed in the settings.
- **An action belongs to a category,** with its text, and a notification names its category. Setting the categories replaces all of them, so those of an earlier run are asked for first and kept: their notifications may still show. One with no option (`UNNotificationActionOptionNone`) tells the program without bringing it to the front. Seen on macOS 27.3 with a bundle signed ad hoc: the action showed, a click on it was told with the notification's session, and macOS took the `claude://` link that the program then opened.
- **How much room there is** (macOS 27.3, seen with a test app, December 2026). Without a subtitle the title has two lines. With one, the title and the subtitle have one each. The text then has up to four lines beside a picture. There is no way to give any of it a color, a fill or another layout, but for an app extension, which only changes the opened notification.
- **A picture** (`UNNotificationAttachment`) shows as a small square at the right, about as high as the app's icon. macOS shows the middle of one that is not square, also when `UNNotificationAttachmentOptionsThumbnailClippingRectKey` asks for another part. It **moves the file away** to a place of its own, so each notification needs a file of its own.
- **The app's icon at the left cannot be changed.** Only a "communication notification", of a message from a person, shows another picture there. It needs an entitlement, and was not tried.
- **A notification is silent** unless its content has a `sound`, also when the app has the permission for sounds. While the app is in front, `willPresentNotification` has to allow the sound too (`UNNotificationPresentationOptionSound`). The user can turn off the sounds of an app in the system's settings.
- **The sounds of macOS work by name:** `soundNamed:` with `Submarine` or `Submarine.aiff` played the file of `/System/Library/Sounds`. Apple's header names only the app's own folders and its bundle, from where a WAV file played too. A name without a file played another sound of the system, with no error to the app. Seen in the system's log on macOS 27.3, December 2026, with a test app signed ad hoc.
- **Taking one away:** `removeDeliveredNotificationsWithIdentifiers:`, by the identifier that its request had. It leaves the others, does not mind one that is gone, and works after a restart of the program too. Seen on macOS 27.3 with a bundle signed ad hoc.
- **Closing one** is told only for a category with `UNNotificationCategoryOptionCustomDismissAction`, as `UNNotificationDismissActionIdentifier`. A banner that ends by itself is not a dismissal. Not tried yet, and neither is Clear All.
- **A bundle below `/private/tmp` gets no permission:** "Notifications are not allowed for this application", without a question. The same one in a folder of the user's got it.
- With the screen locked, the content is hidden by the preview setting. Under Focus, notices are held and shown afterwards.
- The first connection of a new background program to the local network can fail once, most likely while macOS asks about or checks the access. Try again before reporting an error.
- Discovery over loopback worked at once from an app of its own, with no question from the system (M4, macOS 27.3). Real broadcasts are still to be tried.

### Linux

freedesktop.org's Desktop Notifications over D-Bus. As its specification says, and not tried yet on a real desktop:

- `Notify` answers with a number, and `CloseNotification` with that number takes the notification away.
- **The actions** are pairs of a name and a text. The one named `default` is the click, and `ActionInvoked` says which one it was. Each desktop shows the others in its own way.
- **The numbers count only while the program runs:** a server that starts again gives them anew. So one of an earlier run is left alone.
- **The picture** is the hint `image-path`, an address that begins with `file://`. Where the desktop shows it, and how large, is its own choice.
- **The sound:** the hint `sound-name` names one of the desktop's sounds, by freedesktop.org's sound naming specification, and `suppress-sound` asks for none. Many desktops play none at all.
- **The body** may have line breaks. Some desktops show one line of it until the notification is opened.
- `NotificationClosed` comes when one expires too. A desktop that then still lists it keeps it there. Its reason says which it was: 1 expired, 2 closed by the user, 3 taken away by `CloseNotification`.

## Starting at logon

### Windows

- A value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run` needs no elevation. It starts a program at sign-in and never restarts it.
- It can take minutes: 3.5 minutes after a boot was seen. Hooks run before that, so they may start the watcher first. The tray app must then take over from a headless watcher: ask it to stop, wait for its lock, and go on.
- A console program started this way shows a window. Build the tray apps without a console, and start a headless one with none.

### macOS

- A LaunchAgent, or `SMAppService` from a signed app.
- `KeepAlive` with `SuccessfulExit: false` restarts after a crash but not after a normal exit, so stopping on purpose lasts. Exit 0 when another copy already runs, or launchd starts it again every 10 s.
- `launchctl bootout` returns before a running job is gone, and a `bootstrap` right after it fails with error 5. Wait until `launchctl print` no longer finds the job.
- **A loaded entry can refuse a new version** (macOS 27.3, seen once, December 2026). `launchctl print` then shows an `LWCR` with a `cdhash`: launchd runs only the programs with those hashes. After an upgrade macOS ended the collector at once, with "Launch Constraint Violation" in its crash report, and launchd tried every 10 s to renew the rule, with "Unable to get updated LWCR". `launchctl kickstart` had answered 0. After a `bootout` and a `bootstrap` the entry had no such rule. It probably came from a build signed ad hoc, which has no team to go by: one was installed the day before. The same change of signature was no problem for an entry without the rule. So the installer loads the entry anew at each upgrade, looks whether the collector runs, and else opens the app.
- launchd creates the log file itself, readable by everyone. Set its mode when the program starts.
- A LaunchAgent's `PATH` is short: it has neither Homebrew's folders nor `~/.local/bin`.

### Linux

- A desktop file in `$XDG_CONFIG_HOME/autostart` (`~/.config/autostart`). `Hidden=true`, or `X-GNOME-Autostart-enabled=false` from GNOME's settings, turns it off and leaves the file.
- The program's path in `Exec` is escaped twice: as a string of the file, and inside the quotes of the command. `%` is doubled. A path with a line break or another control character is refused: in the file it would begin a line of its own.

### When the user turns it off in the system

The entry stays, so it has to be looked for, or the menu would say "on":

- **Windows:** Task Manager and the Settings write a value of the same name under `…\CurrentVersion\Explorer\StartupApproved\Run`, 12 bytes whose first is odd for "off". Deleting it allows the entry again.
- **macOS:** `launchctl print-disabled gui/<uid>` lists the job as disabled. `launchctl enable` allows it again.

These come from the systems' behavior as documented or known, and were not tried on real ones yet (M7). On macOS 27.3 the list has lines such as `"<label>" => disabled`, and `launchctl print` has `pid = ` for a job exactly when it runs (77 jobs). Whether switching an app off under Login Items puts it in that list is still to be tried.

## Windows services

How [the collector's service](collector.md#the-windows-service) depends on Windows. **Seen** is what was tried on Windows 11 (10.0.26300), by hand and with `packaging/windows/check-service.ps1` as administrator (December 2026). The rest is from Microsoft's documentation.

Seen:

- **The ID of a service's account** is the SHA-1 of the service's name, in capitals and UTF-16, as five numbers after `S-1-5-80`. So its files can be made private to it before there is a service. `sc showsid <name>` gives the same one, also for a service that does not exist.
- **Every user can look at a service,** its state and its command line included, so nothing secret may be on that.
- **Every user can make folders in `C:\ProgramData`,** and stays the owner, who can change who may open them. So a folder that is there already proves nothing about who filled it.
- **`%LOCALAPPDATA%\Programs`** is open to its user, administrators and SYSTEM. A service's account cannot even read a program there.
- `StartServiceCtrlDispatcher` fails at once in a program that was started by hand (error 1063).
- **A service with a virtual account** installs and runs with no password asked for, from a path with spaces in quotes, and opens files that only it, administrators and SYSTEM may open.
- **With `SeChangeNotifyPrivilege` as its only privilege** it still listens, answers over HTTPS and writes its database.
- **After its process is killed** Windows starts it again by itself. After a stop that was asked for, it does not.

From the documentation:

- **A virtual account** is named `NT SERVICE\<service>`, with no password. Windows loads a profile for it, where [Schannel's copy of the key](#windows-schannel) goes. That stays in `C:\Windows\ServiceProfiles` after the service is removed.
- **The dispatcher blocks its thread,** and the service's main function and the controls come on threads of Windows. Qt keeps the main thread, so the dispatcher has one of its own.
- **Report each state in time,** with a number that counts up while starting or stopping. "Stopped" is the last report, when everything is closed: the process may be ended right after it.
- **Restarting after a failure** is for crashes only, unless `SERVICE_CONFIG_FAILURE_ACTIONS_FLAG` is set. Then a stop with an exit code other than 0 counts too.
- **At a shutdown** a service gets a few seconds. One that takes `SERVICE_CONTROL_PRESHUTDOWN` is told before the others, and has a time of its own (`SERVICE_CONFIG_PRESHUTDOWN_INFO`).
- **A console program as a service** also gets the console's events. `CTRL_LOGOFF_EVENT` comes when any user signs out, and is no reason to end.
- **A path with spaces and no quotes** makes Windows try `C:\Program.exe` first.
- **Services may act as a user that connects to them** (`SeImpersonatePrivilege`), which has been turned into the rights of SYSTEM. `SERVICE_CONFIG_REQUIRED_PRIVILEGES_INFO` takes away what is not on its list.
- **The firewall asks nobody** for a service. It just blocks it.
- **A file that an administrator makes** can belong to the user and not to the group, depending on a policy, and the user's other programs could then change who may open it. `TokenOwner` sets it for the process.

## Programs without a console on Windows

- Started from a terminal, they have no stdout unless it is redirected. `AttachConsole(ATTACH_PARENT_PROCESS)` borrows the terminal's. Give it back at once, or closing the terminal ends the program.
- Borrowing replaces the standard handles, and giving back leaves them invalid: look up once, at the start, what the program was started with (M1).
- The terminal does not wait for them, so its prompt shows before their output.

## The terminal of a process

How [a session's terminal](design.md#showing-the-terminal) is found on Windows (seen on Windows 11, build 26300, with Windows Terminal 1.25.3521.0). `src/platform/terminal` does it.

- **From the process to the window.** After `FreeConsole` and `AttachConsole(<process>)`, `GetConsoleWindow` gives the console's window. In a classic console that is the visible one (`ConsoleWindowClass`). In Windows Terminal it is an unseen `PseudoConsoleWindow`, whose `GetAncestor(…, GA_ROOTOWNER)` is the terminal's (`CASCADIA_HOSTING_WINDOW_CLASS`). Two others were seen that had no owner, so nothing leads on from them. A process started with no window has a console and no console window.
- **Joining a console is for the whole process,** and closing that console ends all of its members. So only a program that ends at once does it.
- **All consoles of one terminal window can be listed:** `EnumWindows` gives every `PseudoConsoleWindow`, and `GetWindowThreadProcessId` of one gives a program that runs in it, not the terminal. Joining each gives its title, in 0.4 to 11 ms.
- **UI Automation lists the tabs** as `TabItem`, with their names, in 11 to 250 ms, once 3 s with the window just opened. All of 30 tabs were there, also those out of sight, and also while the window was minimized. `SelectionItemPattern.Select()` works then too. Nothing in a tab leads to its process: `AutomationId` is empty.
- **A tab is known by its title only,** the console's title against the tab's name. Three things make that unsure, and each can be seen: another console of the window has the same title; no tab has it, as one that was renamed (`--title` with `--suppressApplicationTitle`) or shows another of its panes, since a tab has the name of the pane in use; or several tabs have it, as a tab whose program has ended stays with its last name. The panes themselves are all called after the profile.
- **A tab that was sure once is remembered,** so that it is found again when its title says nothing. Each search notes what the titles tell of every console in the window, in `terminal-tabs.json` in the watcher's cache folder: the tab's `GetRuntimeId`, with the window, and the console's window with a program in it and when that was started. By Microsoft's documentation the ID stays the same while the element is there. The titles count first, and the memory only when they are not sure. A tab that was moved to another window has to be told by its title again. A console that never had a title of its own when a terminal of its window was searched for is not known.
- **A tab that is selected already is not selected again.** By [ClaudeSessionMonitor](https://github.com/avatorl/ClaudeSessionMonitor), that takes the keyboard from the terminal to the row of tabs. Not seen here.
- **An agent turns a sign in front of its title while it works,** so the title and the name, read one after the other, can differ in that. The signs in front are left out of the comparison.
- **`SetForegroundWindow` needs the right to it.** The program that was clicked passes it on with `AllowSetForegroundWindow`. With that, a click in High Raven brought the terminal to the front.
- **`WIN32_LEAN_AND_MEAN` leaves out COM,** without which `uiautomation.h` does not compile: include `objbase.h` before it.
- **Not tried:** a terminal that runs as an administrator, a window on another virtual desktop, a tab that was moved to another window, and Windows Terminal without its row of tabs.

### On macOS, as Tokometer does it

Read in December 2026 in the code of [Tokometer](https://github.com/sidharth-venadan/tokometer) 1.1.2 (MIT), `TerminalFocus.swift` and `KernelProcess.swift`, and in its [record of the decision](https://github.com/sidharth-venadan/tokometer/blob/main/specs/adr/0007-jump-to-session.md). Nothing of it was tried here, unless it says so. Its author saw it work with iTerm2.

- **The app** is the nearest program above the agent's process that is an ordinary app (`activationPolicy` `.regular`). The parents come from `sysctl` with `KERN_PROC_PID`, 32 at most.
- **The tab** is found by the terminal device of the agent's process: `e_tdev` of the same answer, which `devname` makes `/dev/ttys004` of. In iTerm2 each session has a `tty`, and in Terminal each tab. So the tab is sure, unlike one that is found by its title.
- **A script in AppleScript** goes through all windows and tabs, selects the one with that `tty`, and takes its window out of the Dock. Only a path that fits `/dev/tty` and letters or digits is put into it. Then the app is shown and activated.
- **It runs in `/usr/bin/osascript`,** since `NSAppleScript` runs on the main thread only, and a busy terminal held up the menu. macOS still asks in the name of the app that started it.
- **macOS asks once for each terminal app.** The signature needs the entitlement `com.apple.security.automation.apple-events` under the hardened runtime, and `Info.plist` needs `NSAppleEventsUsageDescription`. With an ad hoc signature it may ask again after each build.
- **The limit is 60 s,** so that there is time to answer that question.
- **Other terminals** only come to the front. A session in tmux or over SSH has no app above it, and there is only a beep.
- **What it does not tell:** the script's answer is thrown away. When no tab has the device, or the permission was refused, the app comes to the front with the tab it has, and nobody hears why.

[kith](https://github.com/connorhriley/kith) (MIT) finds the tab by its terminal device too. Its [`jump.go`](https://github.com/connorhriley/kith/blob/1fbfb7733463d25b593af5f638a7b3cf0ea8c371/internal/fleet/jump.go) was read on 2027-01-02 and not run. It does two things that Tokometer does not:

- **tmux:** `tmux list-panes -a -F '#{pane_tty} #{pane_id}'` gives the pane with the agent's device. `select-window` and `select-pane` show it, and `list-clients` names the device of the terminal that shows tmux, whose tab is then found as above. When none shows that session, `switch-client` brings the terminal used last to it. An app started at logon does not have Homebrew's folders in its `PATH`, so kith also looks for `tmux` there.
- **A refused permission is told:** `osascript` then fails with the error -1743. kith brings the app to the front and says what to allow in System Settings.

What differs here, by our code:

- **Our hook does not see the terminal.** It asks with `proc_pidinfo`, which gives nothing of a process of root's, and [its list ends there](claude-code.md#processes). `sysctl` does: tried on macOS 27.3, it gave the parents up to `launchd`. So the watcher would look for itself, while the agent runs.
- **10 s are too short** for [our command](design.md#showing-the-terminal) while macOS asks for the permission.
- **Neither of our apps** has the entitlement or the text for the question.
- **To check:** that macOS asks in the name of High Raven when the UI starts our command and that starts `osascript`, and that such a command may bring another app to the front. Tokometer does both in the app that was clicked.

## The Windows firewall

- **It asks about a program** that listens on TCP, or that only binds a UDP port, on every address. On loopback it never asks. It asks again for each path, so for every test in every new build folder.
- **Loopback shows most ports that are in use:** binding `127.0.0.1` alone, with `SO_EXCLUSIVEADDRUSE`, fails when another program has the port on `0.0.0.0`. It does not fail for a TCP port that is taken on `::` for IPv4 as well (Windows 11).

## The address sanitizer

- **A command that exits right after a request seems to leak** 9 or 10 KB of OpenSSL's on Linux, once in twenty times on a busy computer (Qt 6.10.3, OpenSSL 3.5). It is what OpenSSL keeps for the thread of `QNetworkAccessManager`, which Qt does not wait for until its very end. The system frees it with the process. `tools/linux/lsan.supp` leaves it out.

## The thread sanitizer

- **It needs a Qt built with it.** With the prebuilt one it reported races in correct programs (M1): signals queued to another thread, and `QThreadPool`. Some reports point at our own code, so hiding them would hide real ones. `tools/linux/build-qt-tsan.sh` builds Qt once, without GLib.
- With that Qt the same programs gave no report, and real races were found every time, also one behind a queued signal. A race is missed when one of Qt's own locks happens to order the two threads, so let a test's threads overlap.
- **Qt's network client still gives reports** with that Qt, in correct programs: `QNetworkAccessManager` has a thread of its own, which races with the main one when a reply is deleted and when the thread starts (M2). `tools/linux/tsan.supp` names the functions of Qt, one by one, and nothing wider. On the Mac the tests of M2 gave no report without that file.
- It also needs the kernel's random addresses off (`setarch -R`), which Docker's default seccomp profile forbids.
- **It does not start in an emulated x86-64 container** on a Mac with Apple silicon: "unexpected memory mapping" (Docker Desktop 4.103). So the container of `task linux` is for the computer's own processor. The address sanitizer starts in both.
- **That Qt's `moc` and `uic` are built with it too**, and run six times slower (0.3 s against 2.1 s for one header, Qt 6.10.3). AUTOMOC runs them for every target, which took half of a build in CI. They write the same files as those of the prebuilt Qt of the same version, so `tools/linux/check.sh` gives CMake those (`CMAKE_AUTOMOC_EXECUTABLE`, `CMAKE_AUTOUIC_EXECUTABLE`).
- On the Mac the prebuilt Qt is used, so expect such reports there, and believe the container. The programs of M1 gave none, as they have no threads of their own yet. A correct test program with a signal queued to another thread did give one, which pointed at its own code and not at Qt. So the tests over `Intake`, `Aside`, `ForgeCalls`, `NoticePresenter` and `UiOpener` fail there with it, and those that run the watcher itself (M3). Each report is about data that Qt's queued calls carry between two threads of those. The container gives none.
- On the Mac every Qt program takes 2 s to start with this sanitizer, so `tst_programs`, which starts many, takes a minute.
- **A `QProcess` whose program does not exist hangs** under it on Linux (M3, Qt 6.10.3). The child is gone, but Qt waits in a blocking `read` for its `SIGCHLD` handler, which the sanitizer seems to hold back meanwhile. Builds without it, and with the address sanitizer, are fine, so only that test is skipped there.

## Files

- **Owner-only** is mode 600, or on Windows a protected access list with the user, SYSTEM and Administrators, and one of them as the owner.
- **The owner of a file on Windows can always change its list,** also one that leaves them out. So who owns a file counts as much as the list. A program can give a file only to its own user, or to Administrators when it is elevated.
- **After a backup is restored, or Windows is installed again,** the files belong to an account that has no name any more (`LookupAccountSid` gives `ERROR_NONE_MAPPED`), and nobody can sign in as it. `ensurePrivateFolder()` gives such a folder to the user, with what is in it. Where Windows does not allow that, its error has the two `icacls` commands for an administrator. The IDs of packaged apps (`S-1-15-…`) have no name either, and are in use.
- **By its name, a junction's own list is read and set,** not that of the folder it leads to (`GetNamedSecurityInfo` and `SetNamedSecurityInfo`, seen). A link belongs to who made it. So a link of the user is followed, and one of another account is refused.
- **Opening a file with `CreateFile` always asks for `SYNCHRONIZE` too,** which an owner whom the list leaves out does not have. Reading and setting the list by name works for them (seen).
- **Looking at a folder's owner and list** takes about 0.1 ms.
- **Locks** taken from the system (`flock`, `LockFileEx`) go away when a process dies, which lock files by name do not.
- **Replace a file** by writing another and renaming it, so a reader never sees half of it.
- **`QSaveFile` makes a new file readable by all for a moment** on macOS and Linux (Qt 6.10.3), and who opened it then can read what comes later. So `writePrivateFile()` does the same work with a `QTemporaryFile`, which has mode 600 from the start. For a file that belongs to somebody else, such as an agent's settings, `QSaveFile` is right: it keeps the mode, and writes through a link.
- **A file of ours may be a link that the user made,** and so may a folder: a data folder on another disk, a `config.json` in a repository. One of another user is refused. The files of `readPrivate()`, with the collector's key and the tokens of pairing, may be no links at all on macOS and Linux.
- **SQLite gives its `-wal` and `-shm` files the mode of the database** (seen), so only that one is made by us first.
- **Closing any handle on a file gives up all the `fcntl` locks of the process on it,** on macOS and Linux. SQLite uses those, so never open a database that is in use, also not to change its mode.
- **On macOS a file has a list of users too,** which goes before its mode, and a new file can inherit one from its folder. Our files lose such a list, unless it only forbids (not tried there yet). On Linux mode 600 closes that list as well.
- Paths in hook input on Windows have backslashes.
- **`QDir::cleanPath("//server/share")` gives `/server/share`** on macOS and Linux (Qt 6.10.3), so whether a path leads to a server has to be asked before it is cleaned.
- **Windows signs in to a server** as soon as a program looks at a path on it (`\\server\share`), and waits seconds for one that is not there. Never look at such a path just because a text names it.

## Local sockets

How our programs reach each other ([design](design.md#files-and-the-test-mode)), in `src/platform/channel/Channel.h`. Seen with Qt 6.10.3.

- **`QLocalServer` with a bare name** puts the socket in `QDir::tempPath()`, which is `/tmp` or what `TMPDIR` says, and on Windows makes a pipe that the whole computer shares. Any user can take such a name first, so ours are random, and in a file that only the user can read.
- **A socket's path** has at most 104 characters on macOS and 108 on Linux, with one or two of them for zeros. With `UserAccessOption` Qt first makes it as `XXXXXX/s` in the same folder. Where the path is too long, or the disk takes no sockets, ours goes to a new folder of `mkdtemp()` in `/tmp`.
- **Every user can list the pipes of Windows,** so a random name is a secret only until it is used. While its program runs, nobody else can add to the pipe. After a crash the name is free, so who connects looks at the owner of the pipe first.
- **The owner of a pipe** cannot be set to somebody else's account, and whoever may open the pipe may read it. So it should also do for an elevated program that one without those rights asks (not tried). Elsewhere the system tells the user of the other end: `SO_PEERCRED` on Linux, `getpeereid()` on macOS (not tried there yet).
- **`QLocalSocket` waits without an end for a pipe that is busy,** so ours opens the pipe itself. It also asks Windows not to let the other end act as this user (`SECURITY_IDENTIFICATION`).

## TLS

How the collector's HTTPS works on each system (M4, Qt 6.10.3). The collector has an RSA key of 3072 bits and a certificate it signed itself, and a client checks nothing but the fingerprint of the key.

### On every system

- **Use the system's own TLS,** and say so: `useSystemTls()` at the start of every program. With OpenSSL on the `PATH`, as Git for Windows puts it, Qt picks that instead, so the same program would behave differently on two machines. Linux has only OpenSSL, which its package brings.
- **Decide on the fingerprint, never on the errors.** A self-signed certificate gives other errors with each backend.
- **Qt waits for a decision only where there is an error.** `QNetworkAccessManager` lets a handler of `sslErrors` refuse before anything is sent. Where the system finds nothing wrong, such as with a certificate that the user once trusted, `encrypted` comes too late: the request may have been sent. So `PinnedClient` makes sure there is always an error, with an empty list of authorities and a name that no server can have (`collector.invalid`).
- **Ignore only the errors at hand,** which name the certificate. Ignoring all would also let another server in, should Qt connect again for the same request.
- Ask for TLS 1.2 or later, never for 1.3: macOS has only 1.2 here.
- `QHttpServer::bind()` takes over the server it is given, so a `QSslServer` belongs on the heap.

### Windows (Schannel)

- **Schannel leaves the server's private key in the user's key store,** in `%APPDATA%\Microsoft\Crypto\Keys`, under the common name of the certificate, every time and also after the last connection closed. Another key of the same name replaces it. So each collector has its fingerprint in the common name, and deletes the copy again, after checking that it is its own (`removeStoredKey`). The certificate stores stay untouched.
- **A clean end of the connection in the middle of an answer goes unnoticed** by `QNetworkAccessManager` with Schannel: 0 of 10 with a chunked answer, and not always with a length either. A connection that breaks is always noticed, and OpenSSL notices both. So a server ends every stream with its last chunk, and every client has a time limit. Half an answer is never taken for a whole one.
- TLS 1.2 and 1.3 both work with the RSA key. 400 connections, 24 at once, were all answered.
- Making the key with CNG leaves nothing behind (an ephemeral key).

### macOS (Secure Transport)

Measured on macOS 27.3, Apple silicon, with the classes of `src/secure` in a program signed ad hoc:

- It works as it comes: the right fingerprint was answered, a wrong one failed in the handshake with no request reaching the server, and 20 of 20 new connections took about 9 ms each with the key of 3072 bits. It speaks TLS 1.2 at most.
- **No prompt and no keychain item,** at the first start, the second one and after a rebuild. This was seen with a scratch home folder and keychain, and then with the user's own login keychain. Qt probably imports the key into memory only, which needs macOS 15: on 13 and 14 it may go into the default keychain and ask. Not tested there. `QT_SSL_USE_TEMPORARY_KEYCHAIN=1`, set before the first use of TLS, also works and left no files.
- It works in a session of its own, with a bare environment and with no default keychain. Not tested: with nobody logged in, and from a real LaunchAgent.
- The key and the certificate need only Security and CoreFoundation: `SecKeyCreateRandomKey` with `kSecAttrIsPermanent` false, its PKCS#1 form, and a certificate encoded by hand. Qt loads both, and OpenSSL verifies them.
- **Apple's signing hides one kind of damage.** A changed private exponent still gave the right signature (24 of 24), because the signature is worked out from the other numbers. Any other changed number of the key, the primes included, was refused (24 of 24 each). So `CollectorIdentity` opens a file whose private exponent alone is damaged. It serves as before on macOS, but `EVP_PKEY_check` would refuse it on Linux.
- **Qt tries only the first address of a name when that one refuses at once.** "localhost" is `::1` first on macOS, so a server on `127.0.0.1` was never reached, and neither would be any name with both kinds of address. `PinnedClient` asks the other addresses itself, as long as nothing can have been sent.
- **On Windows a refused address takes about 4 s,** and Qt tries a name's other kind of address by itself when the first has not answered after 0.3 s: 8 s for "localhost". So `PinnedClient` asks the other addresses itself only after a refusal that came within a second.
- OpenSSL is not shipped. If it is ever needed, `libssl.3` and `libcrypto.3` in the bundle's `Contents/Frameworks` are enough for Qt to use it.

### Linux (OpenSSL)

- OpenSSL corrects a damaged prime of an RSA key without a word when it signs, so a good signature does not show that the key file is whole. `EVP_PKEY_check` does.

## Linux packages

Found while making the archives (M9, Qt 6.10.3):

- **The prebuilt Qt needs glibc 2.34** and the libstdc++ of gcc 11 (`GLIBCXX_3.4.29`): it is built on RHEL 9. So nothing older than Ubuntu 22.04, Debian 12 or RHEL 9 can run it, whatever our own programs are built on.
- **What it loads without a window:** ICU 73, which comes with it and is 39 of the 52 MB, and from the system GLib, Brotli, zlib, Zstandard, Kerberos and D-Bus. Its TLS plugin loads OpenSSL 3 only when it is first used, so a program starts without OpenSSL and then has no TLS.
- **It asks for OpenSSL 3 by name,** and so do our programs. Fedora 45 has OpenSSL 4, and `openssl3-libs` beside it for programs like these.
- **What it loads with one,** besides: GLib again, which there is the desktop's, since GTK and Qt share it, and X11, Wayland, OpenGL, fontconfig and FreeType, which are the system's too. Only the small `xcb-util` libraries are copied, above all `libxcb-cursor`: Qt's X11 plugin does not start without it, and many desktops lack it.
- **CMake links a program that uses Qt Gui with `libOpenGL`,** though Qt itself uses `libGL`, and a system may have only the latter. `OpenGL_GL_PREFERENCE` set to `LEGACY` prevents it (`cmake/HighRavenQt.cmake`). The linker's `--as-needed` does not: it keeps a library that has what another one misses.
- **Qt's plugin for TIFF images** needs `libtiff.so.5`, which newer systems no longer have, so it is left out.
- **`RUNPATH` does not reach the libraries of a library,** and the old `RPATH` of the program does. GLib from a distribution has neither, so its PCRE beside it is only found with the old kind (`--disable-new-dtags`).
- **An empty entry in either means the current folder.** CMake can leave such entries when a program was linked for another install path than the one it is installed with. `packaging/linux/package.sh` refuses a hook with any, since its current folder is the session's.
- **Wayland shows a window's icon only from a `.desktop` file** with the name that the program gives as its own (`QGuiApplication::setDesktopFileName`). X11 compares `StartupWMClass` with the window's class.

## Phones and tablets

The answers of the [V0 checks](mobile.md#steps), with the programs in `probes/v0`. **Android is from a real phone,** a Samsung with Android 17 (API 37.0), on the collector's own network, and from an emulator with Android 16 (API 36.1). **iOS is from a real iPad** (6th generation, iPadOS 17.7.11) on the same network, and from a simulator with iOS 27.0, both built with Xcode 27.3. What is still open is [below](#not-tried-yet).

The check of the key was watched from the server's side: a server with another key and a certificate of the same kind, which ends TLS itself and counts the bytes of the request that reach it. As a control it also gave its own fingerprint to the app, and then it got the request each time.

### Android

The app is made for API 37, with OkHttp 5.3.2. What names no version was seen on Android 17 and 16.

- **A trust manager of one's own that knows one fingerprint is enough.** With a wrong key the connection ended in the handshake, with TLS 1.3 and with 1.2, and 0 bytes of a request arrived. `certificate.publicKey.encoded` is the SubjectPublicKeyInfo that the [fingerprint](design.md#identity-and-pairing) is made of.
- **One `SSLContext` for each fingerprint.** It keeps TLS sessions by host and port, and a resumed one is not checked again. With one each, the wrong key was refused also just after another client had accepted it.
- **A `.local` name did not resolve** on the phone (Android 17): `UnknownHostException`, in the app and in the phone's own shell, while the computer answered for that name. An address worked. So a collector is reached by its address, or by a name that the network's DNS knows.
- **Android 17 never asks for `ACCESS_LOCAL_NETWORK` by itself.** The app has to ask, or every connection to a local address fails.
- **Without the permission the failure is silent.** Each connection ended after the whole time limit, 10 s, with the `SocketTimeoutException` of a computer that is off. Nothing names the permission, so the app has to look with `checkSelfPermission` first. Once allowed, the next connection worked, with no new start.
- **The question does not mention the local network.** It is the one for nearby devices: whether the app may find, connect to and determine the relative position of devices nearby. So the app has to say before it why it asks.
- **Refused for good, it is never asked again.** Further requests were answered with no within 0.2 s, with nothing shown, and `shouldShowRequestPermissionRationale` was false. Only the app's page in the system's settings helps then. The permission had been taken away before that refusal, so how often a new app may ask was not seen.
- **`ACCESS_LOCAL_NETWORK` does not exist on Android 16.** Asking for it is answered with no at once, and nothing shows. So ask only from API 37 on. The restriction can be tried there with `RESTRICT_LOCAL_NETWORK`, which goes by `NEARBY_WIFI_DEVICES`, and failed in the same way.
- **The collector closes a kept connection** about 11 s after its last answer, and OkHttp may then use it once more and fail with `unexpected end of stream`. The probe had OkHttp's second try switched off (`retryOnConnectionFailure`) to show every failure, so leave it on.
- **Closing a TLS connection counts as using the network** (Android 14): Conscrypt says goodbye on it, so OkHttp's `ConnectionPool.evictAll()` on the main thread ends the app with `NetworkOnMainThreadException`. Close a client on another thread. `Call.cancel()` may stay on the main one. A JVM test does not find it.
- **With the app in front and the screen on, a stream stays open:** 50 minutes over Wi-Fi without an end, until the app was left.
- **A change of network:** the default network's callback told of it at once. When the phone's Wi-Fi came back, the stream was there 0.5 s later, and the full list 2.6 s later. Over mobile data the collector's local address only ran into the time limit, as expected. In the emulator, where both networks reached it, the stream was back after 0.1 s (mobile) and 0.9 s (Wi-Fi).
- **In the background a stream lives 5 s** (Android 17, the phone on its charger, with the screen on). Both times the system then ended it with `Software caused connection abort`, and new connections failed like one to a computer that is off. Later it froze the app, with no more lines in its log. The app was still there after 10 minutes. Back in front, it was connected 0.1 s after a new try, and had the full list 0.5 and 1.9 s after. So close the stream on leaving, and open a new one on coming back without waiting for the old one to fail.
- **`InetAddress.getByName()` looks up what is no valid address,** also a text with colons in it that looks like one of IPv6, and on the main thread that ends the app (from the documentation and a JVM test, not tried on a device). So `literalAddress()` checks the form first.
- **A link `highraven:session/<id>`** opens the app, and the one that runs gets it in `onNewIntent` (`singleTask`). The colon in the session's ID needs no encoding.
- **A link without `//` has no host and no path,** so an intent filter for `highraven:pair?…` matches it with `android:sspPrefix="pair?"` (Android 14).
- **The Keystore's keys go with the app's data, not with its files** (Android 14): with the files put back after `pm clear`, the sealed token could not be opened, and the app asked to pair again.
- **The emulator shows a picture to the camera** with `-camera-back imagefile:<file>` (emulator 37.1.11, Android 14 and 16), so scanning a code can be tried with no phone. It shows only a part of the picture, left of its middle.
- **A foreground service may be of the type `specialUse`, `remoteMessaging` or `connectedDevice`:** Android 17 started each of them from the app's screen, and each kept a stream. In the background, with the screen off for 6 minutes and the phone told that it ran on its battery, `specialUse` kept its connection without the battery exemption, where the app alone loses it after 5 s. A notice came 0.9 s after the collector made it, and 0.15 s in the emulator.
- **Deep sleep, forced** in the emulator (Android 16, `dumpsys deviceidle force-idle`, off its charger, screen off): the stream of a `specialUse` service without the exemption stayed open, a notice came at once, and a new connection worked too. Its network rules name the service as the reason (`allowed=FOREGROUND`). The emulator's processor does not sleep, so this says nothing of timers and of the battery on a phone.
- **No coroutine's delay and no time limit of a socket goes on while the processor sleeps.** Only an alarm wakes it: `setAndAllowWhileIdle` needs no permission, and Android may hold it back by minutes (it gave one for 15 minutes a window of 11 more).
- **`BOOT_COMPLETED` may start a `specialUse` service** (Android 16), which it may not for `dataSync` and some others since Android 15. It comes only after the first unlock. The service was connected within a minute of the restart, with the notice that was made in between, and the app never opened.
- **`USER_PRESENT` never reaches a receiver with `RECEIVER_NOT_EXPORTED`** (Android 16): the system's UI sends it, under a user ID of its own. `SCREEN_ON` comes from the system itself, and does.
- **A refused start is an exception:** `ForegroundServiceStartNotAllowedException` from `startForegroundService` or from `startForeground`. Uncaught, it ends the app.
- **After two refusals of `POST_NOTIFICATIONS` Android asks no more** (Android 16), and answers no at once. Only the system's settings help then.
- **A foreground service goes on without its notification** (Android 17, Samsung, 2026-12-24): with its notification wiped away, and with its channel turned off, the service of the type `specialUse` stayed in the foreground and kept its connection. Seen for some minutes with the screen on.
- **Updating a notification into a channel that is turned off changes nothing:** the system refuses the update ("Suppressing notification … by user request"), and what showed in the other channel stays. So a notification never moves between channels.
- **Samsung's launcher adds up the numbers of an app's notifications** (Android 17, the badge set to numbers, 2026-12-24). One without a number counts as one, and the lasting one of a foreground service counts with its `setNumber`, also in a channel of low importance. The summary that the system adds to a group by itself does not count. The notification of a running service moves to another channel with `notify()`, and the number on the icon follows within seconds.
- **A notification listener can be connected on demand** (API 34): with `android.service.notification.default_autobind_listenerservice` set to `false` in the manifest, the system connects it only after `requestRebind()`, until `requestUnbind()`. Otherwise it stays connected, and the app's process with it.
- **`PendingIntent.getCreatorPackage()` is null for an app that this one does not see** (Android 17), also for the `contentIntent` of a notification that a listener gets. `StatusBarNotification.getPackageName()` names the app all the same, and sending the intent works.

### iOS

With `URLSession` and, beside it, Network.framework. What names no version was seen on the iPad and in the simulator.

- **App Transport Security refuses nothing here,** also with nothing about it in the `Info.plist`: neither a private IPv4 address nor a `.local` name. The collector's certificate is self-signed and names no host.
- **The server trust challenge is enough.** With a wrong key, `URLSession` and Network.framework both ended the connection in the handshake, with TLS 1.3 and 1.2, and 0 bytes of a request arrived.
- **A `.local` name works** on the iPad, unlike on the Android phone. The first byte came after 207 ms, against 61 ms by address. When a name has two addresses, `URLSession` may connect to both at once.
- **The system asks for the local network at the first connection** (iPadOS 17): whether the app may find and connect to devices on the local network, with the text of `NSLocalNetworkUsageDescription` below it. Until the answer every connection fails. By address that is at once, with -1009 ("offline") and "Local network prohibited" among the error's details. By name it is the 20 s time limit, with nothing that names the reason. Once allowed, the next connection worked with no new start, and a request by name that was still waiting went through. So the app should try an address first, and try again when it becomes active.
- **After Don't Allow** every connection fails at once: by address with the same error as before the answer, by name with -1003 ("hostname could not be found"). Network.framework says `localNetworkDenied` by address and `PolicyDenied` by name. The system did not ask again, also not after a new start of the app. Turned on in Settings, it worked when the user came back, with no new start.
- **`openSettingsURLString` opened the Wi-Fi page** on iPadOS 17, not the app's own. So say the way in words: Settings > Privacy & Security > Local Network.
- **`openNotificationSettingsURLString` opened the front page of the settings** in the simulator (iOS 27.0, three times out of three), not the app's own page. Its settings have no **Notifications** of their own, only Apps > High Raven > Notifications.
- **The system keeps a no to notifications when the app is deleted** (iOS 27.0, simulator): installed anew, the app had no data left, and still could not ask. Only a simulator that was erased asks again.
- **`willPresent` has to answer on the thread that it is called on,** the main one. On a real iPad with iPadOS 17 a notice that came while the app was open showed as a banner when the answer came at once, and only in the Notification Center when it came from another thread. Swift's `async` form of the method answers from another thread. iOS 27.0 shows the banner either way.
- **A tap on a notification in the Notification Center opens nothing** on iOS 27.0 (simulator): the system only hints at the swipe to the right, which opens it. A tap on the banner opens it at once.
- **The simulator shows no picture beside a notification** (iOS 27.0, on two simulators): the system takes the file, but its log says "Could not generate a thumbnail", also for an ordinary PNG and a JPEG. The files it took are in the simulator's `data/Library/UserNotifications`. How the picture looks takes a real device.
- **A Mac whose screen is locked refuses to write a file with data protection** (macOS 27.3, "Operation not permitted"), so the tests of `Core` do without it there.
- **With the app in front and the screen on, a stream stays open** (iPadOS 17): 47 minutes over Wi-Fi without an end, the rest of an hour that had a change of network in it.
- **After 1 and after 10 minutes in the background** the app was still there, and its old stream ended with -1001 on coming back. A new one was connected 0.1 s later, and the full list was there 0.2 to 0.3 s after that.
- **A change of network:** with Wi-Fi off the stream ended at once with -1005, and every new try with -1009. When Wi-Fi came back, the network path changed to usable, to not usable and to usable again within 4 s. The try that the last change started was connected after 0.1 s, while the next timed one was up to 30 s away. So follow the path, and expect it to change more than once.
- **`bytes(for:)` asks in another place.** It did not use the delegate's `urlSession(_:didReceive:)`, and the system refused the certificate (-1202). It connects when `urlSession(_:task:didReceive:)` answers as well. `data(for:)` asks the first, and the second only when the delegate has no first (macOS 27.3).
- **A refused key shows only as "cancelled"** (-999), as a request does that the app itself gave up. So the check has to remember where it met another key (macOS 27.3).
- **Two `URLSession`s share no TLS session:** one that expects another key refused the server that the first had just accepted, with TLS 1.2 and 1.3 (macOS 27.3). Within one, a resumed TLS session may skip the check, so each key has a `URLSession` of its own.
- **A `POST` or `PUT` is not repeated** when the server takes it and then closes the connection, whether that is new or was used before (macOS 27.3). So what may be asked only once needs nothing more.
- **On a busy Mac the simulator kills an app that leaves the screen,** as the app then gets too little processor time to end within the system's limit (iOS 27.0, seen twice at a load above 110 on 12 cores, and not in 16 tries as the load fell from there to 6). The log of SpringBoard or `runningboardd` says "watchdog provision violated", or that a background assertion timed out. Try again on a quiet Mac before looking for a fault in the app.
- **The request's `timeoutInterval` wins over the session's.** A stream needs more than the 25 s between the collector's comments, set on the request itself.
- The simulator does not ask for the local network.
- **`NavigationSplitView` with two of three columns** lays the list over the details when the window has no room for both (iPadOS 27.0). It has room when the least width of the list and about 447 points for the details fit: with 300 points for the list it covered them at 747 points of width, with 280 it did not. So give the layout for phones to every window below that.
- **`scrollPosition(id:)` moves on its own** while a new list gets its bars and rows, and says so to its binding (iOS 27.0). What is kept from that is a few rows off after each change of the layout. So listen to it only once the list is still, and scroll to the kept row then.
- **The binding of `scrollPosition(id:)` belongs in a `@State`** (iOS 27.0). With one that nothing observes, the list jumps back to the row it was last drawn with at the next change on the screen, also in the middle of a swipe.
- **SwiftUI's `contextMenu` is a `UIContextMenuInteraction` of the hosting view,** the one that a whole page is in, not of the row (iOS 27.0, in a test). SwiftUI does not say when such a menu opens or closes. By UIKit's header, `menuAppearance` is known only while a menu is active, and iOS 27.0 does that. On a real iPad with iPadOS 17 it was `rich` all the time, also before the first menu, so a list that waited for its end stayed frozen after one touch. The app looks at it only where it was `unknown` as the finger came down. Else it asks the window whether something lies over the page, as an open menu does: on that iPad this was true from the opening of a menu to its end.
- **SwiftUI asks a view's own `==` only some seconds after the app starts** (iOS 27.0, debug build in the simulator). Until then a row with equal content is drawn again with each change of its list: for up to 12 changes in 4 seconds, and in one of three starts for none. In the first run in a new simulator it took up to 40 seconds, and longer than the test waited on GitHub's runner; later runs in the same simulator had no delay. It seems that SwiftUI prepares the comparison on a thread of its own. With the variable `AG_ASYNC_LAYOUTS=0`, which Apple does not document, there was no delay in 3 first runs, where without it 3 of 8 failed. `build.sh` sets it for the tests, which also wait until a change draws no equal rows. `.equatable()` did not help, and with it a `LazyVStack` made all of its rows at once in some starts.
- **A `UISwipeGestureRecognizer` under a list of buttons** is not seen where the swipe begins on a button, unless its delegate lets it work beside the others. Then the button is tapped too when the swipe ends on it (iOS 27.0, simulator). `SwipeWatch` ends the other recognizers of that touch.
- **The controls of a window that does not fill the screen** lie over the top left corner (iPadOS 27.0). A bar of the system leaves room for them, and one of the app's own needs `containerCornerOffset(_:sizeToFit:)`, from iOS 26 on.

### Signing for iPhone and iPad

Seen with Xcode 27.3 on macOS 27.3, 2026-12-23. How long a signature lasts comes from [Apple's documentation](https://developer.apple.com/support/compare-memberships/), and from [TN3125](https://developer.apple.com/documentation/technotes/tn3125-inside-code-signing-provisioning-profiles).

- **An archive with `CODE_SIGNING_ALLOWED=NO`** needs no team, certificate or profile. Its program has no signature at all.
- **It had no path of the files that it was made from.** A debug build has them.
- **`#Preview` is compiled in a release build too,** so what it uses has to exist there.
- **Xcode claims three entitlements for this app:** `application-identifier`, `com.apple.developer.team-identifier` and `get-task-allow`. There is no `keychain-access-groups`, so the app's items in the Keychain belong to the first of the three.
- **The prefix of `application-identifier` need not be the team's ID.** The team's profile for every app (`*`) had another one, and its profiles for single apps had the team's ID. So take it from `ApplicationIdentifierPrefix` of the profile. With another prefix the app would not find its tokens and would have to be paired again.
- **`devicectl device install app`** takes the `.app`, says its help, not the `.ipa`.
- **A release's file, signed by hand, keeps the pairing.** It was installed over a build from Xcode with the same profile, on a real iPad with iPadOS 17. It opened and was still paired.

### GET /sessions

600 invented sessions, with summaries of 200 characters and no pull requests, are **465 KB, not compressed**. With gzip they would be 20 KB, but invented ones are much alike, so real ones would shrink less.

From the start of the app's process to the full list, on the phone over Wi-Fi: **0.8 to 1.0 s, and 2.0 s the first time,** in five cold starts. That is with the list asked for only after the stream's `reset`. The answer itself took 0.35 to 1.1 s of it, and reading its JSON 23 to 37 ms.

On the iPad, measured in the same way: **0.7 to 0.9 s** in five cold starts of a release build, the first one after installing being the slowest, and 0.7 to 1.1 s with a debug build.

### QR codes

Seen on Windows 11 (10.0.26300), 2026-12-22, with the code of the [pairing link](protocol.md#the-pairing-link). The camera of a real iPad (iPadOS 17) read the code of a real collector on 2026-12-23. No phone's camera has read one yet.

- **Two decoders of others read it,** zxing-cpp and OpenCV, and gave back the link: from pictures of the dialog in light and dark, at 100%, 125% and 150%, with a short name and one of 60 characters.
- **In a terminal** the real `pair` ran in a pseudo console, and a picture was made of the cells that it left. Both decoders read it, on a dark and on a light background, as the code sets black on white itself (colors 16 and 231, which themes leave alone).
- A link with two addresses and a short name takes 53 columns and 27 lines, with the margin.
- **A Windows console takes the colors only after `ENABLE_VIRTUAL_TERMINAL_PROCESSING`,** which `pair` sets while it draws and then sets back.

### Not tried yet

- iOS: a real device with a version after iPadOS 17.
- Tailscale on both systems, left out for now: the key check, App Transport Security and whether its address needs the permission.
- An iPad that is away for longer than 10 minutes. After a short lock the app connected again (iPadOS 17).
- The energy that the app uses on an iPad. After the hour with the screen on and the stream open, the user saw that the charger did not keep up (iPad of the 6th generation). Nothing was measured, so whether the screen, the stream or the probe's own drawing caused it is not known. The finished app with its board was not measured either: [how to do it](mobile.md#v4-ios) is in step 10.
- The address of a session with Remote Control on, on an iPad that has the Claude app (the user says that it does not support iPadOS 17, so this needs a newer system; without it, **Open in Claude** opened claude.ai in the default browser, which was not Safari), also with another account signed in. What was seen is in [claude-code.md](claude-code.md#remote-control).
- ntfy on the iPad, and a tap on its notice, left out for now.
- The time from opening over mobile data, which needs a way in from outside such as Tailscale.
- The notice service through a night on a real phone, in the deep sleep that comes by itself: the delay of each notice, the battery it uses with a comment from the collector every 25 s, whether the maker's own battery saver ends it, and whether it needs the exemption. A restart of a real phone. Its other types for longer than a few seconds.

## One app (M14)

The [checks](one-app.md#to-check-first) for an app that starts the headless collector, made with `probes/m14` (its README says how to build and run it). **Seen** on Windows 11 (10.0.26300) with the programs of 0.4.0, and on macOS 27.3 (Apple silicon) with master 3238a15, both on 2026-12-20, in a scratch folder. The rest was not checked, won't do as a check (2026-12-21): the user tests in daily use instead; each item says how it would be checked.

### Time and memory (Windows, seen)

A scratch collector with 35 days of one computer, made by `m14.py fill`: 50 sessions and about 3,400 events a day, which is more than a busy computer was seen to make, 119,000 events and a database of 87 MB. Then `m14.py measure`, five starts:

| | empty | 35 days, one computer | 35 days, 5,600 events a day |
|---|---|---|---|
| until it listens | 0.06 s | 1.2 s (1.1 to 1.9) | 1.8 s |
| `GET /sessions?archived=1` | 0.01 s | 0.1 s, 1,750 sessions, 1.4 MB | 0.12 s, 2,800 sessions, 2.2 MB |
| memory after 30 s (working set, private) | 24 MB, 5 MB | 40 MB, 21 MB (peak 50) | 48 MB, 30 MB (peak 65) |
| CPU while idle for 30 s | 0 | at most 0.03 s | at most 0.03 s |
| stopping | 0.01 s | 0.02 s | 0.02 s |

The watcher alone, beside it, had 18 MB (3 MB private) and no CPU while idle. So a collector beside every watcher costs about twice the watcher's memory and a second at the start, and nothing while nobody asks it. It changes nothing in the design.

### Time and memory (macOS, seen)

The same check on macOS 27.3 (26C62), Apple silicon, with a Release universal build of master 3238a15, `HIGHRAVEN_NO_SYSTEM=1`, scratch folders and loopback. `m14.py fill` made 118,741 events over 35 days in 7 s: 1,750 sessions and a `collector.db` of 87 MB. Then `m14.py measure`, five starts and 30 s idle each:

| | empty | 35 days, one computer |
|---|---|---|
| until it listens | 0.18 s (first start 1.23 s) | 0.74 s |
| `GET /sessions?archived=1` | 0.01 s | 0.04 s, 1,750 sessions, 1.36 MB |
| memory after 30 s (RSS) | 23 MB | 52 MB |
| CPU to start | 0.13 s (first start 1.18 s) | 0.71 s |
| CPU while idle for 30 s | 0.00 s | 0.01 s |
| stopping | 0.01 s | 0.02 s |

The watcher alone had 15 MB (RSS) and no CPU while idle.

- **RSS only.** On macOS `m14.py` reports RSS, not the peak or private memory, so these figures are not comparable with the private ones from Windows.
- **The first start in an empty folder is slow** because the collector makes its identity (key) then. Later starts are not.
- **The first start of the filled collector archived the old ended sessions once,** as expected.

So on macOS too a collector beside every watcher costs memory and under a second at the start, and nothing while nobody asks it. It changes nothing in the design.

### The window: processor and memory (macOS, seen)

On macOS 27.3 with an M2 Pro and Qt 6.10.3, Release builds, with a scratch collector and the sessions of `highraven_seed`, 15 s each. The processor time is that of one core:

| | arranging each row at each step | painting only what moves, with a rest of 5 s |
|---|---|---|
| in sight | 13.95%, 397 M instructions/s | 1.3%, 12.5 M instructions/s |
| hidden | 0.04% | 0.03% |
| memory (footprint) | 82 MB | 82 MB |

- **Compare instructions, not percentages.** The same build took from 1% to 14% in different runs, as macOS chooses the core and its speed. The instructions stayed the same.
- **The mouse counts too.** Moving it over a list arranges the row under it.
- **Updating a window does not reach what is in its scroll areas.** `QWidget::update()` on the window left the dots of the details still. Each widget has to be updated.
- **Qt WebEngine costs no memory while it is only linked.** In a small program: 33 MB before the first page, 118 MB with one and 15 MB in a helper, and 102 MB after it was closed, also without its profile. The helper ends with the page.

### The window: its images (macOS, seen)

Qt draws a window into images of its whole size, 26 MB each for one that fills a 3456 x 2234 screen. Seen on macOS 27.3 with Qt 6.10.3:

- **Each window holds about three,** also while it is hidden. The main window and a detached dashboard, both filling the screen, held 6 or 7: 157 to 183 MB of a footprint of 287 to 313 MB. The sessions are a small part of it.
- **macOS compresses or swaps out those that are not drawn to.** That was 106 of 183 MB once.
- **Do not limit them with `QSurfaceFormat::SingleBuffer`.** It took a test copy with two such windows from 206 to 102 MB, but the app could not be used: almost nothing moved on the screen, and some things at random. The likely reason, from Qt's code and not proved: Qt draws into the image that is shown, and macOS does not notice the change. Counting the images did not show this, only looking at the window did.
- **Destroying the native window of a hidden one does not free them** (a small program). In Qt's code (`qcocoabackingstore.mm`) no other format limits them: `DoubleBuffer` is not looked at.

### Ending with the app and at a sign-out (Windows)

Seen:

- **A collector started with no console has no top-level window** (`m14.py windows`): only Qt's message-only windows, which Windows does not tell of a sign-out. And as it loads `user32.dll`, Windows takes it for a program with windows, so its console handler gets no `CTRL_LOGOFF_EVENT` either ([Microsoft](https://learn.microsoft.com/en-us/windows/console/handlerroutine)). So at a sign-out it is ended without being told, unless the app stops it first.
- **Ended like that, it loses nothing** (`m14.py kill`): killed right after 2,047 events were accepted, it left a `-wal` file of 2.2 MB, the copy of the database was whole and had every event, and it started again in 0.08 s. After a stop that was asked for there is no `-wal` file, which is how `m14.py after` tells the two apart.
- **The launcher stops it at its own end:** closed, it ran `highraven-collector stop` in `aboutToQuit`, and the collector had ended 0.4 s later, with its database closed.
- **It outlives the app:** with the launcher killed (`--leave`, `taskkill /f`), the collector went on, and `status` and `stop` found it.

**A real sign-out** on Windows was not checked, won't do as a check (2026-12-21): the user tests in daily use instead. The steps were:

1. Start `m14-launcher --data <folder>` with a folder from `m14.py fill`, so that the database has something to write.
2. Sign out, sign in again, and run `m14.py after <folder>`.
3. Look for `commitDataRequest` and `stop (end of the session)` in the launcher's log, and whether the `-wal` file is gone. Then the same with `--leave`, which should leave a `-wal` file and a whole database.

### The Windows firewall (seen)

Seen on Windows 11 (10.0.26300), 2026-12-20, with the collector of master copied to a folder that the firewall had never seen, listening on every address (`<folder>/collector/config.json` with `{"listen": "*"}`; with no such file a collector started with `--data` listens on 127.0.0.1 and never asks).

1. Start `m14-launcher --data <new folder>`.
2. Try from another computer of the network: `curl -k https://<this computer>:<port>/healthz`, before and after answering.

- **Windows asked as soon as the collector started listening.** The wording of the prompt and the boxes it offered were not noted, and are not checked, won't do as a check (2026-12-21): the user tests in daily use instead.
- **Until it was answered, the other computer got no answer at all:** `curl` from a Mac timed out after 8 s. There was no refusal: the packets are dropped.
- **After Allow, the same request answered 200 in 0.07 s.**
- **The answer made two inbound Allow rules,** for the Private and the Public profiles. Both are named `highraven-collector.exe`, the file name, so the program carries no description that Windows shows.

So: a new collector program, or one in a new path, is shut out from other computers until somebody at that computer answers. As built in M14, the setup still adds no rule: it runs per user, and a rule needs an administrator. Instead the programs carry a description, so the prompt and its rules name the collector "High Raven Collector", and the install steps say to allow it.

### macOS: the local network (seen)

Seen on macOS 27.3, 2026-12-20, with the launcher built with the collector inside its bundle, signed with a Developer ID with a secure timestamp but without the hardened runtime, and not notarized. The data folder had `collector/config.json` with `{"listen": "*"}`.

1. `open build/m14-launcher.app --args --data <new folder>`.
2. From another computer: `curl -k https://<mac>.local:<port>/healthz`, and a discovery request (see the README of `probes/m14`).
3. Look whether macOS asks, and under which name, and then System Settings > Privacy & Security > Local Network.
4. Build again with `-DVERSION=2`, the same identity, and start it from another path.

- **Listening on every address and accepting HTTPS from another computer needed no permission.** There was no prompt, `GET /healthz` from Windows answered 200, and no Local Network entry appeared.
- **The first discovery answer set off the prompt:** the UDP reply going out to the other computer. It named the app that started the collector, "m14-launcher", not the collector, and that is the entry in the Local Network list. The first answer still arrived before the prompt was answered. Allowed.
- **After an upgrade** (version 2: the same Developer ID and bundle id, another path, `CFBundleVersion` 2) nothing was asked again, discovery and HTTPS still answered, and there was still one entry.
- **Not checked:** ad hoc signing (the release is signed with a Developer ID), and what Don't Allow does to discovery; won't do as a check (2026-12-21).

So: in the one app the permission is the app's, under its name, asked at the first discovery answer, and kept over upgrades. A secondary (M15) also connects out to its primary, which is the case the permission is mainly for: that was not checked, won't do as a check (2026-12-21): the user tests in daily use instead.

### macOS: quitting

- **An ordinary quit reaches a Qt app as `commitDataRequest` too** (Cmd+Q, Quit from the Dock), so the app cannot tell a quit from a sign-out by that signal.

### macOS: the old collector's entry at sign-in

Not checked, and won't do as a check (2026-12-21): the Mac used had no collector entry at sign-in, only the watcher's, and the user tests in daily use instead. On a Mac with 0.4.0 installed and the collector set to start at sign-in, so that `~/Library/LaunchAgents/com.rangelreale.highraven.collector.plist` is there:

1. Start the launcher and click **Remove the old collector's sign-in entry**: it does what the new app would do, `launchctl bootout` and deleting the file.
2. Its log says whether each step worked. Then look at System Settings > General > Login Items & Extensions, and `sfltool dumpbtm`: is the entry gone, or is High Raven Collector still listed?
3. Sign out and in again: does the old collector start?

### macOS: numbers on the Dock icon

Seen on macOS 27.3, 2026-12-23, with a small AppKit app:

- **The system has one badge** (`NSDockTile.badgeLabel`), always red and at the upper right corner. A second number has to be drawn, in a `contentView` of the tile that draws the whole icon.
- **The system's badge does not show for High Raven,** and nothing says so. The same program showed it under a new bundle identifier, and not under High Raven's. The likely reason is that High Raven asked for notifications without `UNAuthorizationOptionBadge`.
- **What a `contentView` draws shows all the same,** so both numbers are drawn, whatever the user allows for notifications. A badge of 46 points in the tile of 128 looks as large as the system's.

### macOS: a window that stays on top

Seen on macOS 27.3 with Qt 6.10.3, for [Stay on Top](design.md#the-toolbar).

- **`Qt::WindowStaysOnTopHint` puts a window at the level of modal panels,** above the Screenshot controls too. So the level is set on the `NSWindow` itself, to `NSFloatingWindowLevel`.
- **Qt sets the usual level again whenever it sets a window's flags.** It does so after the Show event, and each time that a `QToolBar` in the one area with the title bar is laid out: about a second after the start, and with every resize. So High Raven follows the window's `level` with key-value observing, and sets its own again at once. That does not change which window is in front.
- **Full screen has the usual level,** and AppKit leaves it on the window afterwards. Qt's change of the window's state comes before the end of full screen, so `NSWindowDidExitFullScreenNotification` is what to wait for.
- **A modal dialog** goes to the level of its window, or it would open under it.

### macOS: a window that must not show

Seen on macOS 27.3 with Qt 6.10.3, with `highraven_pictures`.

- **`Qt::WA_DontShowOnScreen` holds only for what Qt does.** The window still has an `NSWindow`, and `makeKeyAndOrderFront:` puts that on the screen. So `bringToCurrentDesktop()` leaves such a window alone.
- **A `QMessageBox` can be the system's own alert,** which that attribute does not hide. `highraven_pictures` sets `Qt::AA_DontUseNativeDialogs`.

### macOS: a window with a color

Seen on macOS 27.3 with Qt 6.10.3, for the [window color](design.md#window-color).

- **With the toolbar in one area with the title bar,** Qt makes the title bar see-through (`titlebarAppearsTransparent`) and does not paint behind the content. The `backgroundColor` of the `NSWindow` then shows in the title bar and wherever no widget paints.
- **Taking a color away** means giving back both values that the window had. `NSColor.windowBackgroundColor` is not what it had: the window turned white, with a line under the title bar.
- **The title** follows the `appearance` of the title bar's view. One set on the window would reach the controls that Qt draws.
- **Qt's macOS style** draws the text of a tool button with a shadow, and that of a tab in document mode in gray when the system is dark, whatever the palette says. `AppStyle` draws both itself on a color.
- **A press through accessibility** toggles a button that can be checked, and Qt sends `toggled` without `clicked`. So follow `toggled`, or a choice made with VoiceOver is lost.

### macOS: a list under an icon in the menu bar

Seen on macOS 27.3 with Qt 6.10.3, 2026-12-28, with [`probes/m27`](../probes/m27/README.md), for [M27](milestones.md#m27-a-session-list-under-an-icon). By script, with another app in front:

- **A `Qt::Popup` shows without activating the app, but never gets the keyboard:** its window does not become the key one, also with `NSWindowStyleMaskNonactivatingPanel`. So what the user types goes on to the app in front.
- **A `Qt::Tool` without a frame works,** with `NSWindowStyleMaskNonactivatingPanel` added before it first shows, and shown with `makeKeyAndOrderFront:`. It becomes the key window, takes the arrow keys and Esc, and the other app stays in front. The app's own main window does not become the key one. It is the same while the app is hidden and has no Dock icon.
- **Not with `Qt::WA_ShowWithoutActivating`:** the window was then the key one, but its list got no key.
- **`NSApp.active` is true meanwhile,** although the other app is in front. So it does not tell whether the user works in the app.
- **It has to close by itself,** as only a `Qt::Popup` closes at a click elsewhere: when it is no longer the key window. After Esc the keyboard is back at the other app.
- **By hand,** with real clicks: the list opened under the icon, also over an app that fills the screen and on another Space, where the main window stayed on its own (as the user saw it: the log does not say). A click on a row arrived, and the other app stayed in front. A click elsewhere closed the list.
- **A second click on the icon opens the list again,** three times out of three. The press closes it, as the menu bar counts as another app, and 5 to 11 ms later the icon tells of its click, when the list is closed. So a click right after the list closed must not open it. With clicks within 200 ms ignored it stayed closed, three times out of three.
- **Not tried:** two monitors, and a right-click on the icon.
- **An `NSStatusItem` has no place at first.** For a moment after it was made, its window is at the lower left corner of the screen.

## Qt

- Qt's tray icon on Windows needs a window and a message loop, not a console.
- **The macOS icon is a native `NSStatusItem`.** Up to Qt 6.10, `QSystemTrayIcon` aborts when clicked on macOS 27 (fixed in 6.12). Copy the tray class of the earlier apps, which builds the native menu from the `QMenu`: `src/ui/TrayIcon*` in [favdir](https://github.com/rrgmc/favdir), or mirante-core's `src/platform/Tray*`, which also tells a left click from a right one. Its `NotifierMac.mm` shows notifications and reports which one was clicked.
- **Moving to Qt 6.12** waits until every app can. On 2026-12-18 aqtinstall 3.3.0 could not install 6.12.1 for Windows (Qt changed its folders there), and did not offer WebEngine for it on any system, which other apps need. After the move, drop the native icon only if 6.12 proves as good.
- The native icon of favdir worked in M0 on macOS 27.3 with Qt 6.10.3: the icon showed, a click opened the menu, and its items ran.
- With `AUTOMOC`, list `TrayIcon.h` among the sources: moc finds a header by itself only beside a source of the same name, and `TrayIcon_mac.mm` is not one.
- `QSystemTrayIcon::messageClicked` does not say which message it was.
- **Tooltips take text that looks like HTML for HTML**, with no way to turn it off (Qt 6.10.3). An `<img>` in a name from another computer would be fetched, on Windows also from a file server. So every tooltip with such a text goes through `dialogs::plainToolTip()`. A `QLabel` and a `QMessageBox` need `setTextFormat(Qt::PlainText)`, which in a `QMessageBox` also reaches the informative text, whichever of the two is set first.
- **`QUrl::host()` gives a name with its Unicode letters** (Qt 6.10.3), such as a Cyrillic "а" in place of the Latin one. Show `host(QUrl::FullyEncoded)` where the name says whom to trust.
- **QtSvg opens the files that an SVG names** (Qt 6.10.3): an `<image>` with a path, also of a server on Windows, and style sheets. `ImageFile` reads an SVG without them.
- Check again after every Qt upgrade whatever needed a workaround.
- **`QSettings` with an organization's name** always uses the system's own format, so on Windows the registry, whatever `setDefaultFormat` says. Only a `QSettings()` without arguments follows it (M1).
- **`QCommandLineParser` shows a message box** for `--version` and for errors in a program without a console on Windows. The programs read their common options themselves, before the application object, so `--version` also works with no display.

### Qt WebEngine

Seen with Qt 6.10.3 in Mirante Pages, and taken over from there for [the pages of sessions](design.md#the-page-in-a-tab):

- **Windows: the program ends when Qt WebEngine starts in `C:\Windows\System32`,** the working folder that the Explorer gives a program which it starts by its path. `leaveSystemFolder()` changes the folder first.
- **macOS: a click in a page can end the program** while another one reads its windows through accessibility: Qt takes the table of a table's cell without looking whether there is one. `installAccessibilityGuard()` wraps that method. After an upgrade of Qt, look whether it still needs to.
- **A download gets no mark of the internet** (seen on macOS 27.3: no `com.apple.quarantine`), so Gatekeeper and SmartScreen would not look at it. `markAsDownload()` sets it.
- **A profile that gets its folder after it was made** first makes one in the system's folder for the app's data. `QWebEngineProfileBuilder` (Qt 6.9) takes the folder at once.
- **The window blinks when it gets its first web page.** The page needs a window that is drawn through the GPU, so Qt makes the system's window anew ([QTBUG-136743](https://bugreports.qt.io/browse/QTBUG-136743)). What was set on that window outside Qt is gone, so `MainWindow` sets **Stay on Top**, the move to the current Space and the one area of title bar and toolbars again on `QEvent::WinIdChange`.
- **macOS: Qt WebEngine looks into Google Chrome's folders when it starts,** for Widevine, the module for copy-protected video. One of them is in `~/Library/Application Support`, so macOS 27.3 refuses it and shows "Data Access Blocked" with High Raven's name. With `--widevine-path` Qt looks only at the place that this names. `leaveChromeFoldersAlone()` gives one that cannot exist, through `QTWEBENGINE_CHROMIUM_FLAGS`.
- **Google refuses to sign in a browser that looks like Chrome and is not:** "This browser or app may not be secure". High Raven leaves `QtWebEngine/<version>` out of its user agent, as some sites refuse it. `setEngineIdentity()` reports the engine's own user agent on `accounts.google.com` and `accounts.youtube.com`, in requests and to JavaScript. In Mirante Pages Google's check then passed, and a personal account signed in (macOS 27.3, 2026-12-29). To test the check without an account, enter an address that does not exist: "Couldn't find this account" means that the browser was accepted.
- **Passkeys work only as far as Qt WebEngine supports them.** On macOS that is physical security keys, so the user chooses "Try another way" and signs in with a password.
- **A header set on the request after a redirect is ignored:** `interceptRequest()` runs for it, but it carries the headers of the request before it. So the first request after Google sends the user back to a site still names the engine. The next ones do not.
- **macOS: `QtWebEngineProcess` has a signature of its own,** with the rights that Chromium's JavaScript needs under the hardened runtime (`packaging/macos/webengine.entitlements`).

### From the Qt 6 guide

The [guide](https://github.com/RangelReale/personal-ai-shared/blob/master/app-guides/qt6.md) holds the lessons of earlier Qt apps and is to be read before writing any UI code. These shape the design:

- **The tray may not be there yet at sign-in.** Windows says there is none while the taskbar starts. Try again every 2 s for a minute before going on without an icon.
- **A test mode from the start.** `--data <folder>` moves the settings, the data, the cache and the spool into that folder, adds it to the names of the single-instance locks and sockets, and takes its own ports. Without it the installed copy swallows every trial run. A test copy shows its folder in its title and tray, and stays off the logon entry and the notifications' registration.
- **Windows started at sign-in have a stale environment.** The programs that the watcher and the tray apps start (`claude`, `git`, the UI, the collector) get the `PATH` of a new sign-in (`CreateEnvironmentBlock`, the user's token, not inheriting) behind their own, and `git` is looked up on it (`withSignInPath()`). Their own folders stay first, so nothing that is found now changes, and the tests' `PATH` still holds. The other variables stay those of the program, without a session's.
- **Bringing a window to the front** takes more than raising it: restore it when minimized, then move it to the current virtual desktop (`IVirtualDesktopManager`) or Space (`NSWindowCollectionBehaviorMoveToActiveSpace`). A click on a notification depends on it. In M0 macOS switched to the window's Space by itself; on Windows it was tried on one desktop only.
- **`NSWindowCollectionBehaviorMoveToActiveSpace` stays on the window until it is removed.** Every later activation then moves the window too, also one by a click on the Dock icon or Cmd+Tab. High Raven did so on purpose until 1.16, but then the window was seldom on the Space where the user had left it. Now `followToCurrentSpace()` sets the flag for each use and takes it away 2 s later.
- **A click on a notification activates the app before the app hears of it.** The flag still works when it is set up to about 60 ms after the activation (`SETFRONT` in the system's log); from about 65 ms on macOS switched to the window's Space. High Raven handled three clicks after 24 to 36 ms, so set it first of all when a click arrives. A second window of the app without the flag stays on its Space, and macOS does not switch to it. Seen on macOS 27.3 with a test app, December 2026.
- **A window that hides when minimized must hide before, not after** (Windows). Hidden right after `WindowStateChange`, while the system still drew it shrinking, High Raven's window most likely left that picture on the screen, above all windows: no window was there any more, and neither ending the program nor resetting the graphics driver removed it (Windows 11 26H2, build 26300.10253; seen once, not reproduced). `WM_SYSCOMMAND` with `SC_MINIMIZE` comes first, from the title bar, the taskbar and the window's menu. Take it in `QWidget::nativeEvent()`: an application-wide `QAbstractNativeEventFilter` did not get it (Qt 6.10.3).
- **Window positions are kept per monitor setup,** not with `saveGeometry()` alone, which opens windows on the wrong screen after a monitor was away. Save on hiding to the tray too, and not when the setup changed while hidden. Detached dashboards and details windows need it as much as the main one.
- **A window hidden to the tray comes back on another monitor** after its monitor was switched off or taken by a KVM switch, on Windows 11: the system pushes it onto the screens left and does not move it back, as it does a shown window. So each window that hides to the tray keeps its `normalGeometry()` and its maximized and full-screen state, and gets them back with `setGeometry()` before it shows, if the screens are the same as at the hiding and one holds the rectangle's center (`QGuiApplication::screenAt()`). Not `restoreGeometry()`, which finds the screen by its index in `QGuiApplication::screens()` (Qt 6.10.3). To try it: put the window on the primary monitor, right of the second one's width, hide it, run `DisplaySwitch.exe /external` and then `/extend`, and show it again.
- **A key for every program** (`RegisterHotKey` on Windows, `RegisterEventHotKey` on macOS) needs no permission. `QKeySequenceEdit` leaves Shift out of a key such as "@", so it must be added again from `VkKeyScan`. macOS 15 refuses a key with only Option and Shift.
- **Dialogs** are centered on the screen of their window, and on macOS kept at the normal level. Wrapped text needs `totalHeightForWidth`.
- **A window that comes out of the Dock** does not bring its app to the front on macOS: `raise()` activates the app only for a window that is already on screen. Activate it with AppKit as well (M5).
- **An app without a Dock icon brings its dialog to the front itself** when another program asks it to over a socket, also while that program is the active one: `activateIgnoringOtherApps:` was enough, and the other did not have to yield (macOS 27.3, seen with [the Collector menu](design.md#the-collector-menu)).
- **The app's menu on macOS** holds the About and Quit of the window in front only, so every window's menu bar needs both actions (M5).
- **Tab names** are cut by the macOS style, which asks for a tab narrower than it then needs, by 16 points beside an icon. `AppStyle` adds what is missing (M5).
- **Qt does not tell that the user hid the app** with Cmd+H (macOS 27.3, Qt 6.10.3): the state of the application becomes `Qt::ApplicationInactive`, never `Qt::ApplicationHidden`, and its windows still count as visible. `desktop::whenAppHides()` asks AppKit.
- **`grab()` of a window with a unified toolbar** is see-through on macOS, so draw it over the window's color (M5).
- **A refused `GET` goes unnoticed over plain HTTP** on macOS 27.3 with Qt 6.10.3 (M6). When Qt asks the refused socket again, the system says that it is already connected. `QTcpSocket` then reports `connected` and an error right after it, and `QNetworkAccessManager` nothing at all: a request without a time limit waits for ever. Give every request one. A refused `POST` is told, as is anything over TLS, though there as a failed handshake (M8).
- **`QProcess` can miss the end of a child that was frozen** on macOS (M3, Qt 6.10.3). It happens when another child ends while this one is stopped by `SIGSTOP`. Freeze only programs that are nobody's children.
- **The system font of macOS has digits of different widths,** so make a column of times as wide as its widest digits (M6).
- **Boxes and buttons reach out of their place in a layout** with the macOS style, and a container of their size cuts them. `Qt::WA_LayoutUsesWidgetRect` prevents it (M6).
- **The alternate base color** of the dark theme of macOS is too light to write on (M6).
- **Check boxes in item views** are misplaced on macOS 27 up to Qt 6.10: look at the filter form there.
- **SVG and WebP images** need the `qtsvg` archive and the `qtimageformats` module in the setup scripts and the package, or they load as nothing, with no error.
- **The Windows setup** must read the start-at-sign-in choice before the old version's uninstaller removes it. This one installs for one user, so it is not elevated and starts the apps itself.
- **`windeployqt --exclude-plugins`** of 6.10.3 says that it skips a plugin, and copies it all the same. So the install step deletes the ones that are not needed.
- **PowerShell 5.1** does not wait for a program without a console, such as the hook, nor gives its exit code, unless its output is read.

### The HTTP server

Seen in M0 with Qt 6.10.3, in a Debian 13 container and on Windows.

- **It needs no display.** In the container the server loads Core, Network, HttpServer, WebSockets and ICU, and no Gui. It also needs the system's OpenSSL, GLib, Kerberos (`libgssapi-krb5-2`) and Brotli libraries, and a UTF-8 locale (`LANG=C.UTF-8`), or it prints a warning at each start.
- **A server-sent stream** is `writeBeginChunked` and then `writeChunk`, with the responder moved out of the route's handler and kept.
- **The responder says neither that its client left nor how much is unsent.** Subclass `QSslServer`, keep the sockets that `nextPendingConnection` gives out, and find a request's socket by its remote address and port. Then `disconnected`, `bytesToWrite`, `encryptedBytesToWrite` and `abort` do the rest.
- **Qt keeps the socket object of a stream whose client left,** about 40 KB each, although the connection itself is closed. A UI that reconnects all day would fill the collector's memory. Call `deleteLater` on the socket in `disconnected`: after 40 streams cut off, none was left.
- **Four hours in the container, with that fix,** left 12 streams open and 12 sockets, after 2,897 connections. Two clients lost their network for 90 s every ten minutes, 21 times, and came back each time; three closed and reconnected at random. The six that stayed connected got all 7,110 events each, a quiet stream got only its keep-alive comments and was never silent for a minute, and memory stayed between 22 and 26 MB with no growth. The delay was at most 2 ms in the last minute, the only one kept.
- **A client that stops reading** was dropped after 10 s, while three others on the same server saw at most 2 ms of delay.
- **A client whose network vanishes** shows only once the system's send buffer is full: 3 minutes at 1 KB every 2 s, and far longer on a quiet stream. Set the system's limit on unacknowledged data (`TCP_USER_TIMEOUT` on Linux, `TCP_MAXRT` on Windows, `TCP_RXT_CONNDROPTIME` on macOS): with 30 s it was noticed after 31 s.
- **`SIGTERM`:** ending the streams first, then leaving the event loop, gave exit code 0 in about a second with five clients connected.
- **The server reads a request's whole body before the route sees it,** and Qt 6.10.3 has no setting to limit the head or the body (`QHttpServerConfiguration` has none, M4). So the collector reads each connection before Qt does, and [lets only so much through](protocol.md#what-a-stranger-can-make-it-hold).
- **A `QSslServer` ends a connection that has not finished its handshake after 5 s** by itself (seen on macOS, M4).
- **It stops accepting at 30 unfinished handshakes** (`maxPendingConnections`, Qt 6.10.3), and every other client then hangs until one of them is given up. Set it far above a limit of your own (M4).
- **A `QSslServer` tells of a connection only after its handshake** (M4), so a client that refuses the certificate was never there for the server, and limits on open connections have to count them before.
- **`TCP_USER_TIMEOUT` and its like are set on the socket's descriptor** once the connection is made: Qt has no option for them. On macOS the collector's accepted connection read back the 30 s (M2).
- **`writeEndChunked` with no data prints a warning,** so end a stream with an empty line.
- **SQLite makes its file readable by everyone.** Make an empty one with the right mode first; the `-wal` and `-shm` files follow it.
- **A nested `QEventLoop` still runs after `quit()`** of the application's, so a destructor can wait there for the clients to take the end of their streams (M2).
- **The client** checks the key in `QNetworkReply::sslErrors` (ignore the errors only when the public key's SHA-256 is the paired one) and again in `encrypted`. A wrong key never got a byte of the stream.
- **One `QNetworkAccessManager` opens at most six connections to a host,** and a stream holds one of them.
- **On Windows, Qt uses OpenSSL when it finds one on the `PATH`, else Windows' own TLS (Schannel).** With Schannel a server refuses an elliptic-curve key ("No credentials"), and an RSA key works. So the collector makes an RSA key, which works with both.
