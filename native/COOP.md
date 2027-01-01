# Native LAN co-op

Use matching x64 builds and game data on a trusted LAN. Each player needs a local installation. This protocol is separate from retail multiplayer and its server list.

## Start a session

From the main menu choose **Multiplayer**. Set the mission, player count and revive rule, then choose **Host Co-op**. On another machine type the host IPv4 address and port, then choose **Join LAN**. The same join option works for dedicated deathmatch and team deathmatch servers. Hold Tab for scores.

The host chooses a mission code and the total number of players, including the host. This example starts Marka Breakdown with three players.

```bat
BHD64.exe --host "C:\Games\Delta Force Black Hawk Down" BH01 3
```

Each guest enters the host's IPv4 address. Replace the example address with your host's address.

```bat
BHD64.exe --join "C:\Games\Delta Force Black Hawk Down" 192.168.1.45
```

The default port is TCP 17480. For a different port, append the same port number to both commands. Restrict inbound access to your private LAN. The connection has no authentication or encryption.

The host waits for all two to four players before starting the clock. The top bar shows the roster and health. A dead player watches a surviving teammate. Press Esc and choose Disconnect to leave. The menu releases local input while the match continues. A disconnect ends the match for everyone. Start a new session to change missions or restart. Campaign saves are disabled.

## Optional revives

Revives are off by default. To enable them, the host adds `--revive`. Guests use the normal join command. Everyone needs a build with native protocol revision 2.

```bat
BHD64.exe --host "C:\Games\Delta Force Black Hawk Down" BH01 3 --revive
```

Stand within 2.25 metres of a fallen teammate and **hold H for three seconds**. The HUD shows the nearest eligible player and progress. You both need to be on dry ground, clear of vehicles and with an unobstructed path between you. Moving, firing, reloading, taking damage or releasing H resets progress. The revived player returns to their own view with 40 health and their existing ammunition.

A fallen player watches the first surviving teammate. If everyone goes down, the team cannot revive. A scripted mission failure still ends the session.

## Maps

When available, the client reads the matching BMS and WAC in `CampaignCoop\LAN`. Otherwise it loads the retail campaign archives. All peers must use matching mission files. Single-start missions, including Jungle Airfield, use staggered offsets near the original start. Check for blocked spawns in confined spaces.

For a custom map, append `--map "D:\Missions\Trial.bms"` on every machine. An optional WAC path follows the BMS path. With no explicit WAC, the client checks the adjacent file and the HostScripts directory. The host's mission code selects the base assets and mission conventions. Place a separate start for each player. The network never distributes files.

For editor missions copy the entire project to each player. The custom map check includes terrain edits, camera tracks and referenced voice files. The opening sequence holds the simulation until the shared intro time expires. Individual players cannot skip it in LAN play.

## Simulation and limits

The host validates movement and button inputs, assigns slots and controls the time step. It sends the accepted input set plus position, heading, health and ammunition snapshots. Each client runs the same ordered simulation. The client stops if its event latches or sampled world positions disagree with the host. Slow peers slow the game. No host migration, rejoin, or late entry is available.

Movement, rifle fire, health and animations are per player. AI and mission scripts advance once per team tick. A living teammate can trigger an area, but single-player interactions such as camera cues, waypoint progression and many vehicle orders still use the first living player. Mounted gun control is reserved for the host. Vehicle seats, explosives, scripted insertions and completion conditions need mission-specific testing. There are no automatic respawns.

## Automated checks

Run the Linux loopback harness with both campaigns installed. The optional mission codes narrow the run. The jobs setting controls concurrent sessions, each of which starts two to four processes.

```sh
sh native/coop_test.sh "$game" BH00 TS01
sh native/coop_test.sh "$game" --jobs 4
```

The harness also runs two synthetic two-player cases on Weapons Range South. These force a casualty on both peers to test spectating with the default rules and with revives enabled. The enabled case checks distance, a vehicle exclusion, an interrupted hold and recovery of both a guest and the host. The disabled case verifies that holding H cannot restore a player.

The opening test passed 84 of 84 sessions with Campaign Co-op installed. Each of the 28 maps ran with two, three and four processes for 90 ticks. Each process issued movement, firing and reload controls and rendered one frame. The harness compared final event counts, coordinates, health and ammunition across peers. A synthetic area test covers a guest crossing a trigger and a dead guest being ignored. Two Windows clients also ran under Wine on Weapons Range South, including movement and disconnect handling. These checks do not establish full campaign completion, Windows hardware performance or compatibility across different machines.

### Mogadishu Mile completion

