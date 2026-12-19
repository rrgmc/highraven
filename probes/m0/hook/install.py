"""Adds the M0 hook probe to a Claude config folder's settings.json, beside what is there, or removes it.

  python install.py add    --settings <config folder>/settings.json --hook <m0-hook> --listener <m0-listener> --dir <state> --label work
  python install.py remove --settings <config folder>/settings.json

Only entries whose command is the probe's are touched. `add` first writes settings.json.before-m0.
"""
import argparse, json, os, pathlib, shutil

EVENTS = ["SessionStart", "UserPromptSubmit", "PermissionRequest", "Notification", "PostToolUse", "Stop",
          "StopFailure", "SubagentStart", "SubagentStop", "PreCompact", "SessionEnd"]


def without(settings):
    hooks = settings.get("hooks", {})
    for event in list(hooks):
        for group in hooks[event]:
            group["hooks"] = [h for h in group["hooks"]
                              if pathlib.PurePath(h.get("command", "").replace("\\", "/")).stem not in ("m0-hook", "m0-hookw")]
        hooks[event] = [g for g in hooks[event] if g["hooks"]]
        if not hooks[event]:
            del hooks[event]
    if "hooks" in settings and not hooks:
        del settings["hooks"]
    return settings


p = argparse.ArgumentParser()
p.add_argument("what", choices=["add", "remove"])
p.add_argument("--settings", required=True)
p.add_argument("--hook")
p.add_argument("--listener")
p.add_argument("--dir")
p.add_argument("--label", default="")
a = p.parse_args()

path = pathlib.Path(a.settings)
text = path.read_bytes().decode("utf-8")
settings = without(json.loads(text))
if a.what == "add":
    shutil.copy2(path, str(path) + ".before-m0")
    for e in EVENTS:
        args = ["--dir", a.dir, "--event", e, "--label", a.label, "--witness", "--start", a.listener]
        settings.setdefault("hooks", {}).setdefault(e, []).append(
            {"hooks": [{"type": "command", "command": a.hook, "args": args, "async": True}]})
new = json.dumps(settings, indent=2, ensure_ascii=False) + ("\n" if text.endswith("\n") else "")
tmp = path.with_name(path.name + ".m0-tmp")
tmp.write_bytes(new.encode("utf-8"))
os.replace(tmp, path)
print(a.what, "done:", path)
