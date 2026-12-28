#!/usr/bin/env python3
"""Starts the probe behind the app in front, opens and uses its list, and prints what happened.

It moves no pointer and types nothing into another app. A few seconds for each kind of window.
"""
import json, os, socket, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, "build/m27-popup.app")
SEND = os.path.join(HERE, "build/send")


def main(kind, hidden):
    path = os.path.join(tempfile.mkdtemp(prefix="m27-", dir="/tmp"), "s")

    def ask(command):
        with socket.socket(socket.AF_UNIX) as s:
            s.settimeout(5)
            s.connect(path)
            s.sendall(command.encode() + b"\n")
            data = b""
            while part := s.recv(65536):
                data += part
        return json.loads(data)

    def show(title, state):
        front = subprocess.run("lsappinfo info -only name $(lsappinfo front)", shell=True,
                               capture_output=True, text=True).stdout.split('"')[1]
        print(f"-- {title}: front {front}, probe active {state['active']}, "
              f"list {state['list']['visible']} key {state['list']['key']} row {state['list']['row']}, "
              f"main visible {state['main']['visible']} on Space {state['main']['onSpace']} key {state['main']['key']}")
        for event in state["events"]:
            print("     ", event)
        return state

    def send(*words):
        out = subprocess.run([SEND, str(pid), *map(str, words)], capture_output=True, text=True, timeout=5)
        if out.stdout:
            print("     ", out.stdout.strip())
        time.sleep(0.5)

    print(f"==== {kind}{', hidden app' if hidden else ''}")
    subprocess.run(["open", "-g", "-n", APP, "--args", "--kind", kind, "--socket", path], check=True)
    for _ in range(50):
        if os.path.exists(path):
            break
        time.sleep(0.1)
    time.sleep(0.7)
    pid = int(subprocess.run(["pgrep", "-n", "-x", "m27-popup"], capture_output=True, text=True).stdout)
    try:
        if hidden:
            ask("accessory")
            time.sleep(0.3)
        # The icon has no place at first.
        for _ in range(30):
            if (state := ask("state"))["icon"][1] < 5:
                break
            time.sleep(0.1)
        show("started", state)
        ask("toggle")
        time.sleep(0.5)
        opened = show("opened", ask("state"))
        print("      window:", json.dumps(opened["list"]), "icon", opened["icon"])
        send("key", 125)  # down
        show("arrow down", ask("state"))
        x, y, w, h = opened["list"]["place"]
        send("click", x + 80, y + 110)
        show("click on a row", ask("state"))
        send("key", 53)  # Esc
        show("Esc", ask("state"))
    finally:
        ask("quit")
        time.sleep(0.5)


for one in sys.argv[1:] or ["qt", "popup", "tool", "tool:hidden"]:
    main(one.split(":")[0], one.endswith(":hidden"))
