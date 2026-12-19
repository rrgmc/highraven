# Installing High Raven

The setup for Windows and the disk image for macOS are the files of a [release](https://github.com/rrgmc/highraven/releases). The one for macOS is signed and notarised, the one for Windows is not signed yet. There is no package for Linux yet: [build it](../README.md#build).

## Windows

Windows 10 (version 1809) or newer, 64 bits.

1. Start `highraven-<version>-windows-x64.exe`. SmartScreen warns about a program that it does not know: choose **More info**, then **Run anyway**.
2. Keep **Collector** ticked on the computer that is always on, which is also the one when there is only one. On a laptop it is for the time away from that one. Tick **Start the collector when I sign in** on the one that is always on; it is off at first.
3. On the last page, leave **Start High Raven** ticked. When the collector starts for the first time, Windows asks whether other computers may reach it. Allow it on private networks, or only this computer's own sessions will show.

It installs for your user alone, in `%LOCALAPPDATA%\Programs\HighRaven`, and needs no administrator. Start it from Explorer or from a terminal of your own, not from a session of the Claude Desktop app, whose programs [see folders and a registry of their own](platforms.md).

To upgrade, start the setup of the new version. It stops what runs, keeps your choices, and starts it again. Sessions go on, and their events wait until then.

To remove it, use **Settings > Apps**. That takes the hooks out of Claude Code's settings too. What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

## macOS

macOS 13 or newer, Apple silicon or Intel.

1. Open `highraven-<version>-macos.dmg` and drag the three apps onto **Applications**: High Raven (the dashboards), High Raven Reporter and High Raven Collector. Keep them in one folder, where they look for each other. The collector can be left out on a computer that does not need one.
2. Open High Raven Reporter, High Raven Collector if this computer is to have one, then High Raven. Allow the notifications, and the connections to the local network.
3. To have Reporter always there, choose **Start when I sign in** in the menu of its icon. Do the same for the collector on the computer that is always on.

To upgrade, quit the three apps from their menus, drag the new ones over them, choose **Replace**, and open them again.

To remove it, first take the hooks out, or every session shows an error for the missing program: with **Claude Code…** in the menu of Reporter's icon, or with the command below. Then turn **Start when I sign in** off in both menus, quit the apps, and delete them.

```sh
"/Applications/High Raven Reporter.app/Contents/MacOS/highraven-reporter" uninstall
```

What High Raven has stored stays in `.highraven` in your home folder: delete that folder for a clean end.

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

## More computers

High Raven and Reporter find the collector of their own computer by themselves. For one on another computer:

1. There, choose **Pair a Machine…** in the menu of the collector's icon.
2. Here, choose **Connect to a Collector…** in the menu of Reporter's icon, and pick it.
3. Both show a number. Confirm on both sides that it is the same.

## Making the installers

`task package` makes the one of the system it runs on, in `build/<preset>`: on Windows with [NSIS](https://nsis.sourceforge.io) 3, on macOS with nothing more. A release makes both when a tag such as `v1.2.3` is pushed (`.github/workflows/release.yml`), whose number must be the one in `CMakeLists.txt`. There the disk image is signed with a Developer ID and notarised, with the secrets of the GitHub environment `release`.

A disk image made with `task package` is signed for the Mac that made it only. On another one, allow it in Terminal after copying: `xattr -dr com.apple.quarantine "/Applications/High Raven"*.app`.

On Windows, `packaging/windows/check-setup.ps1 <setup> <Qt folder>` installs a test copy in a temporary folder, upgrades it in use and removes it.
