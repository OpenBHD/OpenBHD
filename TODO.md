# Roadmap

The reference is the 32-bit game with Team Sabre installed. Compare the default graphics and gameplay first. Keep visual upgrades optional until the reference runs are reproducible.

## Progress

| Check | Verified | Progress |
| --- | ---: | ---: |
| Maps loaded | 28 of 28 | 100.0% |
| Editor BMS and WAC round trips | 28 of 28 | 100.0% |
| Native LAN opening tests, 90 ticks with two, three and four players | 84 of 84 | 100.0% |
| Native co-op automated completions by roster size | 3 of 81 | 3.7% |
| Campaign Co-op start markers read | 109 of 109 | 100.0% |
| Opening checkpoints exchanged between Linux x64 and Windows x64 under Wine | 28 of 28 | 100.0% |
| BMS rules accepted | 2,730 of 3,197 | 85.4% |
| WAC blocks enabled | 1,376 of 1,397 | 98.5% |
| Campaign missions completed by the automated player | 1 of 27 | 3.7% |
| Full campaign missions verified against retail from start to finish | 0 of 27 | 0.0% |

Weapons Range South is a training map. The 27 campaign missions include 16 in Black Hawk Down and 11 in Team Sabre. Mogadishu Mile is the only unmodified campaign mission completed by the automated player. No overall parity percentage is available.

## Campaigns

BMS coverage measures the share of nonempty event rules accepted at load time. A rule can load and still wait forever for a missing actor or order. The WAC column counts disabled script blocks. Both figures are checked against the test log.

| ID | Mission | BMS accepted | BMS skipped | WAC disabled | Next check |
| --- | --- | ---: | ---: | ---: | --- |
| BH00 | Weapons Range South | 85.0% | 3 | 0 | Walk across each boundary and return before each warning. Check the save count after leaving. |
| BH01 | Marka Breakdown | 88.3% | 19 | 0 | Check event 115, the first casualty and event 35 in the ambush. |
| BH02 | Bandit's Crossing | 91.5% | 15 | 0 | Check group 59 after its last marker and the truck turn after tick 5592. |
| BH03 | River Raid | 59.2% | 60 | 1 | Trace each boat and passenger order through dismount and extraction. |
| BH04 | Gasoline Alley | 93.8% | 9 | 0 | Compare the Humvee ambush, vehicle damage and squad regrouping. |
| BH06 | Besieged | 87.2% | 15 | 0 | Survive the opening ride with normal enemy sight. Record civilian losses. |
| BH08 | Radio Aidid | 100.0% | 0 | 0 | Follow the generator objective through the final win and loss branches. |
| BH10 | Russian Underground | 86.3% | 20 | 7 | Resolve the seven disabled script blocks and follow the door gun transfer. |
| BH11 | Shattered Palace | 87.2% | 17 | 1 | Trace the first missing event dependency and confirm squad arrival times. |
| BH13 | Diplomatic Immunity | 80.2% | 20 | 3 | Check the escort turn at tick 2538, the player death at 59 seconds and embassy pickups. |
| BH14 | Shore Patrol | 83.0% | 28 | 0 | Compare the minefield directive, mortar impacts and follow-up triggers. |
| BH15 | Irene | 80.4% | 19 | 2 | Check the initial airfield orders and both disabled script branches. |
| BH16 | Lost Convoy | 87.8% | 16 | 1 | Record a complete convoy route with a disabled vehicle. |
| BH17 | Valiant Soldiers | 89.8% | 13 | 1 | Play through the four rescues with combat and compare the extraction at event 114. |
| BH18 | Last Stand | 99.4% | 1 | 0 | Destroy both mortars and extract with normal combat and no repositioning. |
| BH19 | Mogadishu Mile | 100.0% | 0 | 0 | Repeat the automated finish manually. Compare squad survival and scoring. |
| BH20 | Aidid Takedown | 88.6% | 8 | 1 | Verify the truck exit, alley approach and final extraction orders. |
| TS01 | Drug Smuggling Harbor | 89.4% | 7 | 0 | Compare the helicopter turns and landing after tick 1328. |
| TS02 | Jungle Airfield Takedown | 81.2% | 19 | 0 | Clear the camp on foot and destroy both radios without moving the player by script. |
| TS03 | Jungle Raid | 41.5% | 31 | 2 | Resolve both WAC blocks and compare jungle movement and visibility. |
| TS04 | Attempted Arrest | 89.7% | 7 | 0 | Follow the target vehicle, verify arrest conditions and test escape. |
| TS05 | Island Villa Assault | 73.5% | 13 | 2 | Check the landing order, release from the minigun and rear ramp exit. |
| TS06 | Kharq Island Infiltration | 91.5% | 13 | 0 | Follow the squad into the water and board the RHIB without assistance. |
| TS07 | Kharq Island Oil Terminal | 67.5% | 40 | 0 | Trace the first rejected orders and check the terminal approach. |
| TS08 | Doroud Oil Drilling Platform | 85.5% | 19 | 0 | Destroy all launchers and depart without disabling enemy sight. |
| TS09 | Coastal Pipeline Pump Station | 83.7% | 16 | 0 | Check pump station objective order, demolition and retreat. |
| TS10 | Gachsaran Oil Field | 87.9% | 16 | 0 | Compare convoy speeds and waypoint visits through the last stop. |
| TS11 | Rebel Mountain Stronghold | 73.3% | 23 | 0 | Check the gunship route, targeting and final stronghold objectives. |

