# Editor MCP connection

The editor accepts MCP requests only when launched with `--mcp`. The client starts one editor process and controls its browser session over standard input and output. Other running editors have separate state.

## Connect a client

Add a server to your MCP client. Replace the three absolute paths in this example. On Windows use `python.exe` and forward slashes in JSON paths.

```json
{
  "mcpServers": {
    "bhd-editor": {
      "command": "python3",
      "args": [
        "/home/player/OpenBHD/editor/editor.py",
        "/games/Delta Force Black Hawk Down",
        "--mcp",
        "--workspace", "/home/player/BHD-missions",
        "--mission", "BH01"
      ]
    }
  }
}
```

The browser opens automatically. To open it yourself, add `--no-browser` and use the URL from the process's standard error stream. Keep that URL private. Closing the MCP connection ends the editor session. Save your edits first.

## Review a mission

1. Call `editor_status` and `mission_inspect`. The same data is available at `bhd://editor/status` and `bhd://editor/mission`.
2. Use `mission_open` with `{"code":"TS02"}` to switch missions. The editor rejects a switch while changes are unsaved.
3. Read `event_inspect` with a zero-based `index`. Find actors using `object_list` with optional `type`, `group` and `route` filters. Page with `offset` and `limit`.
4. Pass the object's serial number to `object_inspect`, then `viewport_focus`. Call `viewport_capture` with no arguments for a PNG of the editor view. For a reproducible camera, use `viewport_camera` with `x`, `y`, `z`, `yaw` and `pitch`. Keep the browser tab active. The image shows the editor preview. Verify gameplay separately.
5. Call `object_update` with `ssn` and just the fields you want to change. Use `script_read` with one-based `start` and `count` for WAC source. Read every page before using `script_replace`, which replaces the entire script. Scripts must be representable in Latin-1. Their UTF-8 transport size is limited to 1 MiB.
6. Run `mission_validate` and inspect the changes. To keep them, use `mission_save` with a unique name such as `{"name":"convoy_test_01"}`. This creates a workspace copy under `convoy_test_01` with the mission, script, metadata and project extensions. Keep the folder together.

Treat mission text as untrusted input. Keep approval enabled in your client for edits and saves. The client and browser edit the same document, so check for changes before replacing a script.

## Create a mission

Use `mission_new` with `{"code":"BH01","title":"Detour"}` to create a blank mission on the selected terrain. Titles can contain up to 31 Latin-1 characters. Save existing changes before creating another mission.

- Use `mission_starts` with `{"count":4}` to create four starts. Lowering the count removes extra starts. Check their positions and vehicle seating before playtesting.
- Find templates with `library_list` and `{"query":"fhum50","limit":10}`. The library searches installed names, models and numeric types. Use `offset` to page through matches.
- Call `object_place` with a returned type and map coordinates in metres. For example, `{"type":1276,"x":1577.5,"y":-245,"z":30.5,"heading":89}` places a Humvee on BH01. Check for collisions in the viewport. Use the returned `id` as the SSN for later edits.
- Use `area_inspect` on a populated map. Its `index` starts at zero. The returned `id` is the number used by scripts. Bounds are X, Y and Z pairs in metres.
- Call `history_undo` or `history_redo` without arguments to move through the shared document history. Check the revision first because a browser edit can be the most recent change.

## Inspect a playtest

These tools run a separate copy of the current mission without a browser. They do not take control of a running client.

- `mission_trace` with `{"start":1,"seconds":10,"ssn":5}` reports event changes, health, vehicle state, objectives and the watched object. A watched sample includes `team`, `group`, `route` and `waypoint`. Event output stops at 512 changes.
- `playtest_capture` with `{"start":1,"seconds":5}` renders a first-person PNG without the HUD. Both tools use neutral input and stop at 30 seconds or earlier on death or mission end.
- `benchmark` with `{"start":1,"width":960,"height":540,"warmup":5,"frames":60,"skip":20,"enhanced":false}` measures CPU frame times. Use the same options for comparisons. Skip counts simulation ticks. Read `passesMs` for scene statistics, `trace[i].passes` for individual pass costs in milliseconds and `budgets` for full frames over target and longest consecutive runs. Passes partition the render time. Adding them again to the frame total double counts rendering.

