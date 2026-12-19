# High Raven

A desktop dashboard of every AI coding session running across several computers: which ones are working, which are waiting for me, which are done, and what each is about.

Every machine runs a small resident app, Reporter, fed by Claude Code's hooks. It reports to one or more collectors, and a Qt desktop app shows what they hold, as dashboards made of panels. Other agents (Codex, Gemini CLI, Antigravity, Cursor) are planned.

Status: early. The window has its dashboards, with placeholders for the panels; the other programs start, and do nothing useful yet. Start at [docs/README.md](docs/README.md): the design is in [docs/design.md](docs/design.md), and the order of work in [docs/milestones.md](docs/milestones.md).

## Build

It needs CMake 3.25, a C++20 compiler (Visual Studio 2022, Xcode, or gcc) and [uv](https://docs.astral.sh/uv/), which the setup script uses to download Qt 6.10.3 into `$QT_ROOT`, or else into `.qt/`.

```sh
scripts/setup.sh        # on Windows: powershell -File scripts/setup.ps1
cmake --preset macos    # or windows, linux
cmake --build --preset macos
ctest --preset macos
```

With [go-task](https://taskfile.dev), `task test` does all of it, and `task run` starts a test copy that keeps its files in the build folder. `task linux` builds and tests in a Linux container.

## License

[GPLv3](LICENSE).

## Author

Rangel Reale (realerangel@gmail.com)
