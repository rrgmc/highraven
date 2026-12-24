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

## Set aside a session that needs me

A command that takes a session out of what [depends on me](milestones.md#depends-on-me-or-not), for a question that I have read and will answer later. The session stays in its list, marked as set aside, but no longer counts in the tray, on the Dock icon and for [the key to the next session](design.md#the-next-session-that-needs-you). When it asks something new, it counts again.

It also leaves a panel that lists only what needs input. Nothing goes to the agent: the question stays open in the session, with its buttons, however long that takes.

Seen in [Coral](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/using-the-dashboard.md), which removes a request from its list "Needs you" and sends nothing to the agent.

- **What is there already:** the archive also takes a session out of the counts, and [its next event brings it back](collector.md#clocks). But it hides the session, which is wrong for one that I still have to answer.
- **Closing its notification does not do it:** that [handles the notice](collector.md#handled-on-one-device) alone, and the session still needs me.
- **To decide:** whether it can also end at a time, such as in an hour or tomorrow morning. [M11](milestones.md#m11-custom-notifications) has a button to snooze a notification, and the two should be one thing.
- **To decide:** whether a phone may do it. A viewer's token changes [three things](protocol.md#a-viewers-token) today.
- **To keep in mind:** it belongs to the wait and not to the session, so the collector keeps it with the event that began the wait. Then every computer shows the same.

## A notice when a limit is over

A session that stopped at a usage limit says when it can go on: "5-hour limit, resets at 07:00". Nothing tells me when that time has come. One notice for the account could say it, with the sessions that wait for it: "The 5-hour limit is over. 3 sessions can go on."

Coral goes further and can resume such agents by itself. High Raven only watches, so it would only tell.

- **What is there already:** [why a turn failed](protocol.md#why-a-turn-failed), with the time when the limit is over. Nothing new leaves the machine.
- **To decide:** whether it is on at first, and whether it stays silent when I have already gone on with all of them.
- **To keep in mind:** the time is not always known. Codex's failed request has none, so there it needs the limits of [M13](milestones.md#m13-account-usage).
- **It goes well with** M13, which could also count how often each account reached a limit, for each day. Coral shows such a count.

## Seen and unseen

A session counts as unseen from the moment it starts to need me, finishes its turn or fails, until I open it, click its notice or prompt it. A mark on its line shows it. The collector already knows which [notices were handled](collector.md#handled-on-one-device), on any device. So I can tell what is new since I last looked, which matters more as the board fills up.

Coral has a dot on each finished run of its automations that was not opened yet. Opening the run on one device clears the dot on all of them.

- **To decide:** what counts as opening it: the details window, the session's own app, or also selecting its line.
- **To keep in mind:** the collector has to keep it, so that what I saw on one computer is seen on all.
- **To keep in mind:** it says what is new, and never whose move it is. The status and the counts do not change with it.

## Where merged work is now

A session whose pull requests are all merged reads "Merged", and that is the last that its line says. In a repository where work goes through an integration branch, it may still wait for its promotion and its release. The pull request could say how far it came: merged into `next`, on `master`, or in `v1.3.1`.

Seen in [Coral's Merges view](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/merges-view.md), which shows each change as waiting, landed or released, with the tag that holds it. When it cannot tell, it says "unknown" and why.

- **A first version** could show it in the details window and in the tooltip of the pull request's chip alone.
- **To decide:** whether a session can be found by it, such as all that is merged and not released.
- **To check:** what it costs to ask GitHub and GitLab whether a branch or a tag holds a commit, and how to find a pull request that was squashed or rebased.
- **To keep in mind:** the poller stops an hour after a session ends, and a release can come weeks later. It would need a slow round of its own, for each repository and not for each session.

## A note on a session, and finding old ones

A short text of my own on a session, such as "waits for the answer of the design team", shown on its line and in its details. The [search](design.md#searching) would find it too.

Coral has [notes, tags and a search](https://github.com/subgentic/coral/blob/main/coral-go/agent_docs/session-history.md) over all past sessions.

- **What is there already:** the search finds an archived session by its title or its newest summary, but only in a list that shows archived sessions.
- **To decide:** whether the search should offer the archived ones by itself when nothing else fits, and whether it should also look in older summaries.
- **To decide:** whether a note is a [mark](protocol.md#marks), which a secondary trades with its primary, as the archive and the category are.
- **To keep in mind:** the collector can search only what it has. Prompts, replies and transcripts stay on their machine, so Coral's search in the text of the conversations is not possible here.
