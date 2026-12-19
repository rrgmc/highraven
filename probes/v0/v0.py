#!/usr/bin/env python3
"""The collector's side of the V0 checks. See README.md.

  v0.py run <folder> --bin <folder of the programs>   the scratch collector, 600 sessions, the
                                                      impostor and the setup line, until Ctrl+C
  v0.py notice --server <url> --topic <topic> [--session <id>]
                                                      one ntfy notice with a link to a session

The folder is a scratch one. It keeps the collector's data and v0.json, which holds a token of that
collector, so it stays out of the repository.

With `--with segno` (uv) the setup line is also shown as a QR code.
"""

import argparse
import base64
import datetime
import gzip
import hashlib
import http.client
import json
import os
import pathlib
import re
import shutil
import signal
import socket
import ssl
import subprocess
import sys
import threading
import time
import urllib.parse
import urllib.request
import uuid

IMPOSTOR_PORT = 29999  # test copies of the collector take theirs from 20000 to 29998
WINDOWS = os.name == "nt"

log_file = None
log_lock = threading.Lock()


def log(text):
    line = f"{datetime.datetime.now():%H:%M:%S.%f}"[:-3] + "  " + text
    with log_lock:
        print(line, flush=True)
        if log_file:
            print(line, file=log_file, flush=True)


# --- the key check, as every client of the collector does it -------------------------------------


def der_parts(data):
    """The elements of a DER sequence's contents: (whole element, its contents)."""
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
    fields = [element for element, _ in der_parts(body)]
    # version, serial, algorithm, issuer, validity, subject, key
    return hashlib.sha256(fields[6]).hexdigest()


def fingerprint_in(pem):
    block = re.search("-----BEGIN CERTIFICATE-----(.*?)-----END", pem.read_text(), re.S).group(1)
    return fingerprint_of(base64.b64decode(block))


class Collector:
    """Asks the scratch collector, over loopback and only when it has the expected key."""

    def __init__(self, port, fingerprint):
        self.port, self.fingerprint = port, fingerprint

    def ask(self, method, path, body=None, token=None):
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        context.check_hostname = False
        context.verify_mode = ssl.CERT_NONE
        connection = http.client.HTTPSConnection("127.0.0.1", self.port, timeout=30, context=context)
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


# --- the programs --------------------------------------------------------------------------------


def program(folder, name):
    file = pathlib.Path(folder) / (name + (".exe" if WINDOWS else ""))
    if not file.exists():
        raise SystemExit(f"{file} is not there: build the target {name}")
    return str(file)


def find_qt(binaries):
    """On Windows a program of the build folder finds Qt only on the PATH."""
    cache = pathlib.Path(binaries).resolve().parent.parent / "CMakeCache.txt"
    if WINDOWS and cache.exists():
        found = re.search(r"^Qt6_DIR:\w+=(.+)$", cache.read_text(errors="replace"), re.M)
        if found:
            qt = pathlib.Path(found.group(1)).parents[2] / "bin"
            os.environ["PATH"] = str(qt) + os.pathsep + os.environ["PATH"]


def start_collector(binaries, data):
    """Starts a collector and gives it with what its pairing.json says."""
    pairing = data / "collector" / "pairing.json"
    pairing.unlink(missing_ok=True)
    # A group of its own, so that it can be asked to stop: killed, it would leave a copy of its key
    # in the user's key store.
    flags = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP} if WINDOWS else {"start_new_session": True}
    process = subprocess.Popen(
        [program(binaries, "highraven-collector"), "--data", str(data), "run"], **flags
    )
    limit = time.monotonic() + 30
    while True:
        if process.poll() is not None:
            raise SystemExit(f"the collector ended with {process.returncode}")
        try:
            return process, json.loads(pairing.read_text())
        except (FileNotFoundError, PermissionError, json.JSONDecodeError):
            pass
        if time.monotonic() > limit:
            stop_collector(process)
            raise SystemExit("the collector did not start in 30 s")
        time.sleep(0.1)


def stop_collector(process):
    if process.poll() is None:
        process.send_signal(signal.CTRL_BREAK_EVENT if WINDOWS else signal.SIGTERM)
        try:
            process.wait(15)
        except subprocess.TimeoutExpired:
            process.kill()


