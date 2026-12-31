# Display and mouse

On both systems choose **Options** on the title screen for fullscreen and edge filtering. The advanced panel below is Windows only.

Press **F10** in the map or first-person view. Click a setting to cycle forward or right-click to cycle backward. The arrow keys also work. **Esc** or **F10** closes the panel. Solo play pauses here. A LAN match continues with local movement and firing disabled.

**F11** or **Alt+Enter** switches between a window and a borderless view on the current monitor. The desktop resolution stays unchanged. Returning to windowed mode restores the previous window placement.

## Render resolution

The panel shows the actual pixel dimensions beside the selection. Resize the window or use borderless mode to change the output size.

- **Auto** retains the original preview performance setting. It renders at the client size through 1920 pixels wide and half the width and height above that.
- **Native** uses the client size, up to 7680 by 4320. Choose this for full 4K on a 4K desktop.
- **540p through 2160p** limit the height of the rendered scene. Width follows the window aspect ratio. For example, 1080p on a 3440 by 1440 desktop renders 2580 by 1080. A smaller window uses its available pixels.

The CPU renderer can be slow at native resolution. Lowering the render resolution also reduces the detail of the in-world HUD. The map and settings panel have independent drawing paths.

## Supersampling

Open **F10** and select **Supersampling**. The default is **Off**. The client draws the first-person world and weapon at two, three or four times the selected width and height. It averages each block in linear light and draws the HUD at the original render resolution. Supersampling does not apply to maps, cinematics or score screens. The Windows playtest camera keeps cinematic frames on the GPU and composites subtitles and letterboxing before presentation.

| Setting | Samples per pixel | Largest 16:9 render size |
| --- | ---: | ---: |
| 4x | 4 | 1920 by 1080 |
| 9x | 9 | 1280 by 720 |
| 16x | 16 | 960 by 540 |

Start with 4x at 720p. Higher settings can make the game run very slowly. Vulkan resolves the scene on the GPU. The software fallback uses the same linear-light average on the CPU.

The panel shows the dimensions before downsampling. **Inactive** means the requested size would exceed 8,294,400 samples, 7680 columns or 4320 rows. The client renders without SSAA until a smaller resolution or sample count fits. The sample budget limits the color buffer to about 32 MiB. Depth, effects and other renderer allocations use additional memory.

## Mouse

**Raw** uses relative mouse input. If registration fails or a device reports absolute positions, the client falls back to tracking the system cursor. Select **Cursor** for the legacy center-and-read method. Sensitivity ranges from 10% to 300%. The selected method applies to solo and LAN play.

First-person control clips the pointer to the game client while it has focus. Opening the panel, changing focus or starting a window move releases it. The client updates the clip after moving or resizing.

## Night vision

Press **N** to toggle goggles. **Classic** retains the 1.764x world magnification estimated from paired BH08 reference captures at 1024 by 768. **Normal view** removes this extra magnification while retaining the green image and glow. Both options keep the original vertical projection at wider aspect ratios. Weapon optics, HUD and observer cameras have separate projections.

## Reset

Preferences are saved when closing the panel or switching window mode with a shortcut. To restore defaults, close the game and remove `%LOCALAPPDATA%\OpenBHD-display.ini` from the current Windows profile or Wine prefix. The client uses its defaults if this file is missing.

## Linux x64

The native Linux launcher passes the selected client size as `BHD_WINDOW_SIZE` in pixels, for example `1920x1080`. The desktop setting starts fullscreen with `BHD_FULLSCREEN=1`. Press F11 to switch modes. The default window is 1280 by 720. Sizes must be between 640 by 360 and 7680 by 4320 with at most 16,777,216 pixels.


## Renderer diagnostics

Both x64 clients try Vulkan first when built with the shared renderer. If Vulkan initialization fails, they try OpenGL 2.1 before falling back to the platform display. OpenGL is included in all Linux builds and in Windows builds with SDL3. Windows builds without SDL3 use GDI.

OpenGL scales the software scene and applies the Enhanced edge filter while preserving HUD pixels. Terrain, models, effects and optics still render on the CPU. Start at 1280 by 720 on older machines. If an image exceeds the GPU texture limit, the client reduces it to fit before presentation.

| Variable | Effect |
| --- | --- |
| `BHD_VIDEO=vulkan` | Require Vulkan and report initialization errors. |
| `BHD_VIDEO=opengl` | Require OpenGL presentation and report initialization errors. |
| `BHD_GL_VSYNC=0` | Disable OpenGL vertical sync. Set 1 to force it. By default the client disables sync after two consecutive swaps over 250 ms. |
| `BHD_VIDEO=software` | Use the software renderer and platform display. |
| `BHD_MESHES=cpu` | Draw the scene in software while retaining Vulkan presentation. |
| `BHD_READBACK=1` | Download the scene before drawing the HUD. Use this to isolate composition issues. |