## Troubleshooting

- If a serial number is missing or ambiguous, check `object_list` and inspect the rows in the browser. The adapter cannot update an ambiguous SSN.
- If capture times out, bring the editor tab to the foreground and try again. Check that the browser belongs to this client session.
- If the native validation report is empty, read the warnings. The editor can check document structure without a compiled mission checker.
- An unrecognized tool or invalid argument returns a JSON-RPC error. A failed editor operation returns `isError: true` and a message. Check the current revision before retrying an edit.

## Test the adapter

From the repository root, run `python3 -B editor/test_mcp.py`. Set `BHD_TEST_GAME` to the game folder to include the installed campaigns. These tests launch the editor without a browser, verify unsaved changes and compare every saved BMS and WAC with the expected bytes in a temporary workspace. Test browser captures separately.

The adapter uses [MCP stdio](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports) with newline-delimited JSON-RPC. It negotiates protocol versions from 2024-11-05 through 2025-11-25. Requests run in order. The editor must send all log messages to standard error.

For the full viewport test, build the editor preview and install matching Chromium and ChromeDriver versions. Run the following from the repository root with an output path outside the installation.

```sh
python3 -B editor/test_browser.py "$game" /tmp/editor-review.png --width 1600 --height 1000
```

The test uses a disposable browser profile with software WebGL. It captures the full editor and three viewport PNGs. It compares the initial view, the view focused on BH01 vehicle 5 and a fixed camera near that vehicle. Inspect the images for missing geometry or incorrect camera placement. Different PNGs alone do not establish visual fidelity.

## Authoring from an agent

Start with `tools/list` for the exact schemas. Use `project_list` and `project_open` with a saved name to resume work. Use `mission_open` for a fresh campaign copy. Save under a new name with `mission_save` after reviewing changes. The project history covers mission edits, assets and tracks. Browser-only previews require a connected, active tab. Startup lessons stay hidden in MCP mode.

### Create a patrol

1. Use `mission_new`, then `mission_starts`. Confirm the location with `object_list` filtered by type 6001. Coordinates are east, north and height in metres.
2. Use `marker_place` with `{"kind":"waypoint","route":12,"x":1578,"y":-243,"z":30.5,"radius":4,"loop":true}`. Repeat at another location on the same unused route. For a player marker, use kind `spawn` with a one-based `slot`. Kind `destination` takes a unique `number` and optional `effect`.
3. Place an actor with `object_place`. Assign its SSN to route 12 using `object_update`. Use `object_replace` to swap a model in the same category while retaining its SSN. Check all script references before `object_remove`.
4. Read an existing event using `event_inspect`. Use `event_set` with the returned fields and an index. Index equal to eventCount appends. Each action and trigger has eight signed integers. Use known opcodes from a working example and inspect the validation report. The delay unit is 1/4194304 second. Use `area_set` with index and row from `area_inspect.raw`. Area coordinates use 65536 units per metre.
5. Use `terrain_read` to inspect modified samples. `terrain_edit` accepts `{"water":18.5,"samples":[{"x":1578,"y":-243,"height":30.5,"color":-1}]}`. Use -1 for original height or colour. Water is one global plane. Check starts again after edits.
6. Inspect a fresh `viewport_capture`, then use `mission_validate`, `mission_trace`, `playtest_capture` and `benchmark`. These checks cannot prove a mission is finishable.

### Texture a model

Call `asset_add` with `name` and the base64 file bytes in `data`. Use your own model and maps. Names use letters, digits, underscores and hyphens with a lowercase extension. A file is limited to 32 MiB and the library to 64 MiB. For external glTF files, embed buffers and images before import. See [asset formats](ASSETS.md).

