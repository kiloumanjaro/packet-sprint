# Project plan

Multiplayer typing race in the terminal, written in C. CMSC 137 course project.
Name: Packet Sprint. Status: **approved** (decisions are in section 10).

## 1. What we are building

Two to eight players connect to one server and wait in a lobby. When everyone is ready, the
server counts down and sends all of them the same sentence. While they type, every player
sees everyone's live progress and words per minute (WPM). The first to type the sentence
correctly wins. The server shows the rankings and everyone returns to the lobby.

**In scope**

- Lobby with join, ready and leave notices
- Countdown, race, results, then another round
- Live progress and WPM for every player
- Server checks the typing and computes the results
- Finding a server on the local network without typing its address
- Continuing the race when a player disconnects

**Out of scope:** accounts, saved scores, internet play, graphics, native Windows, reconnecting
to a race in progress. New ideas go in section 11, not straight into the code.

## 2. Final architecture

| Topic | Decision | Compared with the team's suggestion |
|---|---|---|
| Players per race | 2 to 8 | Same |
| Language and build | C (gnu11), `make`, no libraries to install | Not specified |
| Processes | 1 server, 1 client per player | Same |
| Server model | Single thread, one `poll()` loop, non-blocking sockets | Same |
| Client model | Single thread, one `select()` loop | **Changed**, see 3.1 |
| TCP | Control, keystrokes, results | Same, results made explicit |
| UDP | Discovery and live standings, **each with a TCP or manual fallback** | **Changed**, see 3.2 |
| Timers | Deadlines on a monotonic clock, used to set the `poll()` timeout | Same, clock made explicit |
| Standings rate | Every 100 ms during a race | Same |
| Typing check | Server replays every keystroke, client mirrors it for display | Not specified, see 3.4 |
| Platforms | Linux and WSL 2 (the instructor's), and macOS | Same. Native Windows is out, see 3.5 |
| Port | 13700 for both TCP and UDP | Not specified |

```
   player 1                                       server
 +-----------+   TCP: JOIN READY KEYS PING    +--------------------+
 |  client   | -----------------------------> | poll() loop        |
 | select()  | <----------------------------- |  main.c   sockets  |
 | keyboard  |   TCP: PLAYER START RESULTS    |  race.c   rules    |
 | + sockets |                                |  udp.c    datagrams|
 |           |   UDP: DISCOVER HELLO          |                    |
 |           | -----------------------------> |                    |
 |           | <----------------------------- |                    |
 +-----------+   UDP: OFFER STANDINGS         +--------------------+
   players 2 to 8 connect the same way
```

Every message is defined in [docs/PROTOCOL.md](docs/PROTOCOL.md).

## 3. Why these choices

### 3.1 `poll()` on the server, `select()` on the client

The server only watches sockets, so `poll()` works on every platform we target. The client
also watches the keyboard. The macOS manual page for `poll()` says it "currently does not
support devices", and a terminal is a device. `select()` handles the client's three inputs
(keyboard, TCP, UDP) without that problem.

A single thread is enough: eight players produce at most a few hundred small messages per
second, and one thread means no locks.

### 3.2 What goes over TCP and what goes over UDP

| Data | Transport | Reason |
|---|---|---|
| JOIN, READY, START, RESULTS | TCP | Losing one breaks the game |
| KEYS | TCP | One lost or reordered keystroke corrupts the player's text |
| STANDINGS | UDP | The next one replaces it 100 ms later. Over TCP, one lost packet would hold up newer standings behind it |
| DISCOVER, OFFER | UDP | Only UDP can broadcast to a whole network |

Each STANDINGS datagram is a complete picture with a sequence number. A client ignores any
that are older than the last one it drew, so loss and reordering need no repair.

UDP is the part most likely to fail on campus Wi-Fi, under WSL or behind a firewall.
So nothing depends on it:

- **Standings:** a client announces its UDP address by sending HELLO every second. If the
  server has not heard one for 3 seconds, it sends that player's standings over TCP.
- **Discovery:** `./build/client name 192.168.1.20` connects directly.

Known gap: if HELLO reaches the server but its replies are blocked, the fallback does not
start. The client flag `--tcp` (M4) covers this by not sending HELLO at all.

### 3.3 Text messages, one per line

Messages can be read in Wireshark and typed by hand with `nc`, which helps debugging and the
demo. TCP does not keep message boundaries, so `LineBuf` in `src/common/net.c` rebuilds
lines. Both sides turn off Nagle's algorithm (`TCP_NODELAY`), otherwise the kernel may hold
back single keystrokes.

### 3.4 The server decides everything

If clients reported "I am 80% done", a modified client could lie. They send raw keystrokes
instead. The server runs the same function the client uses to draw (`typed_key()` in
`src/common/typing.c`), so the two cannot disagree about the rule.

This does not stop a bot that types the correct text. We do not claim that it does.

### 3.5 No native Windows

Winsock's `select()` cannot watch the keyboard, so a native port needs a different client
loop. WSL 2 runs the Linux build unchanged.

## 4. Repository layout

| Path | Contents | State |
|---|---|---|
| `README.md` | First page for a new collaborator | Done |
| `PLAN.md` | This file | Approved |
| `CONTRIBUTING.md` | Setup per platform, LAN testing, workflow, code rules | Done |
| `docs/PROTOCOL.md` | Every message on the wire | Approved |
| `docs/PROPOSAL.md` | Proposal for the instructor | Done, names missing |
| `Makefile` | `make`, `make test`, `make debug`, `make todo` | Done |
| `data/sentences.txt` | Sentences, one per line, 40 to 200 ASCII characters | Done |
| `src/common/config.h` | Every limit and timer | Done |
| `src/common/net.{h,c}` | Line buffering, clock, socket options | Done |
| `src/common/protocol.{h,c}` | Message splitting, name check | Done |
| `src/common/typing.{h,c}` | The typing rule both sides share | Done |
| `src/server/main.c` | Sockets and the `poll()` loop | M1 done, grows in M2 to M4 |
| `src/server/race.{h,c}` | Game rules, no sockets | Lobby done, the rest is M2 |
| `src/server/sentences.{h,c}` | Loads the sentences, picks one at random | Done |
| `src/server/udp.{h,c}` | Server side of UDP | Interface only, M4 |
| `src/client/main.c` | Connection and the `select()` loop | M1 done, grows in M3 to M4 |
| `src/client/term.{h,c}` | Raw keyboard mode | Interface only, M3 |
| `src/client/udp.{h,c}` | Client side of UDP | Created in M4 |
| `src/client/ui.{h,c}` | The four screens | Done (#8, #15) |
| `tests/test_common.c` | Unit tests for `src/common` | Done |
| `tests/test_race.c` | Unit tests for the rules | Lobby done, the rest is M2 |
| `tests/test_sentences.c` | Unit tests for the sentences | Done |
| `tests/test_ui.c` | All four screens fit 80 columns in the hard cases | Done |
| `tests/smoke.py` | Starts the real server and client and talks to them | M1 done, grows each milestone |

## 5. Race rules

### Phases

| Phase | Starts when | Ends when |
|---|---|---|
| LOBBY | Server starts, or results time is over | At least 2 players, and all are ready |
| COUNTDOWN | Everyone is ready | 3 seconds pass. Fewer than 2 players left: back to LOBBY |
| RACE | Countdown ends and START is sent | Everyone has finished or left, or 120 seconds pass |
| RESULTS | Race ends and RESULTS is sent | 8 seconds pass, then LOBBY with nobody ready |

If every player leaves, the server returns to LOBBY from any phase.

### Typing

- A correct key moves the player forward.
- A wrong key adds a mistake. Nothing counts until every mistake is backspaced, so mashing
  keys does not work.
- At most 20 mistakes can pile up. Further keys are ignored until some are deleted.
- A player finishes when the whole sentence is correct with no mistakes. Later keys are ignored.

### Scoring

- WPM = (correct characters / 5) / minutes since START, rounded down.
  In code: `correct * 12000 / elapsed_ms`, and 0 when `elapsed_ms` is 0.
- WPM freezes at the moment a player finishes.
- Ranking: finishers by time, then the rest by correct characters, then players who left.
- The clock is the server's, from sending START to receiving the last key. On a local network
  the difference in delay between players is a few milliseconds, and we accept it.

### Joining and leaving

- Joining is allowed only in LOBBY. Otherwise: `ERROR RACE_IN_PROGRESS`.
- A player who leaves mid-race keeps their row, marked as left, until the results are over.
  The race continues for the others, even if only one remains.
- A client sends PING every 5 seconds. After 15 seconds of silence the server treats it as
  disconnected. Without this, a laptop that loses Wi-Fi would block the lobby from starting.

## 6. Limits and safety

| Risk | Handling |
|---|---|
| Message never ends | Over 512 bytes without a newline: ERROR and disconnect |
| Client stops reading | Over 8192 unsent bytes: disconnect, so others are not delayed |
| Name contains terminal escape codes | Only letters, digits, `_` and `-`, 1 to 12 characters |
| Server sends escape codes | Client prints only printable ASCII from the network |
| Connections that never JOIN | Dropped after 5 seconds. At most 12 sockets in total |
| Forged HELLO steals someone's standings | HELLO must repeat the random token from WELCOME |
| Writing to a closed socket | `SIGPIPE` ignored, the send error is handled |
| Program crashes in raw mode | Terminal restored on exit, Ctrl-C and SIGTERM (M3) |

Traffic is not encrypted. The server listens on all interfaces, so run it only on a network you trust.

## 7. Milestones

The game is playable over TCP once M2 and M3 are joined. UDP is added beside it, so a UDP
problem cannot leave us without a demo. We are 3 people with about 2 weeks.

| | Deliverable | Done when | Time | Owner |
|---|---|---|---|---|
| M0 | Skeleton: connect, JOIN, roster, PING, tests | `make test` passes | Done | |
| M1 | Lobby: READY, notices, PING and JOIN timeouts, client PING | Two clients see each other become ready. A silent one is dropped | Done | |
| M2 | Race engine: phases, countdown, START, time limit, results | `tests/test_race.c` plays a full race with a fake clock | 3 to 4 days | ____ |
| M3 | Typing: raw mode, KEYS, standings over TCP | Two people can race to the end, with plain output | 3 to 4 days | ____ |
| M4 | UDP: discovery, HELLO, standings, `--tcp` | Standings arrive by UDP, and still arrive with UDP blocked | 3 to 4 days | ____ |
| M5 | Screens: lobby, countdown, race, results | A new player understands it without help | 3 to 4 days | ____ |
| M6 | Two-laptop test on demo Wi-Fi, fixes, rehearsal | Section 8 passes | 2 days | ____ |

### Schedule

Each person takes a milestone and puts their name in the Owner column. Dates are in December 2026
and assume the deadline is Monday the 14th. Correct them when the exact date is known.

| Dates | Person 1 | Person 2 | Person 3 |
|---|---|---|---|
| 1 to 5 | M2 race engine | M3 raw mode and KEYS | M4 discovery and HELLO |
| 6 to 7 | Join M2 and M3: **playable over TCP by the 7th** | Same | M4 standings over UDP |
| 8 to 10 | M5 lobby and countdown screens | M5 race screen | M4 finish, M5 results screen |
| 11 to 13 | M6 test, fixes, rehearsal | Same | Same |
| 14 | Due | | |

- By the 2nd: whoever has the Mac runs `make test` and reports.
- By the 7th: the three open screens in section 10 are designed. *(Done, #7)*

**Working in parallel:** M2 is mostly `race.c` and its test, M3's raw mode is only `term.c`, and
M4's discovery needs no race. `main.c` on each side is where they meet, so agree before two
people edit it at once. UDP standings need M2, so they come second in M4.

**If time runs short, cut in this order:** discovery, then UDP standings, then screen polish.
Check with the instructor before cutting all UDP.

## 8. How we verify it

| Check | How |
|---|---|
| Rules and shared code | `make test`, on every change |
| Memory errors | `make debug`, before merging |
| Split and joined TCP messages | In `test_common.c` and `smoke.py` already |
| Player leaves in each phase | `test_race.c`, then by hand with Ctrl-C |
| 8 players, 9th refused | In `smoke.py` already |
| Lost Wi-Fi | Turn Wi-Fi off mid-race: marked as left within 15 s, race continues |
| Blocked UDP | Linux: `sudo iptables -A INPUT -p udp --dport 13700 -j DROP`, then remove it with `-D` |
| Packet loss | Linux: `sudo tc qdisc add dev lo root netem loss 10%`, then remove it with `del dev lo root` |
| Platforms | Build and play on Linux and WSL (required) and macOS (whoever has the Mac) |
| Demo | 2 laptops, 3 or more players, 3 rounds in a row |

## 9. Risks

| Risk | Likelihood | Response |
|---|---|---|
| Campus Wi-Fi blocks laptop-to-laptop traffic | High | Test the room early. Backup: phone hotspot or one laptop with several terminals |
| WSL is not reachable from other laptops | High with default settings | Mirrored mode and firewall rules, in CONTRIBUTING.md. Best: host the server on Linux or macOS |
| Broadcast fails in WSL | Medium | Microsoft's page promises multicast in mirrored mode but does not mention broadcast. Type the address instead |
| macOS differs from Linux | Medium | Whoever has the Mac runs `make test` by 2 December |
| 2 weeks for 3 people leaves little slack | High | TCP game first, then the cut list in section 7 |
| `main.c` merge conflicts | Medium | Small pull requests, agree first |

**Not verified yet:** macOS, native Linux, two machines, and anything using UDP. M0 and M1 were built
and tested on Ubuntu under WSL 2 only.

## 10. Decisions

| Question | Answer |
|---|---|
| Deadline | About 2 weeks, planned as 14 December 2026 |
| Team | 3 people, everyone takes milestones |
| Instructor runs it on | Linux and WSL |
| Name | Packet Sprint |
| Race screen | Sentence on top, see below |
| Lobby, countdown and results screens | Same layout as the race screen, see below |
| Key that makes a player ready | Enter |
| Instructor proposal | [docs/PROPOSAL.md](docs/PROPOSAL.md) |
| Repository | Public, on GitHub |

**Still open**

1. The exact deadline.

### Race screen

```
  Every handshake begins with someone willing to speak first.

> Every handshake begins wi_

----------------------------------------------------
Round 1                                    time 0:14

> ana          [########............]  42%  21 wpm
  ben          [#########...........]  45%  23 wpm
  cy           [####################] DONE  71 wpm
```

The sentence wraps at the terminal width, at most 80. Wrong keys show in reverse red, and the
line under the typing says how many to backspace. The rule is 52 columns (`ROW_MAX`), the time is
right-aligned to it, and names are padded to 12. Your row starts with `>` and is bold.

### The other three screens

The four screens share one layout:

- **Top:** text in the sentence's place, indented 2, then a blank line, then the typing line (or
  what stands in its place), then a status line.
- **A rule** 52 columns wide (`ROW_MAX`), then a header line: the phase on the left, a clock or
  count right-aligned to the rule.
- **Player rows**, one per player. Your row starts with `>` and is bold. Names are padded to 12
  and followed by one space, so the marker, the names and the column after them stay put from
  one screen to the next.

When the sentence fits on one line, the rule is on row 5 on every screen, so only the text
changes. A sentence that wraps (some are 81 to 87 characters, and the race wraps at 78) pushes
the rule down one row per extra line. The race screen already does this while the typing
wraps, so the rows move once at START and once more as the typing reaches each new line. The
results screen keeps the race's top part at the height it ended at, so leaving the race does
not move the rows.

Lines stay within 80 columns. With stdout not a terminal, the client keeps printing plain lines,
as the tests expect.

#### Lobby

Press **Enter** to send READY. Enter is a deliberate key, which matters because READY cannot be
undone. With stdin a terminal, the lobby runs in raw mode, as the race does:

- Enter sends READY. Both `\r` (what a terminal sends in raw mode) and `\n` count as Enter.
  Pressing it again does nothing, because a second READY announces nothing.
- Ctrl-C quits, and so does Ctrl-D (byte 4), which quits the lobby today by closing stdin.
- Every other key is ignored.

With stdin not a terminal, a typed `READY` line still works, so the pipe tests do not change.
`check_pty_race` in `tests/smoke.py` writes `READY\n` to a pty: with `\n` counted as Enter it
still passes. It has stdout on a pipe, so the client stays in line mode there. `check_pty_screens`
puts both stdin and stdout on a terminal and presses `\r`, which is what a real terminal sends.

```
  Press Enter when you are ready. Ctrl-C or Ctrl-D quits.
  The race starts when everyone is ready.

  cy is ready
----------------------------------------------------
Lobby                                   1 of 3 ready

> ana          waiting
  ben          waiting
  cy           ready
```

- Rows are in id order, as in the race. The state is a word, so bold is never the only sign.
- The status line shows the latest notice: `<name> joined`, `<name> is ready`, `<name> left`.
  A player who leaves loses their row.
- Joining sends you a PLAYER for everyone already there, yourself included, in any order. The
  server queues them right behind WELCOME, so PLAYER messages from the same `read()` as WELCOME
  only fill the rows and set no notice. Only later ones do. If TCP splits them, the worst case
  is one notice about a player who was already there.
- With fewer than 2 players, the status line says so and nothing starts:

```
  Press Enter when you are ready. Ctrl-C or Ctrl-D quits.
  The race starts when everyone is ready.

  ben left. Waiting for at least one more player
----------------------------------------------------
Lobby                                   0 of 1 ready

> ana          waiting
```

- After you press Enter, the top lines change. This one is 8 players with 12-letter names:

```
  You are ready. The race starts when everyone is.
  Ctrl-C or Ctrl-D quits.

  gus joined
----------------------------------------------------
Lobby                                   6 of 8 ready

> ana          ready
  christabelle ready
  ben          ready
  maximilian-r ready
  dora         waiting
  eve_2004     ready
  fumiko       ready
  gus          waiting
```

- If the countdown stops because players left, the lobby comes back with everyone waiting
  (the server resets READY) and the status line says `Countdown stopped: <name> left`.

#### Countdown

This is the race screen with no sentence yet: empty bars, and the cursor already after `> `
(drawn as `_`). Keys pressed now are dropped, not sent. The header counts 3, 2, 1 by the
client's clock from COUNTDOWN. It says "Get ready" rather than the round, because COUNTDOWN
does not carry the round and a player who just joined does not know it. When START arrives,
the sentence fills the top and the race screen takes over.

```
  The sentence appears here when the race starts.

> _

----------------------------------------------------
Get ready                                starts in 3

> ana          [....................]   0%   0 wpm
  ben          [....................]   0%   0 wpm
  cy           [....................]   0%   0 wpm
```

With 8 players and 12-letter names the rows are the race rows, which `tests/test_ui.c` already
checks at that size.

#### Results

The sentence stays on top. The typing lines are replaced by a bold summary of your result,
padded with blank lines to the height the typing had, so the rule stays where it was. Rows are
in RESULTS order, best first. Each shows the place where the race had its bar, then WPM and
time (`did not finish` for `-`, and `left` for a `-` from a player who left). The header counts
down the 8 seconds to the lobby.

```
  Every handshake begins with someone willing to speak first.

  You came 2nd of 3: 62 wpm in 11.4 s

----------------------------------------------------
Round 1 results                        lobby in 0:06

  cy           1st  71 wpm  10.2 s
> ana          2nd  62 wpm  11.4 s
  ben          3rd  55 wpm  12.9 s
```

Here 8 players run out the 120 seconds, two do not finish and two left:

```
  Every handshake begins with someone willing to speak first.

  You did not finish: 6th of 8, 31 wpm
  Time is up
----------------------------------------------------
Round 3 results                        lobby in 0:08

  christabelle 1st  88 wpm  14.7 s
  maximilian-r 2nd  74 wpm  17.0 s
  ben          3rd  61 wpm  21.3 s
  fumiko       4th  40 wpm  98.6 s
  dora         5th  35 wpm  did not finish
> ana          6th  31 wpm  did not finish
  gus          7th  12 wpm  left
  eve_2004     8th   0 wpm  left
```

Summary lines: `You won! 71 wpm in 10.2 s`, `You came 2nd of 3: ...`, `You did not finish: ...`.
The status line says `Time is up` only when the 120 seconds ran out.

## 11. Parking lot

Ideas that are **not** part of the plan: lobby chat, accuracy percentage, choosing the
sentence category, several rooms, spectators, limits on paste speed, automatic builds on GitHub.
