"""Exercises the real server and client over TCP and UDP. Run with: make test."""
import os
import pty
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

    def until(self, want):
        while got := self.line():
            if got.startswith(want):
                return got
        raise AssertionError(f"connection closed, wanted {want!r}")

    def close(self):
        self.f.close()
        self.s.close()


def refused(message, code, port=PORT):
    p = Peer(message, port)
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
    def __init__(self, program, name, port, stdin=subprocess.PIPE, *, tcp_only=False):
        self.p = subprocess.Popen(
            [os.path.join(ROOT, "build", program), name, "127.0.0.1", str(port)]
            + (["--tcp"] if tcp_only else []),
            stdin=stdin, stdout=subprocess.PIPE, stderr=subprocess.PIPE, bufsize=0)

    def line(self, want):
        assert select.select([self.p.stdout], [], [], 3)[0], f"no output, wanted {want!r}"
        return self.p.stdout.readline().decode().rstrip("\n")

    def expect(self, want):
        got = self.line(want)
        assert got.startswith(want), f"wanted {want!r}, got {got!r}"
        return got

    def until(self, want):
        """Skips lines whose order does not matter, such as who joined or is ready."""
        while not (got := self.line(want)).startswith(want):
            pass
        return got

    def type(self, text):
        self.p.stdin.write(text.encode())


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


def check_keys_race():
    """A full race on the normal server: 3 s countdown, typed KEYS, 8 s results."""
    time.sleep(0.2)                     # let the server notice everyone left
    ana = Peer("JOIN 1 ana\n")
    ana.expect("WELCOME 0 ")
    ana.expect("PLAYER 0 0 ana")
    ana.send("KEYS x\nPING\n")          # KEYS in LOBBY is ignored, not an error
    ana.expect("PONG")
    ben = Peer("JOIN 1 ben\n")
    ben.expect("WELCOME 1 ")

    ana.send("READY\n")
    ben.send("READY\n")
    sentence = None
    for p in (ana, ben):
        p.s.settimeout(5)               # START comes 3 s after COUNTDOWN
        while not (got := p.line()).startswith("START 1 "):
            pass
        sentence = got[len("START 1 "):]

    # ana types the sentence in thirds and finishes first. ben types a wrong key,
    # backspaces it (byte 8), and finishes a step later, which ends the race.
    third = len(sentence) // 3
    wrong = "~" if sentence[third] != "~" else "!"
    time.sleep(0.15)
    ana.send(f"KEYS {sentence[:third]}\n")
    ben.send(f"KEYS {sentence[:third]}\nKEYS {wrong}\n")
    time.sleep(0.15)
    ana.send(f"KEYS {sentence[third:2 * third]}\n")
    ben.send(f"KEYS {chr(8)}\n")
    time.sleep(0.15)
    ana.send(f"KEYS {sentence[2 * third:]}\n")
    time.sleep(0.15)
    ben.send(f"KEYS {sentence[third:]}\n")

    seqs, correct, ana_finished = [], {"0": [], "1": []}, False
    while not (got := ana.line()).startswith("RESULTS"):
        assert got.startswith("STANDINGS 1 "), got
        parts = got.split(" ")
        seqs.append(int(parts[2]))
        for entry in parts[3:]:
            pid, chars, wpm, state = entry.split(":")
            correct[pid].append(int(chars))
            ana_finished |= pid == "0" and state == "f"
    assert seqs == list(range(1, len(seqs) + 1)), seqs
    for history in correct.values():
        assert history == sorted(history) and history[-1] > 0, correct
    assert correct["0"][-1] == len(sentence) and ana_finished

    pid, wpm, took = got.split(" ")[2].split(":")   # the winner's entry
    assert pid == "0" and int(wpm) > 0 and took != "-", got
    for p in (ana, ben):
        p.s.settimeout(10)              # LOBBY comes 8 s after RESULTS
        while not (got := p.line()).startswith("LOBBY"):
            assert got.startswith(("STANDINGS", "RESULTS", "PONG")), got
        p.close()


