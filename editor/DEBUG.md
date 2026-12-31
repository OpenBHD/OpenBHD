# Mission debugger

Choose **Tools > Mission debugger**. The editor starts an isolated x64 simulation from the open mission, including unsaved edits. The player gives no input. The helper advances the same session each time you step. It never attaches to an existing game or opens a network port.

## Find an objective that has not advanced

1. Choose a start. **Step 50 ms** advances one tick. **Advance** runs the requested number of ticks, up to 600. **Resume** runs batches at the selected speed. **Pause** stops after the current batch. Rendering and simulation costs may reduce playback speed.
2. Select a BMS event and choose **Break on event**. The debugger finishes the tick in which that event fires. You can inspect a different event while keeping the breakpoint armed.
3. Enter a unique object SSN and choose **Inspect** to follow its position, available health, team, group, route and waypoint. **Save frame** writes the native first-person view at the current tick.
4. Review the conditions for the selected event. Each result comes from the interpreter's last evaluation. Conditions combine in file order. A false condition alone can be overridden by a later OR. Pending rules have passed their conditions and may be waiting for a delay or movement order. Unsupported rules do not run.
5. Choose a firing history entry to inspect that event at the current time. **Restart** resets the simulation. Close the debugger before editing the mission.

On Marka Breakdown, watch SSN 5 and break on event 4. Select event 35 and advance 150 ticks. The native simulation stops at 5.00 seconds. Objective 1 is visible. Event 35 still needs four casualties from group 18 before the 11-second delay can begin.

## Automation

The browser and MCP client share one debug session. Start a new session after a document edit. A session expires after five idle minutes or one simulated hour.

| Operation | Arguments | Result |
| --- | --- | --- |
| `debug_start` | `{"start":1}` | Reset to the requested player start |
| `debug_step` | `{"ticks":150,"breakpoint":4,"event":35,"ssn":5}` | Advance up to 150 ticks, watch SSN 5 and inspect event 35 |
| `debug_step` | `{"ticks":0,"event":4}` | Read a paused event without advancing |
| `debug_capture` | `{}` | Capture a 960 × 540 PNG without advancing |
| `debug_stop` | `{}` | Release the helper and temporary mission |

Event indices start at zero. Supply the breakpoint, event and watch on each step. Each response includes up to 512 firings, 128 inspected conditions and 128 actions. The timeline describes BMS events. It does not step through WAC source or establish that a player can complete the mission.

Run `python3 -B editor/test_debug.py "$game" /tmp` after building the helpers. The browser test needs Chromium and ChromeDriver. It writes `Debug.png` to the chosen output directory.

## Follow a rescued squad member

In the event action templates, **Move SSN to group** uses word 4 for one actor’s SSN. **Merge groups** uses word 4 for the source group. Word 5 is the destination group in both cases. Actions run in order. Send a rescued group to route 126 before merging it into group 1 if only the new arrivals should receive the follow order. Changing groups leaves the team unchanged.

In a copy of Valiant Soldiers, inspect event 18 and watch SSN 125. It starts in group 26. After the pickup it belongs to team 1 and group 1 and follows route 126. The debugger shows the live values. The object inspector retains the starting values.
