# Packet Sprint

A multiplayer typing race for the terminal, in C. One server, 2 to 8 players, TCP and UDP.
CMSC 137 course project.

**Right now (M1):** players can join, become ready, see each other and leave. A silent player is
dropped. No race yet. The next work is M2, M3 and M4 in [PLAN.md](PLAN.md#7-milestones).

## Run it

You need `gcc` or `clang`, `make` and `python3` (tests only). On Windows, use WSL. Setup for each
platform is in [CONTRIBUTING.md](CONTRIBUTING.md).

```
make test               # build everything and run the tests
./build/server          # terminal 1
./build/client ana      # terminal 2
./build/client ben      # terminal 3
```

Type `READY` and press Enter in one client, and both show it.

From another computer on the same network: `./build/client ben <server address>`.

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
  protocol      splits messages, checks names
  typing        the rule for correct and wrong keys
src/server/
  main.c        sockets and the poll() loop
  race          game rules, no sockets           (lobby done, rest M2)
  udp           discovery and live standings     (M4)
src/client/
  main.c        connection and the select() loop
  term          raw keyboard mode                (M3)
  ui            the screens                      (race done, the rest #15)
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