def check_race():
    """On the fast server: countdown 0.5 s, race limit 1 s, results 0.5 s."""
    with open(os.path.join(ROOT, "data", "sentences.txt")) as f:
        sentences = f.read().split("\n")
    amy = Client("client_fast", "amy", FAST_PORT)
    amy.until("amy joined")
    bob = Client("client_fast", "bob", FAST_PORT)
    bob.until("bob joined")
    amy.expect("bob joined")

    for c in (amy, bob):
        c.type("READY\n")
    for c in (amy, bob):
        c.until("Race starts in 0.5 s")
    starts = [c.expect("Round 1: ") for c in (amy, bob)]
    began = time.monotonic()
    assert starts[0] == starts[1], starts
    assert starts[0][len("Round 1: "):] in sentences, "sentence changed on the way"
    refused("JOIN 1 cat\n", "RACE_IN_PROGRESS", FAST_PORT)
    for c in (amy, bob):            # nobody can type yet (M3), so nobody finishes
        c.expect("Round 1 results: 1. amy 0 wpm did not finish, 2. bob 0 wpm did not finish")
    assert time.monotonic() - began > 0.5, "results before the time limit"
    for c in (amy, bob):
        c.expect("Back in the lobby")
        c.type("READY\n")

    for c in (amy, bob):
        c.until("Round 2: ")
    bob.p.send_signal(signal.SIGINT)    # leaves mid-race: the race goes on
    amy.expect("bob left")
    amy.expect("Round 2 results: 1. amy 0 wpm did not finish, 2. bob 0 wpm did not finish")
    amy.expect("Back in the lobby")

    cy = Client("client_fast", "cy", FAST_PORT)
    amy.expect("cy joined")
    cy.until("cy joined")
    for c in (amy, cy):
        c.type("READY\n")
    for c in (amy, cy):
        c.until("Race starts in")
    cy.p.send_signal(signal.SIGINT)     # leaves during the countdown: back to LOBBY at once
    amy.expect("cy left")
    amy.expect("Back in the lobby")

    amy.p.stdin.close()
    assert amy.p.wait(3) == 0
    bob.p.wait(3)
    cy.p.wait(3)


def check_pty_race():
    """A real terminal on stdin: raw mode during the race, keystrokes become KEYS."""
    time.sleep(0.2)                     # let the fast server notice everyone left
    master, slave = pty.openpty()
    pat = Client("client_fast", "pat", FAST_PORT, stdin=slave)
    os.close(slave)
    pat.until("pat joined")
    mia = Client("client_fast", "mia", FAST_PORT)
    mia.until("mia joined")
    pat.expect("mia joined")

    os.write(master, b"READY\n")        # line mode still works on a terminal
    mia.type("READY\n")
    round_, _, sentence = pat.until("Round ")[len("Round "):].partition(": ")

    third = len(sentence) // 3
    wrong = b"~" if sentence[third] != "~" else b"!"
    os.write(master, sentence[:third].encode() + wrong)
    time.sleep(0.05)                    # keep each special key in its own read()
    os.write(master, b"\x7f")           # Backspace as terminals send it: byte 127
    time.sleep(0.05)
    os.write(master, b"\x1b[A")         # Up arrow: the whole sequence is dropped
    time.sleep(0.05)
    os.write(master, sentence[third:].encode())

    pat.until("Finished, waiting for the others")
    want = f"Round {round_} results: "    # the round counter keeps counting up
    got = pat.until(want)
    first = got[len(want):].split(",")[0]
    assert first.startswith("1. pat") and first.endswith(" s"), got
    pat.until("Back in the lobby")      # terminal is line mode again here
    os.close(master)                    # EOF: the client exits as with a pipe
    assert pat.p.wait(3) == 0
    mia.p.stdin.close()
    mia.p.wait(3)


