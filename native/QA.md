# Native parity checks

Run `sh native/test.sh` for synthetic checks with AddressSanitizer and UndefinedBehaviorSanitizer. Give it the game directory for the installed archive checks. Use `BHD64.exe --verify GAME_FOLDER` to compare the Windows parser output with the Linux reader.

The installed checks compare object counts, event totals, player starts, terrain heights and trigger, action and WAC bytes against Python. They load the first-person meshes and firing sounds for 11 primary weapons, render two frames at each of 28 starts and exercise shots against a retail BH00 target with and without an intervening ridge.

Short commit IDs in older test notes refer to pre-public builds. All captures used local game data.

## Standalone build

A clean archive of 6b96ba0 built outside the game directory on Linux with MinGW-w64. The resulting Windows x64 client under Wine produced the same 28 verification rows as the Linux reader. Both classic and enhanced clients opened Weapons Range South on a private display. The 28 Linux opening traces matched the previous Windows x64 traces after normalizing line endings. These traces stop at death or 60 seconds.

The UCRT64 tool selection was exercised on Linux with MinGW-w64 tools named `g++` and `windres` and an output directory containing a space. Its executable produced the same 28 verification rows under Wine. MSYS2 and the Windows desktop still need testing on a Windows machine.

## Sky projection and fog

Capture the same missions twice. Use `--classic --opening` before the change and `--classic --sky` afterwards. The second pass writes a grayscale mask of world pixels with zero depth before the first-person pass. Supply a 1024 by 768 retail PNG for each mission, named by ID.

```sh
maps=$(cd native && python3 -B -c 'from review_radar import CODES
print(*CODES)')
sh native/capture.sh "$game" "$after" --classic --sky $maps
python3 -B native/review_sky.py "$retail" "$before" "$after"
```

The new projection centres the cloud plane on the camera. Columns in the original texture run south and rows run east. The test checks both axes and the same angular sample at three times the resolution. Fog visibility and motion remain estimates.

The comparison uses rows 0 through 334 and requires at least 5,000 unoccluded world pixels. The mask does not exclude particles or mismatched retail geometry. The mean of the 25 per-map errors fell from 27.83 to 19.71 levels per RGB channel. Four views got worse, BH03, BH16, TS02 and TS04. BH16 still has a bright low cloud layer. Cabin and camera differences affect the other three. BH18, BH20 and TS09 had too little visible sky.

All 28 classic frames were identical with and without mask capture on Linux. Windows x64 under Wine matched 27 of 28 Linux classic openings. One TS05 radar pixel differed by up to two channel levels. The enhanced TS11 capture matched. Enhanced BH00 differed on 260 weapon pixels by up to 16 levels.

## Radar calibration

Generate each panel in a fresh directory. Copy only the generated mission files into a disposable retail installation. Open Weapons Range South in Instant Action without moving the mouse. Compare the 1024 by 768 radar with the predicted contact centres in `contacts.tsv`.

```sh
python3 -B native/radar_probe.py "$game" /tmp/bhd-objects
python3 -B native/radar_probe.py "$game" /tmp/bhd-equipment --panel equipment
python3 -B native/radar_probe.py "$game" /tmp/bhd-vehicles --panel vehicles
python3 -B native/review_radar.py "$retail" "$before" "$after"
```

The original panel moves 18 objects. The other panels substitute model IDs and set the team byte to zero. A placement can still inherit properties from its original record. Verify the result in an unmodified mission before assuming the same tint everywhere.

The retail range showed green supply icons, a blue flag, three A markers, lettered gun positions and no outlines on the two small slum huts. Trucks with parked or wrecked models were absent. The new icons use the installed TSD atlas. The projection, rotation and icon sizes are estimates.

Use the same 28 neutral opening captures as the opening review below. The comparison stops on missing files, wrong resolution or changes outside the radar region. In the isolated radar pass, mean absolute channel error inside the 84-pixel radius fell from 17.771 to 13.437 in BH00 and from 10.057 to 9.830 across the full set. TS01 rose from 7.508 to 7.510. These figures include the terrain and background visible through the radar.

## Weapons Range South

```sh
sh native/capture.sh "$game" /tmp/bhd-range --classic --detail BH00
```

For the retail check, move the four mission boundaries 500 metres east in a disposable copy. Leave the player and event table unchanged. The original 32-bit game shows the three exit messages, hides the weapon and HUD, tightens the view and awards all eight objectives. Three delayed listeners reference an absent waypoint and have no actions. They remain unavailable as dependencies.

The native replay shifts the same boundaries in memory. It checks the messages at 6, 21 and 31 seconds, then checks that the mission ends at 34 seconds with eight objectives. The five frames matched between Windows x64 under Wine and Linux x64. The original showed one unused save. The native results page now subtracts the slot number from the authored limit. The closing lens is estimated from the tower and flag.

## December 2026 development run

Linux x64 sanitizer tests passed. A Windows x64 client ran under Wine 11.23 on a private Xvfb display. BH00 firing, aiming, reloading, map toggling and switching to BH01 were exercised. The Windows client also fired the mounted gun, followed the BH02 boat and jumped to the dock with E. Additional runs covered the BH10 door gun and rooftop exit, then the BH20 truck ride and alley exit. Screen captures and parser output stay outside Git. In BH06 the player died during the convoy ride. F5 restored the starting position, health and mounted reticle. Shot playback has not been auditioned.

| Observation | Result |
| --- | --- |
| Static and vehicle instances | 26,303 across 28 maps, including 906 in BH00 |
| Character and animal placements | 4,294 across 108 item types and 91 GPP files |
| Initial passengers | 144 placements associated with a carrier |
| Training target geometry | 74 placements in BH00 |
| BMS event rules skipped | 638 |
| WAC blocks disabled | 22 |
| Carrier starts | 20, including 8 mounted guns |
| Route tests with carrier displacement | 20 of 20 |
| Retail text | 28 briefings, 171 objectives, 119 loss conditions |
| Weather assets | 31 cloud maps across 20 presets |
| Native missions completed by an automated player | 1 (BH19) |

The placement count includes repeated static meshes. The BMS record count includes editor markers and sound sources, so the ratio does not measure map completion. Script tests cover selected triggers, variables, conditional branches and weather fades. They do not establish timing parity. Most maps still have unsupported actions and incomplete combat simulation.

## Mission events

The two campaigns have 3,197 nonempty BMS rules. The interpreter accepts 2,635. The remainder includes unsupported actions, unresolved dependencies and terminal events blocked to avoid crediting a partial mission. A missing dependency blocks the outcome. Explicit player death can still trigger a scripted loss. A rule accepted at load time can still wait indefinitely for an order or condition.

