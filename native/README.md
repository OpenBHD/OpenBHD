# BHD64 development build

Run `BHD64.exe` on Windows or `./BHD64 "/path/to/game"` on Linux. On Windows select the original `dfbhd.exe` when prompted. This standalone x64 program reads your game archives. It does not start the retail game.

Omit the mission code to start at the title screen. Press **S** for Single Player, **M** for Multiplayer, **P** for Player Info, **O** for Options or **X** to exit. In Single Player use Left and Right to change campaign, Up and Down to select a mission and Enter to start. The range and all installed missions are available immediately.

Player Info changes the local display name for this session and loads the latest save. The server still identifies players by slot. Options controls fullscreen, the edge filter and [sound](AUDIO.md). These menus use installed artwork. Profile management, campaign unlocks and the pause screen still differ from retail.

The weapons range opens in first person with the CAR15 and original training targets. Launching a campaign mission directly on Windows starts in the map view. Press F to enter first person. Automated players completed Radio Aidid, Last Stand, Mogadishu Mile and Drug Smuggling Harbor. Both campaigns are still incomplete.

| Control | Action |
| --- | --- |
| WASD and mouse | Move and look |
| Left mouse button | Fire |
| Hold right mouse button | Aim |
| R | Reload during play or restart from the results screen |
| Enter | Return to mission selection from the results screen |
| 3 | Return to the primary weapon |
| 7 | Select a satchel if issued. Left click to place it. Walk over an ammo box to refill. |
| 8 | Select the detonator. Left click to trigger all placed charges. |
| Space | Jump on foot |
| W in water | Swim in the direction you look. Look down to dive or up to surface. |
| G | Use a nearby RHIB bow gun or helicopter minigun. Press again to return to your weapon. |
| N | Toggle night vision. It narrows the field of view and starts enabled in BH08. |
| Q and E | Lean left or right on foot. Go prone to roll. Hold to repeat. |
| E | Leave a vehicle when safe or return to the Black Hawk at a landing |
| B | Read the briefing and scroll with the wheel |
| F | Toggle the map |
| F5 | Save during play |
| F8 | Choose a saved slot for the selected mission |
| F9 | Load the latest native save |
| F6 | Restart the current mission |
| Z, X, C | Go prone, crouch or stand. Press Z or X again to stand. |
| Page Down, End, Delete | Alternate stance keys in first person |
| Page Up and Ctrl + Page Down | Change mission and reset the session. Page Down also works on the map. |
| Drag and scroll | Pan and zoom the map |
| Home and Space | Center on your position or fit all objects |
| Escape | Open the pause menu or resume. LAN play continues while the menu is open. |

In Radio Aidid, stand facing a ladder and hold W to climb. Release W to stop or hold S to go back. To descend, face the roof opening from the ladder side and walk forward.

In TS02, return to the same open door after destroying the radios. Stand near the spot where you stepped out and press E to board.

In TS05, wait for the landing zone order and press S to leave the minigun. Turn toward the tail and walk down the ramp. In TS06, follow the squad through the rear door. Swim into the side of the boat at the surface to climb aboard.

## Enhanced graphics

Run `Enhanced.cmd` on Windows or `sh enhanced.sh` on Linux with Wine. Keep the script beside `BHD64.exe`. Choose the original game executable when prompted. Run `BHD64.exe` directly for classic graphics.

The enhanced preview adds filtered textures, material shading, ambient occlusion, curved edges and nearby grass blades. It builds detail from the installed assets in memory. The first load takes longer. The CPU renderer can be slow on large maps.

## Saves

Press **F5** during play. Each mission allows one to nine saves. The HUD shows how many remain. Loading an earlier slot and saving again replaces the next slot. Restarting a mission with **F6** resets its allowance and the next save replaces slot one.

Press **F8** from the map or during play. Choose a thumbnail and click **OK**, or use the arrow keys and Enter. Keys **1** through **9** select slots. Escape cancels. Press **F9** to load the most recent save across missions.

Classic and enhanced share `%LOCALAPPDATA%\BHD64\Saves`. Under Wine, use the same prefix. Each slot includes its preview and its elapsed mission time. F9 also recognizes the earlier `quick.bhd64` file.

Loading reconstructs the session from recorded inputs, so longer runs take more time. A different mission file or a change in simulation behavior can prevent a save from loading. Keep a copy before changing builds.