### Mission acceptance

- [ ] Capture a reference run from briefing to results with the game version, loadout, difficulty, input timings and mission ID recorded.
- [ ] Log each rejected trigger and action with its event index, operands and dependent rules. Start with individual route orders in River Raid and Valiant Soldiers. Check group orders, duplicate markers, occupants and missing recipients separately.
- [ ] Resolve disabled WAC branches with tests for both outcomes. Check repeats, timer resets, delayed actions and event dependencies. Never award a win by ignoring an unknown prerequisite.
- [ ] Complete each mission with stock enemies, normal damage, no teleports and no scripted kills. Compare objectives, dialogue, checkpoints, failure conditions, extraction and final scores.
- [ ] Replay each loss condition and restart. Verify that health, vehicle seats, navigation, timers and pending dialogue reset.

## World and HUD

- [ ] Match reference frames at 1024 by 768 before testing widescreen, ultrawide and 4K. Record the same camera pose, pitch, stance, game time and field of view.
- [ ] Compare the large map and radar at known coordinates. Check friendly units, vehicles, buildings, mission markers, heading, elevation arrows and zoom.
- [ ] Align health, ammo, compass, warnings, objective history and damage indicators. Verify long lines at each aspect ratio.
- [ ] Compare terrain height, collision, vegetation density, sky transitions, fog, shadows and night vision. Check crocodile placement, movement and attacks in Team Sabre.
- [ ] Compare waterlines at rest and in motion. Test boat draft and roll, player buoyancy, wakes, entry spray, swimming, underwater visibility and boarding. Suppress dust on wet and paved surfaces.
- [ ] Verify cockpit views, ramps, mounted guns, seat changes, fast ropes and dismount clearance. Prevent boarding in motion and premature takeoff.

## Weapons and combat

- [ ] Compare every issued weapon in idle, aim, fire, reload and switch sequences. Check hand bones, sleeves, iron alignment, scope orientation, near clipping and magnified field of view.
- [ ] Measure recoil, dispersion, hit damage, blast falloff and ammunition consumption against the original. Check target visibility behind terrain, walls and glass.
- [ ] Record squad spacing, pathfinding, cover choices and target selection with the same initial orders. Include civilians and friendly fire.
- [ ] Compare radio priority, speech timing, gunfire loops and water sounds by ear. Log missing assets separately from playback failures.

## Game shell and compatibility

- [x] Open the title menu, select a mission and pause a session on Linux and Windows under Wine. Compare label placement at 1024 by 768.
- [x] Add OpenGL presentation for CPU scenes and selectable sound modes.
- [x] Exercise 32 native competitive peers on a fixed roster. Verify 2 to 4 player co-op openings separately.
- [ ] Compare every equipment, difficulty, key binding, audio and video control with retail. Test cancel, persistence, focus and physical surround output.
- [ ] Profile the slowest rendered client in a 32-seat session. Measure simulation progress separately from packet send rate.
- [ ] Test the Pterodactyl egg on Wings and document service restarts and persistent bans.
- [ ] Verify desktop crash review on clean Windows hardware and check disabled builds without submitting events.
- [x] Exchange native quicksaves between Linux x64 and Windows x64 under Wine. Compare restored openings with continuous play on each map.
- [x] Read original BMX mission metadata and check the action table in BH01, BH02 and TS01. Test selected weapon counters through retail load and save.
- [x] Show nine slots with timestamps and previews. Read each mission's save limit and report the unused count on the results page.
- [ ] Resume original saves with all mission state intact. Verify native exports in the 32-bit game and compare slot timestamps and previews after each round trip.
- [ ] Save and restore player and AI state, script clocks, objectives, vehicles, projectiles and random state. Verify a mid-mission reload against continuous play. Keep retail profiles untouched.
- [ ] Test native Windows on a clean machine and Wine on Linux. Cover paths with spaces, missing expansion data, focus changes and clean shutdown.
- [ ] Document the asset override order. Test Campaign Co-op and Weapons Overhaul individually and together. Identify any 32-bit dependencies that need native counterparts.
- [x] Discover retail LAN sessions with the standalone [server browser](network/README.md).
- [x] Read the installed Campaign Co-op mission files and verify the start markers, terrain heights and script data.
- [ ] Implement in-game discovery, joining, state synchronization and disconnect handling. Verify movement, hits, deaths, spectator view, revives and objectives with two, three and four players. Test latency, packet loss and rejoining.

