# Packet Sprint: a multiplayer typing race

Team: [names]

## What

A typing race played in the terminal by 2 to 8 players. Players connect to a server and wait in
a lobby. When everyone is ready, the server counts down and sends all of them the same sentence.
While they type, everyone sees each player's live progress and words per minute. The first to
type the sentence correctly wins. The server then shows the rankings and returns everyone to the
lobby.

## Why

Online typing races show every player's progress at nearly the same moment, and we wanted to
learn how a server keeps several players in sync. It goes beyond relaying messages as a basic
chat does: the server runs the game phases, checks every keystroke, computes the results, and
updates all players ten times per second.

## How

1. **Join:** a client finds the server by UDP broadcast, or by a typed address, and joins over TCP.
2. **Start:** when all players are ready, the server sends a countdown, then the sentence.
3. **Race:** clients send keystrokes over TCP. The server checks them against the sentence and
   sends live standings over UDP every 100 ms. If UDP is blocked, standings use TCP.
4. **Finish:** the server sends the final ranking over TCP.

We use TCP where losing a message would break the game, and UDP for standings because the next
update replaces a lost one.

## Tools

C with POSIX sockets, on Linux, macOS, and Windows through WSL. The server is a single-threaded
`poll()` loop with non-blocking sockets. No external libraries.
