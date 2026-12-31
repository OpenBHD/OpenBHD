# LAN discovery

List running Delta Force Black Hawk Down games using the LAN IP search request. Tested with the combined 1.4.0.20 installation and Campaign Co-op on the same computer. This tool does not join, host or synchronize a game.

## Build and run

On Windows, use the [x64 Native Tools Command Prompt](../README.md#build-on-windows) in the repository root.

```bat
network\build.cmd
dist\bhd-lan.exe --host 127.0.0.1
dist\bhd-lan.exe --lan --coop
```

On Linux, use a C++17 compiler. The script also builds the Windows executable when MinGW-w64 is present.

```sh
sh network/build.sh
dist/bhd-lan --host 127.0.0.1
dist/bhd-lan --lan --coop
```

Use `dist/bhd-lan.exe` on Windows. The first search queries a server on your computer. Replace the address with a known host to query that computer. The second search broadcasts once on the local network and lists cooperative sessions. Omit `--coop` to include other modes. Running without arguments prints help and sends nothing.

A search lasts up to 1.3 seconds. Results show the sender, elapsed milliseconds to the first reply, mode, dedicated status, occupied player slots, capacity and game name. A cooperative listing alone does not establish that a host has matching mods. The native game menu does not yet use this tool.

## Checks

See the [two-client procedure](qa/README.md) to check retail joins, disconnects and player counts against the native browser.

```sh
sh network/test.sh
python3 -B network/fixtures.py wine dist/bhd-lan.exe
dist/bhd-lan --decode /path/to/reply.bin
```

The first command runs C++ sanitizer checks and Python 3 fixture tests. The optional second command runs the fixture tests against the Windows build under Wine. The fixtures use six synthetic replies and a responder bound only to 127.0.0.1. Stop any server using UDP port 17479 before testing. The tests never use broadcast. The last command reads one 288-byte UDP payload offline. Keep private payloads outside the repository.

## What was measured

The initial query came from the BHD Mods launcher at commit `53d2002`, in `launcher/sessions.hpp`. Its co-op filter required a fixed four-byte reply header. New measurements found additional header variants and a dedicated server slot. The native implementation is independent of the launcher checkout.

The host ran in a disposable Wine prefix on a private display inside a network namespace containing only loopback. In Multiplayer, select LAN IP and Host Game. Choose Serve for dedicated or Serve and Play for a player host. Select the map, set Max Players and start hosting. Query 127.0.0.1 after loading. Each row below represents a separate run with no guests. The counts include the player host when present.

| Host | Mode | Map | Bytes 4 to 7 | Raw slots, occupied | Displayed |
| --- | --- | --- | --- | --- | --- |
| Serve | Deathmatch | Crude City Conflict | 10 10 1c 01 | 17, 1 | 0 of 16 |
| Serve | Team Deathmatch | Crude City Conflict A | 10 10 1c 00 | 16, 1 | 0 of 15 |
| Serve and Play | Team Deathmatch | Crude City Conflict A | 11 11 1d 00 | 14, 1 | 1 of 14 |
| Serve | Cooperative | BH01 Marka Breakdown | 10 10 1d 01 | 5, 1 | 0 of 4 |
| Serve and Play | Cooperative | BH01 Marka Breakdown | 11 10 1d 01 | 4, 1 | 1 of 4 |
| Serve | Cooperative | BH01 Marka Breakdown | 10 11 1c 01 | 4, 1 | 0 of 3 |

Linux x64 and Windows x64 under Wine both decoded all six saved replies and discovered the last two hosts live. The loopback fixture checks the 28-byte query, truncated and oversized replies, and cooperative filtering. Separate computers, real LAN broadcast, additional game modes, password flags and remote player counts remain unverified.

## Wire fields

Send the 28 bytes in `discovery.hpp` to UDP port 17479. Replies from the same port were 288 bytes. Integers below are little-endian. The parser ignores unknown fields and does not infer a map name.

| Offset | Meaning |
| --- | --- |
| 4 | Four bytes matching 10 10 1c 00 after ignoring each low bit |
| 36 | Slot count, including the dedicated server when present |
| 40 | Occupied slots, including the dedicated server when present |
| 44 | Game name, up to 64 bytes ending at the first zero |
| 268 | Mode. 0 is Deathmatch, 1 is Team Deathmatch, 2 is Cooperative |
| 272 | 1 for Serve and 0 for Serve and Play in the six runs |
| 276 | Build value 0x01040014 |

Search results are advisory. The parser rejects other build values, impossible counts and control characters. The CLI escapes non-ASCII bytes because the host's code page is unknown. Each refresh starts empty and retains at most 128 distinct sender addresses.
