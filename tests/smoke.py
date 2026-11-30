"""Starts the real server and talks to it over TCP. Run with: make test"""
import os
import select
import signal
import socket
import subprocess
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


PORT = free_port()
FAST_PORT = free_port()     # a server with short time limits


class Peer:
    def __init__(self, first, port=PORT):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=3)
        self.f = self.s.makefile("rb")
        self.send(first)

    def send(self, text):
        self.s.sendall(text.encode())

    def line(self):
        return self.f.readline().decode().rstrip("\n")

    def expect(self, want):
        got = self.line()
        assert got.startswith(want), f"wanted {want!r}, got {got!r}"

    def close(self):
        self.f.close()
        self.s.close()


def refused(message, code):
    p = Peer(message)
    p.expect(f"ERROR {code}")
    assert p.line() == "", "server should close after ERROR"
    p.close()


def check_sentences():
    with open(os.path.join(ROOT, "data", "sentences.txt"), "rb") as f:
        lines = f.read().split(b"\n")
    assert lines.pop() == b"", "sentences.txt must end with a newline"
    assert len(lines) >= 10
    for s in lines:
        assert 40 <= len(s) <= 200 and all(32 <= b <= 126 for b in s), s


def check_server():
    ana = Peer("JOIN 1 ana\n")
    ana.expect("WELCOME 0 ")
    ana.expect("PLAYER 0 0 ana")
    ana.send("PI")                      # one message split over two packets
    time.sleep(0.05)
    ana.send("NG\nPING\n")              # and two messages in one
    ana.expect("PONG")
    ana.expect("PONG")

    ben = Peer("JOIN 1 ben\n")
    ben.expect("WELCOME 1 ")
    assert {ben.line(), ben.line()} == {"PLAYER 0 0 ana", "PLAYER 1 0 ben"}
    ana.expect("PLAYER 1 0 ben")

    ben.send("READY\nREADY\nPING\n")  # the second READY announces nothing
    for p in (ana, ben):
        p.expect("PLAYER 1 1 ben")
    ben.expect("PONG")
    cat = Peer("JOIN 1 cat\n")         # a late joiner sees who is ready
    cat.expect("WELCOME 2 ")
    assert {cat.line(), cat.line(), cat.line()} == {
        "PLAYER 0 0 ana", "PLAYER 1 1 ben", "PLAYER 2 0 cat"}
    cat.close()
    ana.expect("PLAYER 2 0 cat")
    ana.expect("LEFT 2")

    refused("JOIN 1 ana\n", "NAME_TAKEN")
    refused("JOIN 1 bad name\n", "BAD_NAME")
    refused("JOIN 9 cy\n", "VERSION")
    refused("PING\n", "JOIN_FIRST")
    refused("x" * 512, "BAD_MESSAGE")

    ben.close()
    ana.expect("LEFT 1")

    others = [Peer(f"JOIN 1 p{i}\n") for i in range(7)]
    for p in others:
        p.expect("WELCOME ")
    refused("JOIN 1 ninth\n", "FULL")
    for p in others + [ana]:
        p.close()


class Client:
    def __init__(self, program, name, port):
        self.p = subprocess.Popen(
            [os.path.join(ROOT, "build", program), name, "127.0.0.1", str(port)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)

    def expect(self, want):
        assert select.select([self.p.stdout], [], [], 3)[0], f"no output, wanted {want!r}"
        got = self.p.stdout.readline().decode().rstrip("\n")
        assert got.startswith(want), f"wanted {want!r}, got {got!r}"


def check_client():
    zed = Client("client", "zed", PORT)
    zed.expect("WELCOME 0 ")
    zed.expect("zed joined")
    yan = Peer("JOIN 1 yan\n")
    yan.expect("WELCOME 1 ")
    zed.expect("yan joined")
    zed.p.stdin.write(b"PING\nREADY\n")  # PONG is not shown
    zed.expect("zed is ready")
    yan.close()
    zed.expect("yan left")
    zed.p.stdin.close()
    assert zed.p.wait(3) == 0


def check_timeouts(server):
    lurker = Peer("", FAST_PORT)        # never joins
    start = time.monotonic()
    assert lurker.line() == ""
    assert time.monotonic() - start > 0.3, "dropped too early"
    lurker.close()

    idle = Client("client_fast", "idle", FAST_PORT)     # sends PING by itself
    idle.expect("WELCOME 0 ")
    idle.expect("idle joined")
    quiet = Peer("JOIN 1 quiet\n", FAST_PORT)           # joins, then says nothing
    idle.expect("quiet joined")
    idle.expect("quiet left")
    quiet.close()
    time.sleep(1.5)                     # longer than the limit
    assert idle.p.poll() is None, "idle client was dropped"

    server.send_signal(signal.SIGSTOP)  # a server that hangs without closing
    try:
        assert idle.p.wait(5) == 1
    finally:
        server.send_signal(signal.SIGCONT)
    assert b"server not responding" in idle.p.stderr.read()


def start_server(program, port):
    s = subprocess.Popen([os.path.join(ROOT, "build", program), str(port)],
                         stdout=subprocess.PIPE)
    assert b"listening" in s.stdout.readline()
    return s


check_sentences()
servers = [start_server("server", PORT), start_server("server_fast", FAST_PORT)]
try:
    check_server()
    time.sleep(0.2)                     # let the server notice everyone left
    check_client()
    check_timeouts(servers[1])
    assert all(s.poll() is None for s in servers), "a server died"
finally:
    for s in servers:
        s.terminate()
print("smoke: ok")
