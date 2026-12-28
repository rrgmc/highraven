# High Raven

A dashboard of AI coding sessions across several computers, as native C++20 / Qt 6 apps: a hook, the collector (one app with two parts: the watcher follows this machine's agents, the collector proper stores the board), and the UI. Users see only the name "collector"; never write "Reporter", its old name. M1 to M8 are built.

Read `docs/design.md` first, then the current milestone in `docs/milestones.md`. `docs/README.md` says which document covers what.

This file is for every coding agent. `CLAUDE.md` only imports it, so write new rules here. Keep it below 24,000 bytes: Antigravity cuts off the rest.

## General rules

In Claude Code the `personal-rules` plugin supplies these in full, with skills for C++ and Qt. Other agents follow this short form:

- Make every change in a git worktree of its own, never in the main checkout: `git fetch origin`, then `git worktree add -b <branch> .claude/worktrees/<branch> origin/next`. Other sessions work here at the same time: never touch their worktrees, branches or running builds.
- `CLAUDE.local.md` in the main checkout, when it is there, holds rules for this computer. Read it before you build or test. Git does not track it, so a worktree has no copy.
- Put `highraven-build-queue` in front of heavy commands, unless the user says that a run should not queue, such as one that measures time (below, "Build and test").
- Commit each finished piece, as `type(scope): summary` (Conventional Commits). Stage files by name, never with `git add -A`. Never force-push or rewrite pushed history.
- Open pull requests with `gh pr create --base next`, and merge them with `gh pr merge --merge`, never squashed or rebased. Never push to `master` or `next` directly.
- A change that users notice adds `changelog.d/<branch>.<type>.md`. Never edit `CHANGELOG.md`.
- No tracked file names a local folder, a LAN address, or a person's private details.
- Write US English, in plain and short sentences.
- `/personal-rules:<name>` in this file is a skill of Claude Code. Without it, tell the user when one is due.

## Build and test

Qt 6.10.3 comes from `scripts/setup.ps1` or `setup.sh`, into `$QT_ROOT` or `.qt/`. The version is pinned in both and in `CMakePresets.json`. After changing `QT_ROOT`, configure with `--fresh`.

- `cmake --preset windows && cmake --build --preset windows -j 8 && ctest --preset windows -j 8`. Also `macos`, `linux`, and `<system>-debug` to build and test.
- On a computer whose build queue is on, heavy runs of all worktrees take turns: put `build-queue` in front, such as `build-queue task test`, and start it in the background. `.github/personal-rules.yml` lists the commands, also when they are part of a longer script. Where the queue is off, `build-queue` runs the command at once, so it is always safe to use. Only Claude Code has `build-queue` itself, from its plugin. Other agents use `highraven-build-queue` in its place, a launcher that the user puts on the `PATH`. Where `command -v` finds neither, run one heavy command at a time, and tell the user that it did not queue. The user may exempt a run from the queue, such as one that measures time: then leave it out for that run only. Quick ones, such as `task ios -- core` and `ctest --preset macos -R <test>`, need none.
- Run the tests only through `ctest`: it finds Qt, shows no window, and gives each test a home folder of its own.
- Before calling a change done, run `task test` (the line above) on the system you are on. It is the only test before a promotion: CI costs money, so it runs only on the pull request that promotes `next` to `master`, and on releases. That one tests Linux; Windows, macOS and the iOS app only with the labels `ci:windows`, `ci:macos` and `ci:ios`, or `ci:full` for everything. Say in your pull request which system you tested on, and list in `untested.d/<branch>.md` what you could not test (its README says how): `/personal-rules:promote` recommends its labels from those files. Never start a run by hand unasked. Tag a release as soon as its version change is promoted to `master`, on that merge commit, with no CI run of its own before it: the release workflow tests all three and publishes nothing unless they pass. CI gives a failed test one more try (the `ci` test preset), so look for `***Failed` in the log of a run that passed: that test needs a fix.
- The Linux sanitizers run in CI, only on a pull request into `master` with the label `ci:sanitizers` or `ci:full`. Never add either unasked: when a promotion changes the code where threads and waits live (the group `sanitizers` in `ci.yml`), say so and let the user decide. The thread sanitizer needs a Qt built with it, which `master` keeps in GitHub's cache. A push to `master` that changes how that Qt is made (the `paths` in `sanitizers.yml`) builds it again by itself, in over half an hour and without the tests: the one exception to the rule that no CI runs on a push. GitHub drops it after 7 days without a use: then that job fails and says so, and the user decides on `gh workflow run sanitizers.yml --ref master`, which builds it and runs the sanitizers. Do not run them locally as a routine check.
- Do not run `task linux` as a routine check. It is for finding out why CI fails on Linux, and `task linux -- linux-asan linux-tsan` why a sanitizer failed. Runs of all worktrees take turns, so start it in the background and leave `JOBS` alone. The first thread sanitizer run builds Qt with it, which takes minutes. On a Mac, run `task sanitize` by hand after changing the Mac's own code, unless `CLAUDE.local.md` rules it out; then list it in `untested.d/`.
- Before pushing C++ changes from Windows, run `task clang-check`: it compiles what changed with clang-cl, and finds missing includes and field initializers that MSVC says nothing of and that CI's Linux and macOS jobs refuse. It needs LLVM and Ninja, and does not see code for the other systems.
- Before pushing C++ changes from a Mac, run `task gcc-check`: it reads what changed with GCC, and finds what Apple's clang says nothing of and CI refuses: missing field initializers, `qint64` mixed with the `long` in which Linux counts time, and local names that hide a class member, which only MSVC reports. It needs GCC (`brew install gcc`), and does not see code for the other systems, nor every forgotten include.
- On Windows the Qt headers are precompiled (`cmake/HighRavenPrecompiled.cmake`), so a file that forgets an include still compiles there: CI's Linux job finds it. Files named `*_windows.cpp` do without the precompiled headers, as only Windows compiles them; `-DHIGHRAVEN_PRECOMPILE=OFF` checks an `#ifdef` for Windows in a shared file. `windows-ninja`, the preset of the release, has only Release.
- Work goes into the branch `next`, through pull requests that run no CI: merge yours once your local tests pass. On a computer whose build queue is on, one worktree at a time tests and merges (personal-rules 1.14.0 or newer; an older `build-queue` prints its usage, then merge without it): compile and run the quick tests first, wait for `build-queue --merge-turn` in the background, merge `origin/next` into your branch, run the full tests, merge, and run `build-queue --merge-done`, also when a test fails. `/personal-rules:mmp` does this. A change that no build or test reads needs no turn: `MERGE_TURN=none gh pr merge <n> --merge`. `/personal-rules:promote` brings a batch from `next` to `master`, only when the user asks; CI refuses any other pull request into `master`. The label `hotfix`, which lets an urgent fix through, is the user's: never add it. When you add a folder or a file for one system, update its path rules. The repository variables `LARGE_LINUX_RUNNER`, `LARGE_WINDOWS_RUNNER` and `LARGE_MACOS_RUNNER` give pull requests into `master`, except those from forks, larger, dearer runners when `on`; anything else is the standard runner. Warnings are errors. `task format` runs clang-format.
- `task package` makes the installer. After a change to `cmake/HighRavenPackage*` or `packaging/`, run `packaging/windows/check-setup.ps1` on the Windows one, `packaging/macos/check-package.sh` on the macOS one, and `task linux-package check-linux-package linux-container` for the Linux archives and the container, which works on any system with Docker. After one to the Windows service, ask the user to run `packaging/windows/check-service.ps1`, which needs an administrator. A tag `vX.Y.Z` makes the release (`.github/workflows/release.yml`), on the larger runners unless `RELEASE_LARGE_LINUX_RUNNER`, `RELEASE_LARGE_WINDOWS_RUNNER` or `RELEASE_LARGE_MACOS_RUNNER` is `off`.
- `task android` tests, lints and builds the Android app in `mobile/android` (Kotlin, Compose), which CI builds only when it or `tests/cases` changes. A change in `tests/cases` runs the C++ tests too.
- `task ios`, on a Mac with Xcode 27, tests and builds the iOS app in `mobile/ios` (Swift, SwiftUI), which CI builds on a pull request only with the label `ci:ios`; `tests/cases` and `resources/icons` affect it too. `task ios -- core` runs only the tests of its rules, in seconds.
- `task run -- highraven-collector run` starts a test copy with `--data`.

### Before merging into `next`

No CI runs there, so these are the only tests before the promotion. Run them after merging `origin/next`, one at a time and in the background:

- On Windows `task test` and `task clang-check`; on a Mac `task test` and `task gcc-check`.
- No `task linux` and no sanitizers: the promotion tests Linux, and the sanitizers with their label. List in `untested.d/` what they should look at.
- `task android` when `mobile/android` or `tests/cases` changed, and on a Mac `task ios` when `mobile/ios`, `tests/cases` or `resources/icons` did.
- `actionlint` when a workflow changed.

A change to one system's own code needs that system: `*_mac.*`, `*_posix.*`, `scripts/setup.sh` and `mobile/ios` need the Mac. Without that system, list it in `untested.d/` too. Say in the pull request what was not tested.

## Layout

- `src/<library>` with its tests in `tests/<library>`, each with its own `CMakeLists.txt`; `apps/<program>` holds only a `main`. The functions that make them are in `cmake/HighRavenTargets.cmake`.
- `hook` has no Qt. `protocol`, `platform/core`, `watcher` and `collector` never see Qt Gui; `platform/gui`, `tray` and `ui` do. `tests/links` checks it in the built programs.
- Code for one system is in `<Thing>_windows.cpp`, `_posix.cpp`, `_mac.mm` or `_linux.cpp`, behind one header.
- The UI is in `src/ui`: `layout` (copied from Mirante), `panels` (the interface of every panel, in `PanelType.h`), `dashboard` and `style`. To look at it without showing a window, build the target `highraven_pictures` and run it with a folder. Panel widget tests in `tests/ui` use `InMemoryPanels` / `InMemorySessionPanelFixture` (synchronous in-memory `Board`, zero TLS/SSE); reserve `LivePanels` / `TestServer` for end-to-end integration tests such as `tst_panels` and `tst_settlednotices`.
- The app icons are drawn in `src/platform/gui/AppPicture.cpp`. After changing them, build the target `highraven_icons` and commit what it writes to `resources/`.
- `site/` is the website, one page that `pages.yml` publishes from `master` with the pictures of `docs/images`. It repeats what the README says of systems, agents and first steps: change both.
- `src/headless` is the program `highraven-collector`: its commands, and which of the two parts run (`CollectorParts`). `src/tray` has the icon, menu and settings windows of the app. Only the UI shows notifications: `src/notices` follows the collector's notices, `src/platform/notify` shows them. Every test runs with `HIGHRAVEN_NO_SYSTEM` set: code that changes the system (notifications, logon entries, the registry) must ask `maySetUpSystem()` first.
- Paths, ports, lock and socket names come only from `AppPaths`.
- A test that waits includes `support/Wait.h` in place of `<QTest>`: its `QTRY_*`, `waitUntil`, `waitForSignal`, `waitForWindowExposed`, `waitForWindowActive`, and `onDialogShown` handle each event as it comes, wait at least 30 s whatever limit is written, and end before ctest's limit with what they waited for (`support/TestLimits.h`; not Qt's `qWaitFor`, `QSignalSpy::wait`, `qWaitForWindowExposed`/`Active`, or polling `QTimer`s, whose limits are fixed). Never wait for a fixed time, except to see that nothing happens (`staysFalse`). A test that checks how long the product takes measures it itself and gates timing assertions behind `HIGHRAVEN_CHECK_TIMINGS=1`. Give a class's timers as options, so that a test need not sit through them. Where a limit or a pause of the product matters and all of it runs in the test's own process, let the test move the time (`support/VirtualTime.h`): `VirtualTime::install()` (`highraven_virtual_time`) without windows, or `VirtualTime::installForGui()` (`highraven_gui_virtual_time`) for `offscreen` widget tests, so a slow machine cannot make a limit run out. For that, code that measures time beside a `QTimer` takes `SteadyClock` (`platform/core/SteadyClock.h`) or `WallClock` (`platform/core/WallClock.h`), never `std::chrono::steady_clock` or `std::chrono::system_clock`. A test of the real programs cannot set those: `PACE 10` of `highraven_add_test` makes every pause in the code that is `paced()` ten times shorter, never a limit. Give a slow test its `COST` and `LABELS slow` (tests default to `fast`, run with `task test-fast`), a heavy one `PROCESSORS`, and a long one of many functions `PARTS`. The cache variable `HIGHRAVEN_TEST_TIME_SCALE` multiplies all these limits and ctest's.