def write_config(data, listen):
    folder = data / "collector"
    folder.mkdir(parents=True, exist_ok=True)
    # The sessions must still be in the list after some days of checks.
    rules = {"archive_ended": "90d", "archive_idle": "90d"}
    # A notice as soon as a session waits, so that its delay is the way to the phone alone.
    config = {"name": "V0 checks", "listen": listen, "rules": rules, "notify": {"after": "0"}}
    (folder / "config.json").write_text(json.dumps(config, indent=2))


def count_sessions(collector, token):
    status, data = collector.ask("GET", "/sessions", token=token)
    if status != 200:
        raise SystemExit(f"GET /sessions: {status} {data[:200]}")
    return len(json.loads(data)["sessions"]), data


def seed(binaries, data, collector, tokens, wanted):
    count, _ = count_sessions(collector, tokens["ui"])
    if count == 0:
        # The invented sessions of every state, then as many more as are missing.
        for more in (None, "missing"):
            command = [program(binaries, "highraven_seed"), str(data)]
            if more:
                command.append(str(wanted - count_sessions(collector, tokens["ui"])[0]))
            subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
        give_summaries(collector, tokens)
    count, body = count_sessions(collector, tokens["ui"])
    log(
        f"GET /sessions: {count} sessions, {len(body):,} bytes, "
        f"{len(gzip.compress(body)):,} if it were compressed (gzip)"
    )
    if count < wanted:
        log(f"there are {count} sessions, not {wanted}: use a new folder for the speed check")


def give_summaries(collector, tokens):
    """The seeder's summaries are a few words. Real ones are longer, and the size matters here."""
    sessions = json.loads(collector.ask("GET", "/sessions", token=tokens["ui"])[1])["sessions"]
    events = []
    for number, session in enumerate(sessions):
        text = (
            f"Number {number}: moved the reading of the file into a class of its own, with tests "
            "for the damaged ones. Left: the same for the second format, and a look at how long "
            "the first start takes."
        )
        events.append(event_for(session, "summary", summary=text, summary_source="auto"))
    send(collector, tokens, events)


def event_for(session, kind, **fields):
    agent, _, agent_id = session["id"].partition(":")
    now = datetime.datetime.now(datetime.timezone.utc)
    return {
        "v": 1,
        "id": str(uuid.uuid4()),
        "type": kind,
        "agent": agent,
        "native_event": "V0",
        "machine": session["machine"],
        "account": session.get("account", ""),
        "session_id": agent_id,
        "time": now.isoformat(timespec="milliseconds").replace("+00:00", "Z"),
        **fields,
    }


def send(collector, tokens, events):
    for at in range(0, len(events), 200):
        body = {"events": events[at : at + 200]}
        status, data = collector.ask("POST", "/events", body, tokens["reporter"])
        if status != 200 or json.loads(data).get("refused"):
            raise SystemExit(f"POST /events: {status} {data[:300]}")


def get_tokens(data, collector, pairing):
    """The tokens of v0.json while they work, else new ones through the local pairing."""
    file = data / "v0.json"
    if file.exists():
        tokens = json.loads(file.read_text())
        if collector.ask("GET", "/healthz", token=tokens["ui"])[0] == 200:
            return tokens
    body = {"step": "local", "version": 1, "name": "V0 checks", "secret": pairing["secret"]}
    status, answer = collector.ask("POST", "/pair", body)
    if status != 200:
        raise SystemExit(f"the local pairing was refused: {status} {answer[:200]}")
    answer = json.loads(answer)
    tokens = {"ui": answer["ui_token"], "reporter": answer["reporter_token"]}
    file.touch(mode=0o600)
    file.write_text(json.dumps(tokens))
    return tokens


# --- the impostor --------------------------------------------------------------------------------


