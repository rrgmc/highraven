"""Drives the M0 hook probe. Standard library only.

  python run.py bench  --build <folder with the programs> --dir <scratch state folder>
  python run.py claude --build <...> --dir <...> [--runs 10] [--down] [--start] [--spool-first]

bench   starts the hook many times with inputs of several sizes, the variants taking turns.
claude  runs `claude -p` with only these hooks, and compares the events that arrived with those
        its own stream says happened. --down: no listener runs. --start: the hook may start it.
"""
import argparse, json, os, pathlib, shutil, subprocess, sys, time, urllib.request
from concurrent.futures import ThreadPoolExecutor

WIN = os.name == "nt"
EXE = ".exe" if WIN else ""
FLAGS = {"creationflags": subprocess.CREATE_NO_WINDOW} if WIN else {}
EVENTS = ["SessionStart", "UserPromptSubmit", "PostToolUse", "Stop", "SessionEnd"]


def pct(v, p):
    v = sorted(v)
    return v[min(len(v) - 1, int(len(v) * p / 100))] if v else float("nan")


def line(name, v):
    print(f"  {name:34} n={len(v):4}  p50 {pct(v,50):6.1f}  p90 {pct(v,90):6.1f}  p99 {pct(v,99):6.1f}  max {max(v, default=0):6.1f} ms")


class State:
    def __init__(self, a):
        self.dir = pathlib.Path(a.dir).resolve()
        self.build = pathlib.Path(a.build).resolve()
        shutil.rmtree(self.dir, ignore_errors=True)
        for d in ("spool", "witness"):
            (self.dir / d).mkdir(parents=True)
        self.proc = None
        self.port = a.port

    def exe(self, name):
        return str(self.build / (name + EXE))

    def start(self, *extra):
        (self.dir / "listener").unlink(missing_ok=True)
        self.proc = subprocess.Popen([self.exe("m0-listener"), "--dir", str(self.dir), "--port", str(self.port), *extra], **FLAGS)
        while not (self.dir / "listener").exists():
            if self.proc.poll() is not None:
                sys.exit(f"the listener did not start: is port {self.port} in use?")
            time.sleep(0.02)

    def wait_for(self, n, limit=10):
        """Waits until n different events are in the log, or the limit."""
        end = time.monotonic() + limit
        while len({r["id"] for r in self.log()}) < n and time.monotonic() < end:
            time.sleep(0.05)

    def stop(self):
        """Asks the listener named in our own state folder to stop; True when one answered."""
        try:
            port, token = (self.dir / "listener").read_text().split()
            r = urllib.request.Request(f"http://127.0.0.1:{port}/stop", data=b"", method="POST",
                                       headers={"Authorization": "Bearer " + token})
            try:
                urllib.request.urlopen(r, timeout=3)
            except ConnectionError:
                pass
            return True
        except (OSError, ValueError):
            return False
        finally:
            if self.proc:
                self.proc.wait(5)
                self.proc = None

    def log(self):
        f = self.dir / "log.tsv"
        rows = []
        for l in f.read_text().splitlines() if f.exists() else []:
            at, via, dup, id_, event, label, created, main, read, size = l.split("\t")
            rows.append(dict(at=int(at), via=via, dup=dup == "1", id=id_, event=event, label=label,
                             created=int(created), main=int(main), read=int(read), size=int(size)))
        return rows


def timings(rows, name):
    rows = [r for r in rows if r["via"] == "http" and r["created"]]
    line(name, [(r["at"] - r["created"]) / 1000 for r in rows])
    line("  of it, created to main", [(r["main"] - r["created"]) / 1000 for r in rows])
    line("  main to input read", [(r["read"] - r["main"]) / 1000 for r in rows])
    line("  input read to arrival", [(r["at"] - r["read"]) / 1000 for r in rows])


def bench(a):
    st = State(a)
    sizes = {"1KB": 1000, "20KB": 20000, "150KB": 150000}
    variants = {"console": ["m0-hook"], "console, spool first": ["m0-hook", "--spool-first"]}
    if WIN:
        variants["no console"] = ["m0-hookw"]
        variants["no console, spool first"] = ["m0-hookw", "--spool-first"]

    def call(variant, size, tag):
        exe, *extra = variants[variant]
        body = json.dumps({"session_id": "bench", "prompt": "x" * sizes[size]}).encode()
        t = time.perf_counter()
        r = subprocess.run([st.exe(exe), "--dir", str(st.dir), "--event", "Bench", "--label", f"{tag}|{variant}|{size}", *extra],
                           input=body, stdout=subprocess.PIPE, **FLAGS)
        assert r.returncode == 0 and not r.stdout
        return (time.perf_counter() - t) * 1000

    sent = 0
    st.start()
    for _ in range(a.n):
        for v in variants:
            for s in sizes:
                call(v, s, "one")
                sent += 1
    jobs = [(v, "20KB", "four") for _ in range(a.n) for v in variants]
    with ThreadPoolExecutor(4) as ex:
        list(ex.map(lambda j: call(*j), jobs))
    sent += len(jobs)
    st.wait_for(sent)
    rows = st.log()
    print(f"sent {sent}, arrived {len({r['id'] for r in rows})}, via spool {sum(r['via'] == 'spool' and not r['dup'] for r in rows)}, "
          f"duplicates dropped {sum(r['dup'] for r in rows)}")
    for tag, what in (("one", "one at a time"), ("four", "four at once")):
        print(what)
        for v in variants:
            timings([r for r in rows if r["label"].startswith(f"{tag}|{v}|")], v)
    st.stop()

    print("listener stopped: the hook's whole life, as its caller sees it")
    before = len(list((st.dir / "spool").glob("*.json")))
    for v in variants:
        line(v, [call(v, "20KB", "down") for _ in range(a.n)])
    spooled = len(list((st.dir / "spool").glob("*.json"))) - before
    print(f"  spooled {spooled} of {a.n * len(variants)}")

    st.start("--delay-ms", "400")
    time.sleep(1.5)
    print("listener answers after 400 ms (past the hook's limit)")
    n = 10
    first = len(st.log())
    for _ in range(n):
        call("console", "20KB", "late")
    time.sleep(2.5)
    rows = st.log()[first:]
    print(f"  sent {n}, arrived {len({r['id'] for r in rows if not r['dup']})}, duplicates dropped {sum(r['dup'] for r in rows)}")
    st.stop()


