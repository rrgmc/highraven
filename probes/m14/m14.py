#!/usr/bin/env python3
"""The M14 checks that a script can make. See README.md.

  m14.py fill <folder> --bin <programs>      a scratch collector with 35 days of one computer
  m14.py measure <folder> --bin <programs>   its start time, memory and idle CPU, and the watcher's
  m14.py kill <folder> --bin <programs>      events, then the collector killed: is anything lost?
  m14.py windows <folder> --bin <programs>   Windows: the windows of a collector without a console
  m14.py after <folder>                      after a sign-out: did the collector close its database?

The folder is a scratch one, outside the repository. It keeps the collector's data, m14.json with
its tokens and what was sent, and the launcher's log. Its collector listens on loopback alone,
except where the launcher starts it for the firewall check, so no script here makes the firewall ask.
"""

import argparse
import ctypes
import datetime
import hashlib
import http.client
import json
import os
import pathlib
import random
import re
import shutil
import signal
import sqlite3
import ssl
import statistics
import subprocess
import sys
import time
import uuid

WINDOWS = os.name == "nt"


# --- the collector, asked as every client does it (as probes/v0) ---------------------------------


def der_parts(data):
    at = 0
    while at < len(data):
        start = at
        at += 1
        size = data[at]
        at += 1
        if size & 0x80:
            count = size & 0x7F
            size = int.from_bytes(data[at : at + count], "big")
            at += count
        yield data[start : at + size], data[at : at + size]
        at += size


def fingerprint_of(certificate):
    """SHA-256 of the SubjectPublicKeyInfo, as src/secure/Fingerprint computes it."""
    _, whole = next(der_parts(certificate))
    _, body = next(der_parts(whole))
    return hashlib.sha256([element for element, _ in der_parts(body)][6]).hexdigest()


class Collector:
    def __init__(self, port, fingerprint):
        self.port, self.fingerprint = port, fingerprint

    def ask(self, method, path, body=None, token=None):
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE
        connection = http.client.HTTPSConnection("127.0.0.1", self.port, timeout=120, context=context)
        connection.connect()
        if fingerprint_of(connection.sock.getpeercert(True)) != self.fingerprint:
            raise SystemExit("another program listens on the collector's port")
        headers = {"Highraven-Protocol": "1", "Content-Type": "application/json"}
        if token:
            headers["Authorization"] = "Bearer " + token
        connection.request(method, path, json.dumps(body) if body is not None else None, headers)
        answer = connection.getresponse()
        data = answer.read()
        connection.close()
        return answer.status, data


def program(folder, name):
    file = pathlib.Path(folder) / (name + (".exe" if WINDOWS else ""))
    if not file.exists():
        raise SystemExit(f"{file} is not there: build the target {name}")
    return str(file)


def scratch(folder):
    data = pathlib.Path(folder).resolve()
    if data == pathlib.Path.home() / ".highraven":
        raise SystemExit("this is your own data folder: use a scratch one")
    data.mkdir(parents=True, exist_ok=True)
    return data


def write_config(data):
    folder = data / "collector"
    folder.mkdir(parents=True, exist_ok=True)
    config = folder / "config.json"
    if not config.exists():
        config.write_text(json.dumps({"name": "M14 checks", "listen": "127.0.0.1"}, indent=2))


def start_collector(binaries, data, flags=0):
    """Starts a collector and gives it, with what its pairing.json says and how long it took."""
    pairing = data / "collector" / "pairing.json"
    pairing.unlink(missing_ok=True)
    group = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP | flags} if WINDOWS else {"start_new_session": True}
    began = time.perf_counter()
    process = subprocess.Popen(
        [program(binaries, "highraven-collector"), "--data", str(data), "run"],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **group,
    )
    limit = time.monotonic() + 120
    while True:
        if process.poll() is not None:
            raise SystemExit(f"the collector ended with {process.returncode}")
        try:
            return process, json.loads(pairing.read_text()), time.perf_counter() - began
        except (FileNotFoundError, PermissionError, json.JSONDecodeError):
            pass
        if time.monotonic() > limit:
            stop(process)
            raise SystemExit("the collector did not start in 120 s")
        time.sleep(0.02)


def stop(process):
    """Asks it to stop, and gives how long that took."""
    began = time.perf_counter()
    if process.poll() is None:
        process.send_signal(signal.CTRL_BREAK_EVENT if WINDOWS else signal.SIGTERM)
        try:
            process.wait(30)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
    return time.perf_counter() - began