MED 2.06b identifies route 125 as Go To SSN and 127 as Go To Player. The infantry stop distances are estimates. Route 126 follows a single living group leader on a numbered path. Blue Players use the local player as their leader on foot. Ambiguous leaders, scripted passenger exits and changes of group remain incomplete. The group waypoint trigger fires when any member arrives. See page 32 of the [mission editor manual](https://www.scribd.com/document/863761691/Delta-Force-Black-Hawk-Down-Mission-Editor-Manual). A teleport uses marker type 6088 and the destination number, which differs from the marker's serial number. The interpreter rejects a missing or ambiguous destination. In TS08 the two initial redirects assign units 2523 and 2525 to routes 7 and 8. Event 36 blinds group 14 until event 13 restores sight.

Run a fixed input trace with the installed data. Use `--classic --watch` instead of `--trace` for matching 1024 by 768 frames. The optional review page needs Pillow and one retail capture named after each mission, such as `BH01.png`.

```sh
sh native/capture.sh "$game" /tmp/bhd-trace --trace BH01 BH14 TS08
sh native/capture.sh "$game" /tmp/bhd-review --classic --watch BH01 BH14 TS08
python3 -B native/review_campaign.py /tmp/retail /tmp/bhd-review /tmp/openings.html
```

The TSV records the initial 16 ms frame, then samples every 50 ms. It records each event index once, including when several events share one frame. Audio rows are requests. They do not establish audible playback. In the 28 native starts at f48b63f, 250 event indices fired across the maps, with 109 BMS dialogue requests, 24 SSNwave requests and 38 SSNradio requests. BH14 marked the landing complete at 39.216 seconds and showed the minefield directive. These are native timings only.

## Waypoint height indicator

In a disposable 32-bit Radio Aidid mission, vary only the elevation of Alpha (marker 1338 on route 1). The terrain and the player start are at 35 metres. Restart after each edit. Use X to crouch and Z to go prone. Compare the line and the symbol to the left of the radar.

| Posture | Blue below | Green at | Orange above |
| --- | --- | --- | --- |
| Standing | -1.15 m | -1.10 m and +2.85 m | +2.875 m |
| Crouching | -1.80 m | -1.50 m | +2.50 m |
| Prone | -1.85 m | -1.80 m and +2.15 m | +2.20 m |

Values are sampled offsets from the floor. The native thresholds interpolate between observations. The mounted height is estimated from TS10. The HUD test checks rendered pixels at 1024 by 768 and 1720 by 720. Jungle Raid uses the retail fallback text for an unnamed marker.

The indicator state agreed in 27 of 28 paired opening frames. The TS02 retail frame showed Alpha while the native capture at 4.016 seconds had already hidden it. The navigator test checks the hide order at four seconds. A second 32-bit run timed from Space showed the briefing fading at 3 seconds, Alpha visible at 3.5 through 6 seconds and hidden by 7 seconds. The simulation clocks were not synchronized. The retail distance decreased by 60 metres between 4 and 6 seconds. Before the flight correction below the native approach covered about 38 metres horizontally in two seconds. In River Raid both 30-second frames now show a blue arrow at 161 metres. The passenger symbols and cabin lighting still differ.

## Waypoint lists and Jungle Airfield Takedown

```sh
sh native/capture.sh "$game" /tmp/bhd-circuit --classic --detail TS02
```

The capture follows the original aircraft for 95 seconds without input or changes to enemy vision. It checks two passes into the holding pattern, logs grid coordinates and records ten frames. The first marker after the turn was active at 54 and 89.2 seconds in both x64 builds. All ten Linux and Windows frames matched byte for byte. Windows was tested under Wine.

The 32-bit campaign run used Space to start the clock. The briefing faded for roughly three seconds. Comparing retail seconds 4 through 98 with native seconds 1 through 95 gave 74 matching radar cells. The remaining 21 were adjacent cells. This sequence was used to calibrate flight speed, so it is not an independent validation. The multiplier of 1.52 and turn model apply only to the two TS02 transports on routes 1, 4 and 7. Heading, damage and timing still differ. Native health was 28 at 95 seconds. This passive run ends before camp clearance.

The v17 list table identifies 325 return legs across 25 missions and 60 forward links that skip missing numbers. The route tests check gaps, one-way lists, overlapping points, invalid references and repeated patrols. These counts describe authored links. Many routes only activate later in a mission.

Two Windows opening traces changed relative to d3136bc. TS02 issued the camp objective at 58.866 seconds. In BH04 the Humvee advanced from point 1 to 3 on route 2 and event 13 fired at 49.466 seconds. The idle player died at 55.566 seconds. The earlier vehicle stopped before the ambush.

## Jungle Airfield Takedown

The TS02 detail command above also runs a controlled transfer. In a disposable 32-bit mission, replacing two infantry orders in event 5 with kill orders for groups 9 and 10 allowed the helicopter to land. Event 12 also checks group 11, which has no members. The radio objective appeared about 91 seconds after Space. A second probe removed the radios by script while the player stayed aboard and confirmed departure. Retail movement allowed a walk out of the cabin. Native uses E.

The native replay uses the same two infantry substitutions. It dismounts at 94.5 seconds, places the player inside the radio room, fires at both radios and returns the player to the exit spot. It checks the objective changes, boarding, takeoff and second landing through 205 seconds. It skips the firefight and the walk between locations. Radio and technical damage values are provisional.

All 15 Windows x64 captures under Wine matched Linux x64 byte for byte. The retail views still differ in rotor dust, lighting, weapon pose and radar symbols. Of 28 Windows opening traces through one minute or death, only TS02 changed since 5ee81e9. Event 3 now starts the technicals at 50.766 seconds.

The landing frames now show dust emitted below each rotor over dry ground. The effect uses the blade radius from the aircraft mesh and terrain heights around the disc. It treats all dry surfaces alike, including paved areas. The impact tests check altitude, submerged terrain, depth occlusion, repeated drawing and expiry. The native cloud is thinner than in the retail capture.

## Scripted landings

```sh
sh native/capture.sh "$game" /tmp/bhd-flight --classic --detail BH03 TS01 TS11
```

These replays disable enemy vision, follow the original route and try to exit every half second starting at 25 seconds. They check the landing gear height and the player position after leaving. River Raid also checks departure on route 41. The exterior frames use an observer camera. These are controlled tests of the insertion only.

In the 32-bit River Raid campaign run, the radar showed rows 9, 5, 0, -2 and -3 at 3, 10, 20, 25 and 30 seconds after leaving the briefing. BHD64 showed 8, 5, 0, -2 and -3. Both showed 161 metres to Alpha by 30 seconds. The native 60 Hz trace logged the landing order at 26.166 seconds and the new objective at 29.466 seconds. The approach speed multiplier of 1.42 applies only to aircraft 87 on route 40. Its camera uses standing eye height above the cabin floor. Fog, pilot pose, rifle position and radar symbols still differ.

The Windows opening traces changed in BH03, BH10, BH15 and TS02 relative to a477350. TS02 now starts the takeoff dialogue. These traces stop at death or one minute. The new landing and departure commands made 68 more rules eligible across 12 missions. Eligibility alone does not demonstrate execution.

## Team Sabre helicopter insertions

Run these captures with the original archives.

```sh
sh native/capture.sh "$game" /tmp/bhd-transfer --classic --detail TS05 TS06
```

In TS05 the aircraft stops about two metres above the sea. The native objective changes at about 63 seconds. The retail run showed the new order at 66 seconds. Backing away releases the minigun and restores the M60. The regression turns toward the tail and walks down the ramp into the sea. The final gun heading differed by 18 degrees between runs. Rotor wash, the sky and the underwater view still differ.

In TS06 the ramp starts opening at 47.8 seconds. Three soldiers cross the deck and swim to the RHIB. The regression checks the first twelve events, the boat route and the passengers at 100 seconds. The capture waits another ten seconds before walking to let the squad leave first. It turns toward the bow marker before using the .50 Cal. The capture ends on the boat.

The scene test continues through the landing at 20 Hz. The player covers the approach with the bow gun. A moving RHIB must refuse the exit action. Once it stops, soldiers 264 and 265 leave the boat on foot route 2. At tick 3520 the player releases the gun, uses the board key to climb over the tube and swims around the bow. Turning straight back toward the hull can start another climb.

From tick 3840 the player covers the last swimmer against fire from the patrol boat. The RHIB leaves on route 65 after the player reaches area 16. Event 38 fires at tick 4049 with 64 health left.

The replay switches to 10 Hz and heads south of the ridge, stopping to fire and moving during reloads. It estimates the next position of a moving defender from two consecutive observations. At area 6, events 58 and 59 assign routes to 16 surviving members of four groups and jeep 2050. Soldier 265 must survive.

The player passes supply box 844 on the way to area 13. The loss of gunner 2051 triggers event 61 and destroys the jeep. At inland step 1,310 event 62 confirms the player is inside the area and groups 14, 15 and 39 are clear. Objective one stays pending until event 63 fires 600 steps later.

The player enters the first anti-aircraft emplacement from the north and the other two from the south. Two satchels destroy guns 834 and 833. The player collects supplies at 1794 before destroying gun 832. Linux and Windows x64 under Wine both reached event 78 at inland step 2,953 with 64 health, 235 rounds and one charge. The next order sends two Black Hawks to the island without specifying a cruise speed. The current simulation uses the existing estimate of 70 until a speed order arrives. Retail flight timing still needs measurement.

Both aircraft must stop over their landing zones. Events 86 through 105 cover ten rope descents and releases. The test checks both departures, both technicals and the final area clearance. The Linux and Windows x64 solo replays reached event 132 at inland step 3,934 with 64 health and 140 rounds.

The Breath gauge drains in about 45 seconds based on short retail clips. The five second recovery and ten health lost per second after depletion are estimates. The aircraft speed, stopping distance, hover clearance and boarding reach are approximate. Emplaced gun assignment covers nearby VBL and MH-53 sockets only.

## Scripted grenades

The BH15 and BH17 scripts from the combined 1.4.0.20 installation previously lost three blocks at load time. Run `sh native/test.sh "$game"` to repeat these checks.

- In BH15 the test supplies target numbers through variables 1 and 2. The first flashbang fires at second zero. Each valid request clears its variable. A missing marker leaves the request pending.
- In BH17 the test places the player in area 12 at second zero. Smoke starts at target 15 at second six and does not repeat while the player stays there.
- In a modified BH18 scene, flash and smoke at the player leave health unchanged. A large mine at the same marker kills the player.

Linux x64 and Windows x64 under Wine produced matching WAC counts and verification rows across 28 maps. Both rendered the grenade sprites and checked expiry offscreen. The flash duration and smoke drift are estimates. Player vision, AI reactions and sound still need a 32-bit comparison.

## Scripted artillery

The opening trace in BH18 records impacts at 2, 4, 7, 12 and 19 seconds in areas 40 and 41. In BH14 the mortar blocks also set variable 3, which releases event 137. Across the 28 opening traces these two missions gained 54 blast reports. The other 26 traces matched the previous build.

```sh
sh native/capture.sh "$game" /tmp/bhd-mortar --classic --detail BH18
```

The capture follows the impact points with an observer camera. Each mortar samples its assigned rectangle and hits the first roof, deck or terrain below. The random sequence and damage have not been calibrated against retail. Mortars and large mines use the provisional RPG blast falloff. The Windows client opened BH18 under Wine. The sound driver reported underruns.

The BH19 script test supplies variable 1 for each of the four passes. It checks all twenty target positions and times, including simultaneous explosions. This does not test the helicopter orders that set the variable during play. The BH17 test supplies variable 98 for the first barrage. The BH14 test places the player in overlapping areas and checks both strike orders.

## Radio station ladders

Run `sh native/test.sh "$game"` against Black Hawk Down 1.4.0.20 with Team Sabre. Before this change the player could walk up to the west ladder at (493.64, -1710.72, 49.45) but forward input never reached the roof at 54.65.

The BH08 fixture places players at both ladder feet with enemy vision disabled. Check ascent, stopping, backing down and descent at 100 ms per frame. Repeat with the building rotated 90 degrees at 16 ms per frame. A second participant holds position on a ladder, then continues independently. Another check covers one opening in a private mesh and verifies that only the unobstructed ladder remains usable.

This tests the two built-in ladders on the radio building. The climb speed of two metres per second is provisional. The fixture does not count as a campaign finish.

## Little Bird and generator checks

```sh
sh native/capture.sh "$game" /tmp/bhd-gun-runs --classic --detail BH08 BH19
```

The BH19 scene test briefly places the player in areas 75, 76 and 77 and returns to the start after each trigger. It runs for 300 seconds. The helicopter follows routes 105, 106 and 107, fires from both PRIM sockets at the commanded angle and lands. All four passes set the WAC variable through waypoint events. The test checks all twenty strike positions. It does not exercise a forced landing under fire. A separate run using forward movement from spawn activated the convoy but the player died at 36.5 seconds. Flight speed, turn rate, gun cadence, sound selection and structure damage remain estimates.

The BH19 detail capture uses an observer camera and triggers the first pass. The BH08 capture enters area 21 and positions the player near the generator. Shooting the generator completes objective two and shows objective three. BH00 also switches off its default lamps and removes target 4882. The BH08 Windows run under Wine checked night vision at launch, after pressing N and after restarting. These runs do not establish campaign completion.

## Radio Aidid stairs

Run `sh native/test.sh "$game"` with Black Hawk Down 1.4.0.20 and Team Sabre. The BH08 collision fixture starts the player at (488.87, -1713.76, 35.055) and disables enemy vision. It tests movement alone.

Before the fix, walking west stopped at X 487.87 with 100 ms frames. The leg collision ray reached the next riser before the floor check could lift the player onto the first step. The same approach stopped at X 487.62 with 50 ms frames and X 487.41 with 16 ms frames.

On Linux x64 and Windows x64 under Wine, the player now climbs the three flights to heights 39.855, 44.655 and 49.446, then walks back to 35.055 at all three frame times. A second fixture places the generator over the first tread to test low clearance. The player must stop before stepping up. The separate shuttered building test checks wall collision.

## Humvee convoy

The BH19 detail run also drives the convoy from the starting street. The test moves forward into the trigger for 0.4 seconds, then checks both gunners against the rotating .50 Cal handles through the first turn. At 45 seconds all five vehicles have stayed over eight metres apart. The Humvees and LAVs use the same provisional road acceleration. This does not model general traffic collisions.

The original Humvee controls supply the weapon mount, camera and muzzle. Soldier markers above the roof identify the crew. The mounted animation uses dt1mi2gu.bad. The four Humvee crew rigs omit the rifle mesh and move both wrists to the grips. Tests check arm lengths throughout the clip. The pose assumes a level vehicle.

## Following the player

In retail BH19 the three members of group 1 followed forward and backward movement on list 126. Their radar contacts settled about 2.5, 5.5 and 6 metres from the player after a stop. Native previously left them at spawn. The updated simulation follows the player’s last turns in staggered positions and checks each sidestep against collisions. A three second forward walk from the default heading at 60 steps per second, then seven seconds standing still, left the three contacts at 3.1, 4.5 and 5.5 metres.

On the full replay, soldier 133 died and 132 lagged about 58 metres behind the player at extraction. Soldier 134 was six metres away. Long detours and regrouping after combat remain approximate. All 28 neutral opening traces matched the previous build. BH08 and BH17 also have list 126 group 1 starts.

In retail Radio Aidid the nearest soldier stepped left before input. The other two stepped right. Holding W for three seconds reduced the waypoint distance from 42 to 27 metres. On the native build, soldier 634 previously blocked movement. The scene test waits four seconds, checks that the squad cleared the path and then walks for three seconds with collision checks enabled. The Windows x64 run under Wine now goes from 42 to 27 metres. The HUD truncates the longer planar displacement plus 11/32 of the shorter one. Mission triggers and the arrow still use their original distance checks. Five of six stationary retail readings match. BH19 shows 182 metres instead of 181.

## Radio Aidid at night

Toggle N twice before walking. The retail world projection changed by a factor of 1.764 between paired views. The HUD and weapon stay the same size. The MP5 test projects both the drum and the hood at rest and checks the aiming axis separately. Offscreen checks cover BH08 and TS08 at 1024 by 768, 2560 by 1080 and 3840 by 2160.

In the neutral BH08 opening, sample the green channel from x 184 through 404 and y 480 through 699. Standard deviation fell from 33.38 to 3.85 against 4.11 in retail. Classic terrain now filters detail and modulates the ground colour before lighting. The conversion from detail density to metres remains an estimate.

Fire barrels use the installed flame and smoke textures. The tests check occlusion, animation and removal of barrel 552. The fire is still smaller than in the retail frame, the sky is too dark and the nearest squad member moves away too soon.

The HUD reads the loss directives attached to action 36. Compare the three lines at four seconds in BH06 and BH08. The civilian and friendly casualty warnings in BH06 replace the opening instruction. The BH08 survival warning precedes the radio building instruction. The 60-second traces for all 28 starts differ from 97b2b86 only in HUD text and its expiry in BH06, BH08 and BH11.

## Dawn and night skies

The two PCX cloud layers now multiply with 128 as neutral. Compare the top strip of the 1024 by 768 opening frame to the 32-bit neutral camera. In BH19 the median RGB in pixels x 380 to 649 and y 10 to 66 changed from (176, 151, 160) to (61, 58, 72). The reference measured (57, 51, 62). In BH11 the same sample went from (1, 15, 36) to (6, 13, 23) against (5, 11, 20). The twelve opening comparisons also show remaining differences. TS07 looks too dark and some cabin roofs obscure the sky. Layer position and speed remain estimates.

## Mogadishu Mile

Run `sh native/capture.sh GAME OUTPUT --classic --detail BH19` to save convoy views and the extraction HUD. Add `--enhanced` before `--detail` to check the second graphics preset.

The automated player follows road markers with two stops for helicopter support. It reads enemy positions and uses a visibility check to aim, prioritizing RPG soldiers. It uses the scene movement, weapon, reload and damage code at ten steps per second. No health, positions, event flags or objectives are set by the test. It can turn instantly. This measures the simulation and leaves human playability and retail timing unverified.

Classic and enhanced replays reached event 35 at 419 seconds with three objectives complete, all five vehicles surviving, 46 health and 23 rounds left. The scene test checks the four Little Bird passes. Walking only the first two metres and waiting originally led to the lead Humvee being destroyed at 24 seconds. With the updated launcher timing the unescorted run reaches this loss after about 56 seconds. Events 34 and 36 ended the mission and killed the gunner. Separate event tests damage each convoy member and check protection, loss and crew cleanup.

BMS outcomes require complete rules. The WAC preflight also checks both sides of conditional effects, weather limits and unique strike markers. Dynamic commands outside the validated subset still block completion. Engagement distances within a range use a deterministic draw. Humvee and LAV armour and blast damage are estimates. Of the 28 neutral opening traces, BH16 alone changed from 20a79b0. Event 132 fired, one rocket disappeared and the dialogue timing changed. The stationary player still died at 16.4 seconds.

## Combat

Run an unattended start for up to 60 simulated seconds with a 50 ms step. The capture tool stops on death and records the first shot and first hit when they occur.

```sh
sh native/capture.sh "$game" /tmp/bhd-watch --watch BH01 BH06 BH14 BH16 BH18 TS03
```

The latest scan covered 28 starts. The stationary player died in BH06, BH14 and BH16. BH13, BH18 and BH20 ended the minute at 64 health. No shots were recorded in Team Sabre during this window. BH01 survived the minute after the order changes. The previous simulation died at 58.35 seconds.

### Marka Breakdown

Capture a stationary player for up to 100 seconds. Name the retail 1024 by 768 PNGs by elapsed seconds from the briefing dismissal, for example `BH01-005.png` and `BH01-030.png`. The default radar must be visible to estimate heading. Use a fresh output directory for each run.

```sh
sh native/capture.sh "$game" /tmp/bhd-convoy64 --classic --sequence BH01
python3 -B native/review_sequence.py /tmp/bhd-convoy32 /tmp/bhd-convoy64 BH01 /tmp/convoy.html
```

The 32-bit run showed the player alive at 90 seconds and dead at 95. The native run reached the pass and ended at 86.416 seconds. With neutral input at 30 and 60 seconds the native headings were 74 and 100 degrees. The retail estimates were 75 and 99. The largest measured difference was about 16 degrees at 70 seconds. These measurements come from a single pair of runs. Vehicle spacing, camera tilt, the mounted rear sight, dust, lighting and radar contacts still differ. The external Humvee gun uses the vehicle socket and stays aligned with the hull.

A separate flat test scene uses the retail esomal01 mesh. A ridge blocks fire in both directions. Removing the ridge lets the actor kill the player. After restart, one CAR15 hit kills the actor and triggers a scripted second death. Other tests cover group casualties, blindness, indestructibility, effect depth, gunfire panning, damage direction and the final human and crocodile poses.

MED group action 48 favors the named group while allowing other visible targets. Action 49 limits fire to that group until cleared. In BH11 the first minute now includes events 4, 5, 6 and 14. SSN 109 acquires the player aircraft after event 4. This checks target selection only. SSN condition 6 counts the full damage of a fatal hit. It ignores blocked shots and scripted health assignments. The corresponding vehicle health condition remains disabled.

Only armed actors on foot acquire targets, normally within 240 metres of the player. Scripted attack distances can extend the radius to 450 metres. Accuracy reduces aim spread linearly, pending retail measurements. Shots use provisional spread, timing and damage. AI fire and co-op shots retain ally protection. The gun sounds approximate weapon choice by team. Enemy type 1698 fires a single moving RPG with positional launch and impact sounds. Guided variants remain unsupported. Health tint, flash intensity and the estimated NPC muzzle position need retail comparisons. Passengers share the standing death animation. Combat does not yet include vehicle damage, suppression, player explosives, medical care or squad tactics.

### RPG fire

The RPG test checks travel at four simulation rates and uses a ridge raised after launch to test impact and cover. A separate test checks reload time. An early 60 second scan of all 28 openings recorded 14 launches and seven impacts. Unobstructed shots expire after 480 metres. The earlier build used 90 metres per second and a five second reload. See the launcher trials below for the revised measurements. Blast damage, sprite choices and sound mapping are estimates. That BH11 run showed a passenger casualty at 35.516 seconds. Retail showed the player falling at about 50 seconds, with no confirmed cause. A trial extrapolating the target position to the predicted arrival time caused death at 32.516 seconds in BH13, earlier than retail. It was excluded. Use the BH11 detail captures to inspect the incoming trail, impact and smoke.

## Characters and audio

The character table starts at the last BMS object partition. The retail editor’s People thumbnails associate item types with model names. Initial crew assignments use the mission, object types, serial numbers and starting offsets. The scene test checks the two rear passengers in TS04 after departure. These checks do not cover reinforcements, suppression, scripted animation changes or the times when actors should appear and disappear.

For a fixed-camera review of a model and pose, run from the native directory

```sh
g++ -std=c++17 -O2 inspect_rig.cpp runtime.cpp world.cpp -o /tmp/bhd-rig
/tmp/bhd-rig "$game" delta01.3di dt1sita.bad 0.25 /tmp/seated.ppm WPN_CAR15AUTO
```

The last argument is optional. The attachment test checks all 11 primaries. In the game, armed meshes use their built-in weapons. Unarmed models keep their original geometry. Poses use a small selection of the original clips. They are shared between instances and update near the player. Full loadout selection remains missing.

The mission DBF files contain DLG0 groups. Tests resolve 644 of 648 dialogue requests into 1,200 lines. Three references use ID zero and TS02 requests a missing CmdR561.wav. A flag of one allows playback after the mission ends. The voice queue waits for WAC playback. WAC can still interrupt an active line.

TS04 event 32 is a two-second timer gated on the local player being alive. Tests check seven dialogue requests and the ADPCM decoder. A private PipeWire sink captured the Wine client. The first two lines matched TDltC013.wav and Tplay029.wav by waveform correlation. The playback path uses a separate waveOut device from gun sounds. It has distance gating for local lines and no positional mixing. Disabled WAC counts measure syntax support. A parsed block can still depend on unsupported events.

## First-person view and navigation

All 11 primary weapons and the mounted .50 use the retail arms rig. The BAD translation table supplies wrist and magazine motion. Tests check the grip, magazine travel and handedness against the animated receiver. The first-person camera previously mirrored the scope controls. A visual pass covered hip, aim and three reload positions for each primary. A Wine run covered carbine fire and reload, the BH01 gun and BH02 exit. The M60 shares M249 clips and the CAR15 with launcher shares M203 clips. Sleeve selection, camera framing and reload timing are approximations.

The minimap uses the retail icon atlas and player path table. BMS offset 572 supplies the zoom. The estimated radius in metres is 80 times one minus zoom. TS02 and TS09 use 25.6 metres. Building outlines use the model volumes where available and projected roofs elsewhere. Tests cover marker timing, hidden routes, names, gates and altitude. Grid references use 50 metre cells. In BH00 moving only editor marker 2043 by 49 metres from zero did not shift the grid. Both signs shifted by one cell at 50 metres. Without a marker the native grid matches a fresh game. Retail sometimes carries state across loads, including TS07 after BH00. Two underwater probes disagreed at exact cell boundaries. Infantry can follow numbered paths, stop for combat and resume. Travel speeds are provisional. Repeated commands, special destinations and pathfinding around obstacles remain incomplete.

## Vehicle checks

The BH02 boat starts at the mission waterline while the raw waypoints sit on the riverbed. The route test in the scene suite keeps the carrier at the surface, rejects an early exit, dismounts after 29 seconds and checks the deck height above the water. TS01 and TS02 reject exits at altitude. The standalone route tests measure displacements, speed orders and selected waypoint transitions. They do not verify collision avoidance, formation spacing or arrival tolerances. The default Black Hawk and Little Bird cruise speed of 110 km/h is an estimate from the BH10 approach and the change in distance to Alpha in BH13. Numbered orders override it.

Both group and individual redirects to list zero cancel the active path. TS06 event 55 uses this at the opening for group 43. The command tests stop a mixed group, preserve the assigned speed and reject a nonzero point on the empty list.

In BH03 the movement test runs a short WAC script against the original map markers. It assigns a character to list 101 starting at point 1, clears that order, teleports to target 28, then selects list 93 and the player follow command. It checks rollback with a duplicate teleport destination. This test moves the character off the boat before the script starts. It does not establish the full escort or boarding sequence.

In BH20 the initialization table clears a target for missing SSN 34 before assigning its number to a variable. Only that paired operation is treated as inert for an absent actor. The variables now identify the informant and the truck for three voice requests at 20, 30 and 49 seconds.

In BH20 SSN 2874 is the covered truck. The player looks out the back with informant 2875 inside. The truck follows list 24 and then list 2. The native test checks both turns, the stop at point 10 and the informant leaving on list 123. At 47.766 seconds the native objective changed to follow the informant. Retail showed that instruction at 50 seconds. The largest paired compass difference was 10 degrees. Both players came under fire. At 60 seconds native had 64 health and the retail health indicator was green.

BH11 uses the original Black Hawk attachment and rope texture. MED part animation 1 extends or retracts the rope on items 1243 and 1289. Find and Use SSN starts a descent only for a matching passenger on a stationary aircraft with a deployed line. The cabin and descent clips are estimates. The landing ray hits the rim of building 1128 about 89 cm above the roof. The test follows all four soldiers through events 15 to 24 and checks separation on the roof and departure event 30. It uses the original mission without player input.

At 45 seconds the retail heading was about 272 degrees and native was 268. The approach uses a measured speed correction for the two aircraft. Retail showed a deployed rope and the native line was still extending. Retail lost the player by 52 seconds. The native player survived the full 80 second test. Vehicle damage and combat timing remain incomplete. The other four missions have seating and animation tests only. The MH53 ramp in TS06 is a separate mechanism.

In BH10 the final markers are lower than the embassy roof once the landing gear is included. The scene checks the supporting mesh, waits for a safe exit and moves the three passengers onto paths 5, 6 and 7. Test the door gun with G after the prompt appears. Press G again and then E to step onto the roof. Event 10 waits for the player to dismount before starting its delay. The aircraft waits for surviving passengers to leave. The test checks that combat does not stop the team before its first exit markers. The cabin animation clips are estimates.

With no input the native BH10 helicopter stayed at the roof through 100 seconds. Retail was observed through 60 seconds. The largest paired compass difference was 12 degrees at eight seconds. In BH13 it was 70 degrees at 35 seconds during a turn. The earlier rifle simulation killed the player at 52.75 seconds, between the last live and first dead retail samples. With RPG flight enabled the native player survived the minute. Moving target tracking still differs. In BH14 the paired headings differed by at most one degree, but native died at 49.8 seconds and retail was still alive at 60.

The live scene stages movement orders together before crediting dependent events. Unsupported rules can still drive partial route previews without granting objective credit. The HUD can display opening text based on spawn conditions or an unconditional timer. These cues do not change script state.

## Visual checks

- Capture BH03, BH10, TS04, TS05 and TS11 at the starting pose. Deck and gun transforms now resolve the roof intersections in the reviewed views. Check crew, seat positions and vehicle attitude against the original.
- Compare BH02, TS03 and TS08 against the retail waterline. BMS water levels now override the terrain default. Check reflected shorelines and occlusion at the side of the boat. Review the TS08 jump as well as the view from water level.
- Compare street scenes for missing or premature characters, vehicle poses, animation, lighting and alpha masks. Static geometry alone cannot verify collision or a correct vehicle insertion.
- Check the HUD against retail at matching resolution and loadout. The compass, stance, weapon and ammunition use game assets. Mounted guns use the retail ring reticle. Gun cadence, recoil, wheel radius, rotor speeds, cloud motion and light response are estimates. Team state, health, objectives, grid labels and scope overlays need further comparison.
- Test launcher selections independently. Weapon mesh conversion is integrated in memory. Campaign Co-op and Vulkan Renderer have no native session path yet.

## Item mapping evidence

The retail mission editor reads models in order of first use. Run `python3 -B native/map_items.py generate GAME_DIR NEW_PROBE_DIR` to build 36 disposable editor missions from the local sample. In isolated Wine sessions open each probe with a fresh copy of the editor process. Collect file seek offsets with `strace -f -e trace=lseek -o NAME.trace wine dfbhdmed.exe`. Open the matching MIS through File and Open. Verify the title and allow loading to finish before closing. Reusing an editor session can suppress reads.

Run `python3 -B native/map_items.py recover GAME_DIR TRACE_DIR` and compare stdout with `native/items.inc`. The first 90 buildings must load in forward and reverse order. Two differently ordered series then alternate known models with test items. Missing reads leave holes. A conflict or a missing reference sequence invalidates the result. This method associates 535 IDs with mesh names. It cannot infer hidden actor choices, collision or animation from file reads.

## River and dock

Show Waypoints (action 40) now lets the TS08 opening rule run. Check the scheduled weather change as well as the waypoint. The three supported lamp models use GPM emitter positions, colors and radii. Falloff and beam shape are estimates. The default switch controls these fixtures only. Depth checks cannot rule out light leaks from offscreen sources.

Set BHD_RENDER_THREADS=1 before running capture.sh to compare the serial renderer with the default of up to eight threads. Compare the resulting PPM files byte for byte. In a local 1024 by 768 replay, four frames each from BH02, TS03, TS08, TS05 and BH15 matched across both settings. This checks deterministic rendering on one machine. It does not measure agreement with the retail renderer.

## Water motion and terrain

Run the same two inputs after changes to collision or rendering.

```sh
sh native/capture.sh "$game" /tmp/bhd-water --classic --water BH02 TS08
```

BH02 follows the carrier for 5.5 seconds before capturing the stern from an observer camera. TS08 faces south, jumps from the starting pier, moves forward, dips below the surface and floats. The spray frame uses a separate camera to show the point of entry. Observer views omit the local player model. The other TS08 frames use the player camera.

The water simulation advances at 60 Hz inside a 32 metre square. Four samples drive vertical motion, pitch and roll for the RHIB and riverboat. Deck collision, passenger anchors and hit tests use the same rotation. The route system still controls travel and heading. Grounding, steering by the player and diving controls remain missing. Splash, step and stroke timing are estimates. The mixer test checks the seven water cues for nonzero output.

The shadow test moves an occluder, hides it and switches off sunlight. Nearby models cast onto terrain with an estimated sun angle. Buildings do not receive these shadows. Thirteen missions use foliage from the terrain descriptors. Grass placement checks terrain slope and samples mission road decals across each patch. Tests cover the BH01 convoy path and TS03 riverbank. Dry grass height and range remain estimates.

Wildlife checks cover 21 crocodiles in BH03, BH06, BH20 and TS04. BH03 event 77 redirects five animals. Land and swimming attacks use the retail clips. Turn speed and bite damage remain provisional.

## TS08 departure

The scene test walks onto boat 2438 from the default start. It checks objective 1, the six-second acceleration delay, pilot 2455 and the exit from area 47. A second test leaves the player on the pier and verifies the failure signal. In a two-minute replay the player stayed aboard through the first route change. The original failure occurred when the passenger crossed the area edge one tick before the boat.

Use G near the bow to man the .50. The water capture command also records the approach, the gun view and the return to the MP5. The Wine run reached Bravo guidance, fired from the boat and restored the MP5. WAC variables 6 and 14 responded to gun use and boat contact in the simulation. The weapon use range is an estimate.

The event interpreter checks vehicle order dispatch and reads arrival history from both drivers and patrols. It requires all group members to reach a waypoint. Unverified orders and missing targets stay disabled. WAC reads live positions, area volumes and actor state. The random stream is repeatable. Its sequence has not been matched to retail. Particle requests still need rendering.

## Comparing mission starts

Collect 1024 × 768 retail PNGs named BH00.png through TS11.png in a separate folder. Pass the same list of mission codes to both runs. The gallery needs Pillow.

```sh
set -- BH00 BH01 BH02 BH03 BH04 BH06 BH08 BH10 BH11 BH13 BH14 BH15 BH16 BH17 BH18 BH19 BH20 \
       TS01 TS02 TS03 TS04 TS05 TS06 TS07 TS08 TS09 TS10 TS11
sh native/capture.sh "$game" classic --classic "$@"
sh native/capture.sh "$game" wide "$@"
python3 native/compare.py classic wide retail report
```

Open report/Comparison.html. The gallery checks dimensions, flat frames and identical aim frames. Missing retail captures are labeled. Use `--ultrawide` for 2560 × 1080 and `--4k` for 3840 × 2160 offscreen checks. Windowed rendering can use a smaller buffer.

Reviewed 28 retail starts from Wine against 112 offscreen frames and cycled the Windows x64 client through all starts. These are separate runs. The retail camera and vehicle positions differ with elapsed time. The camera pitch, Little Bird viewing direction, night vision gain, door gun reach and lamp falloff are estimates. In the earlier run the player died within a minute on BH01, BH06, BH14 and BH16. The convoy changes moved the BH01 death past one minute.

The comparisons exposed missing tracks, absent night vision in BH08 and the wrong gun in TS01. The reader now uses the mission tile atlas for road surfaces. The crew checks cover 17 Little Bird passengers and 12 MH53 bench positions. Sky colors, dust, objective timing, cabin poses, the minimap and lights still differ.

## Enhanced graphics

Run the same camera twice. The detail option adds the BH13 passenger and TS07 briefing cameras. It replaces the TS04 entry with an alternate player spawn within striking distance of crocodile 1844. Use separate directories for normal starts.

```sh
sh native/capture.sh "$game" standard --classic --detail BH00 BH11 BH13 TS04 TS07
sh native/capture.sh "$game" enhanced --classic --enhanced --detail BH00 BH11 BH13 TS04 TS07
python3 native/compare_art.py standard enhanced report
```

The comparison tool checks for matching sizes and different pixels. Drag the divider in report/Comparison.html to inspect the full-resolution PNGs. Both sides come from native x64. The Linux tool draws small engraved letters with a bitmap font. The Windows build uses GDI.

The renderer reads the original static and skinned vertex normals. It derives relief and roughness from the color maps and surface type. The GGX highlights use the estimated sun direction. Filtering uses bilinear samples at a mip level estimated per triangle. The normal and roughness values are approximations. Some materials share a texture, such as a soldier's equipment and uniform.

The weapon test uses 29 first-person models, including equipment, with 40 active texture bindings. The larger dimension of each generated sheet is 2048 pixels. Selected Delta uniforms and heads, Ranger clothing and the three crocodile sheets also receive new detail levels up to 2048. The original lower levels take over at distance. Other surfaces retain their installed image resolution. None of these conversions changes the archived files.

The extra geometry uses render copies. Near-camera refinement covers at most six skinned actors within 12 metres and eligible rigid meshes within 28 metres. Hard edges and split UV boundaries limit subdivision. Collision and weapon traces retain the original meshes. Screen-space ambient occlusion runs before water and first-person geometry. It cannot see offscreen surfaces.

The enhanced run produced hip and aimed frames for all 28 starts at 1024 × 768, plus three observer comparisons. Both launch scripts opened BH00 under Wine on a private Xvfb display. The TS08 Windows run reached the bow gun and restored the MP5. The synthetic and installed sanitizer suites passed. The 29-model texture bake runs separately with optimization enabled.

A short Linux software-renderer sample at 1024 × 768 took 41 to 86 ms per frame after the first frame on BH00, BH13, TS04 and TS08. This was a four-frame spot check per scene with other tests running. It excludes loading, movement updates and display. It does not establish sustained frame rate.

The Windows convoy build cycled from BH00 through TS11 under Wine 11.23 on a private Xvfb display. Its verification output matched the Linux reader for all 28 missions. The earlier TS02 comparison used a mouse click at the briefing. This moved the retail camera before the first screenshot.

## Neutral input comparison

Retail 1.4.0.20 ran under Wine 11.23 on private 1024 by 768 Xvnc displays. At the fully loaded briefing, place the pointer at (320, 240), wait 250 ms and hold Return for 140 ms. Release it and take the screenshot four seconds after keydown. BH00 starts automatically. The timed BH01 reference uses the campaign at three seconds. The other mission samples use original loose missions in Instant Action. These are opening checks only.

In BH01 the same Return key produced headings of 312, 330, 347 and 358 degrees at pointer x positions 110, 320, 512 and 638. Two runs at (320, 240) gave 330 degrees. Clicking Continue moved the view by about 17 degrees. The native client now preserves the authored heading on boarding and starts level.

Use one retail PNG per mission in the reference folder. The comparison estimates bearings from the north marker in both images and lists native camera yaw separately. To reproduce a deliberate turn, insert `--look 33 -44` before `--opening`. The first number adds to yaw and the second sets pitch in degrees.

```sh
set -- BH00 BH01 BH02 BH03 BH04 BH06 BH08 BH10 BH11 BH13 BH14 BH15 BH16 BH17 BH18 BH19 BH20 \
       TS01 TS02 TS03 TS04 TS05 TS06 TS07 TS08 TS09 TS10 TS11
sh native/capture.sh "$game" /tmp/starts --classic --opening "$@" > /tmp/starts.log
python3 -B native/review_openings.py /tmp/retail /tmp/starts /tmp/starts.log /tmp/starts.html
```

Use Radar to inspect the north marker, building outlines and contacts, or HUD to compare the lower part of each frame. The last column of the report measures mean absolute RGB channel error within 84 pixels of (916, 604). Across 28 openings the average fell from 19.3 in 97b2b86 to 11.6 in 236360d and 10.1 in this run. BH06 fell from 36.2 to 16.2, BH15 from 15.5 to 10.3 and BH16 from 22.6 to 14.2. The score includes the scene visible through the radar and depends on capture timing.

The radar uses model volumes for 51 building types and falls back to roof triangles elsewhere. The reader checks the length of an optional 0x100 chunk before reading volumes. BH08 object 13 includes 15 volumes. The footprint test checks the east block, the road and the seam separating two buildings. The Windows x64 capture tool under Wine and Linux x64 produced identical frames at the BH06, BH08, BH17 and BH19 openings and at BH19 extraction. This checks portability only.

Clearing bit 0x20 of BMS byte 136 in isolated retail BH10 and BH14 copies reversed the north marker without changing the scene. At four seconds the bearings changed from 261 to 81 degrees and from 216 to 36 degrees. The field of view and CAR15 position are estimates from the range and cabin. All 28 opening markers were within two degrees of retail. Several radar grids, aircraft contacts, lighting presets and passenger poses still differ.

The TS09 Windows test entered first person with F, pressed G, fired the minigun and pressed G again. The carbine and prompt returned. The prompt follows the gun handle, and only appears in TS02 when looking toward the door. The TS07 tripod now casts a directional beam. The stand remains dark, though brightness and ground coverage still differ. The TS01 water capture includes a separate view of rotor wash. The rotor radius comes from the animated blade vertices. Foam extends beyond the local simulation and fades with rotor height.


## Besieged

Start the timer on the briefing's final Continue press. Keep the mouse centred and leave the gun idle. Compare the north marker, building outlines, sight posts and charging handle. Use the same neutral camera for both runs.

```sh
sh native/capture.sh "$game" /tmp/bhd-road --classic --sequence BH06
python3 native/review_sequence.py "$reference" /tmp/bhd-road BH06 /tmp/Besieged.html
```

The 32-bit radar indicates about 23 metres of travel at four seconds and 46 metres at seven. At ten seconds the observed turn was about 61 degrees. The native truck reached 61.4 degrees and switched routes on event 8. The largest heading difference was about 12 degrees at 40 seconds. The unattended player died at 45.17 seconds in the native simulation. In the retail run the player was alive at 50 seconds and dead at 60. Road position, dust, texture filtering and incoming fire still differ.

Changing only the mission fog distance in an isolated retail copy gave an ochre sky at 100 and 200 metres and visible clouds at 300 metres. A zero field inherits the environment. Later WAC commands can override it. BH16 still lacks the retail dust veil.

The mounted .50 uses a separate camera fitted to the retail receiver at 1024 by 768. Keep the recoil skeleton active and the rifle sleeves out of this view. Compare BH01, BH06, BH16 and TS10 in daylight and dusk.

The 60-second simulation traces changed only in BH06 and BH17 compared with 236360d. Both now run event 1. The missing actor exception applies only when an immediately following assignment stores that same serial number in a valid variable.

## Player stance

In retail Radio Aidid press X to crouch, Z to go prone and C to stand. X and Z toggle back to standing when repeated. The alternate keys are End, Page Down and Delete respectively. These were checked using the Remap menu and in play. In first person use Ctrl + Page Down to change missions in the native client.

```sh
sh native/capture.sh "$game" /tmp/stance --classic --stances BH08 BH00
sh native/capture.sh "$game" /tmp/stance-wide --ultrawide --enhanced --stances BH08
sh native/capture.sh "$game" /tmp/stance-4k --4k --enhanced --stances BH08
```

Each capture records standing, crouching, prone and standing again, with a frame 150 milliseconds into each transition. The 32-bit HUD briefly retains the previous silhouette. Compare the window ledge on the left and the three silhouettes. Teammate positions differ between runs.

In one retail run the Alpha reading went from 40 to 33 metres after seven seconds crawling forward and to 15 after seven more crouching. Walking backwards for four seconds per pose moved the reading from 15 to 19, 26 and 40 metres. The distance display rounds to whole metres. Speeds, camera heights and transition duration remain estimates.

The Windows x64 client under Wine showed all six controls changing the HUD and view in BH08. The 28 neutral openings matched the previous Linux x64 build. Of 75 paired Windows and Linux x64 frames, only TS05 had a difference, affecting two channels of one pixel. This does not measure agreement with 32-bit retail.

## Lean and roll

```sh
sh native/capture.sh "$game" /tmp/lean --classic --lean BH08 BH00
sh native/capture.sh "$game" /tmp/lean-wide --ultrawide --enhanced --lean BH00
sh native/capture.sh "$game" /tmp/lean-4k --4k --lean BH08
```

In Radio Aidid on retail 1.4.0.20, hold Q or E for 1.6 seconds. The building edges tilt about 17 degrees and the radar buildings stay fixed. The rifle and HUD stay level. In prone, tapping Q for 0.18 seconds completes a turn in about one second. The radar buildings move four to five pixels at a 36 metre radius. Holding E repeats the roll. The native estimates are 1.8 metres per turn and 0.55 metres of lateral eye movement at full lean.

The Windows client under Wine showed both lean directions and a prone roll. In the native wall test walk forward for 1.5 seconds and strafe right for 2.5 seconds after the initial four seconds. Against the shuttered building the player stayed at X 270.88 through the right lean and roll. The open street test covers a tap and two consecutive turns. Turning the body against irregular cover and the exact eye path remain unverified.

The 75 earlier Linux frames were unchanged. Of 95 Windows and Linux x64 frame pairs, only TS05 differed at one pixel. The banked view test under address and undefined behaviour sanitizers covered both directions through 360 degrees. Extra rendering around the viewport increases memory and CPU cost while tilted. Team positions, the friendly warning reticle and night lighting still differ from retail.

## Friendly-fire warning and TS10 convoy

In an isolated retail 1.4.0.20 copy of Radio Aidid, place soldier 634 five metres ahead. Set group and route to zero and move 633 and 635 six metres to either side. Sweep across the torso, then aim through the MP5 sight. The white crosshair turns red over the soldier and adds four diagonal strokes. Only the diagonal strokes remain with the sight raised. The rifle test uses a terrain ridge between the player and the same model, then removes the ridge and checks both teams.

```sh
sh native/capture.sh "$game" /tmp/ally --classic --look 13.5 -4.5 --opening BH08
sh native/capture.sh "$game" /tmp/ally --classic --look 2.5 0 --opening BH19
sh native/capture.sh "$game" /tmp/convoy --classic --opening TS10
sh native/capture.sh "$game" /tmp/clear --classic --look 12 0 --opening TS10
```

The native warning follows the first visible allied actor hit by the firing ray. The neutral retail frames for BH08 and BH19 show a warning at four seconds. Native squad members stand farther to the side, so the first two commands turn toward them. Civilian warnings and the precise retail hit boundaries remain unverified.

In Gachsaran Oil Field the lead truck carries gunner 9. The other two gunners are 8 and 1368. All three markers start on the vehicle centreline one metre above the base. Items 1241 and 1276 share the FHum50 model. Previously 1241 moved at full speed immediately and the rear vehicle overtook the player. At four seconds the native lead and rear trucks now maintain their original 17 and 15 metre offsets. Under Wine the Windows client showed a red ring over the lead gunner and a white ring after turning away.

The 28 one-minute event logs matched 1df7289. Only TS10 changed outside the central 29 by 29 pixels of the opening frames. The lower seat rule requires a grouped vehicle. Without that check it also moved a radar contact in training. Windows and Linux x64 agreed on 94 of 95 frames. TS05 differed by up to two levels at one pixel.

## Last Stand demolition

Run `sh native/capture.sh "$game" /tmp/bhd-last --classic --detail BH18`. After the opening artillery sequence the capture reloads the map, moves the player beside the first mortar and blinds enemy actors. The same setup in a disposable copy of the 32-bit game cleared both tubes with one satchel. The three HUD lines came from the mission text. The two cameras differ in position and pitch.

The native scene test checks the two-second delay on events 22 and 23, completion of objective four, display of objective five, dialogue requests 12 and 13, effect request 21 and routes 38 and 39. Moving the second tube out of range prevents credit. A separate check places both charges and fires them once. These checks cover requests, not audio timing or the full extraction.

Fourteen starting loadouts contain both items. The two-charge allowance comes from Last Stand. Toss distance, damage falloff and flash timing are estimates. Placed charges stay at their resting world position. The test does not cover moving vehicles or network replication.

The 28 opening images matched 3469834. The only changes in one-minute traces were completion messages in BH14 and BH20. Mogadishu Mile completed at 419 seconds with 46 health and 277 shots.

Windows and Linux x64 matched on 106 of 107 captures. TS05 differed by up to two levels at one pixel. The Windows client also selected both items in BH18 under Wine.

## Last Stand extraction

The same BH18 detail command now records the pickup and extraction. In the 32-bit disposable test the player and two mortar tubes were relocated to area 8. Enemy actors were blinded. The player placed one charge, moved away, detonated it and returned. The HUD showed Alpha at 12 seconds and Pickup Point by 20 seconds. The convoy passed at 42 seconds. The closing camera began between 46 and 48 seconds. Retail reported two objectives out of five.

The native test blinds the enemies, places the player beside the original mortars and moves the player to the pickup area after demolition. The helicopter dispatches the convoy. Its arrival and the player's presence start the one-second win timer. The win occurs at 47.5 seconds using a speed estimate for this column. The pending fifth objective completes three seconds later. Neither test covers the street fight from spawn. The closing sequence was missing in that build.

One BH18 rule remains unsupported. Event 57 has no area 36 for its dialogue. The tests also cover a missing strike area, invalid sound target, conflicting fog variables, inverted missing area, leaving the map and reaching the waypoint without entering the pickup area.

BH01, BH03, BH18 and BH20 send some alert or cleanup orders to empty groups. Those orders have no recipients. Other actions in the same events now run. Of 28 one-minute traces, only BH03 changed from 7cf4963. Event 3 now queues its four radio clips.

In a separate native probe with enemy sight enabled, the stationary player died in the courtyard 0.7 seconds after detonation. That probe did not cover the full mission. The pickup marker reads 17 metres in the native capture and 10 metres in the retail capture because the player positions differ. Windows and Linux x64 matched on 108 of 109 frames. TS05 differed at one pixel by up to two levels.

## Mission results

Run the classic detail capture for BH18 and BH19, then the sequence capture for BH06. The outputs include the two wins, the BH06 loss and the Last Stand closing pan. The pan uses an estimated path through the live scene. The other missions still hold the last view before results.

The combined 1.4.0.20 installation uses the orange expansion win background and the purple base game loss background. The active image is 640 by 360 inside a 640 by 480 TGA. The tests compare the picture and label positions at equal scale across classic, widescreen and ultrawide frames. They also render 3840 by 2160 and an odd window size. AddressSanitizer and UndefinedBehaviorSanitizer passed on the HUD and debrief test translation units.

In a disposable retail BH18 run a close detonation led to the failure screen. Enter returned to mission selection. Under Wine the native Windows client reached the same screen, restarted with R, then returned to its map picker with Enter after a second death. Wine reported audio underruns.

The BH18 victory comparison shows two completed objectives out of five and 150 enemy actors in both builds. The standard native courtyard test counted seven enemy deaths. Moving both tubes to the pickup zone as in the retail test yielded five deaths against 14 in retail. Timing, player movement and combat differ. The native count uses actor deaths by current team and excludes removed units with no death event. Neutral casualties are provisional. Save slots remain unavailable.

The Windows x64 capture under Wine matched Linux x64 exactly in 112 of 113 frames. TS05 differed at one pixel by at most two levels per channel. The BH06 timeline matched after newline normalization. All 109 existing Linux frames were unchanged. These are regression checks between native builds.

## Last Stand patrol alert

When SSN 3441 dies, event 19 puts group 11 on red alert and sends it to route 32. This path has no markers. To check whether the event still fires in retail, use a disposable BH18 copy. Move the start inside area 8. Copy the area 8 trigger from event 37 to event 19 in place of the death test. Replace the convoy waypoint test in event 37 with a positive dependency on event 19. Keep both events' actions intact.

The 32-bit game began the closing pan and showed victory with zero objectives complete. The native test checks the same dependency and the original death trigger separately. The native patrol keeps its previous movement when the requested path is absent. The retail probe establishes the event dependency but does not establish the patrol's subsequent path. A missing point on an existing route still fails validation.

All 26 Windows x64 detail frames for BH18 and BH19 matched the preceding build. The controlled BH18 extraction took 47.5 seconds after demolition and BH19 ended in victory after 419 seconds.

The Linux sanitizer test relocated SSN 3441 one metre from the first mortar. A single satchel killed the guard and destroyed both tubes. Event 19 fired and the convoy reached pickup, awarded victory and credited the final objective. Windows under Wine and Linux returned the same event test counts across all 28 maps.

## Satchel areas and Doroud Oil Drilling Platform

Run `sh native/capture.sh "$game" /tmp/bhd-doroud --classic --detail TS08`. The replay disables enemy sight and moves between the three launcher sites, the original ammunition box and the starting pier. It checks each placement with the player away from the pack. The third zone credits event 29 after two seconds. Event 42 completes objective six. Detonating all three charges increments variable 3 to three through events 30 to 32. This test skips the hostage rescue and extraction.

Two disposable retail probes used BH18 event 37. Replace the convoy waypoint condition with PLAYER_SATCHEL for area 8. Start at (2256.78, 2260.02, 35) facing south. In the second run set the upper Y bound to 2259.5 and invert the player area condition. Both runs began the closing sequence after placement without touching the detonator.

In a disposable TS08 copy, face east on the pier and put ammo box 2582 six metres east of the start. After one placement the retail HUD showed one charge. Walking over the box restored two. The box disappeared. Placing another charge and walking back left one. A separate retail test kept the charge selected at zero. The native refill radius, reserve ammunition amount and launcher damage radius are estimates. Respawn timing remains unverified.

Windows x64 under Wine and Linux x64 matched on the four platform frames and the event test counts for all 28 maps. All 26 Windows BH18 and BH19 detail frames matched the previous build. Linux sanitizer checks passed for both demolition sequences and the event, command, lifecycle, patrol, WAC, route and script tests. The new predicate and its dependent rules account for 32 additional accepted events across eight maps.

## Trigger order and repeat intervals

Use a disposable BH18 copy on the combined 1.4.0.20 installation. Start in area 8 with the mortars alive. For event 37 replace the convoy check with a copy of the area check and set a four-second delay. In events 1, 57 and 73 use SSN 3157 alive for true and dead for false. Replace their actions with objective credits for goals 1 and 2, goal 3 and goal 4 respectively.

| Event | Connector flags | First run | Second run |
| --- | --- | --- | --- |
| 1 | 0 2 2 2 | F F T F | F T F F |
| 57 | 2 0 0 | T F F | F T T |
| 73 | 2 0 0 | T T T | T T T |

Retail credited three goals and then two. The interpreter combines terms from left to right, with flag 2 joining the following predicate by OR. A final OR has no effect. Unknown prerequisites still invalidate the entire rule. The installed BH04 test checks event 108 with each placement zone, a simulated route arrival, the one-second action delay, the dialogue request and the patrol order.

For the repeat check, delay victory six seconds. Event 1 has a true condition, a two-second interval and two actions that credit goal 1 and increment variable 88. Events 73 and 57 credit goals 3 and 2 when the variable equals one and two respectively. Event 13 credits goal 4 with a one-second delay and a saved ten-second interval. With repeat disabled retail reported three goals. Enabling repeat on event 1 alone yielded four. The campaigns contain 42 nonempty rules with a saved interval and flags zero.

The Linux sanitizer suites for events, commands, lifecycle, patrols, WAC, routes and scripts passed. Windows x64 under Wine agreed on event counts across all 28 maps. Against e99b840, all 28 Windows opening timelines through death or 60 seconds and all 30 detail frames for BH18, BH19 and TS08 were unchanged. These opening timelines do not exercise the later campaign branches. The new installed tests inject contacts and waypoint histories for BH01, BH04, BH14 and TS01.

## Classic terrain lighting

Compared four-second openings at 1024 × 768 with retail 1.4.0.20. The previous classic pass left nearby dry ground too dark. The revised pass uses 128 as neutral light, attenuates direct light in linear haze and blends back to the previous lighting between 75 and 150 metres.

Measure the mean absolute RGB channel error per map. Keep dry pixels within 75 metres that still match the initial ground draw. Use 153 ≤ x < 806 and 356 ≤ y < 702 with y < 495 or x < 500. Retail occlusion can differ inside this mask. Across 17 maps with over 5,000 qualifying pixels, mean error fell from 24.27 to 14.90. TS01 rose by 2.60 and TS03 by 0.91. Enhanced captures for BH00, BH06, TS03 and TS10 were unchanged.

## Campaign Co-op file checks

With the mod installed under `CampaignCoop/LAN`, run this from the source folder on Windows.

```bat
py -3 native\check.py --coop dist\native\BHD64.exe "C:\Games\Delta Force Black Hawk Down"
```

The first stock parser rejected the second BH00 marker. The separate co-op reader checks four starts on 27 maps and the single shared helicopter start on TS02. It loads the WAC from the map folder or HostScripts and rejects ambiguous copies. Stock parsing still requires one start.

The Python reader independently compares object and event counts, trigger and action data, WAC bytes, spawn coordinates and terrain heights with the executable's `--verify-coop` output. Linux x64 and Windows x64 under Wine agreed on all 109 rows. This checks installed files only. Joining, movement and vehicle seats require live client tests.

## Native checkpoints

The quicksave stores an ordered input history with frame durations and a mission fingerprint. Playback rebuilds a separate session. A mismatch in the state check aborts the load before changing the active mission. The check covers player pose, health, carried weapon, selected equipment, ammunition, mission variables, objectives, triggered rules, actor positions and health. The history reconstructs other state through simulation. Private AI timers, current sound playback and projectile internals have no independent field comparison.

The opening test drives 50 frames at 50 ms each and saves during a reload on the range. It resumes for 60 more frames, comparing the simulation and the final 640 × 480 image with a continuous run. All 28 maps passed. The two x64 builds exchanged all 28 saves in both directions. Each incoming file reproduced the same payload on immediate re-save. Independent input histories differed in seven moving vehicle starts due to floating-point yaw rounding. The check permits less than one billionth of a degree on that field only. Saved headings retain full precision.

On TS02 the test restores at 90 seconds. During unmodified play the idle rider died under fire in both runs. In the controlled landing test, event 5 removes two enemy groups. Both runs dismounted, completed the first goal and displayed the second. The controlled result does not demonstrate survival in a normal mission.

In the Windows x64 viewer under Wine, walk and fire on BH00, save with F5, restart with F6 and exit. Start enhanced graphics on TS01 and press F9. The game returned to the saved BH00 position with the depleted magazine. Longer histories may take several seconds to reconstruct.

To repeat the exchange, build the `checkpoint` target from `native/check.mk` for Linux and compile the same test for Windows. Run this in an isolated Wine prefix with a private display. Keep the output directory out of Git.

```sh
mkdir -p dist/save-linux
make -C native -r -f check.mk out=../dist/save-linux ../dist/save-linux/checkpoint
(cd native && x86_64-w64-mingw32-g++ -std=c++17 -O3 -pthread -static checkpoint_tests.cpp scene.cpp runtime.cpp events.cpp routes.cpp landscape.cpp wac.cpp world.cpp -lwinmm -lgdi32 -o ../dist/checkpoint.exe)
sh native/check_saves.sh "$game" dist/save-linux/checkpoint dist/checkpoint.exe
```

The [retail tests](RETAIL_SAVES.md) cover the separate BMX format. The original executable cannot consume native input journals.

## Scripted particles

The simulation reads target marker 6088 and passes BMS and WAC effect requests to timed emitters. Both the main view and the weapon scope sample the simulation clock. Controlled tests use real mission markers for white haze in BH18, water explosions in BH02 and dirt bursts in TS10. Linux sanitizer and Windows x64 Wine runs checked depth rejection, repeated requests, deterministic redraw and expiry. Durations, trajectories and opacity remain estimates. Oil slicks and burning debris are missing.

## Slot menu and limits

The 28 installed maps specify 140 save slots in total. Linux x64 and Windows x64 under Wine checked the slot reader, wrong filenames, replacement after an earlier load, screen coordinates and the 128 × 128 preview. Linux also ran the menu tests with address and undefined behavior sanitizers.

In TS01 save three times while changing the camera heading. Check that F5 rejects a fourth save. Press F8, choose the first slot and confirm. Saving again replaces slot two. Relaunch, open the menu from the TS01 map, click slot two and click OK. Confirm that the camera returns to the saved view and the next save uses slot three. In BH00 compare the file byte for byte before and after a rejected second save, then repeat after F9. These checks passed using the Windows executable under Wine.

Compare the original load screen at 1024 × 768 with the centered 4:3 native page. The background and fonts come from the installed archives. Button shading and typography are approximate. The two sets of previews show separate play sessions. [Retail probes](RETAIL_SAVES.md) document the original menu and file layout.

### Radio Aidid endings

The event test sets the four earlier milestones and puts the player in the extraction area. Check the one-second delay, helicopter dispatch, fifth objective and victory dialogue. A separate casualty test checks the two-second delay and failure dialogue. The flyby test moves the helicopter into the script area. All 177 rules load. The separate solo replay starts at the campaign spawn. See [retail save comparisons](RETAIL_SAVES.md#event-timing) for the separate range experiment.

### Bandit's Crossing river landing

Use the unmodified 1.4.0.20 campaign with neutral input. The first three snapshots showed the native boat arriving early. Event 22 stopped the boat before the original did, which also started events 8, 23, 24, 27 and 44 early. The corrected boat uses measured cruising speed, braking and a one metre margin inside the authored waypoint radius. The margin is an estimate for type 1256. Check it on other rivers.

| Retail tick | Player position difference | Matching event states |
| ---: | ---: | ---: |
| 383 | 1.016 m | 177 of 177 |
| 1098 | 1.123 m | 177 of 177 |
| 1501 | 1.106 m | 177 of 177 |
| 1843 | 0.764 m | 177 of 177 |
| 1900 | 0.838 m | 177 of 177 |
| 2126 | 0.858 m | 177 of 177 |
| 3117 | 0.845 m | 177 of 177 |
| 4037 | 0.881 m | 177 of 177 |
| 5592 | 0.813 m | 177 of 177 |

All nine snapshots now agree on the 177 nonempty event flags. They were used for calibration. At ticks 3117, 4037 and 5592 the previous build matched 172, 173 and 171 flags respectively. These results cover the opening 90 seconds with a stationary player. They do not measure the route after leaving the boat.

At tick 1900 the lead soldier in group 20 was roughly 20 metres behind the original. The earlier movement model turned him into building 317 before waypoint 9 on route 22. During a numbered patrol order the estimated default pace is now 2.04 metres per second walking and 5.45 running. Using half the authored waypoint distance for arrival keeps the patrol in the alley. Sidesteps use the same collision checks as forward movement. The group reaches point 9 before tick 3117.

Group 27 is a truck. SSN 1138 moved only 5.3 metres before the first landing snapshot at tick 3117. Using road acceleration and steering keeps it short of point 5 at tick 5592. Its position error is still about five metres there. Check the final turn against a later sample.

Event 1 assigns group 59 to the nearest marker on list 67 and reveals the first objective. The compiled list ends with two distinct markers labelled 7. The patrol test uses the stored order on level terrain without combat. It checks both soldiers and rejects explicit destinations 7 and 8. Their subsequent movement south in the original still needs investigation.

### Replaying a report

Use [trace_save](tools/README.md#trace-a-native-save) on a copy of the original journal. Compare the same journal across builds before comparing different input recordings. A change to movement or script timing can cause a save from a previous development build to fail its final state check. Preserve that check and the original file. The trace retains the prefix for diagnosis.

The first native slot build at `24b67e0` predates the patrol and flight changes. The current loader checks the save format, mission data and input stream before simulating. If playback ends early or the final checksum differs, it retries the campaign build at `9607647` and then the earlier slot build. A mismatch after both attempts still fails. The retry uses the same mission files and input records. Successful playback keeps the selected rules for the rest of that session.

All 28 opening saves from that build passed on Linux. BH02, BH14, TS01 and TS07 used the fallback and also passed in the Windows build under Wine. The TS01 regression test starts a flight with the earlier movement model, saves and reloads twice, and compares the exact journal after both cycles. The BH02 test does the same for the campaign build. Of 28 opening saves from that build, 20 loaded directly and eight used campaign rules. Longer sessions and other development versions still need separate checks.

### Marka Breakdown convoy timing

Start the unmodified campaign in 1.4.0.20, leave the player stationary and take F5 snapshots. Record SSNs 4, 9, 3, 5 and 486 in convoy order. Run the same opening through the classic simulation.

```sh
dist/tools/compare_events --actor 4 --actor 9 --actor 3 --actor 5 --actor 486 "$game" "$save"
```

The first difference was event 8 at tick 527. The lead Humvee was already on the shared road in x64. The new model integrates forward movement along the steering angle, carries velocity across the junction and uses separate approach speeds for the two Humvee models. Acceleration and turn radius are estimates from the reference positions. The model applies to the five departure groups in this mission.

Sixteen snapshots at fifteen distinct ticks matched all 162 nonempty event flags apiece. Two independent captures at tick 1563 agreed on the vehicle positions. Each vehicle column gives horizontal separation in metres.

| Tick | Lead Humvee 4 | Humvee 9 | Humvee 3 | Player vehicle 5 | Rear Humvee 486 |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 238 | 0.150 | 0.000 | 0.000 | 0.000 | 0.000 |
| 366 | 0.888 | 0.246 | 0.000 | 0.000 | 0.000 |
| 484 | 1.155 | 0.108 | 0.000 | 0.000 | 0.000 |
| 527 | 1.181 | 0.314 | 0.000 | 0.000 | 0.000 |
| 763 | 1.429 | 1.440 | 0.240 | 0.384 | 0.000 |
| 1139 | 0.751 | 2.853 | 0.362 | 1.431 | 0.000 |
| 1563 | 0.838 | 0.543 | 2.356 | 2.045 | 0.273 |
| 2189 | 0.690 | 1.960 | 0.766 | 0.683 | 3.059 |
| 2811 | 1.314 | 0.663 | 0.559 | 0.621 | 1.637 |
| 3751 | 0.563 | 2.013 | 1.484 | 1.002 | 2.766 |
| 4203 | 0.869 | 1.824 | 4.636 | 0.695 | 5.561 |
| 5027 | 1.427 | 0.511 | 1.165 | 0.343 | 3.415 |
| 5279 | 1.762 | 0.582 | 0.921 | 0.689 | 4.186 |
| 5608 | 1.667 | 1.505 | 1.676 | 0.399 | 3.165 |
| 5641 | 1.621 | 1.811 | 2.027 | 0.291 | 3.345 |

On the previous build the rear Humvee was 8.451 metres ahead at tick 3751 and event 13 had fired early. Slowing the fast approach and short bends brought that separation down to 2.766 metres and kept the speed change pending. The second Humvee's error grew from 1.685 to 2.013 metres at the same tick. The player vehicle's error grew from 0.985 to 1.002 metres.

Two later saves exposed a second divergence. At tick 5027 the mounted Humvee was 17.167 metres behind and event 85 was still waiting for group 7 to reach point 27. Separate high-speed corner estimates for the leading pair and the mounted truck kept the lead Humvee ahead of the second Humvee and put the player vehicle within 0.35 metres of the reference. These snapshots informed the estimates. Check the trailing escorts again on fresh runs through the ambush. A matching latch does not establish the exact trigger time or action completion.

### Marka Breakdown ridge

Continue the same neutral opening and add `--actor 2560`. The first new save at tick 5279 showed the lead pair 7.056 and 5.608 metres ahead. Braking before leaving list 2 brings both within two metres. On the ridge the RPG soldier walks a triangle on list 60. In the original the last return leg covers 10.85 metres in 329 ticks. Moving at 1.5 metres per second without stopping put him 12.678 metres off at tick 5641. A walking pace of 2.04 metres per second with a turn at each point left him within a metre horizontally across these samples. His height origin differs by about a metre. The walking pace, turn duration and corner radius are estimates.

Before the contact correction, event 115 was set at ticks 5608 and 5641 only in the native run. A contact trace identified the stationary RPG soldier 1765 targeting Humvee 9 at 90.18 seconds. In the two retail saves the soldier still faced 150 degrees. Compare the isolated test below before adjusting any mission triggers. The latest neutral simulation died at tick 6531. The original showed the death camera shortly after saving tick 5641. The difference in damage timing remains open. No run here demonstrates event 35 or victory.

### Controlled vehicle contact

Use a disposable 1.4.0.20 installation. This experiment replaces the range with two stationary pairs on the same terrain. North has a protected Humvee, south has an ordinary one. The soldiers face away from the player. The attack distance field is 140. No combat outcome is forced.

```sh
python3 -B native/probe_humvee.py "$game" "$new_folder" --north 41 --south 40 --fov 180
python3 -B native/probe_humvee.py "$slot"
```

Between commands, put the generated files in the disposable game root. Start Weapons Range South in Instant Action and press F5 after four and nine seconds. Check the seen, targeted and hit flags in each save. Both saves in each of these runs agreed.

| North metres | South metres | Field of view | North seen and targeted | South seen and targeted |
| ---: | ---: | ---: | --- | --- |
| 38 | 38 | 90 | Yes | Yes |
| 40 | 45 | 90 | Yes | No |
| 41 | 40 | 180 | Yes | Yes |
| 42 | 41 | 180 | No | No |
| 43 | 42 | 180 | No | No |
| 50 | 60 | 90 | No | No |
| 70 | 80 | 90 | No | No |
| 118 | 95 | 90 and 180 | No | No |

For the 38 metre pair use `--offset 127` to move the northern pair away from the player. The northern soldier settles about 0.64 metres closer to the Humvee than his placement suggests. The observations bracket automatic acquisition between about 40.4 and 41 metres. The simulation uses 40.5 for this pairing. Explicit targeting, scripted attack distances, retention of an existing target and other vehicle types need separate checks. Neither pair set the hit flag.

Build the trace tool with `mkdir -p dist/tools && make -C native -f check.mk out=../dist/tools ../dist/tools/trace`. Run `python3 -B native/test_humvee.py "$game" dist/tools/trace` for the native visibility and targeting checks. The simulator now enables combat when a hostile actor appears in an edited BH00. The stock map starts with five friendly actors. These tests check automatic acquisition by type 1698 against type 1226 (`fhum2`). The LAV is a different vehicle, type 1216 (`flav`).

Two differences remain in the controlled test. At a placement of 41 metres north, the native soldier stays at the placed position and misses the contact the original soldier makes after settling. When a rocket intersects a Humvee, the native game can set the hit flag even though neither original hit flag was set. The tests print those flags separately. Check actual impacts before changing the meaning of a hit.

### Individual sight and targeting conditions

Use a disposable 1.4.0.20 installation with the same setup as the vehicle test. This version gives the northern soldier an RPG and the southern soldier a rifle. Both face blind infantry targets. The probe records both directions of contact and watches casualties, health loss and shooter survival.

```sh
python3 -B native/probe_contacts.py "$game" --case boundary --write "$work/boundary"
python3 -B native/probe_contacts.py "$save" --case boundary
python3 -B native/probe_contacts.py "$game" --trace dist/tools/trace
```

Between the first two commands, copy the generated files into the disposable game root. Start Weapons Range South, leave the player still and save after four and nine seconds. Repeat with each case in a new folder. The control used a later second save at about 16 seconds.

| Case | Shooters | Targets | North forward events | South forward events |
| --- | --- | --- | --- | --- |
| control | 60, 61 | 20, 21 | 1, 2, 5, 6, 13, 14 | 21, 22, 25, 26, 33, 34 |
| boundary | 127, 128 | 255, 256 | 1, 2, 5, 6 | 21, 25 |
| swapped | 128, 127 | 126, 129 | 1, 5, 13 | 21, 22, 25, 26 |
| high | 168, 169 | 132, 133 | 1, 5 | 21, 25 |

The first native difference in the boundary case was event 13. Group 40 reported seeing actor 255. Retail registered sight of group 4 but left event 13 clear. The same distinction applied to individual shooters at 128 and above. Both saves for each case agree on all 12 forward sight and targeting conditions and the three control events. The probe verifies the trigger table before comparing a save.

The native rule applies to nonplayer contacts only. It keeps full IDs for group membership, hit records and lifecycle checks. In the swapped case the original recorded actor 127 hitting actor 129 even though it did not record sight of 129 by individual ID. The probe prints additional events separately. Before the launcher correction the native RPG killed the northern target within nine seconds in all four tests. After the change it still does so in the boundary and high cases. None of the eight retail saves reports this kill. Reverse contacts, player contacts and hit attribution still need independent tests.

### Launcher trials

Record the original game at 1024 by 768 and 20 frames per second. Use the disposable 1.4.0.20 range setup above. Test one generated folder at a time. Leave the player still after entering the map. These are edited maps with a side view of the shooter. The observer is still a valid player target.

From the native directory run

```sh
out=$(mktemp -d)
python3 -B probe_launcher.py "$game" --write "$out/maps"
make -r -s -j3 -f check.mk out="$out" "$out/trace_launcher"
python3 -B probe_launcher.py "$game" --trace "$out/trace_launcher"
```

Start recording half a second before pressing Enter. Times below are seconds from the recording start. The native trace starts at simulation time zero, so the comparison allows half a second for the different start and frame sampling. Compare the intervals separately.

| Target | Original muzzle flashes | Native launches |
| --- | --- | --- |
| Infantry at 10 metres | 2.00, 25.85 | 2.05, 26.05, 50.10 |
| Humvee at 38 metres | 2.10, 25.90, 49.70 | 2.05, 26.05, 50.10 |

The third retail rocket crossed the Humvee's position in about 15 frames. The native estimate is 50 metres per second with a 24 second firing interval. The game previously fired every five seconds. The native launcher keeps checking visibility between shots. Reacquiring a target cannot bypass the interval. Older checkpoints can retry the previous flight, timing and aim rules when replay diverges.

The first retail rocket passed the infantry target. The second burst at his feet. Save tick 2606 shows a death and health loss without a direct hit. The native target survived until the third rocket. In the vehicle trial the original save at tick 3537 shows no hits. A separate close test with the Humvee at (1242, 205) and heading 53 showed an impact at the hull and a positive hit flag at tick 3605. Keep direct hits distinct from blast damage. The wider spread is an estimate. Aim, target choice, launch pose, gravity and collision still need work.

Both generated maps match the filmed BMS inputs byte for byte. Linux and Windows x64 under Wine produced identical launch and blast traces. The timing check only compares shots while a retail target is present. It does not certify hit locations or outcomes.

A native 60 second scan of all 28 openings recorded eight launches. BH11 fired twice, BH13 fired four times and BH16 fired twice. The blast log also includes artillery. The player survived the minute in BH11 and BH13, unlike the earlier retail casualties. BH14 ended at 46.016 seconds without a launcher firing. Check moving targets and the cause of death separately before tuning the launcher again.

The same build passed the scene checks and all 86 co-op opening and casualty checks. Separate native TCP participants finished BH19 with two, three and four players at ticks 4199, 4194 and 4198 respectively. Each run completed all three objectives and retained all five vehicles. Player one died in the two-player run. These are local native sessions with automated input. They do not establish interoperability with retail.

### Absent order recipients

Use the disposable 1.4.0.20 range setup. From the native directory, generate one test at a time, copy the loose files into the disposable game, enter Weapons Range South and save after about four and nine seconds. Verify the two saves before switching cases.

```sh
python3 -B probe_recipients.py "$game" --write "$work/orders"
python3 -B probe_recipients.py "$save"
python3 -B probe_recipients.py "$game" --conditions --write "$work/conditions"
python3 -B probe_recipients.py "$save" --conditions
```

Each order sits between two writes to a variable. A second event tests both the first latch and the final value. The original set all 23 flags at ticks 237 and 565. The native trace agrees. Another capture checked clearing a route, following, speed 90 and removing blindness. No actor is created for an absent recipient. Real recipients still have to accept their orders before the batch can fire.

At ticks 235 and 563 the original treated three absent individual actors as dead. It rejected Alive and Not Dead and accepted Not Alive. The native runtime now matches these checks, the live player controls and both linked cleanup events. The probe also records empty group 58 and waypoint marker 659. The four group conditions are covered by the empty group tests below. The four marker conditions remain unsupported. Duplicate IDs and invalid destinations still block orders.

For the three changed opening traces, copy the original BMS unchanged from the installed archive into the disposable game as a loose Instant Action mission. Keep the stock sidecars and save without walking or firing. Compare each F5 file with `compare_events`. Counts include pending delayed actions.

| Mission | Tick | First mismatch before | Previous match | Current match | Player position difference |
| --- | ---: | ---: | ---: | ---: | ---: |
| Diplomatic Immunity | 351 | 56 | 96 of 101 | 101 of 101 | 38.996 m |
| Valiant Soldiers | 642 | 0 | 120 of 128 | 128 of 128 | 0.868 m |
| Aidid Takedown | 227 | 0 | 69 of 70 | 70 of 70 | 3.905 m |

Valiant Soldiers event 72 latches at the start and fires after one second. The previous build also dropped event 6 when soldiers 4207 and 4230 were absent, suppressing the initial rescue instructions. In Diplomatic Immunity the two helicopters still differ horizontally by 38.779 and 36.725 metres. These are opening checks only.

Two more runs of Diplomatic Immunity also matched all 101 flags. Use `--actor 761 --actor 2337` to compare the inbound pair. Before the flight correction the native lead helicopter covered too much distance before the first marker. Its horizontal error grew from 36.379 metres at tick 215 to 38.779 at 351 and 45.634 at 713. The second aircraft differed by 34.440, 36.725 and 43.360 metres. Check acceleration and cruise separately. The later two samples imply a retail speed near 29.5 metres per second against 30.56 in the native build.

### Diplomatic Immunity flight

Compare the unmodified BH13 opening in Instant Action with no movement or firing. Make multiple F5 saves on the approach and in the circuit. Keep each run in a separate directory because the original reuses slot names. Compare the same files with fc3ef91 and the revised build.

```sh
dist/tools/compare_events --actor 761 --actor 2337 "$game" "$slots"/*.bmx > revised.txt
python3 native/tools/plot_convoy.py earlier.txt revised.txt flight.html
```

The pair accelerated from rest and covered about 476 metres between ticks 215 and 1218. The native estimate uses a 29.46 metre per second cruise. It applies only to the initial routes of these two Little Birds before scripted speed changes. The aircraft slow inside the waypoint radius and begin turning before reaching the marker. The event clock still waits for the marker crossing.

| Retail tick | Earlier player error | Revised player error | Lead horizontal error | Escort horizontal error |
| ---: | ---: | ---: | ---: | ---: |
| 215 | 36.568 m | 0.119 m | 0.120 m | 0.317 m |
| 1218 | 54.506 m | 0.340 m | 0.132 m | 0.373 m |
| 2035 | 71.952 m | 1.654 m | 1.885 m | 10.849 m |
| 2203 | 72.865 m | 2.358 m | 0.860 m | 5.936 m |
| 2538 | 79.682 m | 6.743 m | 6.512 m | 6.616 m |

Linux x64 and Windows x64 under Wine produced identical comparisons. All 101 event flags agreed at 12 of 12 samples, up from seven. Events 19, 23, 40, 42 and 46 had fired early. Check the escort separately at tick 2538. Its heading was 171.115 degrees against 221.228 degrees in the original. Matching flags at a sample does not establish exact trigger times or verify the remaining objectives.

Of 28 one-minute opening traces only BH13 changed. The stationary player died at 58.816 seconds after four RPG launches. The last paired save is at 40.94 seconds. The later death and the pickup sequence still need retail comparison.

### AI group transfers

Use the original 1.4.0.20 executable in a disposable copy. Generate two separate Weapons Range South maps. For each map, copy its files into the test game, select it in Instant Action and use F5 after the first second. Preserve the corresponding save before switching maps.

```sh
python3 -B native/probe_groups.py "$game" "$work/later"
python3 -B native/probe_groups.py "$game" "$work/immediate" --same-batch
dist/tools/compare_events --map "$work/later/spbhd_00.bms" "$game" "$work/later.bmx"
dist/tools/compare_events --map "$work/immediate/spbhd_00.bms" "$game" "$work/immediate.bmx"
```

Each fixture assigns two soldiers to each source group and one to each destination. MED 25 moves a single SSN. MED 17 moves both source members. A kill order addresses either the source or the destination. SSNs 302, 304, 306, 310, 311 and 312 died. The emptied source groups 24 and 26 satisfied Dead and Not Alive even when their former members survived. This differs from a group that never existed.

Linux x64 and Windows x64 under Wine agreed with all 14 retail flags at tick 375 for delayed kills and all 21 at tick 372 for same-event kills. Both tests had 0.868 m of player position error. Neither fixture is a campaign run.

The Valiant Soldiers test in `group_order_tests.cpp` moves the player directly between areas on the original BH17 map with combat disabled. Events 18, 54, 86 and 105 add five people to the squad and increment variable 99 to four. Event 114 dispatches all six squad members onto route 32. The separate debugger test removes event 18's triggers in a temporary copy to inspect SSN 125 immediately.

Compared with 35cc67f, 95 additional BMS rules loaded across 15 maps. No earlier rule was disabled. All 28 neutral one-minute traces were unchanged. These traces stop on death and do not exercise the rescues.

### Co-op passenger views

Run the carriage tests with the game directory as the first argument. In BH01 check the stock formation and the Campaign Co-op markers. The Humvee passenger floor is about 0.44 metres above the model origin. The gunner starts above the roof. Each front passenger should see the road through the glass and the gunner should see no boots across the sights. The rear view should show both seated passengers. Check the same seats during a turn and after dismounting.

In TS01 check the right rear passenger against the Black Hawk floor. The seated animation starts at the hips. A camera measured from the marker instead of the deck can put the player near the ceiling.

These checks cover initial placement. They do not establish retail camera alignment or a complete mission run.

### Delayed objective credits

Run `sh native/coop_test.sh "$game" BH00` for a quick check. The closing tests replace the range events with two timers that reproduce the Last Stand delay. Each peer checks victory and objective five at frames 13 and 44 on the batched clock. The legacy run checks frames 10 and 40. Both use ten updates per second. Movement and firing inputs must have no effect after victory. The clock runs once per shared frame regardless of player count.

Before the fix all three rosters missed the objective. Linux x64 and Windows x64 under Wine passed with two, three and four players after the change. These are timing tests. They do not count as campaign completions.

### Competitive multiplayer

After `sh native/coop_test.sh`, build a persistent copy of its test peer by linking `coop_tests.cpp` with the scene, runtime, events, routes, landscape, world and WAC objects. Run the following from the repository root.

```sh
python3 -B native/arena_matrix.py "$peer" "$game" --jobs 4
```

On Linux x64, all 44 sessions passed with Black Hawk Down and Team Sabre installed. Four sessions on Weapons Range South used real rifle fire, three-second respawns and a two-kill score limit. Player one won in two, three and four player deathmatch and four player team deathmatch. The other 40 sessions launched four separate processes on each multiplayer BMS. The peers exchanged controls for 90 ticks, rendered one frame and compared final positions, health and ammunition. These are opening checks only.

Before the terrain fixes, six Team Sabre maps failed on missing terrain overlays and two Black Hawk Down maps rejected a tile index of 71 outside the atlas. The six use the terrain colormap. Mines Eye and Road Rage omit the invalid tile. Compare those areas with retail before claiming visual parity.

### Blue Players without AI

Use `probe_recipients.py --blue` for both generation and save inspection. In the disposable Weapons Range South mission the original set all 31 flags at tick 317. Native replay of the same map and save matched all 31 event states. The position difference was 0.868 metres. The four extra orders come from TS01 events 26 and 28. TS01 transfers soldiers into group 1 at event 4, so this empty-group observation cannot establish those soldiers' behaviour.

## Vulkan scene comparison

Build the Vulkan client and run the same camera through both rasterizers on a machine with a Vulkan driver. The output directory must be separate from the game data.

```sh
BHD_VULKAN=1 sh native/build_linux.sh
sh native/tools/vulkan_compare.sh "$GAME" /tmp/openbhd-check --enhanced --require-direct --frames 3 --max-mae 0.5 BH00 BH06 TS03 TS10
sh native/tools/vulkan_compare.sh "$GAME" /tmp/openbhd-check --classic --require-direct --night --size 2560 1080 --zoom 1.6 BH08 TS07
sh native/tools/vulkan_compare.sh "$GAME" /tmp/openbhd-check --enhanced --timing-only --frames 5 BH00 TS03
```

The harness advances the opening for four seconds and freezes the simulation. It warms each renderer once, times repeated scene draws and writes CSV to standard output. Each PPM pair shows software on the left and Vulkan on the right. Inspect the difference images for displaced edges and lost detail even when the mean absolute RGB error passes. The threshold uses channel values from 0 to 255.

This test excludes HUD drawing, swapchain presentation and live input. It compares two OpenBHD paths. Retail reference captures and multiplayer tests are separate checks.

The CSV counts one warmup plus the timed frames. `--require-direct` fails if any scene needs a CPU readback or finishes without a GPU image. In comparison mode the harness downloads each finished frame to measure the result. That diagnostic transfer is included in the elapsed time and excluded from `scene_readbacks`. `uploads` counts camera depth uploads, including reflected views. It does not measure bytes. `occlusion` counts contact shadow passes. `direct_frames` counts completed scenes available for GPU presentation.

Use `--timing-only` to measure scene latency without downloading images. It requires direct output and waits for GPU completion after every draw. It writes no images and leaves pixel error columns blank. Run the comparison separately for `--max-mae`. The wait prevents frames from overlapping, so these timings cannot predict live frame rates.

Check TS03 along the reeds on both banks. On BH00 go prone and check the nearest terrain for a flat stripe. Repeat with the rifle raised, then use BH08 to compare the night vision toggle. On Windows, repeat at 4x supersampling and open F10 over the scene.

## Desktop and network checks

The title label comparison at 1024 by 768 was within two pixels on Linux and one under Wine. This checks placement only. Native Windows hardware and physical surround playback still need coverage.

With 32 scripted native peers over 500 ticks, observed send rates after startup were 31.93 to 32, 37.92 to 38.98, 63.74 to 64 and 124.57 to 124.87 Hz for targets of 32, 40, 64 and 125 Hz. A separate virtual display run with one rendered client and 31 bots advanced at about 12 ticks per second with OpenGL and 16 with Vulkan at a 40 Hz target. Repeat on hardware before drawing conclusions about GPU performance.

Run `sh .github/test-crash.sh native client` from the repository root for offline crash review checks. See [crash privacy](../CRASHES.md).

### Enhanced light and shadows

Enhanced terrain uses the same estimated sun direction as the shadow map.
Central height differences shade slopes and a local height comparison darkens
hollows. A filtered shadow test softens projected edges. The material pass
estimates sky colour from haze, adds ground bounce and compresses bright
reflections before quantization. These are approximations.

For the paired check, use the matching OpenBHD-Renderer checkout and run
the following commands from the engine root. Compare the right half of each
pair between revisions for Vulkan. The error limit measures CPU agreement.

```sh
sh native/tools/vulkan_compare.sh "$GAME" "$OUT" --enhanced --size 1280 720 --require-direct --frames 3 --max-mae 0.5 BH00 BH06 TS03 TS10 BH08
sh native/tools/vulkan_compare.sh "$GAME" "$OUT" --classic --size 960 540 --require-direct --frames 1 BH00 TS10
```

On Linux with a Radeon RX 6900 XT and Mesa 26.3.3 the highest enhanced
mean absolute channel error was 0.071 on BH06. Classic frame pairs matched
the earlier engine deeafb6 and renderer 7c319ff byte for byte on BH00 and
TS10. These checks use stationary opening views without HUD or presentation
filter. They do not measure sustained frame rate or retail accuracy.

## Drug Smuggling Harbor squad orders

In TS01 event 4 transfers soldiers 32, 33 and 34 to Blue Players. Events 26 and 28 issue AI order 28 followed by individual routes. To isolate those orders on retail 1.4.0.20, run the following from the native directory. Each output directory must be new.

```sh
python3 -B probe_squad.py GAME control18 --route 18 --mode 0
python3 -B probe_squad.py GAME run18 --route 18 --mode 5
python3 -B probe_squad.py GAME control19 --route 19 --mode 0
python3 -B probe_squad.py GAME run19 --route 19 --mode 1
```

Copy one set of loose files at a time into a disposable installation. Start Weapons Range South, stand still and press F5 at about four, seven and ten seconds. Archive the saves separately before changing maps. Run the comparison for each set with its own BMS file.

```sh
compare_events --map run18/spbhd_00.bms --actor 32 --actor 33 --actor 34 GAME saves18/*.bmx
```

With no enemies present, both orders preserved the subsequent routes. At tick 441 all three 1460-byte actor records matched their respective retail controls. The original squad ran about 5.45 metres per second. On the control for route 18, native soldier 32 was 8.24 metres behind at tick 243 and 30.08 metres behind at tick 640. Restoring running pace alone left two soldiers blocked at the first marker. A lateral step with collision checks let them continue.

The five runs included an additional mode 1 test on route 18. Across 15 saves all three event flags matched. Maximum horizontal position error was 5.734 metres. These tests cover movement after explicit redirects. They do not establish the effect of either order alone or during combat. The TS01 result still requires WAC validation.

## Harbor mission results

On TS01 with the combined 1.4.0.20 archives, the WAC checker previously withheld BMS events 15 and 19. The active script checks event latches, actor 38 and the voice queue. Door examples in the language reference are comments. The boundary warning clears variable 4. Validate the original actor references and literal operands before allowing either result.

Run the event and WAC suites against the installed campaigns. The TS01 dialogue test sets variable 4, checks the warning from actor 67, then supplies all event latches. All 70 further requests must load an audio sample and wait for the preceding voice. This checks the queue with controlled inputs. It does not verify the order of dialogue during live play.

The extraction test places the player in area 10 with event 10 set and group 17 alive. Objective six and the win must fire together. Removing each prerequisite separately must withhold both. A separate run sets variable 1 and checks that the loss waits two seconds. These are isolated outcome tests. A complete playthrough is still outstanding.

## Harbor landing zone

Start TS01 with the original G3 and crew. In the 10 Hz scene test, dismount at 66 seconds and walk on heading 36 for 3.7 seconds. Before the fix, soldiers 32, 33 and 34 remained near the hull on point zero of routes 5, 6 and 4. At 135 seconds event 4 had still not fired.

The first exit leg now allows the same collision-checked sidesteps as the squad's numbered patrols. In the 20 Hz case, walk on heading 105 for 1.6 seconds and then heading 15 for 2.1 seconds to clear the hull. The direct heading 36 can leave the player against the aircraft at this timestep.

Linux x64 and Windows x64 under Wine reached event 4 at tick 1013 and tick 2026 respectively for 10 and 20 Hz. From 105 seconds walk north for 15 seconds. At 135 seconds both aircraft must have progressed on route 11. All three soldiers must be alive, in Blue Players, following route 126 and within eight metres of the player. Enemy sight and mission scripts remain unchanged. This test stops before the harbor fight.

## Harbor boats

In a TS01 save from retail 1.4.0.20 at tick 981 the pickup boat and both drug boats were within four centimetres of water level 35. Previously the native drug boats were at 29.805. The pickup boat descended to 27.17 on route 16. Pilot 38 stayed at the original pickup location while boat 67 moved.

Run `compare_events --actor 67 --actor 38 --actor 65 --actor 66 GAME SAVE.bmx` with an opening save. At tick 981 the three native hulls were within six centimetres of their retail heights. The pilot differed by 0.392 metres horizontally. The native position is at deck height, about a metre below the retail actor origin. The flotation and boarding motion are estimates.

To board, swim toward either side of the open aft deck. Face the rail and swim forward. To leave, stand beside the same rail and use the boarding control. The scene suite starts a controlled swimmer beside the pickup with only the three hulls, pilot and river markers present. Check the pilot follows the pickup, the player stays aboard through the turn and the exit returns the player to the water. Check older TS01 journals with the checkpoint suite.

An unmodified solo run boarded at the pickup, completed objective one and followed route 16 through point two. The squad missed its boarding deadline in that run. The controlled boat test and this partial replay do not count as mission completion.

## Drug boat demolition

Use the TS01 scene test with the combined 1.4.0.20 archives. The test detaches the player from the insertion helicopter, disables enemy sight and places a swimmer next to each drug boat. Both hulls previously returned unknown health and survived every charge. The native estimate now gives each 100 health and uses the existing explosive damage and obstruction checks. Retail blast thresholds and resistance to small arms remain unverified.

After visiting area 16, plant one satchel at a time and detonate from a distance. Only the second destruction should trigger event 10. Repeat without visiting the village. Event 61 must report the objective failure and event 19 must end the mission after two seconds. In a third run protect the first hull with its mission attribute and detonate too far from the other. Both boats must retain full health.

## TS01 squad crossing

Run the scene suite with the combined 1.4.0.20 installation. The first crossing test uses the original spawn, squad, hostiles and mission script. It repeats the 10 Hz dismount, fights through the approach with the G3 and boards the pickup from the water. The three soldiers should swim west, turn back along the pier and walk onto separate positions on the raised stern. Before this change they stopped at the waterline and events 49 through 51 killed them.

Thirty seconds after boarding, check objective one, event 27 and all three living passengers. The timeout may fire, but none of the three kill actions may run. This test ends during the river passage.

The second run moves enemies north of the pickup approach out of range to isolate the landing. Keep the player aboard. Event 28 should send all three soldiers over the stern into the water. At the end of route 19 they should be on the bank near (-892, -381). This controlled run does not count toward campaign completion. The timing and placement of the deck crossing still need a retail comparison.

## TS01 ground placement

Compare a retail 1.4.0.20 save at tick 981 with the native scene. Inspect the stationary defenders in groups 11, 12 and 14. Twenty markers put the feet more than three centimetres below the terrain. The corresponding retail actor origins were between 0.848 and 1.037 metres above that terrain. Actor 3 at Foxtrot had native feet at 35.237 metres, a terrain height of 37.726 and a retail origin at 38.722.

The scene test checks both body geometry and simulation positions. Keep the four raised guards at their authored heights and preserve the old placement for the Squad checkpoint profile. In a live replay clear group 12 with the G3 and check event 12 and objective three. This comparison does not establish the exact retail posture or foot offset.

## Drug Smuggling Harbor solo finish

Run the scene suite with the combined 1.4.0.20 game data. The 10 Hz replay in `harbor_finish.hpp` starts in the helicopter with the default G3. It uses ordinary movement, aim, reload, boarding, jumping and equipment controls. The mission, enemy roster, health and loadout are unchanged.

Check the helicopter exit, boat departure and Foxtrot clearance. Follow the river north and visit India. Plant a charge beside each drug boat and detonate from shore after visiting the village. Both hulls must be destroyed and the premature demolition failure must stay clear. Cross the ridge south of the village and enter extraction. Event 15, a Blue win and six completed objectives are required.

Linux x64 and Windows x64 under Wine finished on tick 7234 with 10 health. The three squad members died during the pickup timeout on this route. The separate crossing replay exercises a faster pickup with all three alive. Neither run establishes retail completion or co-op support.

## Active mission navigation

Run the navigator suite with the combined 1.4.0.20 installation and Campaign Co-op installed. Before the fix, TS01 had no initial LAN waypoint. The navigator read a solo table against 1,496 co-op objects. The LAN file also lists its first route 124 marker at index 23 while the marker itself is at 26. All 124 route entries resolve with the same three-place adjustment. TS02 has one shared start and all 164 references already resolve.

The test compares the opening marker of each installed co-op map to the campaign. It then places a test player on each TS01 marker through India and verifies the visits even while the helicopter script hides the display. This is a controlled navigation check. The malformed table cases cover wrong routes, invalid indices, repeated markers, oversized lists and truncation.

## Last Stand solo completion

Run `sh native/test.sh "$game"` with Black Hawk Down 1.4.0.20 and Team Sabre installed. The BH18 replay starts in the damaged building with the campaign loadout. It uses 100 ms frames and ordinary player controls. Enemies, damage, collision and mission rules stay active. The separate demolition fixture still changes the setup and does not count toward completion.

The route follows the east street after the first objective removes the obstruction. The player resupplies at crate 4428, crosses the northern road, clears the mortar crew and plants a satchel. The test checks both tubes, the convoy, the pickup volume and all five objectives. At the pickup point the player goes prone and waits. Event 33 posts the fifth objective three seconds after event 37 grants victory.

On Linux x64 and Windows x64 under Wine the focused replay finished at tick 2,688 with 10 health, 492 firing frames and one round left. This checks the simulation. A full retail comparison is still open.

## Full LAN mission tests

Run `python3 native/coop_mile.py "$game" --jobs 3` with Campaign Co-op installed. Use `--mission` with BH08, BH18, BH19, TS01 or TS04 for a single mission. Omit `--jobs 3` to run one squad at a time. The runner prints the mission source before building. The results below use the installed Campaign Co-op files on Linux x64.

Each player runs in a separate process over loopback TCP. The test compares the final tick, objective results, event IDs, health, ammunition and positions across peers.

In Radio Aidid, every player must fire, reach the roof in area 26 and return alive to area 30. The lead player handles the charge. All clients must confirm the generator and mast are destroyed and both vehicles arrived.

Last Stand requires both mortars destroyed, all five objectives and every survivor inside area 8. Every player must leave the start and fire. Mogadishu Mile checks all three objectives and the five convoy vehicles.

The three-player Radio Aidid squad takes a short detour past the roadblock on the way into the station. In two-player Last Stand the guest leaves 1.5 seconds before the host. Both changes affect replay input only.

| Players | Radio Aidid | Last Stand with final credit | Mogadishu Mile | Drug Smuggling Harbor | Attempted Arrest |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 2 | 2,448 ticks | 2,699 ticks | 4,199 ticks | 7,346 ticks | 5,600 ticks |
| 3 | 2,420 ticks | 2,666 ticks | 4,194 ticks | 7,340 ticks | 5,617 ticks |
| 4 | 2,419 ticks | 2,615 ticks | 4,198 ticks | 7,338 ticks | 5,626 ticks |

The final reports matched between Linux x64 and Windows x64 under Wine in all fifteen sessions. One player died in the three-player Last Stand run and one in the two-player escort. Each mission still requires every peer to report the same outcome. These runs do not test a retail client or a remote network.

### Blocked starts

In Last Stand, marker 9998 places the third player across a wall in building 3202. The short LAN test checks the wall and the chosen start. An earlier run awarded victory even though this player never left the room.

For compact automatic spawns on foot, the engine checks the path from the leader at three heights. If scenery blocks the path, the player shares the original start. This changed only the third Last Stand marker among the installed on-foot formations. Vehicle insertions and explicit `--map` starts keep their positions. The mission files stay unchanged.

Use matching builds and load the mission the same way on every peer. The mission fingerprint distinguishes automatic Campaign Co-op starts from an explicit map, even when the files are identical.

## Radio Aidid rooftop demolition

Run `sh native/test.sh "$game"` with Black Hawk Down 1.4.0.20 and Team Sabre installed. The BH08 fixture in `radio_tests.hpp` moves the player between floors. It leaves enemy sight enabled and uses the mission's own targets and event chain. It does not count as a playthrough.

Before the fix, the generator and radio equipment credited objectives two and three. Event 120 detected a charge near the mast. Detonation left SSN 618 alive because type 1615 had no structural health. Objective four remained open.

The test fires at the mast and then places a charge facing west from (488, -1716.46, 54.65). Planting alone must leave the mast alive. A close explosion destroys it, removes the mesh and fires event 123. Events 132 and 136 follow after the delay with the player back in area 21. A charge on the ground floor and a separate run with the protection flag set on the mast must both leave the objective open.

All three cases passed on Linux x64 and Windows x64 under Wine. The mast uses the existing blast falloff and line of sight check. Its 100 health and resistance to rifle fire are provisional. The [mission walkthrough](https://portforward.com/games/walkthroughs/Delta-Force-Black-Hawk-Down/Mission-6-Radio-Aidid.htm) describes rooftop demolition. A retail damage comparison is still needed.


## Radio Aidid solo completion

Run `sh native/test.sh "$game"` with Black Hawk Down 1.4.0.20 and Team Sabre. The BH08 replay uses normal input from the original campaign start. It leaves enemy sight, damage, equipment, buildings, actors and scripts intact.

The player enters area 21, cuts power, climbs three flights, disables a radio and takes the west ladder to the roof. After planting a charge, the player returns downstairs and detonates inside area 21. The replay checks that the tower fell, the delayed orders fired and both vehicles reached their waypoints. The route passes ammunition crate 3206 on the return trip. Without that stop the player ran dry and died before extraction.

Linux x64 and Windows x64 under Wine both finished in 2,480 frames of 100 ms each. The player completed all five objectives with 10 health, 359 firing frames and 21 rounds loaded plus 185 in reserve. A full 32-bit retail comparison remains open.

## Diplomatic Immunity location checks

The BH13 script describes entering an area with `location`. The installed map defines area 2 but has no area 6. Entering area 2 sets V1. The missing area leaves the second test unresolved, so it cannot set V2 or authorize the later kill order. All five blocks parse. That count does not establish that all five can fire.

The WAC suite checks the installed script at the centre of area 2. A separate fixture visits area 6 too early, then enters 2, 6 and 2 in sequence. It checks boundary points, malformed arguments and both branches of a negated missing location. Linux x64 and Windows x64 under Wine produced matching WAC reports for all 28 maps.

## Startup event conditions

Generate a modified training map outside the game directory. Copy its loose files into a disposable 1.4.0.20 installation. In Instant Action select Weapons Range South. Stand still and save around five seconds and again after fifteen seconds.

```sh
python3 -B native/probe_startup.py "$game" /tmp/bhd-startup
python3 -B native/probe_startup.py "$copy/0spbhd_001.bmx" "$copy/0spbhd_002.bmx"
```

Event 9 changes variable 88 after ten seconds. Each row pairs a startup rule with an ordinary rule. The retail saves gave these latch values.

| Condition | Events | Tick 555 | Tick 1169 |
| --- | --- | --- | --- |
| Variable equals one | 5 and 6 | 0 and 0 | 0 and 1 |
| Variable equals zero | 7 and 8 | 1 and 1 | 1 and 1 |
| Event 9 fired | 11 and 12 | 0 and 0 | 0 and 1 |

The engine previously rejected flag 2 with any condition. It now samples the condition once before ordinary delayed actions can run. Ordering between simultaneous startup and ordinary writes remains provisional. The BH13 test supplies late waypoint arrivals and checks that events 80, 87 and 88 stay inactive. TS04 event 6 still references an absent group.

Linux x64 and Windows x64 under Wine agreed on all 28 BMS and WAC reports. The training map isolates scheduling. It does not verify the full embassy mission.

## Empty groups in Team Sabre

Generate the training map below and copy its loose files into a disposable 1.4.0.20 installation. Play Weapons Range South in Instant Action and save twice without moving.

```sh
python3 -B native/probe_empty_groups.py "$game" --write /tmp/bhd-empty
python3 -B native/probe_empty_groups.py "$copy/0spbhd_001.bmx"
python3 -B native/probe_empty_groups.py "$copy/0spbhd_002.bmx"
```

At ticks 444 and 766 all five absent groups satisfied Dead and Not Alive. An unconditional takeoff order to group 16 allowed the next action to run. The TS04 conditional order stayed inactive. The native test reproduces all 24 latches. A group reserved for a later transfer still uses its own roster history.

For a separate check, extract the original TS03 mission and sidecars unchanged into a disposable installation. Start Jungle Raid in Instant Action. Save without moving or firing. Run `compare_events "$game" "$copy"/0tsbhd_03*.bmx`.

At ticks 495, 1088 and 1636 both Linux x64 and Windows x64 under Wine matched 51 of 53 nonempty event states, previously 48. Events 31, 32 and 33 now fire on the opening update. Events 0 and 40 remain unsupported. At tick 1636 the native boat was 109.25 metres from its retail position.

## Jungle Raid boat approach

Event 0 sets the routes and speeds of the player boat and an absent escort group. The missing recipient used to block the entire batch, including the timer for event 40. The movement model now accelerates the assault boat from rest and uses the authored waypoint radius on turns. Acceleration and cruising speed are estimates.

Use the stock Team Sabre 1.4.0.20 files for TS03 in a disposable installation. Leave the mounted gun idle. Save at several points along the river and run `compare_events --actor 258 "$game" "$copy"/0tsbhd_03*.bmx`.

The first two runs provided seven samples between ticks 233 and 1877. At tick 1636 the horizontal error for boat 258 fell from 109.25 to 9.94 metres. A separate run after calibration gave the following results.

| Retail tick | Previous error | Current error |
| ---: | ---: | ---: |
| 236 | 2.72 m | 3.32 m |
| 1106 | 69.90 m | 4.50 m |
| 2383 | 181.85 m | 18.63 m |
| 2910 | 226.39 m | 11.01 m |

The earliest sample regressed by 60 centimetres. The largest remaining error is on the turn into route 3. All 53 event latches matched at each of the eleven samples. Only the opening was tested. Linux x64 and Windows x64 under Wine agreed on the comparison reports. The route test also compares the first 30 seconds at 32, 64 and 125 updates per second.

### Mission manual pickup

Run the following with a clean retail installation in `$game` and a disposable copy in `$copy`. Use a new empty directory for the generated mission.

```sh
probe=$(mktemp -d)
python3 -B native/probe_manual.py "$game" --write "$probe"
cp "$probe"/* "$copy/"
```

In Team Sabre 1.4.0.20 start Weapons Range South from Instant Action. Save at spawn, walk straight forward for about seven seconds, stop in the finish zone and save again. Inspect both saves before replaying the input.

```sh
python3 -B native/probe_manual.py "$copy/0spbhd_001.bmx"
python3 -B native/probe_manual.py "$copy/0spbhd_002.bmx" --finish
compare_events --map "$probe/spbhd_00.bms" --forward 257 691 "$game" \
  "$copy/0spbhd_001.bmx" "$copy/0spbhd_002.bmx"
```

Replace 257 and 691 with the first moving tick and the first stopped tick for a new capture. The replay uses 62 ticks per second. At ticks 257 and 837, Linux x64 and Windows x64 under Wine each matched all 29 event states. Position errors were 0.868 m and 3.565 m.

The first pickup was at a lateral offset of 0.75 m. The player passed the item at 1 m and kept the first pickup through the remaining items and the finish zone. The native radius of 0.875 m falls between these observations. Vertical tolerance, squad sharing and retention after death still need retail checks. Controlled objective tests in River Raid and Jungle Raid cover individual triggers only.

### Jungle Raid reinforcement routes

The jeeps in groups 52, 60 and 11 receive paths 52, 55 and 65. Each path contains ten distinct markers numbered zero. To reproduce the route check, use an empty output directory and a disposable Team Sabre 1.4.0.20 installation.

```sh
python3 -B native/probe_vehicle_paths.py "$game" numbered --write "$probe"
cp "$probe"/spbhd_00.* "$copy/"
```

Start Weapons Range South in Instant Action. Save on the first straight, through each turn and after both vehicles stop. Repeat in a clean copy for each variant. Compare each set of saves against its own generated map.

```sh
compare_events --map "$probe/spbhd_00.bms" --actor 9999 --actor 9995 \
  "$game" "$copy"/0spbhd_00?.bmx
```

| Variant | Retail ticks | Largest horizontal error | Final error for each jeep |
| --- | --- | ---: | --- |
| numbered | 193, 390, 649, 1033 | 5.46 m | 0.40 m and 0.81 m |
| reverse | 329, 589, 910, 1476 | 4.45 m | 2.35 m and 2.55 m |
| default | 256, 453, 712, 1034 | 4.55 m | 0.39 m and 0.80 m |

The numbered run compares a list of three zeros with a conventional list at velocity 20. The reverse run changes the first lane's table order while leaving its marker positions and IDs intact. Both lanes use velocity 30. The first jeep turns east before driving north. In the default run both lists contain only zeros and neither vehicle gets a speed order. The second vehicle is type 1239.

Linux x64 and Windows x64 under Wine produced identical reports. These samples informed the steering and braking estimates. They measure isolated vehicles on flat ground. Recheck convoy spacing in Mogadishu Mile before applying those estimates to groups with several vehicles.

### Vehicle dispatch to an empty list

Use the same procedure with the `empty` variant. Two technicals from Jungle Raid group 57 start on path 65. After three seconds a group order selects path 57, a one-way list with no markers. A variable write follows in the same action list. A third event checks both the variable and the preceding event.

Retail stopped both vehicles and continued the script. At tick 205 the third event was already set in native and still clear in retail. At 402, 661 and 983 all three latches matched. The largest horizontal error was 2.75 m rounded up. Both x64 builds reported the same values. See [issue 61](https://github.com/OpenBHD/OpenBHD/issues/61) for the timing discrepancy.

The loader requires an explicit one-way flag, zero count, zero indices and no markers. The test suite also checks missing directory flags, stale indices, unsupported recipients, old save behavior and stops at 32, 62, 64 and 125 updates per second.

### Startup timer batches

Use a clean disposable Team Sabre 1.4.0.20 copy for each run. Generate a Weapons Range South replacement, start it from Instant Action, stay still and save several times in the first 15 seconds. Use the same spacing value for generation and inspection.

```sh
python3 -B native/probe_clock.py "$game" --spacing 16 --write "$probe"
cp "$probe"/spbhd_00.* "$copy/"
python3 -B native/probe_clock.py "$game" "$copy"/0spbhd_00?.bmx --spacing 16
compare_events --map "$probe/spbhd_00.bms" "$game" "$copy"/0spbhd_00?.bmx
```

Each timer writes a variable. One event watches the timer and another watches the value. The table shows how many pairs fired in retail. Each native replay matched every nonempty event flag at these saves.

| Spacing in timer units | Save ticks | Pairs fired |
| --- | --- | --- |
| 16 | 191, 388, 648, 1327 | 8, 20, 36, 60 |
| 11 | 221, 471, 1246 | 15, 34, 60 |
| 23 | 370, 564, 758 | 13, 19, 19 |

Spacing 23 uses 57 rows and was recorded after the timing model was chosen. The other two maps include the blank opening row. The empty-list probe above now matches all three flags at tick 205 as well as the later saves.

For the countdown alone, replace the spacing option with `--timers 181`, `--timers 53` or `--timers 60`. Each row has the same long delay. The low 16 bits of its live delay record count down in steps of 64. At ticks 408, 614 and 820 the 181-row save had advanced the first 47, 94 and 141 rows by an extra step. The smaller tables advanced in groups of 15 and 16.

The native model scans one batch every 16 ticks and includes empty rows when computing batch size. It applies to unconditional, nonrepeating startup delays in compiled missions. Conditional delays, repeat intervals and exact scan boundaries still need separate measurements. For Bandit's Crossing, retest the delayed departure at tick 144, the soldier at tick 1900 and the truck at tick 5592. Keep the earlier clock available for checkpoint replay.

## Attempted Arrest helicopter ambush

Use Team Sabre 1.4.0.20. Generate each variant in a separate empty directory outside the installation. Run the loose Weapons Range map in a disposable game copy. Leave the player still and save at intervals with F5. Use each save with its own BMS.

```sh
python3 -B native/probe_aircraft.py "$game" --write "$work/control"
python3 -B native/probe_aircraft.py "$game" --explicit --write "$work/flag"
python3 -B native/probe_aircraft.py "$game" --foliage --write "$work/trees"
python3 -B native/probe_aircraft.py "$game" --flight --write "$work/flight"
compare_events --map "$work/flight/spbhd_00.bms" --actor 100 --actor 101 --actor 102 --actor 103 "$game" "$saves"/*.bmx
```

Each contact lane checks dispatch, sight, targeting, hit and death in that order. Lanes 1 and 3 set flag 45 to one. Lanes 2 and 3 name the aircraft. The explicit variant sets the flag to zero in lanes 0 and 2. All four shooters hit in both variants. With tree 1916 placed at the same relative muzzle offset, all four recorded hits by tick 576. Treating every leaf polygon as solid prevented the ambush.

| Variant | Retail save ticks | Matching event states |
| --- | --- | ---: |
| Control | 351, 573, 795, 1735 | 79 of 80 |
| Explicit zero | 255, 576, 961, 1592 | 75 of 80 |
| Foliage | 354, 576, 798, 1214 | 79 of 80 |
| Flight | 340, 562, 783 | 12 of 12 |

The seven differences concern hit and death timing. Damage, aim and the descent after a fatal hit still need work. Event counts exclude position differences. At tick 783 the default flight covered 341.36 metres in retail and 343.86 metres in the native build. Speed zero held position. Speeds 25 and 110 differed by 2.62 and 15.66 metres.

The scene and LAN tests start event 46 immediately. They keep the original flight path and require the shooters to bring down aircraft 1449 before event 43 awards the second objective. Run `sh native/coop_test.sh "$game" TS04` to compare the order, destruction and credit ticks across peers. These tests skip the preceding fight and arrest. They do not count as campaign completions.

## Simultaneous passenger exits

The TS04 network matrix also runs the original insertion without changing any events. Each peer requests an exit every half second while aboard. The test requires the landing event first, waits for the last jump to finish and checks that everyone is alive, on the ground and at least 70 centimetres apart. Each process reports all exit ticks and final positions for comparison.

Before the fix, the first two passengers landed less than a centimetre apart at all three roster sizes. At tick 1806 the second passenger selected the same patch of ground while the first was still in the air. The exit search now reserves each jump destination until touchdown and checks the player's current position afterward. The solo check uses the same 100 ms frames and runs the exit action after movement, one tick earlier than the network test.

## Attempted Arrest demolition

Run the installed scene tests with Team Sabre. The controlled test in `arrest_replay.hpp` removes the starting ride and blinds enemy actors. It places the player at the original wreck and bridge, plants each charge using the equipment controls and retreats before detonation. The wreck must trigger event 38 and credit objective seven. The west span must disappear while the protected east span remains. Repeat with the second charge on the east span and require both spans to survive.

The centre planks of span 1429 sit around 25.4 metres above datum. Its origin is at 6.57 metres. Check the supporting triangle under a settled charge. A blast at the origin would test the riverbed instead. Deck contact and wreck durability are provisional until compared with retail. This fixture skips the village and keeps the two enemy groups alive, so it must leave objective five open.

## Attempted Arrest solo replay

The installed scene suite also runs `arrestApproach` on the unmodified mission. Stay aboard through touchdown, follow the ridge, clear the village and wait for the Black Hawk. After the ambush, head east to the wreck. Lead the pilot away before detonating the charge.

The replay uses the original Barrett and satchels with 100 ms frames. It checks events 31 and 64 for the village fight, the ambush sequence and the wreck demolition. At the bridge, move north of the soldier at the midpoint and wait for the pilot on the east bank. Destroy the bridge, cover the landing zone and wait for the pilot to reach the helicopter.

The first direct pursuit left the pilot near (336, -819). Following the player around the bend exposed a second problem at the raised bridge entrance near x = 350. The pilot now follows the centre of the player trail. Infantry can step up to 65 cm onto bridge geometry and check for the next plank within half a metre. These movement limits are provisional. They have not been measured in retail.

Run `sh native/test.sh "$game"` with Team Sabre installed. Linux x64 and Windows x64 under Wine reached the wreck checkpoint at tick 3936 with 64 health and won at tick 5533 with 46 health. The test requires all seven objectives, the pilot alive at extraction, both demolition targets destroyed and the scripted Blue win. This counts as one native solo completion. A full comparison with retail 1.4.0.20 is still open.

## Attempted Arrest co-op rescue

With Campaign Co-op installed, run `sh native/coop_test.sh "$game" TS04 --jobs 3`. The three `--rescue` cases require `CampaignCoop/LAN/ccts04.bms`. The matrix skips them if that file is absent. Each process drives its own player over loopback TCP. The host plants and detonates the charge at the wreck. Guests leave on the west side of the helicopter and stagger their departure from the village.

At tick 4080 all players must be alive on foot, the wreck destroyed, the pilot alive and objectives one, two, three and seven complete. Each peer reports player health, centimetre positions and the fired event list. The matrix compares these reports within each session.

The host turns east of the trees on the larger rosters. Guests approach the hill from the west, cover the bridge and follow the host to separate positions at the landing zone. The extraction test requires the pilot alive, the bridge destroyed, all seven objectives credited and every player on foot within 16 m of pickup. Each peer also reports the final tick, ammunition and event list. Run `python3 native/coop_mile.py "$game" --mission TS04 --jobs 3` for these three sessions alone.

The three-player and four-player routes bring two guests within a few centimetres of each other while leaving the wreck. This checks their ability to finish the mission together. It does not establish correct player collision or formation spacing.

## Rope bridge footing

The isolated TS04 demolition test places the player over a gap at (363.1, -826) on the west span. Before the fix a standing player fell from 25.9 m to 14.8 m in 15 frames at 10 Hz. Check the adjacent planks within 25 cm of the player. The test also walks east across the gap at 10, 20 and 40 Hz, then checks that destroying the west span removes its support.

A separate co-op fall near the east bank started at tick 5051. The player drifted south while aiming and left the deck near (423, -828.3). The replay needs to stay on the bridge. The footprint check does not extend the deck to cover that route.

## Gasoline Alley gunship orders

On the combined 1.4.0.20 installation, BH04 events 51 and 52 command group 6 at route 4 point 11. The only member is AH-6 SSN 623. The engine accepted individual firing orders but skipped both group events. The lifecycle tests cover both orders on two gunships and reject invalid values, empty groups and mixed groups.

The scene test keeps events 5, 51 and 52, starts the flight immediately, disables enemy sight and clears the other scripts. The helicopter follows the original route. Linux x64 and Windows x64 under Wine both started the pass at tick 1748, fired 24 salvos at minus four degrees and stopped at tick 1767. The test also checks the exclusive target group and scripted deaths. These are native results at 10 Hz. The unattended original mission ended in player death before the pass. Its full convoy sequence and retail timing remain unverified.

## Individual targeting orders

The MED 2.06b action labels identify three pairs of priority and exclusive orders. Actions 42 and 43 target one actor from another, 44 and 45 target a group from one actor, and 46 and 47 target one actor from a group. The combat tests cover replacement, target loss and selection between surviving players. The lifecycle test reproduces the seven deaths and two second delay in BH04 event 64, then checks all three orders and the objective state.

Linux and Windows x64 under Wine produced matching event, combat and lifecycle reports. The compiler accepts 2,806 of 3,197 campaign events. This measures accepted rules, not mission completions. The player target test below distinguishes the start marker from the live player in TS06 event 52.

## Kharq Island patrol boats

Run the route and checkpoint tests with Team Sabre installed. In TS06 the route test enters area 40, checks the three patrol routes and speeds, then destroys boat 314. Boat 1808 must leave for waypoint 4 on list 4 while the destroyed hull stops. Area 20 dispatches three more boats at 75, 45 and 75 km/h. The test checks the commanded speeds and the lead hull's water height. Retail turn timing and crew behavior still need comparison.

The checkpoint fixture saves and restores both generations of the patrol boat rules twice. A restore must match the recorded state before it can replace the session. Linux and Windows x64 under Wine produced identical route, event and lifecycle reports across the installed missions.

## Valiant Soldiers approach

Run the scene suite with the combined 1.4.0.20 installation. The BH17 replay uses normal movement, combat and reloads. A three second stop at the southern intersection replaces the approach that died at tick 922. The test checks the first rescue in area 6, both flights of the stairs to area 5, the delay before the second rescue and the descent to the third pickup in area 7.

Linux and Windows x64 under Wine reached the first stop at tick 318 and the upstairs room at tick 1,127. Both passed the ammunition pickup and triggered events 68, 87 and 88. With the measured actor health values, Linux x64 and Windows x64 under Wine reached the third rescue at tick 2,316 and the fourth at tick 2,796. It covered the intersection for 70 frames from the resupply doorway and reached extraction at tick 3,337 with 34 health. Joining the squad does not prove a soldier reached extraction. The full extraction test below continues from this point.

## Mutually exclusive event guards

Run the event suite against the combined 1.4.0.20 archives. In the BH17 fixture only the five squad loss events retain their original conditions, delay and actions. Controlled rosters and stage markers put each event at its casualty threshold. Only the matching stage may end the mission after two seconds. Invalid actors, positive cycles and invalid actions must still block dependent events.

The isolated loss checks do not exercise extraction. Linux and Windows x64 under Wine agreed on the event reports and the three rescue replay.

## Valiant Soldiers truck gun

In the combined 1.4.0.20 installation, event 87 sends soldier 41 to list 33. Event 88 orders him onto the gun after waypoint 1 beside pickup 3616. The scene test places the player inside area 16 and lets the soldier walk. The mount fired after 27 frames at 10 Hz. The next frame placed his feet at (570.97, -2421.15, 35.615). A second fixture duplicates the soldier a metre behind him and checks that the occupied seat stays unavailable.

The emplacement test checks the installed gun controls, muzzle rotation, height and visibility. The activation distance is an estimate based on the marker and truck geometry.

## One point past a foot route

BH17 event 68 teleports soldier 4235 before sending him to point 12 of list 23. Its numbered markers stop at 11. Generate a controlled Weapons Range South mission from an owned 1.4.0.20 installation. Use a fresh output directory for each run.

```sh
python3 -B native/probe_foot_orders.py "$game" "$probe" --delayed
cp "$probe"/spbhd_00.* "$copy/"
```

In a disposable copy, start Instant Action and strafe right before the twelve second delay expires. Save before the order, twice on approach and once after the soldier stops. Repeat without the delay, once stationary and once moving after the first save. Compare each set against its own map.

```sh
compare_events --map "$probe/spbhd_00.bms" --actor 4235 "$game" "$copy"/0spbhd_00?.bmx
```

Soldier 4242 follows the valid first point. Soldier 4240 has no order and remains within a metre of his placement. Soldier 4235 walks toward the original player start. In the delayed run the player was at (1268.25, 152.72) before dispatch. At tick 3,103 the soldier stood at (1253.85, 161.25), within 0.25 m of the start.

All six event states matched at each of twelve saves. Across the three runs, the largest horizontal difference for soldier 4235 was 2.231 m. The delayed run ended 0.119 m apart. The comparison replays a stationary player and measures the soldier separately. His starting turn and final facing still differ. Gaps inside a route, duplicate markers and vehicle orders are outside this test.

## Missing event subjects

Generate a fresh range mission and use a disposable copy of the combined 1.4.0.20 game. Start Weapons Range South in Instant Action and save twice.

```sh
python3 -B native/probe_absent_triggers.py "$game" "$probe"
cp "$probe"/spbhd_00.* "$copy/"
# Play and save before comparing the two files.
compare_events --map "$probe/spbhd_00.bms" "$game" "$copy"/0spbhd_00?.bmx
```

At ticks 256 and 580 all 13 event states matched. A missing soldier failed both waypoint tests, whether the waypoint existed or not. A missing targeting source and a missing player group area also tested false. Each negated test fired, as did each alternative with a true second condition. Duplicate IDs, malformed areas and markers used as soldiers still fail validation.

## Valiant Soldiers extraction

Run the event suite with the combined installation. All BH17 rules must load. The test supplies the four rescue markers, the two extraction markers and the rescue count, then checks that event 119 waits three seconds before awarding victory. Withhold each marker separately, lower the count or set the previous outcome flag and the mission must stay open.

The script check rejects delayed or conflicting speaker assignments, a missing listener for the final radio reply, a missing mortar area and an invalid speaker. It runs on a copy of the mission state. These tests cover the extraction conditions in isolation. The scene replay checks the same outcome during combat.

## Valiant Soldiers fourth approach

Run the scene test with the combined installation. A short pause at the ammunition crossing lets the squad approach the third rescue. After that pickup the player reloads behind cover and crosses the intersection. The test player checks the rifle elevation limit before aiming at the rooftops. In the alley it engages targets within 25 metres.

Event 89 must have released the escort after the radio reply, event 96 must have started the reinforcements and the player must have reached area 13. Enter the generator house from the west. Event 105 must latch before it fires. After the delay, soldier 119 must join the squad and the rescue count must reach four.

## Generator house door

Run `python3 -B native/probe_generator_door.py "$game" "$probe"` with a new output directory. Copy the generated range files to a disposable installation. Start Weapons Range South and walk forward without pressing Use. On 1.4.0.20 the door swings inward to the left. Back away past the spawn and wait. The door remained open during the observation.

The scene suite checks a partially open door through a checkpoint restore, passage in both directions and a guest approaching while the host stands still. The shared scene advances the hinge once per frame. The two metre approach distance and quarter second swing are estimates. The test covers the generator house only.

## Valiant Soldiers solo finish

Run the scene suite against the combined installation. After all four rescues the player takes ammunition inside the generator house, exits through the hinged door and follows the street to the extraction zone. Events 113 and 114 start the counterattack. The replay turns back to clear group 14 before entering area 1. It checks events 115, 117, 118 and 119 in order and requires a live player and a blue victory.

Linux and Windows x64 under Wine finished at tick 3,295 with 10 health. Soldiers 120 and 122 died. Some survivors remained near earlier objectives. Compare squad movement and losses with the original game before treating that result as retail parity.

## Valiant Soldiers over LAN

With Campaign Co-op installed, run `sh native/coop_test.sh "$game" BH17 --jobs 3`. The three full runs need `CampaignCoop/LAN/ccbh17.bms`. Without that file the matrix runs only the opening and shared regression cases.

Each process steers one player from the campaign start. The players cover the first building for 20 seconds before the rescue. Leaving too soon led to a squad loss at tick 828. The test checks all five objectives, the rescue count, the counterattack and the delayed victory. All players must be alive within four metres of the pickup. The peers compare the extraction tick, fired events and each player's position, health and ammunition.

| Linux players | Extraction tick | Health at extraction |
| --- | ---: | --- |
| 2 | 3,481 | 46, 100 |
| 3 | 3,463 | 82, 100, 100 |
| 4 | 3,467 | 82, 82, 64, 100 |

These runs use separate processes on loopback. The two player guest finished with an empty rifle. Players follow the same route and can overlap. The test does not measure latency or packet loss.

A Linux x64 host and Windows x64 guest under Wine also finished together at tick 3,481. Their reports matched the two player Linux run. This checks the native builds together. It does not establish compatibility with the original 32-bit network protocol.

## Kharq Island Infiltration player target

Run `python3 -B native/probe_player_target.py "$game" "$probe"`. Copy the generated files into an isolated installation and save on Weapons Range South. Run the same command with the save path in place of the output directory to verify the sight and targeting flags. Repeat with a fresh directory and `--reverse` on both commands.

On 1.4.0.20 the shooter assigned to player start 1 acquired neither the player nor the nearer decoy. The live target 10000 selected the player. An absent target acquired neither and the unordered shooter selected the decoy. This held at ticks 279 and 478 and at ticks 205 and 540 with the positions reversed. The test checks acquisition, not where a stray round lands.

The native combat test checks that an exclusive start marker order suppresses fallback and a later live player order replaces it. The TS06 event test checks that no targeting change takes effect until the movement batch can run. The route to list 16 and the orders to all six members of group 17 then take effect together. This enables both terminal events without proving a playthrough.

## Kharq Island anti-aircraft guns

The isolated TS06 scene test moves the start off the helicopter and blinds the other defenders. It places the player beside each gun and moves the player clear before detonation. The original terrain, pickups and script remain active.

Four rifle shots must leave each gun intact. Use a satchel at 834 and another at 833. Event 77 should fire, but event 78 must wait. The pickup at 1794 restores two charges. Destroying gun 832 must credit objective two and leave one charge. The explosive damage threshold is provisional. Older simulation profiles keep their original behavior.

## Kharq Island LAN finish

Run `sh native/coop_test.sh "$game" TS06 --jobs 1` with Campaign Co-op installed. On the combined 1.4.0.20 data, players climbing onto boat 268 together could claim the same deck position. The replay checks for at least 70 cm of separation at approach tick 2000. Each player must survive through event 132.

| Linux x64 peers | Final network tick | Health in slot order |
| ---: | ---: | --- |
| 2 | 7701 | 82, 82 |
| 3 | 7704 | 82, 100, 100 |
| 4 | 7578 | 82, 100, 100, 100 |

The tests use player inputs over loopback TCP. Each roster agreed on the final positions, ammunition, health and triggered events. All three objectives were credited. Event 131 checks the enemy groups and event 129. It does not require every player to regroup. In the three-player run the leader stopped near (268, -178) while both guests advanced. Guests can still overlap on land.

The four-player team lost its AI squad on the steady 20 Hz approach. The passing run uses 10 Hz from approach tick 3300 until dismount at 3520, measured on the original 20 Hz clock. See [the co-op test notes](COOP.md#kharq-island-infiltration) for the other rates. Retail accuracy and play under network delay remain unverified.

## Gasoline Alley route gaps

Run `python3 -B native/probe_alley_orders.py "$game" "$probe"` with a new output directory. Copy the four generated files into a disposable 1.4.0.20 installation. Start Weapons Range South in Instant Action, save twice and run the comparison.

```sh
compare_events --map "$probe/spbhd_00.bms" "$game" "$copy"/0spbhd_00?.bmx
```

At ticks 425 and 875, the empty route order and its dependent event both fired. Pickup group 61 was absent. Route 2 had points 1 and 3 but no point 2. Both positive tests stayed false and both negated tests fired. The native player position differed by 0.868 m. The range probe checks event state only. It does not show how a moving soldier reacts to the empty route.

These cases cover BH04 events 67, 98 and 129. The next check covers the exclusive target and fire order at event 131.

## Gasoline Alley fuel drum

Event 130 changes the team of a protected drum. Event 131 directs a rifleman to fire exclusively at it. Event 52 later kills the shooter. Use `python3 -B native/probe_alley_fire.py "$game" "$probe"` to build a separate range map. Save in Instant Action and use the comparison command above with the new map.

On version 1.4.0.20 at tick 530, both ordered riflemen saw, targeted and hit their drums. Neither targeted a closer soldier or the player. Only one received the extra fire command. The control shooter had no exclusive target.

Linux x64 and Windows x64 under Wine each matched 25 of 28 flags. Event 17 recorded a stray hit on the nearby group only in retail. The control shooter saw the player and hit its drum only in OpenBHD, events 21 and 25. The test checks acquisition separately from shot dispersion. The native combat suite checks neutral scenery, the team change, both fire settings and removal of the shooter.

The fire order alone does not validate the WAC conditions for either terminal rule.

## Gasoline Alley ride flags

Run the WAC tests against the combined 1.4.0.20 archives. The test injects player vehicle IDs and script inputs. With the seatbelt on in Humvee 261, variable 68 stays clear. After release it becomes 1. Boarding either 4564 or 4565 sets variable 69, which stays set after dismount.

Check the five numbered sound requests and the engine sound on 261. Two emitters share number 20. The sound request preserves that number. Artillery still requires a unique position. The test does not establish which emitter plays in retail. The garage music cue references missing actor 1766. Its isolated write never runs here. No gameplay command may use that exception.

Both native builds accepted all 145 BMS rules and 13 WAC blocks. The first unmodified Linux x64 run with automatic aiming ended at tick 471 at 10 Hz. The player died on the Humvee before the first objective.

## Gasoline Alley convoy

Run the scene tests on the original combined archives. The automated player aims from the Humvee gun camera. At 10 Hz, aiming from the current position missed the first rifleman and the player died at tick 471. The new replay extrapolates the last frame of vehicle movement before aiming. The mission, enemy sight and combat rules are unchanged.

Linux x64 and Windows x64 under Wine both triggered the barrel ambush, credited the first objective at tick 1138 and allowed dismount at 1141. The player reached the ground with 46 health and two charges. The separate gunship test still uses an isolated route with enemy sight disabled.

## Gasoline Alley garage

Continue the convoy replay on the original BH04 map. The M16 needs a fresh press to start each burst. The player circles the western building for objective two, crouches through the low garage entrance and clears seven defenders for objective three. A charge goes beside vehicle 4214. Reload and take cover while the reinforcement vehicles arrive.

The replay reached event 109 after 2134 more steps at 10 Hz with 46 health and one unused charge. It checks the vehicle transfers, all five credits and the protection change after event 108. The last objective must still be pending. No actors were moved by the test and no WAC variables were injected.

## Gasoline Alley demolition

The isolated scene test moves the start inside the garage, disables enemy sight and runs just the original group 56 protection order four seconds after spawn. Place a charge beside 4214 twice and move clear before each detonation. The first blast must leave all five targets alive. The second must destroy 4214 while the other four survive. Linux x64 and Windows x64 under Wine passed. The 100 health value and blast falloff are provisional.

In a separate unmodified Linux run, detonation after event 109 destroyed 4214 and left 2504 at 55 health. The player retained 46 health. Boarding was still required for the sixth objective.

## Gasoline Alley rear seats

On the combined 1.4.0.20 installation, BH04 has two five-ton trucks at extraction. The native board action previously required a remembered helicopter seat. The scene test isolates truck 4564 on level ground with scripts and enemy sight disabled. Two players enter through the rear on the same tick. Neither counts as aboard after eight 100 ms frames. On frame nine each occupies a different bench. The second passenger must wait for the first to clear the step before leaving. Front entry fails.

Linux x64 and Windows x64 under Wine passed this controlled test. The 850 ms climb and entry tolerances still need a retail timing comparison. Run the scene suite with the combined game directory.

## Gasoline Alley solo finish

Run the BH04 scene test with the unmodified combined 1.4.0.20 game files. Leaving the garage after event 109 resulted in death near the doorway. The finishing route plants a charge beside 4214 on foot, waits three frames, exits west under the low door and takes cover south of the pickup before the reinforcements arrive. Wait for events 108 and 109, detonate the charge and board the rear of truck 4564.

Linux x64 and Windows x64 under Wine both credited the convoy at tick 1138, dismounted at 1141 and finished after another 2270 steps at 10 Hz following the exit animation. Both reached events 113 and 114, all six credits and a blue win with 10 health. The replay uses normal controls throughout. No retail finish or LAN completion is counted here.

## Gasoline Alley native LAN finish

The BH04 matrix passed 14 sessions on Linux x64, including three complete Campaign Co-op matches on loopback TCP. The first four-player route stuck at the corner near (-415, 437). The wider exit needs a turn at (-417, 435.4). A passenger who stopped to shoot fell behind at tick 1409. Suppressing that pause when trailing the lead by 1.5 metres kept the group together.

The host earned convoy credit at tick 1138. All nine processes reported a blue win at tick 3420 with six objectives and truck 4564. Final health was 28 and 64 for two players, 46, 82 and 100 for three, and 46, 100, 100 and 82 for four. The automation can overlap players on foot. The truck seats were distinct. These tests cover matching native builds only.

## Marka Breakdown civilian response

MED 2.06b calls group AI field 21 Coward. BH01 event 109 sends it to civilian group 21 after a hit from Blue Players. The event test injects one contact with SSN 2434 and checks the dialogue, group flag, red alert and reset. Enemy and vehicle groups remain unsupported.

Run `python3 -B native/probe_civilian.py "$game" "$new_directory"` and use the loose files in a disposable combined 1.4.0.20 installation. From left to right the four actors have blind and Coward enabled, blind only, Coward only, or neither. Save before and after firing above them. At tick 551 all four still faced 180 degrees. After the shot only the third actor ducked and turned, reaching 190.88 degrees at tick 1098. At tick 1959 its heading was 194.63 degrees. Both script latches matched the native replay in all three saves.

Native uses the installed cower animation for nearby shots. The 20 metre radius and three second duration are estimates. The turn and small displacement remain unverified in native. Event, WAC and character tests passed on Linux x64 and Windows x64 under Wine. The script logs matched across all 28 maps.

## Marka Breakdown script validation

The unmodified BH01 script loaded all ten blocks but the outcome checks rejected the player sound, escort health orders and two conditional ride commands. The installed WAC test sets the ride inputs on a controlled player. At second 100 it checks all three escort health orders. At second 101 the jeep reminder must set variable 13. The penalty must spare a passenger aboard helicopter 245 and trigger after leaving it. WAC evaluates these conditions once per mission second.

Invalid health, an unknown vehicle, a reversed penalty condition and a nonboolean ride signal must still block victory. Both x64 test builds produced matching BMS and WAC logs across 28 installed maps, with Windows run under Wine. Three empty BH01 waypoint listeners remain unavailable.

## Marka Breakdown extraction

Run the installed scene test against the combined 1.4.0.20 game. The solo replay starts on Humvee 5, fires from the mount for 2,250 frames and gets off after event 35. Wait near the convoy until the Black Hawk reaches its holding point. Crossing too early can leave the pilot waiting for a resume order that has already fired.

The helicopter stops on its wheels without a scripted landing order. The player has no previous seat. Boarding from six metres away must fail. Approach the side of the cabin and board. The first frame of the climb must leave the player on foot. Event 78 credits the ride, event 98 credits the convoy and event 108 ends the mission.

Linux x64 and Windows x64 under Wine both finished aboard aircraft 245 with 28 health after 6,146 frames on the replay counter following dismount. The test uses 100 ms frames and checks six credits and no casualty failure. It keeps the original actors, scripts and enemy sight. Native LAN extraction, Windows hardware and a complete retail comparison remain untested for this route.

## Campaign script diagnostics

Reference checkout 376e315, combined 1.4.0.20 installation. Run the [mission checker](tools/README.md#check-installed-campaigns) with `--campaign-wac` and the game directory. No simulation ticks run. The previous loose-file checker reported a generic invalid condition at BH03 line 239. The compiler identifies the rejected `ssndead` predicate in block 11.

The initial scan found 20 rejected statements in 18 distinct blocks across 28 maps. Three group orders at BH16 lines 213 through 215 belong to block 6. Count this block once. Linux x64 and Windows x64 under Wine produced identical diagnostics after normalizing line endings. This measures load-time acceptance only.

## Jungle Raid dialogue

The installed WAC test supplies the signals for events 13 and 15 at time zero. It reads six clips from the game archives and checks the request order, speaker, duration and reply timing. The two calls without a range use 1,000, the value on all 13 explicit calls for those speakers. Compare their audible range with retail before treating that value as confirmed.

The test isolates the script. Both events depend on event 11, which checks player condition 11 with argument 18 and entry into area 30. The pickup test covers the item check separately. A passing audio test gives no credit for reaching the objective.

## Campaign event diagnostics

On the combined 1.4.0.20 installation, the [BMS scan](tools/README.md#check-installed-campaigns) reported 330 disabled events in 3,733 slots across 28 maps. The first rejection was an action in 126 events, a trigger in 48 and a schedule in four. Unresolved dependencies accounted for 77 more. The outcome guard withheld the remaining 75.

In Jungle Raid the scan rejects action two in events 1 and 2. Both use opcode 48. Compare the order with the original game before changing its interpretation.

## Coastal Pipeline vehicle targeting

Run the combat test with the 1.4.0.20 game directory. It reads TS09 event 47 and applies the original orders for infantry 39 and 25 using controlled positions and visibility. Before the fix both kept targeting the nearer player on the first update after the order. They now select Black Hawk 60, fall back when it is hidden, friendly or out of range, and drop the order when cleared. The test does not simulate vehicle shooter 58.

BH01 event 15 already selected Humvee 5 through the convoy rules. The same checks cover it as a regression. Both fixtures passed on Linux x64 and Windows x64 under Wine. The cabin aim point is an estimate. These checks establish target selection and do not measure retail hit rates.


## Solo friendly fire and failure

Use the combined 1.4.0.20 installation with the installed scene tests.
The controlled native encounter places a friendly five metres ahead of a CAR15.
A single torso hit kills type 1696. Type 1752 survives with 449 health.
A head hit on a fresh type 1752 leaves 347. The native test expects a lost
mission when the friendly dies and keeps the shooter alive. The exact retail
failure rule still needs comparison across missions.

[Retail damage measurements](DAMAGE.md) cover both campaigns' primary weapons.
The checkpoint test restores a hit under each of the three rule sets, including
the earlier builds with ally protection and fixed damage.

The BH01 convoy replay used to hit allies 2490 and 564 with the mounted gun.
The automated gunner now keeps one metre clear of friendly positions along
the predicted shot. Linux x64 with Clang finished this replay aboard aircraft 245 with 28 health
after 6,125 frames following dismount.
This is an automated native completion, not a retail comparison.

Linux now advances delayed dialogue after death and uses the same loss
screen as Windows. After the screen appears, R restarts and Enter returns
to mission selection or leaves a custom playtest.

## Water reflection coverage

The Vulkan pass builds a list of mirror rows touched by the waves in each
eight-column strip. The water test checks both bilinear neighbours, clamping,
odd dimensions and empty strips. Keep animated meshes and objects crossing
the near plane in the reflection.

Compared against 0e83b8a on Linux x64 with SDL offscreen Vulkan, using the
installed 1.4.0.20 maps. Load BH02, BH03, TS01, TS03 and TS08 with the editor
simulation in clear view. Step 60 times at 50 ms. Draw six 803 by 451 frames
with one more step before each. Turn 45 degrees on every step except the first,
alternating pitch changes of +9 and -14 degrees starting at +9. All 30 frames
matched byte for byte. The TS01 frame at tick 60 also matched at 1280 by 720.
These comparisons check the optimization against the previous renderer.

## Solo death camera

Use a private 1.4.0.20 installation. Record a 1024 by 768 window at 15 frames
per second. Leave the BH01 gunner idle. For the on-foot check use a blank
range with an alert enemy seven metres ahead, facing the player. Restart
once to check the same shot with a different delay before the hit.

Measure from the first exterior frame. In the first range run the cut was
at 4.4 seconds, the top bar reached black at 5.9 and the loss page appeared
at 8.9. The second run and the mounted capture also showed a white fade
inside the bars. The opening pose, camera distance and descent are fitted
to those views. Other vehicles, slopes and death directions still need
comparison. A surviving player who fails an objective keeps the existing
mission failure timing.

Run the scene and debrief tests with the game directory. They check the
letterbox, fade, transition boundary, frozen player position and delayed
speech. The editor simulation test covers a mounted death during playtest.

## Replays after damage calibration

Run the installed scene suite with the combined 1.4.0.20 archives. These
are native solo checks. A replay supplies player input and checks mission
events. Timings below use 100 ms steps.

* **Gasoline Alley**. The player dismounted at tick 1141 with 67 health.
  The replay reached the garage charge in 521 steps. It now waits for
  event 109 before leaving cover. Extraction followed at step 2190 with
  34 health and all six objectives.
* **Last Stand**. The courtyard route now passes closer to the ammunition
  pickup. All five objectives completed and the player had 100 health
  at extraction.
* **Drug Smuggling Harbor**. The short river test covers nearby attackers
  first. All three squad members boarded and the separate controlled exit
  reached shore. Taking longer shots too early can still leave soldiers
  stuck together on the approach. The full replay crosses the eastern
  shoulder of the ridge and completes six objectives at tick 7233 with
  64 health.
* **Kharq Island**. The former approach could trigger objective three
  while gunner 1090 was still alive. Taking the east flank after the last
  detonation also triggers event 114. The test still requires both gunner
  events, the landing sequence, all three objectives and a blue win.