def claude(a):
    st = State(a)
    hook = [st.exe(a.hook), []]
    args = ["--dir", st.dir.as_posix(), "--witness"]
    if a.spool_first:
        args.append("--spool-first")
    if a.start:
        args += ["--start", st.exe("m0-listener")]
    hooks = {e: [{"hooks": [{"type": "command", "command": hook[0], "args": args + ["--event", e], "async": True}]}]
             for e in EVENTS}
    settings = st.dir / "settings.json"
    settings.write_text(json.dumps({"hooks": hooks}))
    st.start()
    if a.down or a.start:
        st.stop()  # leaves its port file behind, as a crash would
    work = st.dir / "work"
    work.mkdir()
    (work / "a.txt").write_text("hello\n")
    expected = dict.fromkeys(EVENTS, 0)
    clean = {k: v for k, v in os.environ.items() if not k.startswith(("CLAUDE_CODE_", "CLAUDECODE", "CLAUDE_PROJECT_DIR", "CLAUDE_ENV_FILE"))}
    for i in range(a.runs):
        tool = i % 2 == 0
        prompt = "Read a.txt and answer with its content only." if tool else "Answer with the word ok only."
        r = subprocess.run([a.claude, "-p", "--model", "haiku", "--settings", str(settings), "--setting-sources", "",
                            "--system-prompt", "Be brief.", "--strict-mcp-config", "--disable-slash-commands",
                            "--tools", "Read" if tool else "", "--no-session-persistence", "--output-format", "stream-json",
                            "--verbose", prompt], cwd=work, env=clean, capture_output=True, text=True, encoding="utf-8",
                           timeout=180, **FLAGS)
        results = 0
        for l in r.stdout.splitlines():
            m = json.loads(l)
            if m.get("type") == "result" and not m.get("is_error"):
                for e in ("SessionStart", "UserPromptSubmit", "Stop", "SessionEnd"):
                    expected[e] += 1
                results += 1
            for b in m.get("message", {}).get("content", []) if m.get("type") == "user" else []:
                if isinstance(b, dict) and b.get("type") == "tool_result" and not b.get("is_error"):
                    expected["PostToolUse"] += 1
        if results != 1:
            print("run", i, "failed:", r.returncode, r.stdout[-300:], r.stderr[-300:])
    total = sum(expected.values())
    if a.down:
        print("spool files with no listener:", len(list((st.dir / "spool").glob("*.json"))),
              "| half written:", len(list((st.dir / "spool").glob("*.tmp"))))
        st.start()
    st.wait_for(total)
    rows = [r for r in st.log() if not r["dup"]]
    started = [p.name.split(".")[0] for p in (st.dir / "witness").iterdir()]
    print(f"{'event':18}{'expected':>9}{'started':>9}{'arrived':>9}{'by http':>9}{'by spool':>9}")
    for e in EVENTS:
        got = [r for r in rows if r["event"] == e]
        print(f"{e:18}{expected[e]:9}{started.count(e):9}{len(got):9}{sum(r['via'] == 'http' for r in got):9}{sum(r['via'] == 'spool' for r in got):9}")
    print("half-written spool files:", len(list((st.dir / "spool").glob("*.tmp"))))
    timings(rows, "created to arrival")
    print("a listener is running at the end:", st.stop())


p = argparse.ArgumentParser()
p.add_argument("what", choices=["bench", "claude"])
p.add_argument("--build", required=True)
p.add_argument("--dir", required=True)
p.add_argument("--port", type=int, default=47632)  # --start always uses the default
p.add_argument("--n", type=int, default=50)
p.add_argument("--runs", type=int, default=10)
p.add_argument("--hook", default="m0-hook")
p.add_argument("--claude", default=shutil.which("claude") or "claude")
p.add_argument("--down", action="store_true")
p.add_argument("--start", action="store_true")
p.add_argument("--spool-first", action="store_true")
a = p.parse_args()
{"bench": bench, "claude": claude}[a.what](a)
