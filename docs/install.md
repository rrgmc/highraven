# Installing High Raven

The installers for Windows and macOS are the files of a [release](https://github.com/rrgmc/highraven/releases). The one for macOS is signed and notarised, the one for Windows is not signed yet. For Linux there is [an archive](#linux-and-wsl) with Reporter alone, for WSL and for servers; the other programs have to be [built](../README.md#build).

## Windows

Windows 10 (version 1809) or newer, 64 bits.

1. Start `highraven-<version>-windows-x64.exe`. SmartScreen warns about a program that it does not know: choose **More info**, then **Run anyway**.
2. Keep **Collector** ticked on the computer that is always on, which is also the one when there is only one. On a laptop it is for the time away from that one. Tick **Start the collector when I sign in** on the one that is always on; it is off at first, and the collector then runs only when you open it from the Start menu.
3. On the last page, leave **Start High Raven** ticked. When the collector starts for the first time, Windows asks whether other computers may reach it. Allow it on private networks, or only this computer's own sessions will show.

It installs for your user alone, in `%LOCALAPPDATA%\Programs\HighRaven`, and needs no administrator. Start it from Explorer or from a terminal of your own, not from a session of the Claude Desktop app, whose programs [see folders and a registry of their own](platforms.md).

To upgrade, start the setup of the new version. It stops what runs, keeps your choices, and starts it again. Sessions go on, and their events wait until then.

The collector can also run as a [Windows service](#the-collector-as-a-windows-service), with nobody signed in.

To remove it, use **Settings > Apps**. That takes the hooks out of the settings of Claude Code and Codex too. What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

### The collector as a Windows service

For a computer that is always on, where nobody may be signed in. Install High Raven with **Collector** ticked first, and leave **Start the collector when I sign in** off. Then open a terminal with **Run as administrator**:

1. With a collector that you use already, stop it from the menu of its icon and move it, so that the computers stay paired:

   ```powershell
   & "$env:LOCALAPPDATA\Programs\HighRaven\highraven-collector.exe" service install --move-data
   ```

   For a new one, leave out `--move-data`. Then pair each computer, this one as well: give `service pair` in the same way, and choose **Connect to a Collector…** there.
2. For the other computers, give the `New-NetFirewallRule` command that it prints.

After an upgrade of High Raven, give `service install` again, which the setup reminds you of. `service status` says whether it runs, and `service uninstall` removes it. Its data stays in `C:\ProgramData\High Raven`. When the administrator is another user, write the whole path of your own folder in place of `$env:LOCALAPPDATA`; a collector can then not be moved. [More about the service](collector.md#the-windows-service).

## macOS

macOS 13 or newer, Apple silicon or Intel.

1. Open `highraven-<version>-macos.pkg`. It asks for an administrator's password, as it installs in `/Applications`.
2. Choose whether this computer has a collector. Keep it on the computer that is always on, which is also the one when there is only one, and tick **Start the collector when I sign in** there. On a laptop it is for the time away from that one, and runs only when you open **High Raven Collector**.
3. High Raven starts. Allow the notifications, and the connections to the local network.

To upgrade, open the new one. It stops what runs, keeps your choices, and starts it again. Leaving the collector out then leaves the one that is there. What starts at sign-in is changed in the menu of each icon.

To remove it, open **Uninstall High Raven** in the folder `/Library/Application Support/High Raven`. In the Finder, **Go > Go to Folder…** takes you there. It takes the hooks out of the settings of Claude Code and Codex, and the apps out of the sign-in entries first. Without that, every session shows an error for the missing program, so do not just drag the apps to the Trash.

What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## Linux and WSL

`highraven-reporter-<version>-linux-x86_64.tar.gz` has the headless Reporter and the hook, with no window, no icon and no collector. It is for a computer where sessions run, and sends them to a collector on another one. In WSL, that can be the collector of its Windows.

It needs 64 bits (x86-64) and glibc 2.34: Ubuntu 22.04, Debian 12, RHEL or AlmaLinux 9, Fedora 35, or newer. Qt itself asks for that. It brings Qt, ICU, GLib and Brotli. What gets security updates comes from the system: OpenSSL 3, Kerberos and D-Bus. Most systems have them. If not, the installation names what is missing and changes nothing, and an administrator can add it:

```sh
sudo apt install libssl3 libgssapi-krb5-2 libdbus-1-3      # Ubuntu, Debian
sudo dnf install openssl-libs krb5-libs dbus-libs          # RHEL, Fedora up to 44
sudo dnf install openssl3-libs krb5-libs dbus-libs         # Fedora 45, whose own OpenSSL is 4
```

1. Unpack it in your home folder, and install it. This needs no administrator.

   ```sh
   tar -xzf highraven-reporter-<version>-linux-x86_64.tar.gz -C ~
   sh ~/highraven-reporter/install.sh
   ```

2. In WSL, give it a name of its own, as it has the host name of its Windows and both would show as one. Do this before it is paired, in `~/.highraven/reporter/config.json`:

   ```sh
   mkdir -p -m 700 ~/.highraven ~/.highraven/reporter
   echo '{"machine": "laptop-wsl"}' > ~/.highraven/reporter/config.json
   ```

   When the file is there already, add `machine` to it.
3. Start it, and pair it. `pair` lists the collectors that it finds. Give the address when the list is empty, as it can be in WSL and on a server: `pair 192.0.2.10`. Open the collector for pairing first, as under [More computers](#more-computers).

   ```sh
   ~/highraven-reporter/highraven-reporter start
   ~/highraven-reporter/highraven-reporter pair
   ```

4. Put the hooks into each config folder of Claude Code: `~/highraven-reporter/highraven-reporter install --dir ~/.claude`. For Codex it is `install --agent codex`, and [a step in Codex itself](#the-hooks).

Leave the folder where it is: the hooks hold its path. After moving it, do step 4 again.

**Nothing starts at sign-in,** in WSL or on a server, and nothing has to: the first hook of a session starts Reporter. `autostart on` is for the version with an icon, and says so here. When the system ends Reporter, as WSL does when it shuts down and some servers do when you sign out, the next hook starts it again. Events that were not sent wait on the disk until then.

To upgrade, do step 1 with the new version. Unpacking changes nothing that is in use. `install.sh` then stops Reporter, replaces it and starts it again, and one that you had stopped stays stopped. Sessions go on, and their events wait until then.

To remove it, run `sh ~/highraven-reporter/uninstall.sh`. It takes the hooks out of the settings of Claude Code and Codex first. What Reporter has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## The hooks

Reporter hears of the sessions once its hooks are in the agent's settings. Each account of Claude Code has a config folder of its own, such as `.claude` in your home folder, and each needs them once.

1. Choose **Coding Agents…** in the menu of Reporter's icon. The window also opens by itself when Reporter starts for the first time, and when the hooks have to be put right, as after moving the apps.
2. Pick an account. With more than one, give each a label, which the dashboards show.
3. Press **Install Hooks**. With **Add the command /highraven-summary** ticked, a session can also send its status when you type that.

Sessions that already run take the hooks at their next start.

On a computer without a display, or in a script, the commands do the same, with `--account` for the label. `skill` in place of `install` adds `/highraven-summary`.

```powershell
& "$env:LOCALAPPDATA\Programs\HighRaven\highraven-reporter.exe" install --dir "$HOME\.claude"
```

```sh
"/Applications/High Raven Reporter.app/Contents/MacOS/highraven-reporter" install --dir ~/.claude
```

**Codex** is in the same window, or `install --agent codex` without `--dir`. It skips new hooks until you trust them once: type `/hooks` in Codex, or open **Settings > Hooks** in its app. `status --agent codex` says whether that is still to do. After an update that changes the hooks, trust them again.

## More computers

High Raven and Reporter find the collector of their own computer by themselves. For one on another computer:

1. There, choose **Pair a Machine…** in the menu of the collector's icon.
2. Here, choose **Connect to a Collector…** in the menu of Reporter's icon, and pick it.
3. Both show a number. Confirm on both sides that it is the same.

## Pull requests and checks

To see them beside the sessions, give the collector a token that can only read:

1. Choose **GitHub and GitLab…** in the menu of the collector's icon, or in the collector's menu in High Raven, and then **Add…**.
2. Choose the service. **Create One in the Browser** opens the page that makes a token, and the dialog says which permissions it needs.
3. Paste the token and save. It counts at once. Leave **Owners** empty for one token for everything, or name the organizations or groups that it is for.

## Making the installers

`task package` makes the one of the system it runs on, in `build/<preset>`: on Windows with [NSIS](https://nsis.sourceforge.io) 3, on macOS with nothing more. On Linux it is the same as `task linux-package`, which needs only Docker and works on every system. A release makes all of them when a tag such as `v1.2.3` is pushed (`.github/workflows/release.yml`), whose number must be the one in `CMakeLists.txt`. There the apps and the macOS installer are signed with a Developer ID and the installer is notarised, with the secrets of the GitHub environment `release`. `MACOS_CERTIFICATE_P12` and `MACOS_CERTIFICATES_P12_B64` there hold the certificates "Developer ID Application" and "Developer ID Installer", both with the password `MACOS_CERTIFICATE_PASSWORD`.

The macOS installer that `task package` makes is not signed. A Mac that downloaded it refuses to open it until it is allowed under **System Settings > Privacy & Security**. What it offers is in `packaging/macos/installer`.

On Windows, `packaging/windows/check-setup.ps1 <setup> <Qt folder>` installs a test copy in a temporary folder, upgrades it in use and removes it. `packaging/windows/check-service.ps1 <folder with the programs>` does the same for the collector's service, and needs an administrator's terminal.

On macOS, `bash packaging/macos/check-package.sh <installer>` looks at what is in the installer and what it offers, and tries its scripts and the uninstaller on stand-ins in a temporary folder. It installs nothing.

`task linux-package` builds, tests and packs the archive for Linux in a container of AlmaLinux 9, into `build/linux-package`. That system has the glibc that the prebuilt Qt asks for, and no newer one. `task check-linux-package` then tries the archive in a fresh container of each supported distribution, with a user who is not root: the hook, a collector over TLS, upgrades in use, and the removal. `packaging/linux/install.sh` says how an upgrade works.
