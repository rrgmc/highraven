# High Raven

A desktop dashboard of every AI coding session running across several computers: which ones are working, which are waiting for me, which are done, and what each is about.

Every machine runs a small resident app, the collector, fed by the hooks of Claude Code, OpenAI Codex and Google Antigravity. One of them, the primary, keeps the sessions of all, and a Qt desktop app shows what it holds, as dashboards made of panels. Other agents (Gemini CLI, Cursor) are planned.

Status: early, with no release yet. It works for Claude Code on Windows and macOS, and is still being tried out; Codex and Antigravity are new, and were tried on Windows only. The packages for Linux are new too, and not yet tried on a real desktop. [docs/install.md](docs/install.md) says how to install it. To work on it, start at [docs/README.md](docs/README.md): the design is in [docs/design.md](docs/design.md), and the order of work in [docs/milestones.md](docs/milestones.md).

## Build

It needs CMake 3.25, a C++20 compiler (Visual Studio 2022, Xcode, or gcc) and [uv](https://docs.astral.sh/uv/), which the setup script uses to download Qt 6.10.3 into `$QT_ROOT`, or else into `.qt/`.

```sh
scripts/setup.sh        # on Windows: powershell -File scripts/setup.ps1
cmake --preset macos    # or windows, linux
cmake --build --preset macos
ctest --preset macos
```

With [go-task](https://taskfile.dev), `task test` does all of it, and `task run` starts a test copy that keeps its files in the build folder. `task linux` builds and tests in a Linux container, and `task linux-package` makes the Linux archives in one.

### The Android app

It is in `mobile/android`, and so far pairs with a collector and shows how many sessions it has, their titles, and its notifications. It needs a JDK, 21 as in CI, with `JAVA_HOME` set to it, and the Android SDK, from Android Studio or its command line tools. `task android` tests, checks and builds it, and finds the SDK where Android Studio puts it. Without go-task, set `ANDROID_HOME`, or `sdk.dir` in `mobile/android/local.properties`, and run this in `mobile/android`:

```sh
./gradlew testDebugUnitTest lintDebug assembleDebug
```

The APK is then `app/build/outputs/apk/debug/app-debug.apk`.

## License

[GPLv3](LICENSE).

## Author

Rangel Reale (realerangel@gmail.com)
