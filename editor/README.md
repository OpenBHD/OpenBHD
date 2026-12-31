# Mission editor

Edit Black Hawk Down and Team Sabre missions in a local browser. The 3D preview reads terrain, models and textures from your installed game. Changes go to a separate project folder.

Start with the [guided walkthrough](GUIDE.md). For object work, see [materials and mesh import](ASSETS.md) and [keyframe animation](ANIMATION.md). Open **Help > Tutorials** to resume a lesson.

## Mission tools

- [Scene tools](SCENE.md) covers group selection, saved compounds and object placement along a path.
- [Mission debugger](DEBUG.md) covers event breakpoints, actor watches, objective conditions and frame capture.
- [Mod manager](MODS.md) explains replacement models, dependency versions and playable packages.

## Controls

Open **File** to create a blank mission or load a campaign, project or loose file. **Mission** edits general settings, events, areas and the WAC script. **Validate** runs the native checker.

- Right drag to look around. Middle drag to pan. Move with WASD and use Q and E for height. Hold Shift to move faster.
- Open **Library**, choose an object and click the terrain. Double-click an entry in **Objects** to focus it. Select a transform tool and drag an object to move, rotate or lift it.
- **Top View** shows a north-up orthographic plan. Scroll to zoom at the pointer. **3D View** returns to the selected object. **View** can hide the side panel.
- Press Ctrl+S to save, Ctrl+Z to undo and Ctrl+Y to redo. Ctrl+Enter applies an event, area or script edit.
- Select a start and press F5 to launch a temporary copy. Playtest again after editing, then press F6 in the client to reload it. Close that client before changing the start or mission.
- For [native LAN co-op](../native/COOP.md), set two to four starts in **Mission**, save the project and give each tester a copy. Choose **Co-op** to host or join. Each participant needs the same x64 build and mission data. The host can enable revives. Hold H for three seconds beside a fallen teammate.

## Workspace

- **Window > Mission map** opens a north-up map. Click to reposition the camera, drag to pan and use the wheel to zoom. **Fit** returns to mission bounds. The minimap has the same controls.
- **Window > Dual cameras** adds an independent view. Drag to pan, right drag to turn and scroll to move. Click an object to select it in both views. **Swap** makes the second camera the editing view. The **Camera** menu stores three positions per campaign code, with ten positions retained across maps.
- Drag the dividers to resize panels. Use **Window** to change the split direction, move the sidebar or open the tools and second view in separate windows. Allow popups for this local session. Closing a detached window returns its panel. **Reset layout** restores the default arrangement.
- **Tools > Preferences and shortcuts** changes the theme, font size, camera speed and bindings. **Help** lists controls. Settings are saved in the workspace.
- [Graphics and weather](ENVIRONMENT.md) controls the preview sky, light, visibility and water. **Mission > General information** sets the mission environment and fog.

## Build a mission

Use **Tools > Terrain and water** to raise, lower, smooth, flatten, paint or restore ground. Shift-click to sample. Each stroke is one undo step. The brush edits up to 262,144 one-metre grid samples. Water uses one level across the map. Check building foundations, routes and starts after changing heights.

Use **Tools > Markers** to place a start, append waypoints to a numbered route or place a destination. Press Esc to finish placing waypoints. Enable **Waypoints** under **Show** to inspect the path. Select a building or other placed object to change its transform or replace its model within the same category.

Double-click a library entry for a 3D preview. Open [Model and texture editor](ASSETS.md) under **Assets** to inspect UVs, transform geometry and paint preview tiles. Export OBJ and PNG files before changing maps. These edits do not write game models.

## Dialogue and cinematics

1. Open **Assets > Sound editor** and load a 16-bit PCM WAV, mono or stereo at 8 to 48 kHz. Select a range on the waveform to trim or adjust levels. Add the result to the project under a new name. Individual files can be up to 8 MiB. The project limit is 64 MiB and 256 files.
2. Use **Mission > Cinematics and voices** to capture camera positions, choose movement and duration, preview the sequence and select a voice or subtitle. Intro shots precede play. The outro runs on victory.
3. For a timed cue use event -1. For a triggered cue select the event number and enter a delay after it fires. Save the project. Space skips a cinematic in solo play.

## Performance checks

Use **Tools > Test mission opening** to simulate up to 30 seconds with neutral input. Check event changes, objective masks and a watched object by SSN. Inspect the first-person frame for blocked starts.

Use **Tools > Benchmark** to measure native CPU simulation, scene rendering and HUD time. Set a baseline, edit the mission and repeat on the same machine with identical settings. Check slow frames as well as median times. Export JSON to keep a record. The benchmark excludes network and display costs. Play through objectives separately.

Choose **Frame stages** for total CPU time, **Scene passes** for the renderer breakdown or a single pass to inspect spikes. Select a bar or focus the chart and use Left, Right, Home and End. **Slowest** returns to the longest complete frame. The histogram groups the selected metric into twelve equal time ranges and marks the selected frame's range in orange. **Target** counts all full frames over budget and the longest consecutive run. The red budget line appears in Frame stages when it falls within the chart.

