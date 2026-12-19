#!/usr/bin/env python3
"""Whether Claude Code's hooks get the Remote Control ID of their session. See README.md, check 6.

  remote.py setup <scratch project> <log>   adds the hook to that project's own .claude/settings.json
  remote.py hook <log>                      what Claude Code calls

The log says whether the variable is there and what it looks like, never the ID itself. The hook writes
nothing to stdout and always ends with 0.
"""

import datetime
import hashlib
import json
import os
import pathlib
import re
import sys

VARIABLE = "CLAUDE_CODE_BRIDGE_SESSION_ID"
EVENTS = [
    "SessionStart", "UserPromptSubmit", "PermissionRequest", "Notification", "PostToolUse", "Stop",
    "SubagentStart", "SubagentStop", "SessionEnd",
]


def form(value):
    """ "session_01AbC…" becomes "session_ + 24 letters and digits"."""
    if value is None:
        return "NOT THERE"
    if not value:
        return "there, but empty"
    found = re.fullmatch(r"([a-z]+_)?([A-Za-z0-9]+)", value)
    if not found:
        return f"there, {len(value)} characters of another form"
    return f"there: {found[1] or ''} + {len(found[2])} letters and digits"


def hook(log):
    data = json.loads(sys.stdin.buffer.read() or b"{}")
    # Enough to tell the sessions of the log apart.
    session = hashlib.sha256(str(data.get("session_id")).encode()).hexdigest()[:4]
    place = os.environ.get("CLAUDE_CODE_ENTRYPOINT", "?")
    others = sorted(name for name in os.environ if re.search("REMOTE|BRIDGE", name) and name != VARIABLE)
    line = (
        f"{datetime.datetime.now():%H:%M:%S}  {place}  session {session}  {data.get('hook_event_name')}: "
        f"{form(os.environ.get(VARIABLE))}" + (f"  (also: {', '.join(others)})" if others else "")
    )
    with open(log, "a", encoding="utf-8") as file:
        file.write(line + "\n")


def setup(project, log):
    folder = pathlib.Path(project).resolve()
    if folder == pathlib.Path.home() or folder.name == ".claude":
        raise SystemExit("this is not a scratch project")
    settings = folder / ".claude" / "settings.json"
    if settings.exists():
        raise SystemExit(f"{settings} is there already: use a new folder")
    settings.parent.mkdir(parents=True, exist_ok=True)
    entry = {
        "type": "command",
        "command": pathlib.Path(sys.executable).as_posix(),
        "args": [pathlib.Path(__file__).resolve().as_posix(), "hook", pathlib.Path(log).resolve().as_posix()],
        "timeout": 10,
    }
    hooks = {event: [{"hooks": [entry]}] for event in EVENTS}
    settings.write_text(json.dumps({"hooks": hooks}, indent=2), encoding="utf-8")
    print(f"{settings} is ready. Start the sessions in {folder}")


if sys.argv[1:2] == ["hook"] and len(sys.argv) == 3:
    try:
        hook(sys.argv[2])
    except Exception:  # a session is never disturbed
        pass
elif sys.argv[1:2] == ["setup"] and len(sys.argv) == 4:
    setup(sys.argv[2], sys.argv[3])
else:
    raise SystemExit(__doc__)
