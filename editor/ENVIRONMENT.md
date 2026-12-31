# Graphics and weather

Open **Tools > Graphics and weather**. Change the sky, then choose a weather preset. The preset sets cloud cover, visibility and the amount of wind on water. Adjust these separately after picking a preset.

- Sun bearing runs clockwise from north. Elevation sets the angle above the horizon. For a low sun over water, select Sunrise and match the bearing to the camera heading.
- Ambient light brightens unlit areas. Direct light controls sunlit terrain and reflections. Exposure changes the whole image.
- Nearest filtering shows individual texture pixels. Linear filtering blends adjacent pixels.
- Detailed water uses the local ground depth, sky color and wind setting for shallow banks, ripples and highlights. Flat water makes shorelines easier to trace.

**Apply** remembers preview settings in this editor workspace. **Cancel** restores the last settings. **Defaults** previews clear weather at noon.

The sky and clouds are procedural. The editor does not import a retail skybox, simulate weather physics or bake lighting. These settings only affect editor cameras. To change the mission itself, use **Mission > General information** for the environment and fog, or **Tools > Terrain and water** for the water level. Verify the result in a playtest.