def tokens_for(data, collector, pairing):
    file = data / "m14.json"
    state = json.loads(file.read_text()) if file.exists() else {}
    if "ui" in state and collector.ask("GET", "/healthz", token=state["ui"])[0] == 200:
        return state
    body = {"step": "local", "version": 1, "name": "M14 checks", "secret": pairing["secret"]}
    status, answer = collector.ask("POST", "/pair", body)
    if status != 200:
        raise SystemExit(f"the local pairing was refused: {status} {answer[:200]}")
    answer = json.loads(answer)
    state.update(ui=answer["ui_token"], reporter=answer["reporter_token"])
    save(data, state)
    return state


def save(data, state):
    file = data / "m14.json"
    file.touch(mode=0o600)
    file.write_text(json.dumps(state, indent=2))


def send(collector, state, events):
    for at in range(0, len(events), 500):
        status, data = collector.ask("POST", "/events", {"events": events[at : at + 500]}, state["reporter"])
        if status != 200 or json.loads(data).get("refused"):
            raise SystemExit(f"POST /events: {status} {data[:300]}")
    state["sent"] = state.get("sent", 0) + len(events)


def count_sessions(collector, state):
    status, data = collector.ask("GET", "/sessions?archived=1", token=state["ui"])
    if status != 200:
        raise SystemExit(f"GET /sessions: {status} {data[:200]}")
    return len(json.loads(data)["sessions"]), len(data)


# --- one computer's days -------------------------------------------------------------------------

PROJECTS = [f"example/project-{n}" for n in range(12)]
TOOLS = ["Bash", "Read", "Edit", "Grep", "Write", "Glob"]


def stamp(moment):
    return moment.isoformat(timespec="milliseconds").replace("+00:00", "Z")


def session_events(start, count, number, rng):
    """About `count` events of one session of this computer, from `start` on."""
    project = rng.choice(PROJECTS)
    base = {
        "v": 1,
        "agent": "claude",
        "agent_version": "2.1.0",
        "native_event": "M14",
        "machine": "laptop",
        "account": "work",
        "session_id": str(uuid.UUID(int=rng.getrandbits(128))),
        "cwd": "/projects/" + project.split("/")[1],
        "project": project,
        "title": f"Session number {number}: change the reading of the files",
        "title_source": "prompt",
    }
    events, moment = [], start

    def add(kind, **fields):
        events.append({**base, "id": str(uuid.UUID(int=rng.getrandbits(128))), "type": kind,
                       "time": stamp(moment), **fields})

    add("session.start", source="startup")
    while len(events) < count - 2:
        moment += datetime.timedelta(seconds=rng.randint(20, 300))
        add("turn.start")
        for _ in range(rng.randint(3, 12)):
            tool = rng.choice(TOOLS)
            moment += datetime.timedelta(seconds=rng.randint(1, 30))
            add("tool.start", tool=tool)
            moment += datetime.timedelta(seconds=rng.randint(1, 60))
            add("tool.end", tool=tool)
        moment += datetime.timedelta(seconds=rng.randint(5, 60))
        add("turn.end", stop_reason="end_turn")
        if rng.random() < 0.3:
            add("summary", summary_source="auto", summary=(
                f"Number {number}: moved the reading of the file into a class of its own, with "
                "tests for the damaged ones. Left: the same for the second format."))
    moment += datetime.timedelta(seconds=rng.randint(60, 600))
    add("session.end", reason="exit")
    return events


