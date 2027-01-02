# Roadmap

The reference is the 32-bit game with Team Sabre installed. Compare the default graphics and gameplay first. Keep visual upgrades optional until the reference runs are reproducible.

## Progress

| Check | Verified | Progress |
| --- | ---: | ---: |
| Maps loaded | 28 of 28 | 100.0% |
| Editor BMS and WAC round trips | 28 of 28 | 100.0% |
| Native LAN opening tests, 90 ticks with two, three and four players | 84 of 84 | 100.0% |
| Native co-op automated completions by roster size | 24 of 81 | 29.6% |
| Campaign Co-op start markers read | 109 of 109 | 100.0% |
| Opening checkpoints exchanged between Linux x64 and Windows x64 under Wine | 28 of 28 | 100.0% |
| BMS rules accepted | 2,867 of 3,197 | 89.7% |
| WAC blocks enabled | 1,384 of 1,397 | 99.1% |
| Campaign missions completed by the automated player | 9 of 27 | 33.3% |
| Full campaign missions verified against retail from start to finish | 0 of 27 | 0.0% |

Weapons Range South is a training map. The 27 campaign missions include 16 in Black Hawk Down and 11 in Team Sabre. Automated players finished Gasoline Alley, Radio Aidid, Valiant Soldiers, Last Stand, Mogadishu Mile, Drug Smuggling Harbor, Attempted Arrest and Kharq Island Infiltration solo and with two, three and four native LAN players. Marka Breakdown also passed solo. No overall parity percentage is available.

## Gameplay checks

These results supplement the ten progress checks above. They do not change the score.

- **Weapon damage**. We measured hits from all 11 campaign primary weapons at six metres and checked starting health for 58 actor types. Head hits with the CAR15 and G3 did triple damage. Longer ranges and other difficulty settings still need testing.
- **Solo deaths**. The camera follows the player to the ground before the results screen appears. We checked an on-foot death at the training range and a mounted death in Marka Breakdown. Camera angles and timing on other vehicles still need checking.
- **Campaign music**. Tests covered all 27 mission scores and 103 zone transitions. In Marka Breakdown, the opening and defeat cues loaded in the same order as in the original game. Exact playback timing is still under review.
- **Saves and playtests**. Checkpoints restored on all 28 maps. All 28 maps also opened in the editor. A separate mounted death test checked that the captured frame matched the playtest.

## Campaigns

BMS coverage measures the share of nonempty event rules accepted at load time. A rule can load and still wait forever for a missing actor or order. The WAC column counts disabled script blocks. Both figures are checked against the test log.

| ID | Mission | BMS accepted | BMS skipped | WAC disabled | Next check |
| --- | --- | ---: | ---: | ---: | --- |
| BH00 | Weapons Range South | 85.0% | 3 | 0 | Walk across each boundary and return before each warning. Check the save count after leaving. |
| BH01 | Marka Breakdown | 98.1% | 3 | 0 | Test Black Hawk boarding and extraction with two to four native LAN players. |
| BH02 | Bandit's Crossing | 93.8% | 11 | 0 | Check group 59 after its last marker and the truck turn after tick 5592. |
| BH03 | River Raid | 73.5% | 39 | 1 | Trace each boat and passenger order through dismount and extraction. |
| BH04 | Gasoline Alley | 100.0% | 0 | 0 | Compare the convoy damage, rear boarding and unlock timing with retail. |
| BH06 | Besieged | 87.2% | 15 | 0 | Survive the opening ride with normal enemy sight. Record civilian losses. |
| BH08 | Radio Aidid | 100.0% | 0 | 0 | Compare ladder speed, tower damage and extraction timing with retail. |
| BH10 | Russian Underground | 86.3% | 20 | 7 | Resolve the seven disabled script blocks and follow the door gun transfer. |
| BH11 | Shattered Palace | 88.0% | 16 | 1 | Trace the first missing event dependency and confirm squad arrival times. |
| BH13 | Diplomatic Immunity | 83.2% | 17 | 0 | Check the escort turn at tick 2538, the player death at 59 seconds and embassy pickups. |
| BH14 | Shore Patrol | 83.0% | 28 | 0 | Compare the minefield directive, mortar impacts and follow-up triggers. |
| BH15 | Irene | 80.4% | 19 | 0 | Compare the airfield orders and flashbang timing at the breach. |
| BH16 | Lost Convoy | 90.8% | 12 | 1 | Record a complete convoy route with a disabled vehicle. |
| BH17 | Valiant Soldiers | 100.0% | 0 | 0 | Compare rescue squad movement and deaths with retail at each pickup. |
| BH18 | Last Stand | 100.0% | 0 | 0 | Compare the convoy arrival and delayed fifth objective with a full retail run. |
| BH19 | Mogadishu Mile | 100.0% | 0 | 0 | Repeat the automated finish manually. Compare squad survival and scoring. |
| BH20 | Aidid Takedown | 90.0% | 7 | 1 | Verify the truck exit, alley approach and final extraction orders. |
| TS01 | Drug Smuggling Harbor | 100.0% | 0 | 0 | Check why squadmates can get stuck on the approach to the pier when the player takes longer shots. |
| TS02 | Jungle Airfield Takedown | 84.2% | 16 | 0 | Clear the camp on foot and destroy both radios without moving the player by script. |
| TS03 | Jungle Raid | 83.0% | 9 | 0 | Compare the river turn at tick 2383, the landing and both voice ranges with retail. |
| TS04 | Attempted Arrest | 100.0% | 0 | 0 | Compare player separation, bridge crossing and pilot pickup with retail. |
| TS05 | Island Villa Assault | 73.5% | 13 | 2 | Check the landing order, release from the minigun and rear ramp exit. |
| TS06 | Kharq Island Infiltration | 100.0% | 0 | 0 | Check whether the landing zone objective can finish while the second gunner is alive in the original game. |
| TS07 | Kharq Island Oil Terminal | 72.4% | 34 | 0 | Trace the first rejected orders and check the terminal approach. |
| TS08 | Doroud Oil Drilling Platform | 87.0% | 17 | 0 | Destroy all launchers and depart without disabling enemy sight. |
| TS09 | Coastal Pipeline Pump Station | 83.7% | 16 | 0 | Check pump station objective order, demolition and retreat. |
| TS10 | Gachsaran Oil Field | 90.9% | 12 | 0 | Compare convoy speeds and waypoint visits through the last stop. |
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
- [x] Measure [campaign weapon damage](native/DAMAGE.md) at six metres and check starting health against original saves.
- [x] Compare [solo death sequences](native/QA.md#solo-death-camera) on foot and at the Humvee gun. Check the transition to the results screen in the editor.
- [ ] Compare camera distance, angle and timing on slopes and in other vehicles. Check when friendly fire ends each mission.
- [ ] Test limb hits, armour, range, difficulty and multiplayer damage. Verify the headshot multiplier on the other nine weapons.
- [ ] Measure recoil, dispersion, blast falloff and ammunition consumption against the original. Check target visibility behind terrain, walls and glass.
- [ ] Record squad spacing, pathfinding, cover choices and target selection with the same initial orders. Include civilians and friendly fire.
- [x] Test [campaign music](native/AUDIO.md#retail-comparison) from local archives and compare the opening and defeat cues in Marka Breakdown.
- [ ] Compare audible cue timing, overlapping music zones and victory transitions in both campaigns.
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

The editor round-trip count records the original tool’s file checks. Track the native port in [OpenBHD Editor](https://github.com/OpenBHD/OpenBHD-Editor).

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
