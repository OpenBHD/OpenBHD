# Mission diagnostics

Use `mission_check` on a loose BMS v17 file and its optional WAC script. It reads only the files you name. It does not install the map, execute the mission or write to the game folder.

## Build from source

Start in the repository root. On Windows use the x64 Native Tools Command Prompt for Visual Studio.

```bat
native\tools\build.cmd
dist\tools\mission_check.exe "C:\Maps\Convoy.bms" "C:\Maps\Convoy.wac"
```

On Linux use GCC and GNU Make. These builds include debug symbols and sanitizers.

```sh
mkdir -p dist/tools
make -C native -f check.mk out=../dist/tools ../dist/tools/mission_check ../dist/tools/trace_save ../dist/tools/compare_events
dist/tools/mission_check Convoy.bms Convoy.wac
```

## Check installed campaigns

Both commands read the installed archives without starting a mission. Quote paths containing spaces. Exit status 1 means the checker found disabled events or script blocks. Status 2 means it could not finish the scan.

```sh
mission_check --campaign-bms GAME_FOLDER
mission_check --campaign-wac GAME_FOLDER
```

The BMS scan prints one line per disabled event. Start with schedule errors and rejected triggers or actions. The number after `trigger` or `action` is the zero-based index in the original event. The next eight numbers are its operands. The checker stops at the first rejection in each event, so repeat the scan after a fix.

A `dependency` line lists unresolved event IDs. Check for cycles if the references lead back to the starting event. The `outcome guard` withholds a result and its dependent events when the simulation cannot verify the mission rules. Check the WAC scan as well.

The same compiler checks loose scripts and installed missions. Each diagnostic includes the mission ID, physical line, block number and rejected operation when available. A single block may have several bad statements. Count distinct mission and block pairs when comparing against the roadmap. Block zero is the script root. Structural errors disable the entire script.

## Read a report

For a campaign edit, put `--base BH01` before the filenames to use that map's dialogue limits and carrier assignments. Without a base mission, retail dialogue references are unavailable. Use `--coop BH01` for a Campaign Co-op edit with four starts. TS02 uses one shared start.

BMS event IDs and byte offsets start at zero. Each record shows eight signed words in file order. Follow a disabled prerequisite back to the first rejected event. WAC line numbers start at one. In a continued condition, the line points to the rejected predicate when known. Fix syntax errors before reviewing dependent events.

Exit code 0 means no disabled events or script blocks. Code 1 means the native interpreter disabled at least one. Code 2 means the input could not be loaded. Limits are 16 MiB for BMS and 1 MiB for WAC.

A script can compile while the outcome check remains unconfirmed. Dynamic commands may prevent the engine from proving that a win or loss can be evaluated safely. The checker cannot verify every command argument, asset dependency or gameplay outcome.

## Tests

Run `python3 -B native/tools/test_mission_check.py dist/tools/mission_check` for generated cases. Append the installed game directory to test both campaigns. On Windows use `py -3` and `dist\tools\mission_check.exe`. The suite creates temporary copies, compares the reported record locations to the source bytes and checks that the input files stay unchanged.

## Trace a native save

Run in Command Prompt from the tools directory. Use the same save and game data on each machine.

```bat
trace_save.exe "C:\Games\Delta Force Black Hawk Down" "C:\Saves\BH02.bhd64" > first.csv
```

The trace follows the classic simulation. The profile column starts at `current`. If the final state differs, the loader can retry older simulations. Maps with group transfers can retry the original fixed rosters under `approach`. Diplomatic Immunity can retry the previous helicopter approach under `recipients`. Missions with absent recipients can retry the previous event rules under `launcher`. Missions with RPG soldiers can retry the earlier five second firing interval under `acquisition`. Marka Breakdown tries the earlier ridge patrol, road turn and Humvee contact rules under `road`, the previous merge speeds under `departure`, then the earlier convoy model under `patrol`. Other maps with grouped Humvees and RPG soldiers can also retry `road`. All missions can retry the previous infantry rules under `campaign` and the original slot rules under `legacy`. Each attempt restarts the step count. Compare rows from the same profile. Each row shows the input number, elapsed seconds, [action number](../session.hpp), player coordinates, health, carrier SSN, magazine, state checksum and event transitions. Event IDs start at zero. Compare the state column from two runs to locate the first differing input. The checksum covers selected simulation fields. A matching checksum cannot prove identical rendering or audio.

