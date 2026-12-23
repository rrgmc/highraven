# Ideas for later

What could be worth building one day, and is not planned. Each idea says what it is, why it waits, and what to decide or check first. When one is chosen, it becomes a milestone in [milestones.md](milestones.md) and leaves this list.

## Subagents in the details window

The [details window](design.md#session-details) says how many subagents run ("2 subagents"), and not which. A section **Subagents** could list them, each under the one that started it, with its type, its state and how long it has worked. Those that ended could stay for some minutes, greyed.

Seen in [ClaudeSessionMonitor](https://github.com/avatorl/ClaudeSessionMonitor), which lists each one with its task, its type, its current step and its state: running, silent for 15 minutes, failed, stopped or finished.

- **What is there already:** the collector keeps the type, the start and the last event of each subagent that runs. The API gives only their number.
- **A first version** could show the type and the times alone. Then nothing new leaves the machine.
- **To decide:** whether the task may leave the machine too. It is one line that the session wrote for its subagent, such as "Find all product filters", and says far more than the type. The list in [Security and privacy](design.md#security-and-privacy) would change with it.
- **To check:** where the task and the parent come from. Claude Code writes them in `<session id>/subagents/agent-<id>.meta.json` (`description`, `agentType`, `toolUseId`, `spawnDepth`, and `parentAgentId` for some of those that another subagent started, 51 of 4,061 files on one Mac). The file is not documented. Seen with 2.1.355.
- **Why it waits:** it helps only when many subagents run at once.

## A narrow strip that stays on top

A small window over all others, at the top of the screen: a count for each state in its colour, and a button for the session that needs me, which goes to it. A click on the rest opens the main window. It is for a computer with one screen, where a dashboard is not in sight.

Seen in the same program, as its collapsed window.

- **What it could reuse:** the numbers on [the Dock icon](design.md#the-numbers-on-the-dock-icon) count sessions through a filter already, and the strip could have a filter for each of its numbers in the same way.
- **To decide:** whether it hides while another program fills the screen, where it goes with several monitors, and whether it is one more kind of dashboard window or a thing of its own.
- **To check:** a window that stays on top on every Space of macOS, and on every virtual desktop of Windows.
- **Why it waits:** the notifications, the tray icon and the numbers on the Dock icon tell most of it. It would be worth most on Windows, which has no such numbers.