Run the full BH19 escort with separate Linux processes on loopback TCP. Each player uses the route and sight decisions from `mile_replay.hpp`, adapted to ordinary network movement, aim, trigger and reload controls. The test uses 100 ms simulation ticks, default rules and no revives.

```sh
python3 -B native/coop_mile.py "$game" --mission BH19 --jobs 3
```

The installed Campaign Co-op mission `ccbh19.bms` and its WAC ran without changes. All nine processes reported victory, three completed objectives, five surviving vehicles and the same 47 triggered events. The test compares final player health, ammunition, convoy health and event IDs between peers in each session.

| Players | Mission time | Final health in slot order |
| --- | --- | --- |
| 2 | 419.9 s | 0, 100 |
| 3 | 419.4 s | 46, 100, 100 |
| 4 | 419.8 s | 46, 100, 100, 100 |

In early attempts, players reached the corner together. An RPG launch from SSN 54 at tick 2189 was followed by a blast at tick 2200 that killed the entire two- and three-player teams. The controller now spaces departures from the regroup point by 1.5 seconds. In the two-player replay the host died and the guest finished the mission while the host process continued running. This test covers shared simulation and results. It does not exercise live human controls, rendering or play over a physical LAN.

### Drug Smuggling Harbor completion

Install Campaign Co-op and run the TS01 replay from the project root.

```sh
python3 -B native/coop_mile.py "$game" --harbor --jobs 3
```

Each process controls one player from the insertion helicopter to extraction. The team regroups at the rail and rides the boat for 35.5 seconds together. The host plants both charges. Every process checks all six objectives, the boat spacing, both destroyed hulls and the final victory. The runner compares the results, including event IDs, player positions, health and ammunition.

| Players | Mission time | Final health in slot order |
| --- | --- | --- |
| 2 | 734.0 s | 46, 64 |
| 3 | 733.6 s | 46, 82, 82 |
| 4 | 733.7 s | 82, 100, 100, 82 |

Linux x64, Windows x64 under Wine and mixed sessions matched over loopback TCP. The mixed tests used a Windows host for three players and a Linux host for two and four players. The three AI squad members died during the pickup timeout. The original extraction trigger ends the mission when the first player enters the zone. The other players finished within 18 metres of the pickup marker. The separate scene test checks that all three AI soldiers can board on a faster approach.

### Kharq Island Infiltration

Install Campaign Co-op and Team Sabre. Run `sh native/coop_test.sh "$game" TS06 --jobs 1`. Look for three lines starting with `kharq`. Without the Campaign Co-op map, only the shorter checks run.

The host operates the boat gun and plants charges. The other players cover the landing with rifles. Each process checks the boarding positions, player survival, resupply, all three objectives and both helicopter departures. The runner compares health, ammunition, positions and event history across peers.

The four-player replay switches from 20 Hz to 10 Hz for the last 11 seconds of the approach. At a steady 20 Hz, the AI squad died before landing in the runs tested. All three teams use 10 Hz inland. These are automated Linux loopback tests with matching OpenBHD builds.

### Gasoline Alley

Install Campaign Co-op and run `sh native/coop_test.sh "$game" BH04 --jobs 3`. The three lines starting with `alley` report each player's health, truck, position in centimetres and ammunition. The runner compares these values and the triggered events across peers.

The host fires the Humvee gun and handles the explosives. Passengers cover the approach with rifles. All players board the same truck through the rear step. The replay waits in cover until 331.5 seconds on the mission clock. A fixed wait after arrival put the four-player team ahead of the convoy.

## Dedicated host

The [dedicated server](https://github.com/OpenBHD/OpenBHD-Server) runs the simulation without occupying a player slot. Start the server before connecting any players. Every player uses the same `--join` command described above. Build the client and server from matching engine sources. Clients that predate the dedicated lobby option cannot take the lead slot.

On Linux, the dedicated host and QA clients agreed on final simulation state after 90 ticks for all 28 maps with two, three and four players. These 84 opening tests used loopback networking and revives enabled. They do not establish full mission completion or compatibility with the original game.

## Update rates

The dedicated host defaults to 40 Hz. Pass `--rate 32`, `--rate 64` or `--rate 125` to set a different target. The host waits for input from every player before simulating a frame. Latency and slow clients can reduce the observed rate. These settings use the OpenBHD protocol only.

Vehicles follow a 60 Hz simulation. The client interpolates route positions between ticks while rendering a co-op scene. At 125 Hz, 260 out of 500 raw position samples repeated in a four-second test of the lead helicopter in TS01. With interpolation, none repeated. The helicopter travelled 85.8 metres in both runs. This measures movement along one route, not latency or a complete mission.
