# Contributing

## Set up

**Linux (Debian or Ubuntu)**

```
sudo apt update && sudo apt install build-essential git python3
```

**macOS**

```
xcode-select --install
```

This provides `clang`, `make`, `git` and `python3`. `make test` passes on macOS 26 (Apple silicon, Apple clang, Python 3.9).

**Windows**

1. In PowerShell as administrator: `wsl --install`, then restart and open Ubuntu.
2. Follow the Linux steps inside Ubuntu.
3. Clone inside Ubuntu (for example `~/packet-sprint`), not under `/mnt/c`. Builds are faster there.

**Then, on any platform:**

```
git clone https://github.com/kiloumanjaro/packet-sprint.git
cd packet-sprint
make test
```

You should see `test_common: ok`, `test_race: ok`, `test_sentences: ok`, `test_ui: ok` and `smoke: ok`.

Playing on one machine, with a terminal per player, needs no network setup, even in WSL.

## Play across two laptops

1. Both on the same Wi-Fi. If they cannot reach each other, try a phone hotspot: many campus
   networks block traffic between laptops.
2. On the server's laptop find its address: `hostname -I` (Linux, WSL) or
   `ipconfig getifaddr en0` (macOS).
3. Start the server there, and on the other laptop run `./build/client ben <address>`.

Hosting on Linux or macOS is easiest. A client inside WSL can connect out without any of the steps below.

### Hosting the server inside WSL

By default other laptops cannot reach WSL. You need Windows 11 22H2 or later.

1. Put this in `C:\Users\<you>\.wslconfig`. If the file exists, add the line under its `[wsl2]` section.

   ```
   [wsl2]
   networkingMode=mirrored
   ```

2. In PowerShell as administrator, allow only our port:

   ```
   New-NetFirewallHyperVRule -Name PacketSprint-TCP -DisplayName "Packet Sprint TCP" -Direction Inbound -VMCreatorId '{40E0AC32-46A5-438A-A0B2-2B479E8F2E90}' -Protocol TCP -LocalPorts 13700
   New-NetFirewallHyperVRule -Name PacketSprint-UDP -DisplayName "Packet Sprint UDP" -Direction Inbound -VMCreatorId '{40E0AC32-46A5-438A-A0B2-2B479E8F2E90}' -Protocol UDP -LocalPorts 13700
   ```

3. Run `wsl --shutdown` and open Ubuntu again. This closes everything running in WSL, so save first.

To undo it after the project: `Remove-NetFirewallHyperVRule -Name PacketSprint-TCP` and the same for
`PacketSprint-UDP`. VPN programs can interfere with mirrored mode. Source:
[Microsoft's WSL networking page](https://learn.microsoft.com/en-us/windows/wsl/networking).
We have not tried these steps between two laptops yet.

## Make a change

1. Pick a milestone with no owner (`make todo` lists its work) and put your name in the Owner column
   of [PLAN.md](PLAN.md#7-milestones).
2. Make a branch: `git switch -c m2-countdown`.
3. Write the code and its test. Remove the `TODO` you finished.
4. Run `make test`, and `make debug` before asking for review.
5. Open a pull request. One other person reads it before merging.

Keep `main` working: anyone should be able to clone it and have `make test` pass.

Wire format changes also go in [docs/PROTOCOL.md](docs/PROTOCOL.md), in the same pull request.
New feature ideas go in the parking lot in PLAN.md first.

## Code rules

- C, no libraries beyond the system ones, no warnings from `-Wall -Wextra`.
- Fixed-size arrays, with the size in `config.h`. No `malloc`.
- 4 spaces. A function's brace goes on its own line, other braces on the same line.
- Names are `module_verb`, such as `race_join`. Functions used in one file are `static`.
- Comments explain why, not what.
- Nothing in the server may block. Use `poll()` for waiting and `now_ms()` for time.
- `race.c` uses no sockets and does not call `now_ms()`, so it can be tested without waiting.
- Treat everything from the network as hostile: check length, range and characters.

## When something goes wrong

| Problem | Try |
|---|---|
| `listen: Address already in use` | Another server is running. Stop it, or use `./build/server 14000` |
| `cannot connect` | Is the server running? Right address? See "Play across two laptops" |
| `ERROR NAME_TAKEN` | Choose another name |
| `smoke.py` fails | Run `make clean`, then `make test` |
| Terminal shows nothing you type (from M3) | Type `reset` and press Enter |
| Want to see the traffic | Wireshark with the filter `tcp.port == 13700 or udp.port == 13700` |
