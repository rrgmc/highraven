# M0 probes

Throwaway programs for the [M0 checks](../../docs/milestones.md#m0-checks). Write what they show in the documents, not here.

Run them from a terminal of your own, not from a session of the Claude Desktop app: on Windows the app gives its programs a private registry and `%LOCALAPPDATA%`.

## Hook, on macOS

Needs CMake, the Xcode command line tools, Python 3 and a signed-in `claude`. The runs use a few small Haiku calls.

```sh
cd probes/m0/hook
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build
python3 run.py bench  --build build --dir /tmp/m0-bench
python3 run.py claude --build build --dir /tmp/m0-claude --runs 20
python3 run.py claude --build build --dir /tmp/m0-down   --runs 20 --down
python3 run.py claude --build build --dir /tmp/m0-start  --runs 20 --start
```

In each `claude` run, `arrived` must equal `expected` for every event.

`install.py` adds the hook to a config folder's settings for a day of normal work, and removes it. `report.py` reads what it logged.

## Tray and notifications, on macOS and Linux

Needs Qt, and on Linux also the OpenGL, xkbcommon and D-Bus development packages. Use 6.10.3, like the other apps. On macOS the icon is a native status item, as in those apps, because `QSystemTrayIcon` aborts when clicked on macOS 27 before Qt 6.12.

```sh
uvx --from aqtinstall aqt install-qt mac desktop 6.10.3 clang_64 -O <your Qt folder> --archives qtbase
```

```sh
cd probes/m0/tray
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<your Qt folder>/6.10.3/macos   # macOS: -DIDENTITY="Developer ID Application: …"
cmake --build build
```

Start `build/m0-tray` (macOS: `open build/m0-tray.app`) and look:

1. Is the icon there, and does its menu open? On GNOME, with and without the AppIndicator extension.
2. "Show three notifications", then click the **middle** one. The window must come to the front and name the session of that notification.
3. The same from the notification center, with the window closed.
4. macOS only: quit it, then run `build/m0-tray.app/Contents/MacOS/m0-tray --headless` in one terminal and the same program with `--send 3` in another. Does anything show, and what does the log say after a click?

Everything is logged to `~/.highraven-m0/tray.log`.

## Live stream, anywhere with Docker

```sh
cd probes/m0/stream
docker build -t highraven-m0-stream .
bash check.sh short
bash check.sh long 4     # hours
```
