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

The title loops. Missions play one opening cue and an outcome cue. BH00 and BH20 have no assigned opening cue. These choices follow the installed bank names. Adaptive score transitions and exact timing still need comparison with the original game. A loaded save restarts the opening cue.

## Verification

Run these commands from `native` on Linux. The test renders into memory and leaves the system audio device closed.

```sh
out=$(mktemp -d)
make -f check.mk out="$out" "$out/audio"
"$out/audio"
```

Pass the path to your game installation as the only argument to check additional weapon clips from installed archives. The tests check levels, speaker routing, headphone timing, resampling, looping, pause, reverb, limiting and concurrent mixer updates. Physical speaker placement and listening quality require a separate listening test.