def check_pty_screens():
    """A terminal on stdin and stdout: the lobby, countdown and results are live screens,
    Enter sends READY, and the keyboard stays raw until the client quits."""
    time.sleep(0.2)                     # let the fast server notice everyone left
    master, slave = pty.openpty()
    scr = subprocess.Popen([os.path.join(ROOT, "build", "client_fast"), "sue", "127.0.0.1",
                            str(FAST_PORT), "--tcp"], stdin=slave, stdout=slave, stderr=slave)
    os.close(slave)
    seen = b""
    pos = 0                             # the screens must come in this order

    def until(text, secs=4):
        nonlocal seen, pos
        end = time.monotonic() + secs
        while (at := seen.find(text.encode(), pos)) < 0:
            assert time.monotonic() < end, f"no {text!r} on the screen, got {seen[-300:]!r}"
            if select.select([master], [], [], 0.1)[0]:
                seen += os.read(master, 4096)
        pos = at + len(text)

    until("Press Enter when you are ready")     # each frame is drawn top to bottom
    until("Lobby")
    until("0 of 1 ready")
    kim = Client("client_fast", "kim", FAST_PORT)
    kim.until("sue joined")
    until("kim joined")                 # a notice on the lobby's status line
    until("0 of 2 ready")
    os.write(master, b"x\r")            # a stray key is ignored, Enter is READY
    until("You are ready")
    until("1 of 2 ready")
    kim.type("READY\n")
    until("The sentence appears here")
    until("Get ready")
    until("starts in")
    os.write(master, b"\r")             # dropped during the countdown, never sent
    until("time 0:0")                   # the race screen takes over at START
    until("Time is up")                 # nobody types: the time limit ends the race
    until(" results")                   # the round counter keeps counting up
    until("lobby in")
    until("did not finish")
    until("Press Enter when you are ready")   # back in the lobby, still a screen
    os.write(master, b"\x04")           # Ctrl-D quits
    end = time.monotonic() + 3
    while scr.poll() is None:           # keep reading: a full terminal blocks the client
        assert time.monotonic() < end, "Ctrl-D did not quit the lobby"
        if select.select([master], [], [], 0.1)[0]:
            try:
                os.read(master, 4096)
            except OSError:             # Linux: EIO once the client has closed the pty
                scr.wait(3)
    assert scr.returncode == 0, f"client exit status {scr.returncode}"
    kim.p.stdin.close()
    kim.p.wait(3)
    os.close(master)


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


def check_udp_discovery():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.connect(("127.0.0.1", PORT))
        udp.settimeout(2)
        for junk in (b"", b"junk", b"DISCOVER 9", b"DISCOVER 1\n",
                     b"DISCOVER 1\x00junk", b"DISCOVER " + b"0" * 512 + b"1"):
            udp.send(junk)
        udp.send(b"DISCOVER 1")
        assert udp.recv(512) == f"OFFER 1 {PORT} 0 8 LOBBY".encode()
        assert not select.select([udp], [], [], 0.1)[0], "unexpected extra OFFER"


def check_udp_standings():
    ana = Peer("JOIN 1 ana\n")
    ben = Peer("JOIN 1 ben\n")
    _, ana_id, ana_token = ana.until("WELCOME ").split()
    _, ben_id, ben_token = ben.until("WELCOME ").split()

    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp, \
                socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as wrong:
            for receiver in (udp, wrong):
                receiver.connect(("127.0.0.1", PORT))
                receiver.settimeout(5)
            for p in (ana, ben):
                p.s.settimeout(6)
                p.send("READY\n")
            ana.until("START ")
            ben.until("START ")
            udp.send(f"HELLO {ana_id} {ana_token}".encode())
            sent = time.monotonic()
            text = udp.recv(512).decode("ascii")
            verb, round_, seq, *entries = text.split()
            assert verb == "STANDINGS" and text == text.strip(), text
            assert sorted(entries) == sorted([f"{ana_id}:0:0:r", f"{ben_id}:0:0:r"]), text  # ids follow join timing

            while (got := ben.until(f"STANDINGS {round_} ")) != text:
                assert int(got.split()[2]) < int(seq), (got, text)

            # A valid token belonging to a different ID must not redirect UDP.
            wrong.send(f"HELLO {ana_id} {ben_token}".encode())
            wrong.send(f"HELLO {ben_id} {ana_token}".encode())
            assert int(udp.recv(512).split()[2]) > int(seq)
            assert not select.select([wrong], [], [], 0.15)[0], "HELLO changed the endpoint"

            ana.send("PING\n")
            while (line := ana.line()) != "PONG":
                # A TCP snapshot may already be queued from before the first HELLO.
                assert line.startswith("STANDINGS ") and int(line.split()[2]) < int(seq), line
            fallback = ana.until(f"STANDINGS {round_} ")
            assert time.monotonic() - sent >= 2.95, "fell back before the HELLO expired"
            assert int(fallback.split()[2]) > int(seq), fallback
    finally:
        ana.close()
        ben.close()


