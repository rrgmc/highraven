# M14 probes

Throwaway programs for [the checks of M14](../../docs/one-app.md#to-check-first). Write what they show in [platforms.md](../../docs/platforms.md#one-app-m14), not here. They are not part of the CMake build.

| | |
|---|---|
| `m14.py` | what a script can check: a scratch collector with 35 days of one computer, its time and memory, a kill, its windows, and its database after a sign-out |
| `launcher/` | an app that starts `highraven-collector` as its child, as the one app will, and logs what happens to both |

Every folder below is a scratch one, outside the repository. Delete it when the checks are done.

## The script

Needs Python 3.8 or later, and the programs of the main build:

```sh
cmake --preset windows && cmake --build --preset windows -j 8          # or macos
python probes/m14/m14.py fill    <folder> --bin build/windows/bin/Release
python probes/m14/m14.py measure <folder> --bin build/windows/bin/Release --watcher
python probes/m14/m14.py kill    <other folder> --bin build/windows/bin/Release
python probes/m14/m14.py windows <other folder> --bin build/windows/bin/Release
```

On macOS the programs are in `build/macos/bin/Release`.

- **`fill`** sends 35 days of one computer: 50 sessions and about 3,400 events a day, more than a busy computer was seen to make, 119,000 events in all. `--per-day` and `--sessions` change it.
- **`measure`** starts that collector 5 times, and gives the time until it listens, the first `GET /sessions`, its memory after 30 s, its CPU at the start and while idle, and the time it takes to stop. `--watcher` measures the watcher alone, for comparison.
- **`kill`** sends events, kills the collector as a sign-out kills a program that is not told, and looks at the database: is the `-wal` file there, is the file whole, are all events in it, does it start again.
- **`windows`**, on Windows: the windows of a collector that was started with no console. Only a top-level window is told of a sign-out.
- **`after`** reads the logs of the launcher and of its collector, and tells whether the collector closed its database.

These collectors listen on loopback alone, so the firewall never asks.

## The launcher

```sh
cd probes/m14/launcher
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<your Qt folder>/6.10.3/<msvc2022_64 or macos>
cmake --build build --config Release
```

On macOS add `-DCOLLECTOR=<repository>/build/macos/bin/Release/highraven-collector`, so that the collector is inside the bundle as it will be in the app, and `-DIDENTITY="Developer ID Application: …"` to sign as the release does. `-DVERSION=2` makes the same app one version later.

```sh
build/Release/m14-launcher --data <folder> --collector <repository>/build/windows/bin/Release/highraven-collector.exe
open build/m14-launcher.app --args --data <folder>          # macOS
```

It starts the collector at once, and has buttons to start and stop it. At the end of the session, or when its window is closed, it asks the collector to stop first; with `--leave` it does not. It logs to `<folder>/m14-launcher.log`, and the collector's output goes to `<folder>/m14-collector.out`.

Every collector started with `--data` listens on 127.0.0.1 only, unless `<folder>/collector/config.json` says `{"listen": "*"}`. For the firewall and local-network checks, write that file first.

The discovery answer of a `--data` collector goes on a port of its own, not the usual one, so an installed app's Connect to a Collector… does not list it. To see it answer, send the text `highraven discover v1` by UDP to that port.

## The checks

The steps of each, and what to look for, are in [platforms.md](../../docs/platforms.md#one-app-m14).
