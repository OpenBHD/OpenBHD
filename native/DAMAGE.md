# Retail damage checks

Tested the combined 1.4.0.20 game in a private Wine prefix. These are
single-player measurements at six metres. The range, difficulty and armour
curves, limb damage, mounted guns and multiplayer modifiers remain unverified.

## Weapon hits

A kneeling type 1752 started with 500 health. The right column is the
remaining health after a torso hit or one complete M16 burst. Each test
started with a fresh actor. The loadout column selects the campaign kit
for the test map.

| Weapon | Loadout | Rounds | Damage per round | Health left |
| --- | --- | ---: | ---: | ---: |
| CAR15 | BH00 | 1 | 51 | 449 |
| CAR15 with M203 | BH11 | 1 | 51 | 449 |
| M16 | BH02 | 3 | 51 | 347 |
| M16 with M203 | BH03 | 3 | 51 | 347 |
| MP5 | BH08 | 1 | 40 | 460 |
| M21 | BH01 | 1 | 105 | 395 |
| G3 | TS01 | 1 | 115 | 385 |
| Barrett | TS04 | 1 | 451 | 49 |
| M60 | TS05 | 1 | 115 | 385 |
| G36 | TS07 | 1 | 51 | 449 |
| M249 | TS11 | 1 | 51 | 449 |

Three separate CAR15 head hits on fresh actors each left 347 health and
29 rounds. A higher G3 hit left 155 health with 19 rounds. Both results
match triple damage. Applying that multiplier to other rifles is an inference.

The first discrepancy was the starting health itself. The previous native
build assigned 100 to every actor. A retail save at tick 701 recorded
40 for type 1696. At tick 1360, one CAR15 hit had left -11. Repeating
with the same type assigned to the other team gave the same result.
In a separate run with type 1752, ticks 608, 1675 and 2314 showed 500,
449 and 398 after zero, one and two body hits respectively.
SSN condition 6 fired through 51. Thresholds 52 through 100 stayed clear.
The native actor stops at zero but the event counter records the full hit.

## Starting health

The lineup used 58 distinct actor types from nine missions. A separate
save from an unmodified Marka Breakdown confirmed the values for the
types present there, including 40 for types 1696 through 1704, 500 for
1752 and 4514, and 2 for 1711 and 1712. The player started at 100.
With a single type 1696 firing from 15 metres, separate saves showed
85 at tick 190, 70 at 320 and 25 at 468. Native player hits from that type cost 15 health.
Other attackers still use provisional values.

## Reproduce

Use a disposable installation with no personal saves. Run these commands
from the repository root. Supply the installed game directory as `game`
and a fresh temporary directory as `work`.

```sh
python3 -B native/probe_damage.py "$game" "$work/body" --actor 2490 --team 1
python3 -B native/probe_damage.py "$game" "$work/g3" --actor 2490 --team 1 --kit TS01
python3 -B native/probe_damage.py "$game" "$work/lethal"
python3 -B native/probe_damage.py "$game" "$work/player" --distance 15 --incoming
python3 -B native/probe_damage.py "$game" "$work/actors" --lineup
```

Copy the three files from one output directory into the disposable game
directory before opening Single Player. Choose Weapons Range South in
Instant Action. Confirm the equipped weapon and select New Mission.
Press F5 before firing. Aim at the torso, tap fire once and check the
ammunition count. Wait for the save cooldown and press F5 again.
For a head hit, start a fresh mission and aim at the face.

Read each save with the same mode used to build the mission.

```sh
python3 -B native/probe_damage.py "$save"
python3 -B native/probe_damage.py "$player_save" --incoming
python3 -B native/probe_damage.py "$lineup_save" --lineup
```

Run the synthetic save reader tests without an installation using
`python3 -B native/probe_damage_tests.py`. The native scene and combat
checks run with `sh native/test.sh "$game"`.

The reader checks the BMX section boundaries and reads signed 16-bit
health at byte 100 of each 1,460-byte actor record. It identifies actors
by SSN at byte 36. The lineup assigns the type number as the SSN, with
10000 reserved for the player. The threshold test uses one startup event,
one death event and 100 damage events. The event count saturates at 100,
so use the health difference for larger hits.

Keep the generated maps and saves local. They contain data from the game.
