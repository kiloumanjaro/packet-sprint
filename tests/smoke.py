"""Starts the real server and talks to it over TCP. Run with: make test"""
import os
import select
import socket
import subprocess
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


PORT = free_port()


class Peer:
    def __init__(self, first):
        self.s = socket.create_connection(("127.0.0.1", PORT), timeout=3)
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


def check_client():
    c = subprocess.Popen([os.path.join(ROOT, "build", "client"), "zed", "127.0.0.1", str(PORT)],
                         stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)

    def expect(want):
        assert select.select([c.stdout], [], [], 3)[0], f"client printed nothing, wanted {want}"
        got = c.stdout.readline()
        assert got.startswith(want), (want, got)

    expect(b"WELCOME ")
    expect(b"PLAYER 0 0 zed")
    c.stdin.write(b"PING\n")
    expect(b"PONG")
    c.stdin.close()
    assert c.wait(3) == 0


check_sentences()
server = subprocess.Popen([os.path.join(ROOT, "build", "server"), str(PORT)],
                          stdout=subprocess.PIPE)
try:
    assert b"listening" in server.stdout.readline()
    check_server()
    time.sleep(0.2)                     # let the server notice everyone left
    check_client()
    assert server.poll() is None, "server died"
finally:
    server.terminate()
print("smoke: ok")