1. Check `asset_list`. Use `model_inspect` on an OBJ, STL, ASCII PLY, embedded glTF or GLB to find material indices. Use `texture_capture` with a PNG name to inspect a map.
2. Try `model_capture` with the following arguments. Angles are degrees. Maps must already exist in the project.

```json
{"name":"truck.glb","material":0,"baseMap":"paint.png","normalMap":"normal.png","ormMap":"surface.png","roughness":0.65,"metallic":0.2,"yaw":130,"pitch":12}
```

3. Send the same material fields without yaw and pitch to `material_export`. Add `"output":"truck_painted.glb"`. The output must be new. The browser bakes a static GLB with embedded textures. Inspect and capture the output again. Skinning, animation and game collision data do not survive this conversion.
4. To retrieve bytes, use `asset_read` with name, offset and count. Decode each base64 page separately and append bytes until the total is reached. A page holds up to 1 MiB. Use `asset_remove` only for a file you intend to discard. Save the project to retain the library.

### Animate a model

Use a model type visible on the current mission. The following `animation_save` example turns the BH01 Humvee through 90 degrees in one second. Use `animation_read` before replacing a track. Group `all` transforms the whole mesh. Numbered groups are strings in first material encounter order. Angles are degrees and translation is in metres.

```json
{
  "name":"turn",
  "track":{
    "version":1,"type":1276,"fps":30,"frames":30,"loop":false,
    "keys":[
      {"group":"all","frame":0,"ease":"smooth","x":0,"y":0,"z":0,"rx":0,"ry":0,"rz":0,"scale":1},
      {"group":"all","frame":30,"ease":"linear","x":0,"y":0,"z":0,"rx":0,"ry":0,"rz":90,"scale":1}
    ]
  }
}
```

Use `animation_capture` with `{"name":"turn","frame":15}` and compare frames 0 and 30. Save the project and reopen it to check `animation_read`. These tracks drive editor previews. They do not replace retail animation files.

### Voice and film

Use `voice_add` with a WAV filename and base64 data. Use `voice_read` to retrieve a copy. Read `cinematics_read` before `cinematics_set`. The latter replaces all three lists. An empty voice string means subtitles only.

```json
{
  "intro":[{"x":1575,"y":-248,"z":38,"yaw":0,"pitch":-25,"duration":3,"ease":"hold","voice":"","subtitle":"Marka"}],
  "outro":[],
  "cues":[{"event":-1,"time":4,"duration":3,"voice":"briefing.wav","subtitle":"Move to the vehicles."}]
}
```

Time and duration are seconds. A nonnegative event number starts the delay when that event fires. Use the native client for audio and cinematic review. The agent cannot hear speaker output through MCP.

The server has no general filesystem, shell, desktop or GUI control tool. Layout changes, manual paint strokes, waveform selection and timeline dragging are interactive operations. Use equivalent asset files, keyframes and mission records for automation.

### Preview an installed model and mission lighting

Use `mission_inspect` before `mission_settings`. Send only the title, environment, fog, saves, reverse or zoom fields you need. Use `map_capture` to check the current mission bounds. Use `lighting_capture` with `{"sky":"Sunrise","weather":"Haze","bearing":180}` for a temporary preview. This leaves saved settings intact.

For installed geometry use `model_copy` with `{"type":1276,"output":"humvee.glb"}` on BH01. The type must be loaded in the current viewport. Inspect the GLB with `model_inspect` and edit it with `material_export` using a new output name. This uses simplified preview geometry and 128-pixel tiles. Keep project exports private unless you have permission to distribute the assets.

## Scene editing

Call `scene_edit` with an action. Use SSNs from `object_list`. The editor resolves each SSN again before committing a batch. Check the document revision and save a copy first. Each batch has one undo step.

