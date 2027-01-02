# Game audio

Open **Options** and choose **Sound**, or select **Sound** when paused. Use Up and Down to select a row and Left and Right to change its value. These adjustments last until exit. Stereo is the default. Choose Headphones for a headset, or select the speaker layout configured in your operating system. Set the variables below before launching to override the defaults.

| Variable | Default | Values |
| --- | --- | --- |
| `BHD_AUDIO` | `stereo` | `mono`, `stereo`, `spatial`, `headphones`, `5.1`, `7.1` |
| `BHD_VOLUME` | 80 | Master level from 0 to 100 |
| `BHD_EFFECTS` | 100 | Weapons and world effects from 0 to 100 |
| `BHD_VOICE` | 100 | Dialogue and narration from 0 to 100 |
| `BHD_AMBIENCE` | 100 | Water entry and movement from 0 to 100 |
| `BHD_MUSIC` | 45 | Installed soundtrack level from 0 to 100 |
| `BHD_REVERB` | 0 | Room reflections from 0 to 100 |
| `BHD_NIGHT_AUDIO` | 0 | Set to 1 to reduce the difference between quiet and loud sounds |
| `BHD_MUTE` | 0 | Set to 1 to skip opening an audio device |

Spatial mode uses distance, height and direction to filter positional sounds in stereo. Headphones adds an ear-to-ear delay of up to 650 microseconds and filters the far ear. This is an approximation without measured head-related transfer functions.

Surround routes sound around a horizontal speaker ring. Non-positional dialogue uses the center channel. The low-frequency channel receives a 120 Hz low-pass mix. If the output refuses the requested surround format, the client tries spatial stereo. The operating system may also downmix a stream it accepts.

## Music

The client reads the title theme from `menumus.sbf`, Black Hawk Down cues from `gamemus.sbf` and Team Sabre cues from `EXP1.sbf`. Keep these files in your own installation. Missing banks leave other audio working. Set Music to zero to disable playback.

The title loops. The two campaigns use the score tables in the installed archives. Entering a music zone queues a change at a section boundary. The score repeats its current loop until a change is available. Victory and defeat replace it with a one-time ending. Weapons Range South has no campaign score. Loading a save restarts the opening cue.

The client reads type 6 locations from the end of each mission file. These are separate from the areas used for objectives. It reads the opening, zone branches and endings from the music tables without running external code. A missing or invalid table leaves that score silent.

## Verification

Run these commands from `native` on Linux. The test renders into memory and leaves the system audio device closed.

```sh
out=$(mktemp -d)
make -f check.mk out="$out" "$out/audio"
"$out/audio"
```

Pass the path to your game installation as the only argument to check weapon clips, opening cues, zone transitions and both endings from installed archives. The tests check levels, speaker routing, headphone timing, resampling, looping, pause, reverb, limiting and concurrent mixer updates. Physical speaker placement and listening quality require a separate listening test.

### Retail comparison

For a private Wine session, record only bank file access with `strace -f -ttt -yy -s 0 -e trace=lseek -P "$copy/gamemus.sbf" -o "$trace"` before the launch command. Use `EXP1.sbf` for Team Sabre. Start a fresh mission, stay in the opening area and let the ending play. Keep the trace outside the repository.

```sh
"$out/audio" "$game" BH01 loss "$trace"
```

Use `win` or `loss` to choose the expected ending. This comparison accepts an opening interrupted by a complete ending. It checks the order of bank seeks. A run that changes music zones needs a separate comparison.

In Marka Breakdown on version 1.4.0.20 under Wine, the original game read a second opening section where the previous client stopped. The recorded loss matched both opening reads and both ending reads. The same trace failed the victory check. Linux sanitizer tests and Windows x64 tests under Wine decoded 27 campaign scores and 103 distinct zone changes from the installed data. These checks do not establish audible timing, the priority of overlapping zones or the effect of entering several zones before a section ends.
