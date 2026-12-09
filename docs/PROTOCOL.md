# Protocol, version 1

Change this file and the code in the same pull request. The "In" column shows the milestone
that implements each message.

## Basics

- Port 13700 for TCP and UDP.
- ASCII text. TCP messages end in `\n`. A UDP datagram is one message with no newline.
- A message is a verb, then arguments separated by one space. At most 512 bytes with the newline.
- In `KEYS` and `START`, everything after the arguments before it is kept exactly, spaces included.
- After `ERROR` the server closes the connection.
- **Player id:** 0 to 7, the lowest free number. Reused only after the old player is gone.

## TCP, client to server

| Message | Meaning | Allowed in | In |
|---|---|---|---|
| `JOIN <version> <name>` | First message. Name: 1 to 12 of `A-Z a-z 0-9 _ -` | LOBBY | M0 |
| `PING` | I am alive. Sent every 5 s | Always | M0 |
| `READY` | I am ready. Cannot be undone. Sending it again does nothing | LOBBY | M1 |
| `KEYS <keys>` | Keys pressed, oldest first. Printable ASCII, or byte 8 for backspace. Most terminals send 127 for Backspace: the client changes it to 8 | RACE | M3 |

`KEYS` or `READY` outside its phase is ignored, not an error: it may have been sent just before
the phase changed. Any unknown message gets `ERROR BAD_MESSAGE`.

## TCP, server to client

| Message | Meaning | In |
|---|---|---|
| `WELCOME <id> <token>` | Joined. Token: 16 hex digits, used in HELLO | M0 |
| `PLAYER <id> <ready> <name>` | A player joined or became ready (`ready` is 0 or 1). A new player gets one for everyone, including themselves, in any order | M0 |
| `LEFT <id>` | That player left. During a race they can still appear in STANDINGS and RESULTS, so keep the name until LOBBY | M0 |
| `PONG` | Answer to PING. A client that hears nothing from the server for 15 s disconnects | M0 |
| `ERROR <code>` | See below | M0 |
| `COUNTDOWN <ms>` | Race starts in this many milliseconds | M2 |
| `START <round> <sentence>` | Go. The sentence is not sent earlier, so nobody can read ahead | M2 |
| `RESULTS <round> <entry>...` | Final ranking, best first. Entry: `id:wpm:time`, time in ms, or `-` if not finished | M2 |
| `LOBBY` | Back in the lobby, nobody is ready | M2 |
| `STANDINGS ...` | Same text as the UDP one, when UDP is not working for this player | M3 |

**Error codes:** `VERSION`, `BAD_NAME`, `NAME_TAKEN`, `FULL`, `JOIN_FIRST`, `BAD_MESSAGE`,
`SERVER`, and from M2 `RACE_IN_PROGRESS`.

## UDP messages

All in M4.

| Message | Direction | Meaning |
|---|---|---|
| `DISCOVER <version>` | Client broadcast | Any servers? Sent to 255.255.255.255 and 127.0.0.1 |
| `OFFER <version> <tcp_port> <players> <max> <phase>` | Server to asker | Phase: `LOBBY`, `COUNTDOWN`, `RACE` or `RESULTS` |
| `HELLO <id> <token>` | Client to server, every 1 s | Send my standings to the address this came from |
| `STANDINGS <round> <seq> <entry>...` | Server to client, every 100 ms in RACE | Entry: `id:correct:wpm:state` |

- **State:** `r` racing, `f` finished, `l` left.
- **seq** starts at 1 each round and goes up by 1. A client ignores a message from another
  round, or whose seq is not higher than the last one it drew.
- The server ignores a HELLO with a wrong token, and any datagram it does not understand.
- No valid HELLO for 3 s: that player's standings go over TCP.
- If HELLO reaches the server but the return path is blocked, use `client --tcp name [host] [port]`
  to skip discovery and HELLO. With no host in this mode, the client uses loopback.
- Read UDP sockets without blocking. `select()` may report one readable and then have nothing.
- STANDINGS may come from a different address of the server than the one the client connected
  to, when the server has several. The client accepts them from any address on the server's port.

## One race

```
ana                          server                          ben
 | JOIN 1 ana  ------------->  |                              |
 | <------- WELCOME 0 9f...    |                              |
 | <--------- PLAYER 0 0 ana   |  <------------- JOIN 1 ben   |
 | <--------- PLAYER 1 0 ben   |  WELCOME 1, PLAYER x2 -----> |
 | READY ------------------->  |  <-------------------- READY |
 | <------- PLAYER 0 1 ana, PLAYER 1 1 ben, to both --------> |
 | <---------------- COUNTDOWN 3000, to both ---------------> |
 | <---------- START 1 Every handshake..., to both ---------> |
 | KEYS E ------------------>  |  <------------------- KEYS E |
 | <======= STANDINGS 1 1 0:1:40:r 1:1:38:r (UDP) ==========> |
 |            ... every 100 ms until the end ...              |
 | <-------- RESULTS 1 0:62:11400 1:55:12900, to both ------> |
 | <------------------- LOBBY, to both ---------------------> |
```

## Try it by hand

```
./build/server          # terminal 1
nc 127.0.0.1 13700      # terminal 2, then type:
JOIN 1 ana
PING
```