The table reports each pass as a fraction of average full frame time. Setup includes mesh preparation and shadows. Water includes reflections. Foreground and finish covers the remaining scene time, including the weapon, any optical view and final image processing. Timings include waits for worker threads. They measure elapsed time on the test machine. Close other heavy applications before comparing runs.

## Windows

Install Python 3, Visual Studio Build Tools with **Desktop development with C++** and a Windows SDK. Open the **x64 Native Tools Command Prompt for Visual Studio** in the repository root.

```bat
editor\build.cmd
py -3 editor\editor.py "C:\Games\Delta Force Black Hawk Down"
```

## Linux

Install Python 3 and a C++17 compiler. From the repository root run

```sh
game="/path/to/Delta Force Black Hawk Down"
sh editor/build.sh
python3 editor/editor.py "$game"
```

Both scripts build the viewport, trace and benchmark helpers in `dist/editor` and the mission checker in `dist/tools`. Set `BHD_BUILD=debug` for a debug build. On Linux, `CXX=x86_64-w64-mingw32-g++ sh editor/build.sh` builds the Windows helpers alongside the Linux binaries.

## Start a project

The editor opens Marka Breakdown by default. Choose an installed mission as a starting point or create a blank mission on its terrain. A blank mission keeps the terrain, environment, loadout and first player start. Import loose BMS v17 files with their matching WAC and select a base mission with the same terrain.

Save under a new name. Keep the whole project folder together, including `project.json`, `mission.bms`, the WAC script, `mission.land`, `mission.cine`, `mission.studio` and any `voices` folder. Reopen the project to keep the native terrain and film extensions. Loose BMS import reads only the mission and optional script. Check the mission before testing it. To play from a selected start, first [build the x64 client](../README.md). On Linux, playtesting also requires Wine.

```sh
python3 editor/editor.py "$game" --mission TS01 --workspace "$HOME/BHD Missions" --no-browser
```

| Option | Purpose |
| --- | --- |
| `--mission BH01` | Open a [campaign map](../TODO.md#campaigns) by ID. |
| `--workspace DIR` | Store projects in this folder. The default is `BHD Missions` under your home folder. |
| `--client PATH` | Use a playtest executable other than `dist/native/BHD64.exe`. |
| `--no-browser` | Print the local URL without opening a browser. Keep the URL private. |
| `--mcp` | Connect a client over standard input and output. See [MCP setup](MCP.md). |

Save before closing the editor. Press Ctrl+C in the terminal to stop the local server.

## Editing limits

- Positions use metres and headings use degrees. Co-op starts use simple spacing around the first player. Check deck height and seat placement manually. A start selection tests one player.
- Object copies receive new serial numbers. Removing an object leaves its event and WAC references intact. Check those references before playing.
- Area and event records use eight signed integers. Area coordinates use 65,536 units per metre. Raw BMS delays use 4,194,304 units per second. Each waypoint route holds up to 32 markers.
- WAC text and mission names use Latin-1. Mission titles fit 31 bytes. Terrain and environment names fit 15 bytes.
- The preview uses simplified materials and static poses. The [mission checker](../native/tools/README.md) reports unsupported rules. It cannot establish that every objective can be completed. The editor does not generate a complete retail deployment package.

## Tests

Run from the repository root. The mission tests use temporary files and compare saved BMS and WAC bytes against the installed campaigns. Omit the game path to run only generated fixtures.

```sh
python3 -B editor/test_mission.py "$game"
python3 -B native/tools/test_mission_check.py dist/tools/mission_check "$game"
BHD_TEST_GAME="$game" python3 -B editor/test_mcp.py
```

For the full UI tests install matching Chromium and ChromeDriver versions.

```sh
python3 -B editor/test_browser.py "$game" /tmp/bhd-editor.png --campaigns
python3 -B editor/test_workflow.py "$game" /tmp
python3 -B editor/test_workspace.py "$game" /tmp
python3 -B editor/test_authoring.py "$game" /tmp
python3 -B editor/test_assets.py "$game" /tmp/model.png
python3 -B editor/test_sound.py
python3 -B editor/test_animation.py
python3 -B editor/test_live_animation.py "$game" /tmp
python3 -B editor/test_studio.py "$game" /tmp
python3 -B editor/test_scene_edit.py "$game"
python3 -B editor/test_scene.py "$game" /tmp
python3 -B editor/test_debug.py "$game" /tmp
python3 -B editor/test_mods.py "$game" /tmp
python3 -B native/model_edits_tests.py dist/editor/trace "$game" /tmp
python3 -B editor/test_benchmark.py "$game"
python3 -B editor/test_profiler.py "$game" /tmp/bhd-profile
```

To package a build, run `python3 editor/package.py dist --platform linux` or `py -3 editor\package.py dist --platform windows` after building the helpers and game client. The ZIP includes no game archives. The optional folder picker requires Tk.

On Linux with both sets of binaries built, run these checks on your own packages. Use a new output directory for screenshots.

```sh
python3 -B editor/package.py dist
python3 -B editor/test_package.py "$game" dist /tmp/bhd-package-review
```

This verifies both ZIPs and runs the Linux editor from a temporary extraction. It checks the browser, MCP, ground layers, texture painting, mission settings, profiler and mod packaging. Run Windows playtests separately.