## Mission editor

- [x] Open and save copies of installed campaign missions without changing untouched BMS or WAC bytes.
- [x] Edit placed objects, player starts, areas, event records and scripts. Preview the installed terrain and models in 3D.
- [x] Playtest a loose mission in the x64 client. Support live browser inspection, validation and viewport capture over opt-in MCP.
- [x] Add terrain brushes, water level, waypoint placement, voice cues and camera tracks for native projects.
- [x] Add a mission overview, second camera, separate windows, preview lighting and native performance measurements.
- [x] Inspect static preview geometry, paint texture tiles and edit PCM dialogue.
- [x] Import static GLB, embedded glTF, OBJ, STL and ASCII PLY models. Author PBR materials and rigid preview tracks. Verify browser and MCP round trips.
- [x] Select and transform groups, place saved compounds and draw repeated static objects along a path.
- [x] Inspect actor state, event predicates and objective progress at native simulation breakpoints.
- [x] Resolve versioned visual overrides and play a packaged mission using static GLB and PNG replacements.
- [ ] Support new collision shapes and animated rigs. Check vehicle seats and attachment points on replacement models.
- [ ] Compare preview weather and lighting against each installed environment in the client.
- [ ] Validate object references after deletions. Add names and field descriptions for each verified event opcode.
- [ ] Verify edited missions in a separate retail installation. Compare actor placement, vehicle seats, script firing times and objective transitions.

## Mod support after baseline verification

- [ ] Define a versioned manifest for each mod with an ID, engine version, dependencies and load order. Show conflicting file overrides before launch.
- [ ] Mount each mod as a separate directory. Restore the stock game when all mods are disabled. Keep campaign progress and settings separate for incompatible mod sets.
- [x] Report disabled events, binary offsets and WAC lines for loose maps without installing them.
- [x] Trace native save playback by input and compare original event flags against neutral runs.
- [ ] Expose mission triggers, objectives, inventory, vehicles, player slots and HUD events through documented interfaces. Build examples for a new objective and a weapon attachment.
- [ ] Add import checks for mesh units, bone names, animation timing, material slots, collision shapes and texture formats. Report the exact asset and failing field.
- [ ] Compare mod versions and content hashes before joining a server. Verify that a mismatched client cannot enter a running mission.
- [ ] Maintain a compatibility list for original mission files, loose assets and tools. Track native replacements for mods that rely on 32-bit DLLs or fixed addresses.

## Rendering after baseline verification

- [ ] Compare scripted particle timing and opacity with retail. Check target effects through scopes, in water and behind scenery. Add oil slicks and burning debris.
- [ ] Keep the CPU renderer as a reference. Profile terrain, characters, transparent effects, water and the second scope camera separately.
- [x] Connect Windows and Linux to the shared Vulkan renderer. Keep scene color and depth on the GPU through the foreground and HUD passes.
- [ ] Move terrain visibility, shadow casting, wave field generation and mesh transforms off the CPU. Measure upload bandwidth on large maps and lower memory use at 4K.
- [ ] Compare GPU and CPU output before enabling optional filtering, SMAA, HDR lighting, ambient occlusion, bloom and physically based materials.
- [ ] Review higher resolution models and textures by asset family. Preserve original dimensions, collision, bone weights, attachment points and animation timing.

## Reproducing a check

Run from the repository root with `game` set to the installed game directory.

```sh
sh native/test.sh "$game" > /tmp/bhd-test.log
python3 native/check_roadmap.py /tmp/bhd-test.log
sh native/capture.sh "$game" /tmp/bhd-range --classic --detail BH00
sh native/capture.sh "$game" /tmp/bhd-flight --classic --detail TS02
sh native/capture.sh "$game" /tmp/bhd-mile --classic --detail BH19
```

Keep raw images, traces and game data outside Git. Record the commit, environment, inputs, observed result and remaining differences in [QA](native/QA.md). Mark controlled probes separately from full playthroughs.
