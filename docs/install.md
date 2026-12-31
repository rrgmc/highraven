# Installing High Raven

The installers for Windows and macOS and the archives for Linux are the files of a [release](https://github.com/rrgmc/highraven/releases). The installer for macOS is signed and notarized, the one for Windows is not signed yet. For Linux there are [two archives](#linux-and-wsl), and the collector also comes as a [container](#the-collector-in-a-container). For a phone or tablet there is an [app for Android](#android) and [one for iPhone and iPad](#iphone-and-ipad), which you sign yourself.

## Windows

Windows 10 (version 1809) or newer, 64 bits.

1. Start `highraven-<version>-windows-x64.exe`. SmartScreen warns about a program that it does not know: choose **More info**, then **Run anyway**.
2. Every computer gets a collector, with an icon beside the clock. It watches the agents of its computer, and sends their sessions to the **primary** collector, which keeps those of all. On the computer that is always on, which is also the one when there is only one, choose **Primary** under **Role** in the collector's settings. The others stay at **Sends only**.
3. Leave **Start High Raven when I sign in** ticked: notifications show only while it runs. It starts without its window, beside the clock.
4. On the last page, leave **Start High Raven** ticked. When the collector starts for the first time, Windows asks whether other computers may reach it. Allow it on private networks, or only this computer's own sessions will show: until somebody answers, other computers get no answer at all. The setup cannot allow it for you, as that needs an administrator.

It installs for your user alone, in `%LOCALAPPDATA%\Programs\HighRaven`, and needs no administrator. Start it from Explorer or from a terminal of your own, not from a session of the Claude Desktop app, whose programs [see folders and a registry of their own](platforms.md).

High Raven tells you when a newer version is out, and **Help > Check for Updates…** looks at once. The notice says what changed since your version, and **Help > Changelog…** has every version. To upgrade, start the setup of the new version. It stops what runs, keeps your choices, and starts it again. Sessions go on, and their events wait until then. The window opens again when you press **Finish** with **Start High Raven** ticked.

The collector can also run as a [Windows service](#the-collector-as-a-windows-service), with nobody signed in.

To remove it, use **Settings > Apps**. That takes the hooks out of the settings of Claude Code, Codex and Antigravity too. What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

### The collector as a Windows service

For a computer that is always on, where nobody may be signed in. Install High Raven first, and leave **Sends only** under **Role** in the collector's settings. Then open a terminal with **Run as administrator**:

1. With a collector that you use already, choose **Sends only** there, which stops it, and move it, so that the computers stay paired:

   ```powershell
   & "$env:LOCALAPPDATA\Programs\HighRaven\highraven-collector.exe" service install --move-data
   ```

   For a new one, leave out `--move-data`. Then pair each computer, this one as well: give `service pair` in the same way, and choose **Connect to a Collector…** there.
2. For the other computers, give the `New-NetFirewallRule` command that it prints.

After an upgrade of High Raven, give `service install` again, which the setup reminds you of. `service status` says whether it runs, and `service uninstall` removes it. Its data stays in `C:\ProgramData\High Raven`. When the administrator is another user, write the whole path of your own folder in place of `$env:LOCALAPPDATA`; a collector can then not be moved. [More about the service](collector.md#the-windows-service).

## macOS

macOS 13 or newer, Apple silicon or Intel.

1. Open `highraven-<version>-macos.pkg`. It asks for an administrator's password, as it installs in `/Applications`.
2. Every computer gets a collector, High Raven Collector, with an icon in the menu bar. It watches the agents of its computer, and sends their sessions to the **primary** collector, which keeps those of all. On the computer that is always on, which is also the one when there is only one, choose **Primary** under **Role** in the collector's settings. The others stay at **Sends only**.
3. Leave **Start High Raven when I sign in** ticked: notifications show only while it runs. It starts without its window, in the menu bar.
4. High Raven starts. Allow its notifications, and the connections to the local network.

To upgrade, open the new one. It stops what runs, keeps your choices, and starts it again. What starts at sign-in is changed in the settings of each app.

To remove it, open **Uninstall High Raven** in the folder `/Library/Application Support/High Raven`. In the Finder, **Go > Go to Folder…** takes you there. It takes the hooks out of the settings of Claude Code, Codex and Antigravity, and the apps out of the sign-in entries first. Without that, every session shows an error for the missing program, so do not just drag the apps to the Trash.

What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## Linux and WSL

There are two archives. Each is a folder that runs from your home folder and needs no administrator:

| Archive | For |
|---|---|
| `highraven-<version>-linux-x86_64.tar.gz` | a computer with a desktop: all the apps |
| `highraven-collector-<version>-linux-x86_64.tar.gz` | a server or WSL: the collector and the hook, with no window and no icon |

The collector has two parts, and each runs only where it is wanted:

| The computer | What its collector does | How |
|---|---|---|
| has agents, and another computer keeps the sessions | watches the agents, and sends | [`role off`](#the-collector-where-agents-run) |
| keeps the sessions, and has no agents | stores them, and watches nothing | [nothing to set](#the-collector-on-a-server): it has no hooks |
| both | both | `role primary`, and the hooks |

`highraven-collector role` says what it does. `run`, `start`, `stop` and `status` are about all of it, and `run storing` or `run watching`, for example, about one part.

They need 64 bits (x86-64) and glibc 2.34: Ubuntu 22.04, Debian 12, RHEL or AlmaLinux 9, Fedora 35, or newer. Qt itself asks for that. They bring Qt, ICU, Brotli and, without a window, GLib. What gets security updates comes from the system: OpenSSL 3, Kerberos and D-Bus. Most systems have them. If not, the installation names what is missing and changes nothing, and an administrator can add it:

```sh
sudo apt install libssl3 libgssapi-krb5-2 libdbus-1-3      # Ubuntu, Debian
sudo dnf install openssl-libs krb5-libs dbus-libs          # RHEL, Fedora up to 44
sudo dnf install openssl3-libs krb5-libs dbus-libs         # Fedora 45, whose own OpenSSL is 4
```

### The collector where agents run

1. Unpack it in your home folder, and install it:

   ```sh
   tar -xzf highraven-collector-<version>-linux-x86_64.tar.gz -C ~
   sh ~/highraven-collector/install.sh
   ```

2. Another computer keeps the sessions, so this one only sends: `~/highraven-collector/highraven-collector role off`. In WSL, that other one can be the collector of its Windows.
3. In WSL, give it a name of its own, as it has the host name of its Windows and both would show as one. Do this before it is paired, in `~/.highraven/watcher/config.json`:

   ```sh
   mkdir -p -m 700 ~/.highraven ~/.highraven/watcher
   echo '{"machine": "laptop-wsl"}' > ~/.highraven/watcher/config.json
   ```

   When the file is there already, add `machine` to it.
4. Start it, and connect it. `connect` lists the collectors that it finds. Give the address when the list is empty, as it can be in WSL and on a server: `connect 192.0.2.10`. Open the collector for pairing first, as under [More computers](#more-computers).

   ```sh
   ~/highraven-collector/highraven-collector start
   ~/highraven-collector/highraven-collector connect
   ```

5. Put the hooks into each config folder of Claude Code: `~/highraven-collector/highraven-collector install --dir ~/.claude`. For Codex it is `install --agent codex`, and [a step in Codex itself](#the-hooks). For Antigravity it is `install --agent antigravity`.

Leave the folder where it is: the hooks hold its path. After moving it, do step 5 again.

**Nothing starts at sign-in,** in WSL or on a server, and nothing has to: the first hook of a session starts the collector. `autostart on` is for the version with an icon, and says so here. When the system ends the collector, as WSL does when it shuts down and some servers do when you sign out, the next hook starts it again. Events that were not sent wait on the disk until then.

### The apps on a desktop

```sh
tar -xzf highraven-<version>-linux-x86_64.tar.gz -C ~
sh ~/highraven/install.sh
```

That also puts **High Raven** and **High Raven Collector** into your own menu. Start the collector, and on the computer that is always on choose **Primary** under **Role** in its settings. Start High Raven too. Whether they start when you sign in is in the settings of each. High Raven shows the notifications, so let it start too. GNOME shows such icons only with an extension. Without one, closing High Raven's window ends it, and `~/highraven/highraven autostart on` and `~/highraven/highraven-collector autostart on` do the same. After moving the folder, run `install-desktop.sh` in it, and put the [hooks](#the-hooks) in again.

A desktop nearly always has what the windows need. When one does not open, install these on Debian and Ubuntu:

```sh
sudo apt install libegl1 libfontconfig1 libfreetype6 libgl1 libglib2.0-0 libwayland-client0 \
    libwayland-cursor0 libx11-xcb1 libxcb-randr0 libxcb-render0 libxcb-shape0 libxcb-shm0 \
    libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxkbcommon-x11-0 libxkbcommon0
```

and these on Fedora and RHEL:

```sh
sudo dnf install fontconfig freetype glib2 libglvnd-egl libglvnd-glx libwayland-client \
    libwayland-cursor libX11-xcb libxcb libxkbcommon libxkbcommon-x11
```

### The collector on a server

The archive has a unit for systemd, which runs it for your user:

```sh
tar -xzf highraven-collector-<version>-linux-x86_64.tar.gz -C ~
sh ~/highraven-collector/install.sh
mkdir -p ~/.config/systemd/user
cp ~/highraven-collector/highraven-collector.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now highraven-collector
loginctl enable-linger
```

The last line keeps it running while nobody is signed in, from the start of the computer on. Some systems ask for an administrator there. `highraven-collector status` says whether it runs, and `journalctl --user -u highraven-collector` shows what it said. `highraven-collector pair` opens it for [pairing](#more-computers). It listens on TCP port 47611, and answers those who look for it on UDP port 47610: open both in a firewall, to your own network only.

### The collector in a container

```sh
docker run -d --name highraven-collector --restart unless-stopped --hostname home \
    --network host -v highraven-collector:/data ghcr.io/rrgmc/highraven-collector
docker exec -it highraven-collector highraven-collector pair
```

- The second line opens it for [pairing](#more-computers), shows the number, and takes the yes.
- `--hostname` is the name that people see, unless `config.json` has another.
- **With `--network host`** other computers find it by themselves. With a network of its own (`-p 47611:47611` in place of it, as on Docker Desktop) broadcasts do not reach it, so type the host's address when pairing.
- The volume holds everything, with the key that the paired computers know it by: without it, each has to be paired again. Its files are in `/data/.highraven/collector`. It does not run as root, so a folder in place of the volume has to belong to user 1000.
- `-e TZ=Europe/Lisbon` sets the time zone, for the hours of a day.
- Its health is what `highraven-collector status` says. Stopping it takes a second or two and closes the database.
- To upgrade, `docker pull` the new image, remove the container, and run it again with the same volume.
- It only stores: a container sees no agents, so nothing for them runs in it.
- It belongs in your own network or a private one such as Tailscale, never on an open port of the internet.

### Upgrading and removing

To upgrade, unpack the new version and run its `install.sh`, as the first time. Unpacking changes nothing that is in use. `install.sh` then stops what runs, replaces it and starts it again, also the service of the collector, and a collector that you had stopped stays stopped. Sessions go on, and their events wait until then.

To remove it, run `uninstall.sh` in its folder, such as `sh ~/highraven-collector/uninstall.sh`. It takes the hooks out of the settings of Claude Code, Codex and Antigravity first, and the programs out of the menu. For the service of the collector, do this before:

```sh
systemctl --user disable --now highraven-collector
rm ~/.config/systemd/user/highraven-collector.service
```

What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## Android

Android 14 or newer. The app watches the sessions of a collector on another computer, and reports nothing itself. It has tabs of your own: **Now**, with the sessions by status and what needs you at the top, **By project** and **Activity** to begin with. `+` adds one more, also of the notifications or of the hours of a day. A tap on a session opens its details, with its timeline, its links and **Open in Claude**. A session can be archived, or given a category, from its menu. The app also [notifies you](#notifications-on-the-phone). Releases up to 0.6.0 have no file for it.

1. On the phone, open the [release](https://github.com/rrgmc/highraven/releases) in the browser and download `highraven-<version>-android.apk`. Or copy the file to the phone, and open it with a file manager.
2. Android does not let an app install others until you allow it: choose **Settings** in its question, and turn on **Allow from this source** for the browser or the file manager. You can turn it off again afterwards. The names differ a little between makers, and Play Protect may ask about an app that it does not know.
3. Choose **Install**, and open High Raven.
4. Choose **Pair with a collector** in it. On the collector's computer, choose **Pair a Machine…** in the menu of its icon, or run `highraven-collector pair`, and scan the code that shows there. Both show a number: compare it, then **They match** on the phone and **Allow** on the computer. The collector has to be newer than 0.6.0. From Android 17 on, the app asks for the local network first, which it needs to reach the collector.

### Notifications on the phone

After the first pairing the app asks whether it may notify you. It then shows what the collector finds worth a notification, while the app is open. A tap on a notification opens the session.

**Also while it is closed:** turn that on under **Collectors > Notifications**. The app then keeps a connection to the collector, also after a restart of the phone, and Android shows "Connected to" and the collector's name for as long as it does. It is new and was not tried through a night on a real phone yet. **When that line is gone, nothing comes:** some makers end such apps to save battery. Open the app to start it again, and set its battery use to unrestricted in Android's settings. If you use [ntfy](collector.md#ntfy) for the same phone, turn one of the two off, or each notice comes twice. A tap on one of ntfy opens the session in the app too.

**Claude with several accounts:** the Claude app does not change its account for a link. Turn on the switch under **Collectors > Claude's accounts**, and **Open in Claude** opens Claude's own notification of the session when there is one, which offers to change the account. It needs Android's notification access. When Android refuses that, open High Raven's page in Android's settings and choose **Allow restricted settings** in its menu.

### Upgrade and removal

The app tells you when a newer version is out, and **Collectors > Updates** looks at once. **To upgrade,** install the newer file over the app, which keeps what is paired. Android refuses an older version, and a file that is not signed with the same key as the installed one. To go back to an older version, remove the app first, and pair again afterwards.

**To check the file,** compare it with its line in `SHA256SUMS.txt` of the same release, on a computer: `sha256sum <file>` on Linux, `shasum -a 256 <file>` on macOS, or `Get-FileHash <file>` in PowerShell.

**To remove it,** remove the phone in the app under **Collectors** first, so that the collector forgets it too, and then uninstall the app. A phone that is lost or was uninstalled without that is taken off under **Paired Machines…** on the collector's computer.

## iPhone and iPad

iOS or iPadOS 17 or newer. The app watches the sessions of a collector on another computer, and reports nothing itself. It has views of your own: **Now**, with the sessions by status and what needs you at the top, **By project** and **Activity** to begin with. A tap on a session opens its details. In a wide window, as on an iPad, they open over the list from the right. Such a window can also show up to three views as the columns of a board.

It is not in the App Store. An iPhone or iPad only runs an app that was signed for it, so you sign this one with your own Apple account, on a Mac with Xcode. The account sets how long the app then runs:

| Your account | The app runs for | Best way |
|---|---|---|
| Free | 7 days, then install it again | [From Xcode](#from-xcode) |
| In the Apple Developer Program, which is paid | Up to a year | From Xcode, or [the file of a release](#the-file-of-a-release) |

The time starts when the **provisioning profile** is made. That is Apple's file that says which app may run on which devices, and a copy of it is in the signed app. A free account allows [3 devices, and 3 such apps on each](https://developer.apple.com/support/compare-memberships/).

### From Xcode

1. Get the source of the release, for example with `git clone --branch v<version> https://github.com/rrgmc/highraven`. It needs Xcode 27.
2. In Xcode, add your Apple account in the settings. Then open `mobile/ios/HighRaven.xcodeproj`, and under **Signing & Capabilities** of the target HighRaven choose your team. A free account shows as a **Personal Team**.
3. If Xcode says that the bundle identifier is not available, another team has it. Enter one of your own there, such as `com.example.highraven`, and keep it for every later version.
4. Connect the device to the Mac, choose it at the top of the window, and choose **Product > Run**. The device asks for [Developer Mode](https://developer.apple.com/documentation/xcode/enabling-developer-mode-on-a-device): turn it on under **Settings > Privacy & Security** and restart the device.
5. If the device says that it does not trust the developer, allow it under **Settings > General > VPN & Device Management**. The device needs the internet for that.

Then [pair it](#pairing-the-iphone-or-ipad). To install it again after 7 days, repeat step 4.

### The file of a release

`highraven-<version>-ios-unsigned.ipa` has no signature, so it does not install as it is. Signing it needs two things on the Mac:

- **A certificate "Apple Development"** in the keychain. Xcode makes one when you run an app on a device for the first time.
- **A development profile** that has this certificate, your device, and the app `com.rangelreale.highraven` or every app (`*`). Xcode keeps those that it made in `~/Library/Developer/Xcode/UserData/Provisioning Profiles`. With a paid account you can also [make one](https://developer.apple.com/help/account/provisioning-profiles/create-a-development-provisioning-profile/) on Apple's site.

Put the names of both files in the first two lines, and run this in an empty folder:

```sh
ipa=~/Downloads/highraven-<version>-ios-unsigned.ipa
profile=~/Downloads/<name>.mobileprovision

unzip -q "$ipa" -d signed
app=signed/Payload/HighRaven.app
cp "$profile" $app/embedded.mobileprovision

# What the app may do, as Xcode writes it. The first part of its identifier comes from the profile.
security cms -D -i "$profile" > profile.plist
prefix=$(plutil -extract ApplicationIdentifierPrefix.0 raw profile.plist)
team=$(plutil -extract TeamIdentifier.0 raw profile.plist)
id=$(plutil -extract CFBundleIdentifier raw $app/Info.plist)
plutil -create xml1 rights.plist
plutil -insert application-identifier -string "$prefix.$id" rights.plist
plutil -insert 'com\.apple\.developer\.team-identifier' -string "$team" rights.plist
plutil -insert get-task-allow -bool true rights.plist

codesign --force --sign "Apple Development" --entitlements rights.plist $app
codesign --verify --deep --strict $app
```

With several such certificates, write the full name of the one in the profile, which `security find-identity -v -p codesigning` lists. Then install the app on the device, which has to be connected and unlocked. `xcrun devicectl list devices` shows its name.

```sh
xcrun devicectl device install app --device "<name of the device>" $app
```

Steps 4 and 5 [above](#from-xcode) say what the device may ask for.

### Pairing the iPhone or iPad

Choose **Pair with a collector** in the app, then go on as [on Android](#android) from **Pair a Machine…**. When the system asks whether High Raven may find devices on your local network, allow it, or the app cannot reach the collector. You can change that later under **Settings > Privacy & Security > Local Network**.

### Notifications while the app is closed

iOS ends the app's connection soon after you leave it, so nothing comes from it while it is closed. [ntfy](https://ntfy.sh), an app of others, can tell you instead:

1. Set up an [ntfy server](https://docs.ntfy.sh/install/) of your own that the iPhone or iPad can reach. On a public server, others could read the titles of your sessions and the names of your projects.
2. In the server's `server.yml`, set `base-url` to its own address and `upstream-base-url` to `https://ntfy.sh`. Without the second one, notices can come hours late. Only Apple can wake the app, and ntfy.sh passes that on. It gets the message's ID and a checksum of the topic's address, and no text.
3. Install ntfy from the App Store. In its settings, enter as the default server exactly what `base-url` has, and subscribe to a topic with a name of your choice.
4. On the primary collector's computer, open **Settings…** in the menu of its icon. On the page **Notifications**, open **More options** and enter the topic's **Address**, such as `https://ntfy.example/topic`, and a token if your server asks for one.

A tap on a notice opens its session in High Raven, which has to show the collector that the session is on. A notice that says only "New message" means that the device could not reach your server. What is sent is in [collector.md](collector.md#ntfy).

### A newer version, and removal

**To upgrade,** install the newer version over the app, in either way. The app stays paired when the team and the bundle identifier are the same as before. The same holds for an app whose time is over: install it again, and do not remove it first. With another team, remove the app and pair again. In an old team two profiles can have different prefixes, which the steps above print with `echo $prefix`: with another one than before, the app has to be paired again too.

**To check the file,** compare it with its line in `SHA256SUMS.txt`, [as on Android](#upgrade-and-removal).

**To remove it,** remove the collector in the app under **Collectors** first, so that the collector forgets the device too, and then delete the app. A device that is lost is taken off under **Paired Machines…** on the collector's computer.

## The hooks

The collector hears of the sessions once its hooks are in the agent's settings. Each account of Claude Code has a config folder of its own, such as `.claude` in your home folder, and each needs them once.

1. Choose **Settings…** in the menu of the collector's icon, and then **Coding Agents**. The window also opens by itself when the collector starts for the first time, and when the hooks have to be put right, as after moving the apps.
2. Pick a config folder.
3. Press **Install Hooks**. That puts in everything that the agent takes:
   - the hooks;
   - the commands `/highraven-summary`, `/highraven-progress` and `/highraven-open`: when you type one of them, the session sends its status, or how far it is, or shows itself in High Raven;
   - for Claude Code a small plugin, and for Codex its own setting for a list of tasks, both described below.

A file with the name of ours that you wrote yourself stays, and the window says which part is not in. **Remove Hooks** takes all of it out again, except Codex's setting.

Sessions that already run take the hooks at their next start.

Claude Code has to be version 2.1.332 or newer. An older one does not know the hook `Interrupt`, and opens a dialog about it at the start.

`/highraven-open` opens the High Raven window on the computer where the session runs, with that session selected. The agent runs a command for it, so it can ask you to allow that. In Claude's desktop app, **Open in High Raven** in the menu of a right click in the conversation does the same without a turn.

In Claude Code, the other two can go on by themselves, in the session where you type them and while it is open:

- `/highraven-progress every 10 minutes` sends the progress now and then every 10 minutes, and `/highraven-summary every 10 minutes` the status. The reports do not show in the chat, and they also come while Claude works. Each one reads the conversation again, so it uses a little of your plan. None comes while nothing happens.
- Both end by themselves when the work is done, after a last report. Type the command again for new work. In Claude Code they first pause, go on with your next prompt, and end when the work is done then too. With `forever` after the interval, as in `/highraven-progress every 10 minutes forever`, it goes on until you stop it. With a duration, as in `every 10 minutes for 2 hours`, it ends after that time, or before it when the work is done.
- The same with another interval replaces the first one, and `/highraven-progress stop` ends it.
- The progress is what the session has at hand: a percentage, a count such as 13 of 20, a rough time left, the goal, the next step and a checklist, or only some of these.
- While the session waits for something that nobody knows the end of, such as a review, the time left is only of the work that follows. It stands still, and says what it waits for: "∞ + 45 min after !123 merges". When the session can only wait, its reports at an interval pause until it has work to do again.
- After an update that changes these commands, High Raven says that the hooks are out of date. Press **Update Hooks**, or run `highraven-collector install --dir <config folder>` again.

In Antigravity, those two send one report when you type them, and intervals do not work.

In Codex, type `$highraven-summary`, `$highraven-progress` or `$highraven-open`: its terminal refuses them with a `/`. The first two send one report, and intervals do not work. Type it when Codex is done with its turn, or press Tab in the terminal to have it wait for that. Typed into a running turn, it sends nothing.

With more than one account, give each a name in High Raven, under **View > Accounts…**. The window lists an account once it has had a session, with the computers and folders where it is signed in. The same Claude account is one entry, whatever its folder is called on each computer, and every dashboard of that collector shows the names.

If a program on your computer keeps several accounts of Claude's desktop app, **Open in Claude** can go through it. Open **Settings…** in the dashboard, then **Opening Sessions**, choose an account, and type what to open, with `{link}` where the link goes. For [AI Account Switch](https://github.com/rrgmc/ai-account-switch), an account with the ID `work` has `ai-account-switch://open/work/{link}`. This is set on each computer, on Windows and macOS. The menu of a session then has both: **Open in Claude with the Custom Link** and **Open in Claude**, which opens the app itself. A middle click on a session takes the custom link, unless you turn that off on the same page.

On a computer without a display, or in a script, the command `install` does the same.

```powershell
& "$env:LOCALAPPDATA\Programs\HighRaven\highraven-collector.exe" install --dir "$HOME\.claude"
```

```sh
"/Applications/High Raven Collector.app/Contents/MacOS/highraven-collector" install --dir ~/.claude
```

**The plugin for Claude Code** tells what its hooks do not say: that a session works again after you approved something, what each subagent was started for, and when the prompt cache goes cold. It also sends the reports of `/highraven-progress every 10 minutes` and `/highraven-summary every 10 minutes`, so that they do not show in the chat. It is in the folder `skills/highraven` of the config folder. It runs inside each new session of Claude Code, version 2.1.333 or newer. In Claude's desktop app it also adds **Open in High Raven** to the menu of a right click in the conversation, which opens the window with that session selected. It sends your collector whether the session works, waits or is idle, the time and size of the cache, and the few words that Claude wrote as each subagent's task.

**Codex** is in the same window, or `install --agent codex` without `--dir`. It skips new hooks until you trust them once: type `/hooks` in Codex, or open **Settings > Hooks** in its app. `status --agent codex` says whether that is still to do. After an update that changes the hooks, trust them again.

Codex keeps a list of its tasks only when that is turned on. Installing the hooks turns it on, for new sessions, and so does **Update Hooks** when it was turned off since.

**Antigravity** is there too, or `install --agent antigravity`. Its app and its command line share one file of hooks, so one step covers both. Restart the app after it. Use version 2.41.1 of the app, or 1.5.30 of `agy`, or a newer one: an older one may refuse its tools because of a hook. The command line says when it waits for an approval through its status line, which this sets up too, unless you have one of your own. The app does not say it, so there it shows as **May need you** once a tool has been silent for a while.

## Notifications

High Raven shows one when a session waits for you, on the computer that you use: after 5 seconds when it is stopped until you answer, and after a minute when the answer can wait. **A session that waits for you** and **When the answer can wait** change these times: in the collector's settings, on the page **Notifications**, under **More options**. It does so while it runs, also with its window closed: its icon stays in the tray or the menu bar until you choose **Quit** there. What shows on a computer is under **Notifications** in **File > Settings…**, which also leads to what you are told of. **Sounds** there gives questions, failed turns and stuck sessions, and everything else a sound of their own, or none. A computer needs no coding agent for it, only High Raven, [connected to the collector](#more-computers).

## More computers

A computer that keeps its own sessions needs nothing here. To send them to the collector of another computer:

1. There, choose **Pair a Machine…** in the menu of the collector's icon. It shows while the collector runs and listens to other computers. Without a desktop, run `highraven-collector pair`.
2. Here, choose **Connect to a Collector…** in the menu of the collector's icon, and pick it.
3. Both show a number. Confirm on both sides that it is the same.

## A laptop away from home

A laptop that leaves the network of the collector can have a collector of its own, a **secondary**. It copies the settings of the one at home, the **primary**, with the tokens for GitHub and GitLab, and shows the laptop's sessions while the primary cannot be reached. Archiving a session or giving it a category there reaches the primary when the laptop is back. [How it works](one-app.md#primary-and-secondary).

1. On the laptop, choose **Connect to a Collector…**, tick **Work without it too**, and pick the primary. A laptop that is paired already chooses **Secondary** under **Role** in the collector's settings instead, picks the primary under **Copies from**, and presses **OK**: the window waits for the yes.
2. On the primary's computer, tick **Let "Laptop" work as a secondary** beside **Allow** while pairing, or later choose the laptop in **Paired Machines…** and **Allow as Secondary…**. Without a desktop, `highraven-collector machines allow-secondary <number or name>`.
3. The laptop's collector starts as a secondary. **Role** in its settings says when it last copied, and the copied pages are gray: change them on the primary.

- **Going over** to the laptop's collector needs a yes, and coming back happens by itself, as for [any other collector](design.md#the-main-collector).
- **Its pull requests and checks** are asked of GitHub and GitLab only while High Raven shows that collector, so the tokens are not used twice at home.
- **Notifications to ntfy** come from the primary alone.
- **A collector that ran before** on the laptop loses its own settings to the primary's. Its sessions keep their category where the primary has one of the same name.

**To take it back**, choose the laptop in **Paired Machines…** on the primary's computer and **Take Back Secondary…**, or give `machines deny-secondary <number or name>`. The laptop's collector deletes the copied tokens for GitHub and GitLab, and keeps the rest. A laptop that is lost or away keeps them until it hears of it, so revoke those tokens at GitHub and GitLab too. On the laptop, choose **Sends only** under **Role** to end its board.

**When the primary is gone for good,** or the collector is to live on the laptop from now on, the laptop's secondary can take its place, and the other computers move to it without pairing again: see [A new primary](#a-new-primary).

## A second home

When two homes share no private network, a computer that stays in the second home can be a secondary that the other computers there report to. Their sessions show there, with the categories of the primary. [How it works](one-app.md#a-secondary-for-other-computers).

1. Make that computer a secondary of the primary, as [for a laptop](#a-laptop-away-from-home).
2. Under **Role** in its settings, tick **Let other computers report to this one**, and press **Save and Restart**, as **OK** now reads. Its collector now listens on the address and port under **More options** there. Windows asks whether other computers may reach "High Raven Collector": allow it on private networks. macOS asks for the local network the first time another computer looks for it: allow it. Until then the others find nothing ([what was seen](platforms.md#one-app-m14)).
3. Pair each other computer in that home with it, as under [More computers](#more-computers): **Pair a Machine…** in the menu of the secondary's icon, then **Connect to a Collector…** on the other computer, where the list names it "Den, secondary of Home", and the number on both.

What the others get:

- **Its settings are read-only for them,** as they are on the secondary itself: they change on the primary. They can hide sessions and give them a category.
- **Its pull requests and checks** are asked while any computer's High Raven shows it.
- **Their sessions and marks stay on the secondary,** and never reach the primary. A computer that should show at both homes is paired with both.
- **They cannot make their own collector a secondary of it:** a secondary is never copied from. For that, pair them with the primary.
- **Turned off,** the switch keeps them paired: their events wait, 30 days at most, until it is on again.
- **When that computer leaves,** they have no board. So choose the one that stays.

## A new primary

A secondary can become the primary, and every other computer then moves to it after one yes on it, without pairing again, with the events that waited meanwhile. That serves two cases: the collector moves to another computer while the old one still runs, and the primary is lost for good, a broken disk or a stolen computer. [How it works](one-app.md#when-the-primary-is-gone-for-good), and [the details](protocol.md#moving-to-a-new-primary).

It works only with what the old primary told the others while it ran: it names its secondaries to every computer paired with it, and gives each secondary the list of its computers. So a computer that has not reached the primary since the secondary first copied, or one paired after the secondary's last copy, cannot move: it pairs with the new primary as with any new collector. The old primary must have run this version before it was lost.

Make the new primary on **one computer only**. Two secondaries that both became the primary would each take some of the computers.

### Moving while the old primary still runs

The names below: **Home** is the primary of today, **Laptop** the computer whose secondary becomes the primary, **Desk** any other computer.

1. **On Laptop,** whose collector is a secondary of Home ([as for a laptop](#a-laptop-away-from-home)): under **Role** in the collector's settings, choose **Make This the Primary…**. The question says what follows. Choose **Make It the Primary**. The page says "Waiting for the yes of "Home"".
2. **On Home,** the collector's icon says that "Laptop" asks to become the primary in place of this computer's collector, and its menu has **Answer Laptop About the Primary…**, which opens **Paired Machines…** at it. Pick the line "Laptop, asks to become the primary", and **Step Down…**. The question is "Laptop asks to become the primary in place of this one. This one then becomes its secondary. Step down?", with three answers:
   - **Step Down:** Home's collector becomes a secondary of Laptop, with its sessions, and copies Laptop's settings from then on.
   - **Turn It Off:** Home's collector stops, and keeps its folder.
   - **Refuse:** nothing changes, and Laptop's page says "The owner of "Home" said no: this computer's collector stays its secondary."

   Without a desktop, `highraven-collector machines` lists the question as "asks to become the primary in place of this one (step-down)", and `highraven-collector step-down <number or name> [secondary|off|refuse]` answers it, `secondary` when nothing is given, or `off` on a server that only stores. Keep Laptop's settings window open until the answer: closed, it stops asking, and the question on Home goes half a minute later. Ask again on Laptop then.
3. **Laptop** says ""Home" has stepped down. Taking its last list of machines…", and then "This computer's collector is the primary now". Its settings can be changed there from then on. It is now reached from the network as its settings say: Windows asks whether other computers may reach "High Raven Collector", and macOS whether it may use the local network, as for [a second home](#a-second-home). Allow both, or the others cannot find it.
4. **Home** takes no change of its settings any more, and tells every computer that reports to it that it moved to Laptop. Its own computer moves at once, with no question, as the yes there was yours. Half a minute later its app starts its collector again as Laptop's secondary, or stops it, and the icon says "This computer's collector has stepped down for "Laptop"". A Home that only stores, as on a server or in a container, can only be turned off: answer with `step-down`, as above, and then stop that collector yourself.
5. **On Desk and every other computer,** the collector's icon asks "Laptop is the new primary, in place of Home. Use it from now on?", with **Use Laptop** and **Not Now**. With the yes it gets new tokens from Laptop, sends Laptop the events that waited for Home, and uses Laptop from then on; a collector on it that was Home's secondary copies from Laptop. Without a desktop, `highraven-collector move` asks the same with `(y/n)`, and says "This computer uses Laptop now, in place of Home."

When Home does not answer at the first try, Laptop becomes the primary at once, as when Home is lost (below), and Home is told when it is back. When Home answered and then went silent, the page offers **Make It the Primary Anyway**.

### When the primary is lost for good

1. **On the secondary that is to take its place:** **Make This the Primary…**, then **Make It the Primary**, as in step 1 above. Home does not answer, so nobody is asked: the page says "This computer's collector is the primary now", and its own computer uses it at once. It keeps the sessions, settings, categories and tokens for GitHub and GitLab that it copied, and its settings can be changed from then on. Allow other computers to reach it, as in step 3 above.
2. **On every other computer,** once Home has been silent for a while, the collector's icon asks "Laptop is the new primary, in place of Home. Use it from now on?", as in step 5 above. **Use Laptop** moves it, with the events that waited for Home since it was lost, none of them twice. **Not Now** keeps Home, and the question comes again at the collector's next start, or a day later while Home is still silent; meanwhile the menu keeps **Use Laptop in Place of Home…**, and `highraven-collector status` names it.
3. **A computer on another network** than the new primary does not find it by itself, as discovery reaches only its own network. Give the address there: `highraven-collector move <address>`, with the running watcher. Typing it in **Connect to a Collector…** would pair it anew instead.
4. **On the new primary,** **Paired Machines…** lists the computers that have not moved yet as "Desk, from Home, has not moved yet". They wait with no time limit. **Remove…** one that will never come: it can then only pair again.

What is lost with Home: the history of the other computers from before it went, as a secondary has only the sessions of its own computer. A backup of Home's collector folder brings everything back, with its key, and then nobody has to move.

**The old tokens** for Home are kept aside on each computer for 30 days after its move, and used for nothing but deciding between [two new primaries](protocol.md#two-secondaries-that-both-became-the-primary): if a second secondary also became the primary meanwhile, the computers take the one that took Home's place first, and name the other, which you then turn off.

### A computer that was off

- **Off while the others moved:** when it is back, it finds Home silent, or told that Home moved, and asks the same question then. Its events have waited for Home, 30 days at most, and go to the new primary. One that was off for longer loses those events, as with any collector, and still moves.
- **Home off when Laptop became the primary,** but not lost: for 30 days the new primary looks for it once a minute, and tells it when it is back. Home's icon then says ""Laptop" took the place of this computer's collector on …", and its menu's **Answer Laptop About the Primary…** asks "Laptop took the place of this one on …. Make this a secondary of "Laptop", or turn it off?", with **Make It a Secondary** and **Turn It Off**, and no third answer. Until you answer it takes no change of its settings, and still takes the events of the computers that have not moved. Then it tells them, as in step 4 above.
- **Home back after those 30 days,** or where the new primary cannot reach it, is not told, and the computers that never moved still use it. Choose **Sends only** under **Role** in its settings.

### What cannot be undone

- **Before the yes,** everything can be: **Cancel** on Laptop, **Refuse** on Home, **Not Now** on each other computer.
- **A step down cannot be undone.** The old primary takes no change of its settings any more, and only becomes a secondary of the new one or Off: never a primary again by itself. Its computers have been told to move.
- **A computer that moved** uses the new primary, and its tokens for the old one go after 30 days.
- **A new primary** stays the primary. It can be set to **Sends only** under **Role** in its settings; it does not become a secondary again by itself.

### Keeping a secondary as a backup

For a primary that may be lost, keep a secondary on another computer that is on often, before it happens:

1. Make that computer's collector a secondary of the primary, [as for a laptop](#a-laptop-away-from-home). It need not take other computers, and its computer still uses the primary while that one answers.
2. Leave it running. At each copy it gets the primary's list of computers, and the primary names it to every computer paired with it, so a computer paired later is covered after the next copy. **Paired Machines…** on the primary shows it as "Laptop, a secondary".
3. When the primary is lost, follow [the steps above](#when-the-primary-is-lost-for-good) on that computer.

Taking it back on the primary (**Take Back Secondary…**) also takes it out of what the computers are told, at their next look, and it deletes the list of computers that it had. A backup of the primary's collector folder, with its key, is the other way: restored, nobody has to move, and nothing is lost.

## Pull requests and checks

To see them beside the sessions, give the collector a token that can only read:

1. Choose **GitHub and GitLab**, under **Settings…** in the menu of the collector's icon on the collector's computer, or in the collector's menu in High Raven, and then **Add…**.
2. Choose the service. **Create One in the Browser** opens the page that makes a token, and the dialog says which permissions it needs.
3. Paste the token and save. It counts at once. Leave **Owners** empty for one token for everything, or name the organizations or groups that it is for.
