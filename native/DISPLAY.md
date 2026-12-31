# Display and mouse

Press **F10** in the map or first-person view. Click a setting to cycle forward or right-click to cycle backward. The arrow keys also work. **Esc** or **F10** closes the panel. Solo play pauses here. A LAN match continues with local movement and firing disabled.

**F11** or **Alt+Enter** switches between a window and a borderless view on the current monitor. The desktop resolution stays unchanged. Returning to windowed mode restores the previous window placement.

## Render resolution

The panel shows the actual pixel dimensions beside the selection. Resize the window or use borderless mode to change the output size.

- **Auto** retains the original preview performance setting. It renders at the client size through 1920 pixels wide and half the width and height above that.
- **Native** uses the client size, up to 7680 by 4320. Choose this for full 4K on a 4K desktop.
- **540p through 2160p** limit the height of the rendered scene. Width follows the window aspect ratio. For example, 1080p on a 3440 by 1440 desktop renders 2580 by 1080. A smaller window uses its available pixels.

The CPU renderer can be slow at native resolution. Lowering the render resolution also reduces the detail of the in-world HUD. The map and settings panel have independent drawing paths.

## Mouse

**Raw** uses relative mouse input. If registration fails or a device reports absolute positions, the client falls back to tracking the system cursor. Select **Cursor** for the legacy center-and-read method. Sensitivity ranges from 10% to 300%. The selected method applies to solo and LAN play.

First-person control clips the pointer to the game client while it has focus. Opening the panel, changing focus or starting a window move releases it. The client updates the clip after moving or resizing.

## Night vision

Press **N** to toggle goggles. **Classic** retains the 1.764x world magnification estimated from paired BH08 reference captures at 1024 by 768. **Normal view** removes this extra magnification while retaining the green image and glow. Both options keep the original vertical projection at wider aspect ratios. Weapon optics, HUD and observer cameras have separate projections.

## Reset

Preferences are saved when closing the panel or switching window mode with a shortcut. To restore defaults, close the game and remove `%LOCALAPPDATA%\OpenBHD-display.ini` from the current Windows profile or Wine prefix. The client uses its defaults if this file is missing.