## Rules

- The hook (`highraven-hook`) links no Qt, never writes to stdout and always exits 0: its stdout lands in the agent's context.
- The headless programs never link Qt Gui or Widgets, so they run on a server with no display.
- The watcher turns each agent's events into neutral ones. The collector and the UI never name an agent's own events.
- A session is never slowed down or broken by being watched: every wait has a limit, and a failure costs an event, not a turn.
- Prompts, replies, transcripts and tool output never leave the machine. `docs/design.md`, "Security and privacy", lists what may.
- Before writing or changing Qt code (tray, windows, dialogs, layouts, icons, tests, installers), read the [Qt 6 guide](https://github.com/RangelReale/personal-ai-shared/blob/master/app-guides/qt6.md): its lessons were each learned by fixing an app afterwards. `docs/platforms.md`, "From the Qt 6 guide", says which ones shape this design. Add a new lesson to the guide, not here.
- Before writing or changing Swift code, read the [Swift guide](https://github.com/RangelReale/personal-ai-shared/blob/master/app-guides/swift.md). Add a lesson that other Swift apps can use to the guide, not here.
- The source code is under the MIT License. Only `highraven-collector` may link Qt HTTP Server, whose GPLv3 then covers the built program (`docs/design.md`, "The license"). Look at the license of any new library or Qt module before using it.
- Files copied from Mirante start with a comment naming their source.
- Before relying on how Claude Code or a system behaves, look in `docs/claude-code.md` and `docs/platforms.md`. Add what you learn there, with the version it was seen on.
- Tick a milestone in `docs/milestones.md` in the change that finishes it.
