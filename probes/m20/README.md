# M20 probe

A throwaway hook for [the check of M20](../../docs/milestones.md#m20-a-second-status-and-work-after-a-turn) (step 1): what Claude Code says of work that goes on after a turn. Write what it shows in [claude-code.md](../../docs/claude-code.md#work-in-the-background), not here. It is not part of the CMake build.

`m20.py` needs Python 3.8 or later and nothing else. As a hook it reads the hook's JSON, appends one line to `m20-hooks.jsonl` in a scratch folder, writes nothing to stdout and always exits 0. It keeps only the time, `hook_event_name`, `session_id`, `agent_id`, `agent_type`, `source`, the first tag of a prompt (such as `task-notification`) and its length, the last two parts of the folder, the names of the hook's keys, and the `background_tasks` of a `Stop` or `SubagentStop` without `command` and `description`. No prompt, reply, command or output is kept.

## Set it up

Use a Claude config folder of your own choosing, and a scratch folder outside the repository, such as `<your scratch folder>/m20`. Add to that config folder's `settings.json`, beside the hooks that are there:

```json
{
  "hooks": {
    "SessionStart":     [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "UserPromptSubmit": [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "SubagentStart":    [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "SubagentStop":     [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "PostToolUse":      [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "Stop":             [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}],
    "SessionEnd":       [{"hooks": [{"type": "command", "command": "python <repository>/probes/m20/m20.py hook <your scratch folder>/m20"}]}]
  }
}
```

On Windows use forward slashes, or `py -3` in place of `python`. High Raven's own hooks may stay: they do not see each other. Take the probe's hooks out again when the check is done, and delete the scratch folder.

Do each check below twice: in the Desktop app, and in a terminal (`claude`). Then:

```sh
python probes/m20/m20.py show   <your scratch folder>/m20     # one line a hook, with the time since the one before
python probes/m20/m20.py report <your scratch folder>/m20     # per session: subagents, lists of Stop, wake-up prompts
```

`report` compares the IDs of the subagents in each `Stop` with those that run by their own hooks, and says whether they are the same.

## The checks

1. **Two subagents in the background.** Ask for two subagents that run in the background (for example "start two Explore agents in the background, one on each half of the code, and end your turn"). Look at: whether both `SubagentStart` come before the `Stop`; whether the `Stop` lists them with `type` `subagent`, and with which `status`; whether their `id` is the `agent_id` of their hooks (`report` says).
2. **When each ends.** Wait for both. Look at each `SubagentStop`, then at what the session sends when it goes on by itself: how long after, whether it is a `UserPromptSubmit`, the tag its prompt begins with (`prompt tag=` in `show`), and the list in the next `Stop`.
3. **A command and a monitor.** The same for a command run in the background (`sleep 300`, "run it in the background and end your turn"), and for a monitor that ends after the turn.
4. **A subagent with a worktree of its own.** Its hooks' `session_id`, and the folder they come from (`in …` in `show`).
5. **Breaking off.** Press Esc while a subagent runs in the background: whether it goes on, and whether its `SubagentStop` comes.
6. **An hour of real work** by a session that coordinates subagents, with today's collector beside the probe: whether its line ever shows idle or possibly stuck while one of them runs, and why (`report`, beside the collector's feed).

## Where it goes

In [claude-code.md](../../docs/claude-code.md#work-in-the-background), with the versions of Claude Code (`claude --version`) and of the Desktop app (its About window), and the system.

Then, in `src/watcher/ClaudeAdapter.cpp`:

- **`kStopCountsSubagents`** stays `true` if `Stop` lists running subagents with `type` `subagent` (check 1). If it does not, set it to `false`: a count of 0 would end the subagents that the collector knows. If their `id` is their `agent_id`, M20 says to send the IDs in place of the count; that is a change of `running_subagents` and of `SessionTimeline::count()`.
- **`kOwnPromptTags`** holds the tags that begin a prompt of the agent's own (check 2 and 3). It has `<task-notification>` and `<ci-monitor-event>` now, and `kPeerPreamble` with `kPeerTags` tells the messages of other sessions. Add what else is seen; if the session goes on without a `UserPromptSubmit`, nothing needs to change, as its next event makes it `working`.

And tick M20 in [milestones.md](../../docs/milestones.md) when "Done when" holds.