def check_client_hello():
    # Give the real client a WELCOME and observe its UDP traffic directly.
    with socket.socket() as listener, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        listener.bind(("127.0.0.1", 0))
        port = listener.getsockname()[1]
        listener.listen()
        listener.settimeout(3)
        udp.bind(("127.0.0.1", port))
        udp.settimeout(3)
        for tcp_only in (True, False):
            client = Client("client", "ana", port, tcp_only=tcp_only)
            try:
                conn, _ = listener.accept()
                with conn, conn.makefile("rb") as tcp:
                    conn.settimeout(3)
                    assert tcp.readline() == b"JOIN 1 ana\n"
                    conn.sendall(b"WELCOME 0 0123456789abcdef\n")
                    client.expect("WELCOME 0 ")
                    if tcp_only:
                        assert not select.select([udp], [], [], 1.2)[0], "--tcp sent UDP"
                    else:
                        first, addr = udp.recvfrom(512)
                        second, same_addr = udp.recvfrom(512)
                        assert first == second == b"HELLO 0 0123456789abcdef"
                        assert addr == same_addr
                    client.p.stdin.close()
                    assert client.p.wait(3) == 0
            finally:
                if client.p.poll() is None:
                    client.p.terminate()
                    client.p.wait(3)


def check_udp_disconnect():
    # Reuse the player ID before its original binding would have expired.
    old = Peer("JOIN 1 old\n", FAST_PORT)
    other = Peer("JOIN 1 other\n", FAST_PORT)
    _, old_id, token = old.until("WELCOME ").split()
    other.until(f"PLAYER {old_id} 0 old")

    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.connect(("127.0.0.1", FAST_PORT))
        udp.settimeout(2)
        hello = f"HELLO {old_id} {token}".encode()
        udp.send(hello)
        # An OFFER on the same socket confirms the earlier HELLO was processed.
        udp.send(b"DISCOVER 1")
        assert udp.recv(512).startswith(b"OFFER ")
        old.close()
        other.until(f"LEFT {old_id}")
        new = Peer("JOIN 1 new\n", FAST_PORT)
        try:
            new.until(f"WELCOME {old_id} ")
            udp.send(hello)  # the old token must not bind the reused ID
            for p in (new, other):
                p.send("READY\n")
            new.until("STANDINGS ")
            assert not select.select([udp], [], [], 0.1)[0], "disconnected endpoint reused"
        finally:
            new.close()
            other.close()


def start_server(program, port):
    s = subprocess.Popen([os.path.join(ROOT, "build", program), str(port)],
                         stdout=subprocess.PIPE)
    assert b"listening" in s.stdout.readline()
    return s


check_sentences()
servers = [start_server("server", PORT), start_server("server_fast", FAST_PORT)]
try:
    check_udp_discovery()
    check_server()
    time.sleep(0.2)                     # let the server notice everyone left
    check_client()
    check_keys_race()
    check_race()
    check_pty_race()
    check_pty_screens()
    time.sleep(0.2)                     # let the fast server notice everyone left
    check_timeouts(servers[1])
    check_udp_standings()
    check_client_hello()
    check_udp_disconnect()
    assert all(s.poll() is None for s in servers), "a server died"
finally:
    for s in servers:
        s.terminate()
print("smoke: ok")
