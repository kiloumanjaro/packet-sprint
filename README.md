# Packet Sprint

A multiplayer typing race for the terminal, in C. One server, 2 to 8 players, TCP and UDP.
CMSC 137 course project.

**Right now (M4):** players can discover a local server and race. Live standings travel over UDP
with TCP fallback; the standings display is part of M5 in [PLAN.md](PLAN.md#7-milestones).

## Run it

You need `gcc` or `clang`, `make` and `python3` (tests only). On Windows, use WSL. Setup for each
platform is in [CONTRIBUTING.md](CONTRIBUTING.md).

```
make test               # build everything and run the tests
./build/server          # terminal 1
./build/client ana      # terminal 2
./build/client ben      # terminal 3
```

Press Enter in both clients to start a race. When output is piped, type `READY` and Enter instead.

Without a host, the client looks for a server on the local network or this machine. If no server
answers, it tries this machine over TCP. To reach another machine anyway, connect directly:
`./build/client ben <server address>`. To bypass UDP entirely, use
`./build/client --tcp ben <server address>`.

## New here? Read in this order (about 25 minutes)

1. This page, and run the commands above.
2. [PLAN.md](PLAN.md): what we are building, why, and who does what.
3. [docs/PROTOCOL.md](docs/PROTOCOL.md): the messages between client and server.
4. [src/server/main.c](src/server/main.c): start at `main()` at the bottom.
5. [CONTRIBUTING.md](CONTRIBUTING.md): how to make a change.

Then run `make todo` and pick a milestone that has no owner.

## Where things are

```
src/common/     used by both programs
  config.h      every limit and timer
  net           turns a TCP byte stream into lines, clock, socket options
  datagram      reads and validates the framing of UDP messages
  protocol      splits messages, checks names
  typing        the rule for correct and wrong keys
src/server/
  main.c        sockets and the poll() loop
  race          game rules, no sockets           (lobby done, rest M2)
  udp           UDP socket and datagram sending
src/client/
  main.c        connection and the select() loop
  term          raw keyboard mode
  udp           discovery and HELLO
  ui            the screens                      (all four screens)
data/           the sentences
tests/          unit tests, and a test against the real server
```

## Commands

| Command | What it does |
|---|---|
| `make` | Build `build/server` and `build/client` |
| `make test` | Build and run all tests |
| `make debug` | Same, with memory error checking |
| `make todo` | List unfinished work by milestone |
| `make clean` | Delete `build/` (also after `make debug`, to go back to a normal build) |