def days_of_events(days, per_day, sessions_per_day, now, seed=14):
    """`days` days of one computer, oldest first, the newest ending two hours before `now`."""
    rng = random.Random(seed)
    events, number = [], 0
    for day in range(days - 1, -1, -1):
        morning = now - datetime.timedelta(days=day, hours=12)
        for index in range(sessions_per_day):
            start = morning + datetime.timedelta(minutes=index * 600 / sessions_per_day)
            events += session_events(start, per_day // sessions_per_day, number, rng)
            number += 1
    return events


# --- process numbers -----------------------------------------------------------------------------


if WINDOWS:
    from ctypes import wintypes

    class MemoryCounters(ctypes.Structure):
        _fields_ = [("cb", wintypes.DWORD), ("PageFaultCount", wintypes.DWORD)] + [
            (name, ctypes.c_size_t) for name in (
                "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
                "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage",
                "PagefileUsage", "PeakPagefileUsage", "PrivateUsage")]

    kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
    psapi = ctypes.WinDLL("psapi", use_last_error=True)
    kernel32.OpenProcess.restype = wintypes.HANDLE


def numbers(pid):
    """Memory in MB (now, peak, private) and CPU seconds of a process."""
    if WINDOWS:
        handle = kernel32.OpenProcess(0x1000 | 0x0010, False, pid)  # limited information, read
        try:
            counters = MemoryCounters()
            counters.cb = ctypes.sizeof(counters)
            psapi.GetProcessMemoryInfo(handle, ctypes.byref(counters), counters.cb)
            times = [wintypes.FILETIME() for _ in range(4)]
            kernel32.GetProcessTimes(handle, *[ctypes.byref(t) for t in times])
            cpu = sum((t.dwHighDateTime << 32 | t.dwLowDateTime) / 1e7 for t in times[2:])
        finally:
            kernel32.CloseHandle(handle)
        mb = 1024 * 1024
        return counters.WorkingSetSize / mb, counters.PeakWorkingSetSize / mb, counters.PrivateUsage / mb, cpu
    out = subprocess.run(["ps", "-o", "rss=,time=", "-p", str(pid)], capture_output=True, text=True).stdout.split()
    parts = [float(part) for part in re.split("[:]", out[1])]
    cpu = sum(value * 60 ** index for index, value in enumerate(reversed(parts)))
    return int(out[0]) / 1024, None, None, cpu


# --- the commands --------------------------------------------------------------------------------


def fill(arguments):
    data = scratch(arguments.folder)
    write_config(data)
    process, pairing, _ = start_collector(arguments.bin, data)
    try:
        collector = Collector(pairing["port"], pairing["fingerprint"])
        state = tokens_for(data, collector, pairing)
        if state.get("sent"):
            raise SystemExit(f"this folder has {state['sent']} events already: use a new one")
        now = datetime.datetime.now(datetime.timezone.utc)
        events = days_of_events(arguments.days, arguments.per_day, arguments.sessions, now)
        size = sum(len(json.dumps(event)) for event in events)
        print(f"sending {len(events):,} events of {arguments.days} days, {size / len(events):.0f} bytes each")
        began = time.perf_counter()
        send(collector, state, events)
        state.update(days=arguments.days, per_day=arguments.per_day)
        save(data, state)
        sessions, body = count_sessions(collector, state)
        print(f"sent in {time.perf_counter() - began:.0f} s; GET /sessions: {sessions} sessions, {body:,} bytes")
    finally:
        stop(process)
    database = data / "collector" / "collector.db"
    print(f"collector.db: {database.stat().st_size / 1024 / 1024:.0f} MB")


def measure(arguments):
    data = scratch(arguments.folder)
    write_config(data)
    rows = []
    for _ in range(arguments.runs):
        process, pairing, listening = start_collector(arguments.bin, data)
        try:
            collector = Collector(pairing["port"], pairing["fingerprint"])
            state = tokens_for(data, collector, pairing)
            began = time.perf_counter()
            sessions, body = count_sessions(collector, state)
            first = time.perf_counter() - began
            at_start = numbers(process.pid)
            time.sleep(arguments.idle)
            idle = numbers(process.pid)
        finally:
            stopping = stop(process)
        rows.append((listening, first, at_start, idle, stopping))
        print(f"listening after {listening:.2f} s, GET /sessions {first:.2f} s ({sessions} sessions, "
              f"{body:,} bytes); memory {idle[0]:.0f} MB" + (f", peak {idle[1]:.0f}, private {idle[2]:.0f}" if idle[1] else "")
              + f"; CPU {at_start[3]:.2f} s to start, {idle[3] - at_start[3]:.2f} s in {arguments.idle} s idle; stopped in {stopping:.2f} s")
    print(f"median of {len(rows)}: listening after {statistics.median(r[0] for r in rows):.2f} s, "
          f"memory {statistics.median(r[3][0] for r in rows):.0f} MB, "
          f"stopped in {statistics.median(r[4] for r in rows):.2f} s")
    if arguments.watcher:
        watcher_data = data / "watcher-only"
        watcher_data.mkdir(exist_ok=True)
        group = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if WINDOWS else {"start_new_session": True}
        process = subprocess.Popen([program(arguments.bin, "highraven-collector"), "--data", str(watcher_data), "run", "watching"],
                                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **group)
        try:
            time.sleep(3)
            first = numbers(process.pid)
            time.sleep(arguments.idle)
            idle = numbers(process.pid)
        finally:
            stop(process)
        print(f"the watcher beside it, with no collector: memory {idle[0]:.0f} MB"
              + (f", peak {idle[1]:.0f}, private {idle[2]:.0f}" if idle[1] else "")
              + f"; CPU {idle[3] - first[3]:.2f} s in {arguments.idle} s idle")


def database_state(data):
    """Whether the -wal file is there, the check of a copy, and its number of events."""
    folder = data / "collector"
    wal = folder / "collector.db-wal"
    copy = data / "m14-copy"
    shutil.rmtree(copy, ignore_errors=True)
    copy.mkdir()
    for name in ("collector.db", "collector.db-wal"):
        if (folder / name).exists():
            shutil.copy2(folder / name, copy / name)
    connection = sqlite3.connect(copy / "collector.db")
    check = connection.execute("PRAGMA integrity_check").fetchone()[0]
    events = connection.execute("SELECT count(*) FROM events").fetchone()[0]
    connection.close()
    shutil.rmtree(copy, ignore_errors=True)
    return (wal.stat().st_size if wal.exists() else None), check, events


def kill(arguments):
    data = scratch(arguments.folder)
    write_config(data)
    process, pairing, _ = start_collector(arguments.bin, data)
    collector = Collector(pairing["port"], pairing["fingerprint"])
    state = tokens_for(data, collector, pairing)
    now = datetime.datetime.now(datetime.timezone.utc)
    events = days_of_events(1, arguments.events, 4, now, seed=int(time.time()))
    send(collector, state, events)
    save(data, state)
    process.kill()  # TerminateProcess or SIGKILL: what a sign-out does to a program that is not told
    process.wait()
    wal, check, stored = database_state(data)
    print(f"killed after {len(events)} events were accepted; -wal file: "
          + (f"{wal:,} bytes" if wal is not None else "none") + f"; integrity: {check}")
    print(f"events in the database: {stored:,}, accepted by it in all: {state['sent']:,}")
    process, pairing, listening = start_collector(arguments.bin, data)
    try:
        sessions, _ = count_sessions(Collector(pairing["port"], pairing["fingerprint"]), state)
        print(f"started again in {listening:.2f} s, {sessions} sessions")
    finally:
        stop(process)
    wal, check, stored = database_state(data)
    print("after a stop that was asked for: -wal file " + ("none" if wal is None else f"{wal:,} bytes"))


def windows(arguments):
    if not WINDOWS:
        raise SystemExit("for Windows only")
    data = scratch(arguments.folder)
    write_config(data)
    # As a program without a window starts it: no console of its own.
    process, _, _ = start_collector(arguments.bin, data, subprocess.CREATE_NO_WINDOW)
    try:
        user32 = ctypes.WinDLL("user32", use_last_error=True)
        found = []
        callback = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

        def describe(window, kind):
            owner = wintypes.DWORD()
            user32.GetWindowThreadProcessId(window, ctypes.byref(owner))
            if owner.value == process.pid:
                name = ctypes.create_unicode_buffer(256)
                user32.GetClassNameW(window, name, 256)
                found.append((kind, name.value))

        user32.EnumWindows(callback(lambda window, _: describe(window, "top-level") or True), 0)
        user32.FindWindowExW.restype = wintypes.HWND
        user32.FindWindowExW.argtypes = [wintypes.HWND, wintypes.HWND, wintypes.LPCWSTR, wintypes.LPCWSTR]
        window = None
        while True:
            window = user32.FindWindowExW(wintypes.HWND(-3), window, None, None)  # HWND_MESSAGE
            if not window:
                break
            describe(window, "message-only")
        for kind, name in found:
            print(f"{kind}: {name}")
        print(f"{sum(kind == 'top-level' for kind, _ in found)} top-level windows, which alone get WM_ENDSESSION")
    finally:
        stop(process)


def after(arguments):
    data = scratch(arguments.folder)
    for name in ("m14-launcher.log", "m14-collector.out"):
        file = data / name
        if file.exists():
            print(f"--- the end of {name}")
            print("\n".join(file.read_text(errors="replace").splitlines()[-15:]))
    wal, check, stored = database_state(data)
    print("---")
    print("-wal file: " + ("none: the collector closed its database" if wal is None else
                           f"{wal:,} bytes: the collector did not close its database"))
    print(f"integrity: {check}; events: {stored:,}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)

    def command(name, do, programs=True):
        one = commands.add_parser(name)
        one.add_argument("folder")
        if programs:
            one.add_argument("--bin", required=True, help="where highraven-collector and highraven-collector are")
        one.set_defaults(do=do)
        return one

    one = command("fill", fill)
    one.add_argument("--days", type=int, default=35)
    one.add_argument("--per-day", type=int, default=3000, help="events of a day")
    one.add_argument("--sessions", type=int, default=50, help="sessions of a day")
    one = command("measure", measure)
    one.add_argument("--runs", type=int, default=5)
    one.add_argument("--idle", type=float, default=30, help="seconds to wait before reading the memory")
    one.add_argument("--watcher", action="store_true", help="also the watcher alone, for comparison")
    one = command("kill", kill)
    one.add_argument("--events", type=int, default=2000)
    command("windows", windows)
    command("after", after, programs=False)
    arguments = parser.parse_args()
    arguments.do(arguments)


if __name__ == "__main__":
    main()
