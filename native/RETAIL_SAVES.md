# Retail mission saves

Tested on the combined 1.4.0.20 game under Wine on a private 1024 × 768 Xvnc display. Keep the installation and all profiles separate from normal play. The tests use unmodified campaign maps and default loadouts. Always back up each test slot before loading it. Another save can overwrite later slots.

Press F5 in a mission. The test profile wrote a BMX snapshot and a 128 × 128 PCX thumbnail, for example `0SPBHD_011.bmx` and `0spbhd_011.pcx` for the first Marka Breakdown slot. Leave with Escape and Y. Select the same mission, choose **Load Saved Mission**, click the timestamp below a thumbnail and confirm. Continue through the briefing. The menu showed nine positions. The active loadout allowed two saves in BH01 and three in BH02 and TS01. On BH01, loading slot one and saving again replaced slot two.

## Controlled round trips

1. In BH02 save once with the M16 at 30 rounds. Fire a three-round burst, save again at 27 and leave. Copy the second BMX to a scratch directory as `before.bmx`.
2. Run `python3 native/retail_save.py before.bmx --output edited.bmx`. Copy the result over **only the second slot in the disposable installation**. Retain its PCX.
3. Load slot two and check the HUD. It should read 23 rounds with 270 in reserve. Save once without firing. Copy slot three to the scratch directory as `resaved.bmx`.
4. Run `python3 native/retail_save.py before.bmx --check edited.bmx resaved.bmx`. The tool compares the entire edited file against a single expected field change, then checks the mission, later clock and ammunition in the new slot.
5. Repeat with TS01 using a fresh scratch directory. Save in slot one without firing the G3. The test changes 20 rounds to 12 and expects 280 in reserve. Load slot one and save to slot two.

Both edited snapshots loaded in retail with the expected HUD and retained the new count on saving. BH02 advanced from tick 1843 to 1900 and TS01 from 981 to 1015. The Linux x64 and MinGW x64 readers under Wine agreed across eight snapshots from BH01, BH02 and TS01. These checks cover selected fields. They do not establish that a native session can resume all scripts or produce an independent retail snapshot.

## Layout observations

The 1064-byte header begins with its length, the ASCII tag `701B` and the BMS filename. Offset 80 stores a clock. The menu showed seven seconds at 484 ticks, 17 seconds at 1098 ticks and 29 seconds at 1843 ticks. Controlled copies of the range save changed only the clock. The slot display advanced from zero to one second at tick 62, to ten seconds at 620, to one minute at 3,720 and to one hour at 223,200. Divide by 62 and discard fractional seconds for the menu.

Descriptors contain little-endian 32-bit offset, count, stride and one more word. The descriptor at 264 identifies one 3656-byte player record followed by a 1460-byte actor. The actor has three signed 16.16 coordinates at byte four and the player SSN 10000 at byte 36. The descriptor at 296 points to the 1360-byte inventory. The two test cases use magazine fields at offsets 1040 and 1016 respectively. The descriptors at 520, 536 and 552 agree with the installed event, trigger and action counts for all three missions. Preserve unfamiliar fields as opaque data.

## Native inspection

Run `BHD64.exe --inspect-save GAME SAVE.bmx` with the game folder and one or more snapshot paths. Redirect output to a text file or pipe it to `Out-Host` in PowerShell. The command checks the installed event and trigger counts and compares every action operand. It reports position, heading and the two verified magazine layouts when recognized. Live trigger operands can differ from the original mission definitions.

Both x64 builds agreed on eleven test files including backup copies. Each BH01 file matched 335 actions, each BH02 file matched 424 and each TS01 file matched 196. The original BH01 heading of minus 30 degrees read back as 330.002 degrees after conversion from the retail angle.


## Mission limits and filenames

In a disposable Instant Action copy of River Raid, changing only BMS byte 555 from 5 to 8 changed the loadout screen from five saves to eight. The original campaign limits were two for BH01, three for BH02, five for BH03 and three for TS01. The range allowed one. After the first save, a second press of F5 produced a warning and left the file unchanged. Reloading the first slot did not renew the allowance.

The loose range snapshot used `spbhd_00.bms` in lowercase. The inspector now accepts either case and matched all 41 range actions against the installed archive. The three campaign checks above used uppercase stems.

## Event timing

Build the comparison tool from the repository root on Linux.

```sh
mkdir -p dist/qa
make -C native -f check.mk out=../dist/qa ../dist/qa/compare_events
dist/qa/compare_events "$game" "$save"
```

Use a fresh mission with no movement or firing and take an F5 snapshot. The tool checks the mission action table, then runs a new classic session at 62 steps per second. It compares byte 20 of each 24-byte event record and reports the distance between the two player positions. It skips empty editor rows. Exit code 1 means differing event states or early termination. Code 2 indicates an input or setup error. Position differences are diagnostic. This test neither imports the save nor reproduces earlier player input.

In Team Sabre mission TS01, snapshots at ticks 981, 1015 and 1328 matched all 66 nonempty events. The player was 0.906, 0.904 and 0.876 metres from the original position. These three samples were used to tune the Black Hawk flight model. Check later turns and the landing independently.

### Controlled range experiment

Run `python3 native/probe_event_flags.py "$game" "$new_directory"` and copy the generated files into a disposable 1.4.0.20 installation. Start Weapons Range South in Instant Action. Save after five seconds and run `python3 native/probe_event_flags.py "$save"`. Repeat with `--delayed` on both commands, taking saves before ten seconds and after forty seconds in separate runs if the slot limit requires it.

With the input pairs FF, FT, TF and TT, flag 3 produced true, true, false and true. It negates the current condition and joins it to the next with OR. A blank dialogue request and a route clear for an empty group both allowed dependent events to run. At tick 211 the delayed event was already marked but its listener was clear. At tick 2607 both were set. This distinguishes the saved flag from completion of the event actions.

### Vehicle and infantry comparisons

The optional `--actor` mode reads three partitions of 1460-byte records. In the observed BH00, BH01, BH02, BH13 and TS01 files the descriptors at 248, 216 and 232 cover consecutive ranges from byte 1064 to the player record. The parser validates their bounds, strides and ordering before using the SSN at offset 36 and the signed coordinates at offsets 4, 8 and 12. The heading at offset 16 uses the same binary angle as the player. The two BH13 helicopters face 296 and 297 degrees on the first leg. The command only compares unique SSNs present in both runs. Check infantry displacement in the horizontal plane because retail and native height origins can differ by about one metre.

Before the steering correction in BH01, original saves at ticks 484, 527, 763 and 1139 put the player within a metre of the native run. At tick 527 native event 8 had already sent SSN 4 onto route 2. The original vehicle was still on its first list. By tick 1139 the lead Humvee was 6.13 metres away from the retail position, while SSN 5 differed by 0.83 metres. Compare the first turn and group departure spacing independently.

See the [convoy comparison](QA.md#marka-breakdown-convoy-timing) for later saves through tick 5027. Record the lead pair and both trailing escorts alongside the mounted vehicle. At road speed the second Humvee can pass the lead Humvee in a simulation that matches every saved event flag. Compare convoy order and separation as well.