class Impostor:
    """Stands where a collector is expected, with another key, and logs what a client tells it.

    It ends TLS itself, so it sees what the client really sent: the number of bytes that came after
    the handshake is the proof that no request was. Its certificate is made by the collector's own
    program, so it differs from the real one in nothing but the key.
    """

    def __init__(self, identity, listen, port, newest):
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.context.load_cert_chain(identity)
        self.context.minimum_version = ssl.TLSVersion.TLSv1_2
        self.context.maximum_version = newest
        self.name = f"impostor :{port}"
        self.socket = socket.create_server(("" if listen == "*" else listen, port))
        threading.Thread(target=self.serve, daemon=True).start()

    def serve(self):
        while True:
            client, address = self.socket.accept()
            threading.Thread(target=self.handle, args=(client, address[0]), daemon=True).start()

    def handle(self, client, address):
        client.settimeout(10)
        say = lambda text: log(f"{self.name}  {address}  {text}")
        tls = None
        try:
            tls = self.context.wrap_socket(client, server_side=True, do_handshake_on_connect=False)
            tls.do_handshake()
        except (ssl.SSLError, OSError) as error:
            reason = getattr(error, "reason", None) or error
            say(f"REFUSED in the handshake, 0 bytes of a request ({reason})")
            (tls or client).close()
            return
        received = b""
        try:
            while b"\r\n\r\n" not in received and len(received) < 65536:
                part = tls.recv(4096)
                if not part:
                    break
                received += part
        except (ssl.SSLError, OSError) as error:
            say(f"after the handshake: {error}")
        if received:
            line = received.split(b"\r\n")[0].decode("latin-1")
            token = " WITH A TOKEN" if b"\nauthorization:" in received.lower() else ""
            say(f"{tls.version()}: GOT {len(received)} bytes: {line}{token}")
            body = b'{"app":"highraven-v0-impostor"}'
            head = f"HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n"
            try:
                tls.sendall(head.encode() + body)
            except OSError:
                pass
        else:
            say(f"{tls.version()}: handshake done, then 0 bytes of a request")
        tls.close()


def impostor_identity(binaries, data):
    """Another collector of the same kind, started once for its key."""
    other = data / "impostor"
    identity = other / "collector" / "identity.pem"
    if not identity.exists():
        write_config(other, "127.0.0.1")
        process, _ = start_collector(binaries, other)
        stop_collector(process)
    return identity


# --- the setup line ------------------------------------------------------------------------------


def tailscale():
    """This computer's address and name in Tailscale, if it runs here."""
    places = [
        shutil.which("tailscale"),
        r"C:\Program Files\Tailscale\tailscale.exe",
        "/Applications/Tailscale.app/Contents/MacOS/Tailscale",
    ]
    for place in filter(None, places):
        if not pathlib.Path(place).exists():
            continue
        try:
            result = subprocess.run([place, "status", "--json"], capture_output=True, timeout=10)
            own = json.loads(result.stdout)["Self"]
            address = next(ip for ip in own["TailscaleIPs"] if "." in ip)
            return [("tailscale", address), ("tailscale-name", own["DNSName"].rstrip("."))]
        except (OSError, subprocess.TimeoutExpired, ValueError, KeyError, TypeError, StopIteration):
            continue
    return []


def local_address():
    """The address of the interface that leads out. Nothing is sent: UDP only picks a route."""
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        try:
            probe.connect(("192.0.2.1", 9))
            return probe.getsockname()[0]
        except OSError:
            return None


def addresses(arguments):
    found = {}
    if address := local_address():
        found["local"] = address
    found["name"] = socket.gethostname().split(".")[0].lower() + ".local"
    found.update(tailscale())
    for given in arguments.address or []:
        label, _, host = given.partition("=")
        if not host:
            raise SystemExit("--address is <label>=<host>, such as local=<address>")
        found[label] = host
    return found


def setup_line(scheme, hosts, pairing, tokens, other):
    values = [("a", f"{label}={host}") for label, host in hosts.items()]
    values += [
        ("p", pairing["port"]),
        ("f", pairing["fingerprint"]),
        ("t", tokens["ui"]),
        ("r", tokens["reporter"]),
        ("ip", IMPOSTOR_PORT),
        ("if", other),
    ]
    return f"{scheme}:setup?" + urllib.parse.urlencode(values, safe="=:")


def show_code(line):
    try:
        import segno
    except ImportError:
        print("(for a QR code, start this with: uv run --with segno …)")
        return
    segno.make(line, error="l").terminal(compact=True)


# --- the commands --------------------------------------------------------------------------------


