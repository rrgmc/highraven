# High Raven

A dashboard of AI coding sessions across several computers, as native C++20 / Qt 6 apps: a hook, Reporter (one per machine), the collector, and the UI. Nothing is built yet.

Read `docs/design.md` first, then the current milestone in `docs/milestones.md`. `docs/README.md` says which document covers what.

The `personal-rules` plugin supplies the general rules (worktrees, commits, merging, C++ and Qt). This file holds only what is specific to this repository.

## Rules

- The hook (`highraven-hook`) links no Qt, never writes to stdout and always exits 0: its stdout lands in the agent's context.
- The headless programs never link Qt Gui or Widgets, so they run on a server with no display.
- Reporter turns each agent's events into neutral ones. The collector and the UI never name an agent's own events.
- A session is never slowed down or broken by being watched: every wait has a limit, and a failure costs an event, not a turn.
- Prompts, replies, transcripts and tool output never leave the machine. `docs/design.md`, "Security and privacy", lists what may.
- Before writing or changing Qt code (tray, windows, dialogs, layouts, icons, tests, installers), read the [Qt 6 guide](https://github.com/RangelReale/personal-ai-shared/blob/master/app-guides/qt6.md): its lessons were each learned by fixing an app afterwards. `docs/platforms.md`, "From the Qt 6 guide", says which ones shape this design. Add a new lesson to the guide, not here.
- Files copied from Mirante start with a comment naming their source.
- Before relying on how Claude Code or a system behaves, look in `docs/claude-code.md` and `docs/platforms.md`. Add what you learn there, with the version it was seen on.
- Tick a milestone in `docs/milestones.md` in the change that finishes it.
