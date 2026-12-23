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

## A cleaner line for a session

A session's [line](design.md#a-sessions-line) holds a lot: the status, the title, the badges, the category, four pills, the numbers, the age, and up to three kinds of lines under them. Each was added for a reason, but together they are much to look through. A calmer look could be one more choice, beside today's.

ClaudeSessionMonitor shows how little can be enough: a dot in the state's colour and the title in bold, the state as a coloured word and the time at the right, and under the title one dim line with the folder and the current step. There are no badges, no pills and no borders, and much space between the sessions.

- **To decide:** what always shows, and what waits for a tooltip, the selected line or the [details window](design.md#session-details). The project, the pull requests and the question are the ones most likely to stay.
- **To decide:** whether it is a look of its own ("Full", "Calm") or a set of the switches that a list has already. The switches alone cannot do it, as they leave out parts but keep the badges and pills of the rest.
- **To keep in mind:** the state must not be told by its colour alone, and the columns at the right make a machine or an account easy to find in a long list.
- **Why it waits:** it is a design of its own, best tried on pictures of real boards first (`highraven_pictures`).

## A preview in the panel's settings

The [form of a panel](design.md#panel-settings) has many choices for how a line looks, in its tab **View**: symbols or labels, the title on a line of its own, summaries, repositories, pull requests, the context size, the times. Their effect shows only after **OK**. A preview in the form could show it at once.

- **What it shows:** two or three lines, drawn by the code of the real list, that change with each switch. Sample sessions show every part, also those that the board has none of at the moment: one that asks something, one at work with a list of tasks, one with a pull request.
- **To decide:** whether it can also show the user's own sessions, and whether the filter and the order count in it. Then it says how many sessions the filter lets in, which helps with the form's other tabs.
- **To decide:** its width. A line looks different in a narrow panel, so the preview should have the width of the panel that is edited, or a switch between narrow and wide.
- **It goes well with** [a cleaner line](#a-cleaner-line-for-a-session): the choice between looks is easier to make with both in sight.