To inspect an original game save in PowerShell, run this beside the executable.

```powershell
.\BHD64.exe --inspect-save "C:\Games\Delta Force Black Hawk Down" "C:\Backups\0SPBHD_022.bmx" | Out-Host
```

This reads the original file and checks mission actions against the installed game. Resuming retail saves in x64 and exporting a native mission to retail remain unfinished. See [retail save tests](RETAIL_SAVES.md).

## Windows

Follow the [Windows build instructions](../README.md#build-on-windows) to compile the game. The executable and Windows startup script are written to `dist/native`. When moving a Vulkan build, copy `BHD64.exe`, `Enhanced.cmd`, `SDL3.dll` and `SDL3-LICENSE.txt` together. Keep the original game installed.

To check the installation or skip the file picker, open PowerShell beside `BHD64.exe` and adjust the game folder below.

```powershell
$Game = 'C:\Games\Delta Force Black Hawk Down'
.\BHD64.exe --verify "$Game" | Out-Host
.\BHD64.exe "$Game" BH00
```

Verification prints one row per map. It reads archives and terrain data. It does not simulate a mission. Change `BH00` to a [mission ID](../TODO.md#campaigns) to select a different start.

## Linux build and tests

From the repository root on Linux with GCC, GNU Make, MinGW-w64, Python 3 and Pillow installed, run

```sh
game="/path/to/Delta Force Black Hawk Down"
sh native/build.sh
sh native/test.sh "$game"
sh native/capture.sh "$game" /tmp/bhd-frames BH00 BH01 TS01
wine dist/native/BHD64.exe "$(winepath -w "$game")" BH00
```

Use a new output directory for each capture run. The capture tool writes hip and aimed PPM frames with the HUD. Put `--classic` before the first mission code for 1024 × 768 comparisons. The [QA notes](QA.md) describe coverage and known failures.

## What works

Water reflects the sky, terrain and visible models using a second camera at half resolution. Boats leave wakes. Jumping into deep water creates spray and ripples, then the player floats. The water model, grass placement and terrain shadows are approximations.

The software renderer reads mission terrain, water levels, cloud textures and lighting presets. Vehicle starts use the cabin deck or mounted gun. All 20 vehicle starts move in the route tests. BH10 includes the rooftop insertion and BH20 starts in the back of the covered truck. The HUD reads the retail weapon icons, mission titles and selected objective messages. The minimap shows nearby units, vehicles and waypoint guidance. First-person hands and weapon parts share the original animation tracks. Characters use the game’s models and skeletal animations. Mission scripts can play radio exchanges and show the full objective instructions. The range uses original target geometry. Nearby armed soldiers can spot and shoot opponents. Health, incoming fire direction, shot sounds, muzzle flashes and bullet impacts respond to combat. Magnified optics render a second view. The standalone build reuses sight geometry from Weapons Overhaul.

## What remains

The retail game is still required for gameplay. Vehicle movement, combat AI, damage, weapon and hand animation, parts of the HUD, mission scripting, menus, saves, multiplayer and full mod support remain incomplete.

## Deathmatch

Use matching x64 builds on a private LAN. Deathmatch supports 2 to 32 players. Team deathmatch needs an even roster of 4 to 32 players. Pass the installation folder in place of GAME. The host occupies one slot. For a separate host, use [OpenBHD Server](https://github.com/OpenBHD/OpenBHD-Server).

```text
BHD64.exe --host GAME BH00 2 17480 --mode dm --arena DMM_01H --frag-limit 10 --time-limit 15
BHD64.exe --host GAME BH00 4 17480 --mode tdm --arena TDMR_01A
BHD64.exe --join GAME 192.168.1.50 17480
```

Keep BH00 in the host command. The optional arena name selects a multiplayer BMS from the installed game. Without it, the round runs on Weapons Range South. Mines Eye uses DMM_01H. Crude City Conflict A uses TDMR_01A and requires Team Sabre. Clients receive the map name and round settings when they connect.

Press Tab for kills and deaths. Teams alternate by join order. A green diamond marks your teammate and friendly fire is off. Players respawn after three seconds. The round ends at the kill limit or when the timer expires. The defaults are ten kills and fifteen minutes.

This is an experimental native protocol with a fixed roster and CAR15 loadout. Every slot must connect before play. A disconnection ends the session. The game does not support retail clients or preserve multiplayer mission scripts, pickups or original spawn-selection logic yet.