Exit code 0 means playback reached the stored final checksum. Code 1 means validation, playback or output failed. A partial trace can help locate the divergence. Code 2 means the command needs different arguments. The tool does not rewrite the save.

## Compare a retail save

```bat
compare_events.exe "C:\Games\Delta Force Black Hawk Down" "C:\Saves\0SPBHD_021.bmx"
```

Use an original F5 save taken without moving or firing. The tool compares a fresh simulation with the saved event flags. See [event timing](../RETAIL_SAVES.md#event-timing) for limits and exit codes.

To track a vehicle or soldier, repeat `--actor` before the game path with each mission object’s SSN.

```bat
compare_events.exe --actor 993 --actor 1138 "C:\Games\Delta Force Black Hawk Down" "C:\Saves\0SPBHD_021.bmx"
```

The report shows both sets of coordinates, horizontal separation in metres, the current native route and waypoint, and both actor headings. The heading difference uses the shorter angle across north. Height origins differ for some infantry records. The tool skips missing or duplicate matches and reports them as ambiguous. Position differences are diagnostic and do not affect the exit code.

## Compare convoy runs

Save the output of two builds with the same neutral opening, original files and actor list. Keep both logs even when the comparison reports a mismatch. The command below creates a new offline HTML report. It refuses incomplete sessions, ambiguous actors, mismatched sample sets and conflicting duplicates.

```sh
dist/tools/compare_events --actor 4 --actor 9 --actor 3 --actor 5 --actor 486 "$game" "$slots"/*.bmx > after.txt
python3 native/tools/plot_convoy.py before.txt after.txt convoy.html
```

Keep one mission per directory. Compare distances at the same tick. Matching event counts cannot establish the exact firing time. For Marka Breakdown, SSN 5 carries the player and SSN 486 brings up the rear.

## Compare a loose mission

For a retail test map, put `--map MAP.bms` before any actor options. The saved mission ID selects the installed base assets. The loose map supplies the events and player start. The tool reads adjacent playtest sidecars, including a matching WAC when present. Keep a separate directory for each fixture. The action table and record counts must match. Live trigger operands can change during gameplay, so this check alone cannot identify an exact revision. See the [group transfer tests](../QA.md#ai-group-transfers).

## Mission and model load time

From `native` run

```sh
g++ -std=c++17 -O2 tools/bench_load.cpp runtime.cpp world.cpp -o ../dist/bench_load
../dist/bench_load "$game"
```

The four passes measure mission parsing and world model loading for every installed campaign map. Compare both the times and object totals using the same installation and filesystem. Terrain, animation, audio, shaders and first frame rendering are outside the measurement.

A Linux x64 run over 28 maps took a median of 2.13 seconds before opening each archive once per world load and 0.70 seconds after. Both produced 26,303 model instances and 9,043,334 triangles. A separate byte comparison checked 1,676 model and texture entries against individual reads with the same archive precedence.

## Item counts

The mission reader uses a dynamically sized placement list. The synthetic `item_capacity` test loads 3,000 different item type IDs plus the player start. Preserving an ID does not make its model available. The world loader resolves known associations from `items.inc`. It does not import the retail `items.def` table.

### OpenBHD model overrides

For static world objects, create an optional UTF-8 text file at `OpenBHD/items.def` under your game folder. Leave the original archives untouched. Each line contains a numeric type ID and the base name of an existing 3DI model in your archives. Omit the extension.

```text
# Example for a custom mission
14001 dhut01
14002 dtent1
```

The file accepts up to 3,000 unique definitions. Use IDs 1 through 65535 and model names of up to 11 letters, digits, underscores or hyphens. Matching entries override the built-in associations. All peers and the dedicated host need the same overrides. This OpenBHD format maps world meshes only. It does not change the original executable or read the retail script format.
