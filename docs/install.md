# Installing High Raven

The installers for Windows and macOS and the archives for Linux are the files of a [release](https://github.com/rrgmc/highraven/releases). The installer for macOS is signed and notarised, the one for Windows is not signed yet. The collector also comes as a [container](#the-collector-in-a-container).

## Windows

Windows 10 (version 1809) or newer, 64 bits.

1. Start `highraven-<version>-windows-x64.exe`. SmartScreen warns about a program that it does not know: choose **More info**, then **Run anyway**.
2. Keep **Collector** ticked on the computer that is always on, which is also the one when there is only one. On a laptop it is for the time away from that one. Tick **Start the collector when I sign in** on the one that is always on; it is off at first, and the collector then runs only when you open it from the Start menu.
3. On the last page, leave **Start High Raven** ticked. When the collector starts for the first time, Windows asks whether other computers may reach it. Allow it on private networks, or only this computer's own sessions will show.

It installs for your user alone, in `%LOCALAPPDATA%\Programs\HighRaven`, and needs no administrator. Start it from Explorer or from a terminal of your own, not from a session of the Claude Desktop app, whose programs [see folders and a registry of their own](platforms.md).

To upgrade, start the setup of the new version. It stops what runs, keeps your choices, and starts it again. Sessions go on, and their events wait until then.

To remove it, use **Settings > Apps**. That takes the hooks out of Claude Code's settings too. What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## macOS

macOS 13 or newer, Apple silicon or Intel.

1. Open `highraven-<version>-macos.pkg`. It asks for an administrator's password, as it installs in `/Applications`.
2. Choose whether this computer has a collector. Keep it on the computer that is always on, which is also the one when there is only one, and tick **Start the collector when I sign in** there. On a laptop it is for the time away from that one, and runs only when you open **High Raven Collector**.
3. High Raven starts. Allow the notifications, and the connections to the local network.

To upgrade, open the new one. It stops what runs, keeps your choices, and starts it again. Leaving the collector out then leaves the one that is there. What starts at sign-in is changed in the menu of each icon.

To remove it, open **Uninstall High Raven** in the folder `/Library/Application Support/High Raven`. In the Finder, **Go > Go to Folder…** takes you there. It takes the hooks out of Claude Code's settings and the apps out of the sign-in entries first. Without that, every session shows an error for the missing program, so do not just drag the apps to the Trash.

What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## Linux

64 bits (x86-64), with glibc 2.34 or newer: Ubuntu 22.04, Debian 12, Fedora 35, RHEL 9 and its relatives, or anything newer. There are three archives, and each is a folder that runs from where you unpack it, with no administrator:

| Archive | For |
|---|---|
| `highraven-<version>-linux-x64.tar.gz` | a computer with a desktop: all the apps |
| `highraven-reporter-<version>-linux-x64.tar.gz` | a server or [WSL](#wsl) where sessions run: Reporter and the hook, without a display |
| `highraven-collector-<version>-linux-x64.tar.gz` | a server that is always on: the collector, without a display |

They bring the Qt that they need. OpenSSL 3, Kerberos and D-Bus come from the system, so that its updates reach them. Nearly every system has them; on a very small one an administrator installs them with `apt install libdbus-1-3 libgssapi-krb5-2 libssl3`.

Unpack them where they can stay, as the hooks and the menu hold the path. These steps use `~/.local/opt`:

```sh
mkdir -p ~/.local/opt
tar -xzf highraven-<version>-linux-x64.tar.gz -C ~/.local/opt
```

### The apps on a desktop

```sh
sh ~/.local/opt/highraven/install-desktop.sh
```

That puts **High Raven**, **High Raven Reporter** and **High Raven Collector** with their icons into your own menu. Start Reporter, and the collector on the computer that is always on, then High Raven. Whether they start when you sign in is in the menu of each icon. GNOME shows such icons only with an extension. Without one, `highraven-reporter autostart on` and `highraven-collector autostart on` do the same, and so does `highraven-reporter pair` for pairing.

A desktop has what they need of the system. When one does not start, this names what is missing on Debian and Ubuntu:

```sh
sudo apt install libdbus-1-3 libegl1 libfontconfig1 libfreetype6 libgl1 libglib2.0-0 \
    libgssapi-krb5-2 libssl3 libwayland-client0 libwayland-cursor0 libx11-xcb1 libxcb-randr0 \
    libxcb-render0 libxcb-shape0 libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 \
    libxkbcommon-x11-0 libxkbcommon0
```

and this on Fedora and RHEL:

```sh
sudo dnf install dbus-libs fontconfig freetype glib2 krb5-libs libglvnd-egl libglvnd-glx \
    libwayland-client libwayland-cursor libX11-xcb libxcb libxkbcommon libxkbcommon-x11 openssl-libs
```

### Reporter without a display

1. Unpack it, and put the [hooks](#the-hooks) into each config folder of Claude Code:

   ```sh
   ~/.local/opt/highraven-reporter/highraven-reporter install --dir ~/.claude
   ```

2. Run `highraven-collector pair` on the collector's computer, or choose **Pair a Machine…** there.
3. Pair with it. Without an address it lists the collectors that it finds on the network:

   ```sh
   ~/.local/opt/highraven-reporter/highraven-reporter start
   ~/.local/opt/highraven-reporter/highraven-reporter pair <address>
   ```

Nothing has to start it later: a hook does when it does not run. `highraven-reporter status` says what it does.

#### WSL

A WSL system counts as a computer of its own, and is paired with the collector on its Windows like any other. It has the host name of that Windows, so give it a name before pairing, in `~/.highraven/reporter/config.json`:

```json
{"machine": "Desk (WSL)"}
```

Then `highraven-reporter stop` and `start`, as it reads the file only when it starts. Broadcasts do not reach Windows from there, so pair at the address that `ip route show default` names, or at `localhost` when WSL is set to mirrored networking. The collector has to be allowed through the firewall of Windows for that.

### The collector on a server

The archive has a unit for systemd, which runs it for your user and needs no administrator. It expects the folder in `~/.local/opt`:

```sh
mkdir -p ~/.config/systemd/user
cp ~/.local/opt/highraven-collector/highraven-collector.service ~/.config/systemd/user/
systemctl --user daemon-reload
systemctl --user enable --now highraven-collector
loginctl enable-linger
```

The last line keeps it running while nobody is signed in, from the start of the computer on. Some systems ask for an administrator there. `highraven-collector status` says whether it runs, and `journalctl --user -u highraven-collector` shows what it said. It listens on TCP port 47611, and answers those who look for it on UDP port 47610: open both in a firewall, to your own network only.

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
- It belongs in your own network or a private one such as Tailscale, never on an open port of the internet.

### Upgrading and removing

Stop it, unpack the new archive over the old one, and start it again. For Reporter:

```sh
~/.local/opt/highraven-reporter/highraven-reporter stop
tar -xzf highraven-reporter-<version>-linux-x64.tar.gz -C ~/.local/opt
~/.local/opt/highraven-reporter/highraven-reporter start
```

Sessions go on, and their events wait until then. For the collector, it is `systemctl --user stop highraven-collector` and `start`. For the desktop apps, stop them with `highraven quit`, `highraven-reporter stop` and `highraven-collector stop`, and run `install-desktop.sh` again.

`tar` puts new files in the place of the old ones instead of writing into them, so one that was unpacked without stopping first goes on as the old version until it is started again.

To remove it, take the hooks out first, or every session shows an error for the missing program. Then delete the folder:

```sh
~/.local/opt/highraven-reporter/highraven-reporter uninstall
~/.local/opt/highraven-reporter/highraven-reporter stop
```

On a desktop also turn off what starts at sign-in, and run `sh install-desktop.sh --remove`. For the collector, `systemctl --user disable --now highraven-collector` and delete the unit. What High Raven has stored stays in `.highraven` in your home folder.

## The hooks

Reporter hears of the sessions once its hooks are in the agent's settings. Each account of Claude Code has a config folder of its own, such as `.claude` in your home folder, and each needs them once.

1. Choose **Claude Code…** in the menu of Reporter's icon. The window also opens by itself when Reporter starts for the first time, and when the hooks have to be put right, as after moving the apps.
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

```sh
~/.local/opt/highraven-reporter/highraven-reporter install --dir ~/.claude    # Linux
```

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

`task package` makes the one of the system it runs on, in `build/<preset>`: on Windows with [NSIS](https://nsis.sourceforge.io) 3, on macOS with nothing more, and on Linux with Docker, as `task package-linux` does on any system. A release makes all of them when a tag such as `v1.2.3` is pushed (`.github/workflows/release.yml`), whose number must be the one in `CMakeLists.txt`. There the apps and the macOS installer are signed with a Developer ID and the installer is notarised, with the secrets of the GitHub environment `release`. `MACOS_CERTIFICATE_P12` and `MACOS_CERTIFICATES_P12_B64` there hold the certificates "Developer ID Application" and "Developer ID Installer", both with the password `MACOS_CERTIFICATE_PASSWORD`.

The macOS installer that `task package` makes is not signed. A Mac that downloaded it refuses to open it until it is allowed under **System Settings > Privacy & Security**. What it offers is in `packaging/macos/installer`.

On Windows, `packaging/windows/check-setup.ps1 <setup> <Qt folder>` installs a test copy in a temporary folder, upgrades it in use and removes it.

On macOS, `bash packaging/macos/check-package.sh <installer>` looks at what is in the installer and what it offers, and tries its scripts and the uninstaller on stand-ins in a temporary folder. It installs nothing.

On any system with Docker, `task package-linux` builds and tests the three Linux archives in a container (`packaging/linux/Dockerfile.build`) and leaves them in `build/linux-archives`. `task container-linux` makes the collector's image from its archive. `task check-linux` then tries the archives in clean containers of several distributions, also while they are upgraded in use, and the image with a Reporter in another container. A release does the same, and pushes the image to `ghcr.io/rrgmc/highraven-collector`, as `latest` too unless it is a prerelease.