def change_something(collector, tokens, name, seconds):
    """A session that changes regularly, so that the stream has something to say.

    The "tick" one only works. The "question" one asks something each time, which makes a notice.
    """
    count = 0
    while True:
        time.sleep(seconds)
        count += 1
        session = {"id": f"claude:v0-{name}", "machine": "v0", "account": "v0"}
        fields = {"project": "example/v0", "title": f"V0 {name} {count}", "title_source": "custom"}
        try:
            send(collector, tokens, [event_for(session, "turn.start", **fields)])
            if name == "question":
                time.sleep(0.05)  # events of one millisecond have an order of their own
                needs = {"reason": "question", "message": f"Question {count}, {time.strftime('%H:%M:%S')}?"}
                send(collector, tokens, [event_for(session, "input.required", needs=needs, **fields)])
            log(f"collector  {name} {count} sent")
        except (OSError, SystemExit) as error:
            log(f"collector  {name} {count} failed: {error}")


def run(arguments):
    global log_file
    data = pathlib.Path(arguments.folder).resolve()
    if data == pathlib.Path.home() / ".highraven":
        raise SystemExit("this is your own data folder: use a scratch one")
    write_config(data, arguments.listen)
    log_file = open(data / "v0.log", "a", encoding="utf-8")
    find_qt(arguments.bin)
    identity = impostor_identity(arguments.bin, data)
    process, pairing = start_collector(arguments.bin, data)
    try:
        collector = Collector(pairing["port"], pairing["fingerprint"])
        tokens = get_tokens(data, collector, pairing)
        seed(arguments.bin, data, collector, tokens, arguments.sessions)
        Impostor(identity, arguments.listen, IMPOSTOR_PORT, ssl.TLSVersion.TLSv1_3)
        Impostor(identity, arguments.listen, IMPOSTOR_PORT + 1, ssl.TLSVersion.TLSv1_2)
        hosts = addresses(arguments)
        for label, host in hosts.items():
            log(f"address  {label}: {host}")
        log(f"ports  collector {pairing['port']}, impostor {IMPOSTOR_PORT} and {IMPOSTOR_PORT + 1}")
        line = setup_line(arguments.scheme, hosts, pairing, tokens, fingerprint_in(identity))
        print(f"\nThe setup line, which holds a token of this scratch collector:\n\n{line}\n")
        (data / "setup.txt").write_text(line)
        if not arguments.no_code:
            show_code(line)
        print("Ctrl+C stops everything.\n", flush=True)
        for name, seconds in (("tick", arguments.tick), ("question", arguments.question)):
            if seconds:
                values = (collector, tokens, name, seconds)
                threading.Thread(target=change_something, args=values, daemon=True).start()
        end = time.monotonic() + arguments.minutes * 60 if arguments.minutes else None
        while process.poll() is None and (end is None or time.monotonic() < end):
            time.sleep(0.5)
        if process.poll() is not None:
            log(f"the collector ended with {process.returncode}")
    except KeyboardInterrupt:
        pass
    finally:
        stop_collector(process)


def notice(arguments):
    link = "highraven:session/" + arguments.session
    body = {
        "topic": arguments.topic,
        "title": "V0: a test notice",
        "message": "Tap it: the probe should open and name the session",
        "click": link,
    }
    request = urllib.request.Request(
        arguments.server, json.dumps(body).encode(), {"Content-Type": "application/json"}
    )
    if token := os.environ.get("NTFY_TOKEN"):
        request.add_header("Authorization", "Bearer " + token)
    with urllib.request.urlopen(request, timeout=20) as answer:
        print(answer.status, json.loads(answer.read()).get("id"), link)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    one = commands.add_parser("run")
    one.add_argument("folder")
    one.add_argument("--bin", required=True, help="where highraven-collector and highraven_seed are")
    one.add_argument("--sessions", type=int, default=600)
    one.add_argument("--address", action="append", metavar="LABEL=HOST", help="one more, or another")
    one.add_argument("--listen", default="*", help="127.0.0.1 is enough for an emulator")
    one.add_argument("--scheme", default="highraven", help="of the setup line's link")
    one.add_argument("--tick", type=float, default=60, help="seconds between changes, 0 for none")
    one.add_argument("--question", type=float, default=0, help="seconds between notices, 0 for none")
    one.add_argument("--minutes", type=float, default=0, help="stop after these, 0 for never")
    one.add_argument("--no-code", action="store_true", help="no QR code")
    one.set_defaults(do=run)
    two = commands.add_parser("notice")
    two.add_argument("--server", required=True)
    two.add_argument("--topic", required=True)
    two.add_argument("--session", default="claude:many-5")
    two.set_defaults(do=notice)
    arguments = parser.parse_args()
    arguments.do(arguments)


if __name__ == "__main__":
    main()
