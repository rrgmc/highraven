#!/usr/bin/env python3
"""The M20 check on real sessions: what Claude Code says of work after a turn. See README.md.

  m20.py hook <folder>     a hook: reads the hook's JSON on stdin, and logs a little of it
  m20.py show <folder>     the log, one line a hook, with the time since the one before
  m20.py report <folder>   per session: subagents, the lists of `Stop`, and the prompts that wake it

The folder is a scratch one, outside the repository. As a hook it writes nothing to stdout, never
fails, and keeps only what M20 asks for: the time, hook_event_name, session_id, agent_id,
agent_type, source, the first tag of a prompt, the last two parts of the folder, and the
`background_tasks` of a `Stop` or `SubagentStop` without `command` and `description`. No prompt,
reply, command or output is kept.
"""

import datetime
import json
import os
import pathlib
import re
import sys

LOG = "m20-hooks.jsonl"
# Of a task in `background_tasks`: all but what it runs and what it says it does.
TASK_FIELDS = ("id", "type", "status", "agent_type", "server", "tool", "name")
FIRST_TAG = re.compile(r"\s*<([A-Za-z][\w-]*)[\s>]")


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="milliseconds")


def folder_end(path):
    parts = pathlib.PurePath(path).parts if path else ()
    return "/".join(parts[-2:])


def kept(event):
    line = {"time": now()}
    for key in ("hook_event_name", "session_id", "agent_id", "agent_type", "source"):
        if key in event:
            line[key] = event[key]
    prompt = event.get("prompt")
    if isinstance(prompt, str):
        tag = FIRST_TAG.match(prompt)
        line["prompt_tag"] = tag.group(1) if tag else None
        line["prompt_length"] = len(prompt)
    if "cwd" in event:
        line["folder"] = folder_end(event["cwd"])
    if "background_tasks" in event:
        tasks = event["background_tasks"]
        line["background_tasks"] = (
            [{k: t[k] for k in TASK_FIELDS if isinstance(t, dict) and k in t} for t in tasks]
            if isinstance(tasks, list)
            else repr(type(tasks).__name__)
        )
    # Which other keys there are, without their values: a new field shows here.
    line["keys"] = sorted(event.keys())
    return line


def hook(folder):
    # Never a word on stdout, never an exit code that is not 0: it lands in the agent's context.
    try:
        event = json.loads(sys.stdin.buffer.read().decode("utf-8", "replace") or "{}")
        target = pathlib.Path(folder)
        target.mkdir(parents=True, exist_ok=True)
        with open(target / LOG, "a", encoding="utf-8") as out:
            out.write(json.dumps(kept(event)) + "\n")
    except Exception as error:  # noqa: BLE001 - a hook never breaks a session
        try:
            with open(pathlib.Path(folder) / "m20-errors.txt", "a", encoding="utf-8") as out:
                out.write(f"{now()} {error!r}\n")
        except Exception:  # noqa: BLE001
            pass
    return 0


def lines(folder):
    path = pathlib.Path(folder) / LOG
    if not path.exists():
        sys.exit(f"nothing logged in {path}")
    with open(path, encoding="utf-8") as log:
        for text in log:
            if text.strip():
                yield json.loads(text)


def when(line):
    return datetime.datetime.fromisoformat(line["time"])


def tasks_text(tasks):
    if not isinstance(tasks, list):
        return f"background_tasks: {tasks}"
    if not tasks:
        return "background_tasks: []"
    return "background_tasks: " + ", ".join(
        f"{t.get('type')}:{t.get('status')}:{t.get('id')}" for t in tasks
    )


def show(folder):
    before = None
    for line in lines(folder):
        gap = f"+{(when(line) - before).total_seconds():7.1f}s" if before else " " * 9
        before = when(line)
        parts = [line["time"][11:23], gap, line.get("hook_event_name", "?"),
                 line.get("session_id", "?")[:8]]
        if line.get("agent_id"):
            parts.append(f"agent={line['agent_id']} ({line.get('agent_type', '')})")
        if line.get("source"):
            parts.append(f"source={line['source']}")
        if "prompt_tag" in line:
            parts.append(f"prompt tag={line['prompt_tag']} length={line['prompt_length']}")
        if line.get("folder"):
            parts.append(f"in {line['folder']}")
        if "background_tasks" in line:
            parts.append(tasks_text(line["background_tasks"]))
        print("  ".join(parts))
    return 0


def report(folder):
    sessions = {}
    for line in lines(folder):
        sessions.setdefault(line.get("session_id", "?"), []).append(line)
    for session, its in sessions.items():
        print(f"session {session}: {len(its)} hooks, {its[0]['time']} to {its[-1]['time']}")
        started = {l["agent_id"]: when(l) for l in its
                   if l.get("hook_event_name") == "SubagentStart" and l.get("agent_id")}
        stopped = {l["agent_id"]: when(l) for l in its
                   if l.get("hook_event_name") == "SubagentStop" and l.get("agent_id")}
        for agent, start in started.items():
            end = stopped.get(agent)
            ran = f"{(end - start).total_seconds():.0f} s" if end else "no SubagentStop"
            print(f"  subagent {agent}: {ran}")
        for agent in stopped.keys() - started.keys():
            print(f"  subagent {agent}: a SubagentStop without its start")
        for line in its:
            name = line.get("hook_event_name")
            if name == "Stop":
                tasks = line.get("background_tasks", "no key")
                ids = {t.get("id") for t in tasks if t.get("type") == "subagent"} \
                    if isinstance(tasks, list) else set()
                known = {a for a, s in started.items() if s <= when(line)
                         and (a not in stopped or stopped[a] > when(line))}
                same = "the same as" if ids == known else "NOT the same as"
                print(f"  {line['time'][11:19]} Stop  {tasks_text(tasks) if tasks != 'no key' else 'no background_tasks'}"
                      f"  (subagent ids {sorted(ids)} are {same} those running by their hooks"
                      f" {sorted(known)})")
            elif name == "UserPromptSubmit" and line.get("prompt_tag"):
                print(f"  {line['time'][11:19]} a prompt that begins with <{line['prompt_tag']}>")
            elif name == "SessionStart":
                print(f"  {line['time'][11:19]} SessionStart source={line.get('source')}")
        folders = sorted({l.get("folder") for l in its if l.get("folder")})
        if len(folders) > 1:
            print(f"  its hooks came from {len(folders)} folders: {folders}")
    return 0


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in ("hook", "show", "report"):
        if len(sys.argv) >= 2 and sys.argv[1] == "hook":
            return 0  # a hook that is set up wrong still breaks nothing
        print(__doc__, file=sys.stderr)
        return 2
    command, folder = sys.argv[1], sys.argv[2]
    return {"hook": hook, "show": show, "report": report}[command](folder)


if __name__ == "__main__":
    sys.exit(main())