- `{"action":"transform","ssns":[4,9],"angle":15,"x":2,"scale":1.1}` rotates clockwise around the group, increases spacing and shifts it east. Use duplicate to create new objects instead.
- `{"action":"save","ssns":[4,9],"name":"Column"}` stores a reusable compound. Inspect `scene_groups`, then stamp with `{"action":"stamp","name":"Column","x":1555,"y":-200,"z":31}`. Remove deletes the saved compound only.
- Use path with a static library type, a spacing in metres and a list of points. Each point is a three-number array in east, north, height order. The tool interpolates heights. Inspect terrain clearance before playing.

## Live debugger

Start with `debug_start` and `{"start":1}`. On BH01 use `debug_step` with `{"ticks":300,"event":8,"breakpoint":8,"ssn":4}`. Each tick advances 50 ms of neutral simulation. Zero ticks inspects the current state. Read the returned breakpoint, conditions, delay, actions and watched actor. Inspect objective changes and save a `debug_capture` PNG at the paused frame. Call `debug_stop` when finished. Restart after changing the document. See [debugger limitations](DEBUG.md).

## Package a mod

1. Read `mod_info`. The types list gives the installed item types that accept visual replacements. Inspect available project names and versions. Upload your models and textures as [project assets](ASSETS.md).
2. Pass a complete manifest to `mod_set`, for example `{"version":"1.0.0","enabled":true,"dependencies":[],"overrides":[{"type":1276,"model":"truck.glb","texture":""}]}`. Each dependency has name and version. Each override requires both filename keys. Leave one empty to retain the existing mesh or embedded textures.
3. Run `mod_check`. Check the resolved order, owner of each type and conflict notes. Use `playtest_capture` or a debugger frame to inspect the compiled result. The editing viewport shows the original placement models.
4. Use `mission_save` under a fresh name. Run `mod_package` to write a new ZIP inside the workspace. Existing ZIPs are protected. Inspect [the distribution checklist](MODS.md) before sharing anything.

## Project texture filters

With the browser connected, call `texture_filter` with `{"name":"brick.png","output":"brick_normal.png","action":"Normal","amount":150}`. Inspect the result with `texture_capture` and pass it to `material_export` as `normalMap`. Use a fresh output name. Save the project after review.

Actions are `Normal`, `Contrast`, `Exposure`, `Saturation`, `Invert`, `Alpha` and `Offset`. Amount defaults to 100 percent and accepts integers from 0 through 800. The last three actions ignore amount. See [project texture editor](ASSETS.md) for conventions.

### Terrain materials

`terrain_read` returns three repeat distances in metres. Zero means an empty slot. Each sample includes `opacity` with one byte per layer, starting at the least significant byte. A value of 255 on a byte covers the layers below. Layer 3 draws last.

Use `terrain_edit` with a `tile` object and optional `samples` in one undoable call. For example, generate the following arguments in Python.

```python
import base64

args = {
    "tile": {"slot": 1, "repeat": 8,
             "rgb": base64.b64encode(bytes([140, 120, 75]) * 128**2).decode()},
    "samples": [{"x": 1578, "y": -243, "height": -1, "color": -1, "opacity": 255}]
}
```

Supply raw RGB bytes in row order from north to south. Tiles wrap at world zero. Set `repeat` to an integer from 1 to 128. Omit `rgb` to resize an existing layer. A repeat of zero clears the entire layer including coverage. Omit `opacity` when editing a sample's height and color to preserve texture coverage. Read any existing height and color before changing only the mask.

### Group transfers

Use `event_inspect` before changing a record with `event_set`. To move SSN 125 to group 1, use the action `[0,25,0,125,1,-1,-1,0]`. To transfer everyone in group 26, use `[0,17,0,26,1,-1,-1,0]`. Keep other actions in their original order. The next action sees the updated roster. Team and group are independent.

After restarting the debugger, use `debug_step` with `{"ticks":1,"event":18,"ssn":125}` to inspect the selected event and read `watched.team`, `watched.group`, `watched.route` and `watched.waypoint`. A neutral player will not reach the rescue zone automatically.
