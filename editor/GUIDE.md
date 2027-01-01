# First mission

Start with an installed copy of Black Hawk Down. In a downloaded build use Editor.cmd on Windows or `sh editor.sh "/path/to/game"` on Linux. Install Python 3.10 or newer first. Keep the terminal open. The editor runs locally in a browser. Linux playtests use Wine.

On first launch, select a lesson and click **Start lesson**. Follow the highlighted controls at your own pace. Pause at any time and resume under **Help > Tutorials**. The lessons show instructions and leave all edits to you. Save any work you want to keep. MCP sessions skip the welcome window.

Drag a title bar to move a window. In larger tools, double-click the title bar to maximize or restore it. Minimize Scene tools to work in the viewport without losing the selection. Double-click the collapsed title bar to bring the panel back.

Press **Ctrl+K** to find a command. Type a name or shortcut, use the up and down keys to choose a match, then press Enter. For example, search for **weather** to open Graphics and weather. **Tools > Preferences and shortcuts** lets you change the keys.

Press **Ctrl+F** in the viewport to search mission objects by model, type or serial number. Press Down to browse matches and Enter to select one. Escape returns to the search box. Double-click a result to center the camera.

## Appearance

Open **Tools > Appearance** or press **Ctrl+K** and search for Appearance. Choose Classic light or Classic dark for the original controls. Graphite, Maritime, Woodland and Limestone use the modern layout. Choose a text size and try **Compact controls** to fit more properties on screen. Cancel discards the preview.

Start with a modern palette. Pick the panel surface, input field and accent colors, enter a name and click **Save and apply**. Select a saved theme to edit it. You can keep eight custom themes in your workspace. **Remove** takes effect when you click Apply. **Reset** restores Classic light at 12 px and keeps saved themes.

Use **Export** to share a modern theme and **Import** to preview a JSON file. Theme files are limited to 4 KB. The editor picks a readable text color and checks contrast before saving.

```json
{
  "name": "Harbor",
  "surface": "#20303c",
  "field": "#15222c",
  "accent": "#86edcc"
}
```

## Create a two-player patrol

1. Choose **File > New**. Select BH01 as the base and enter a title. You get an empty copy of the terrain with a starting point. Choose **File > Open** instead to retain the campaign objects and scripts.
2. Click **Top View**. Scroll to zoom. Open **Window > Mission map** to see your location. Drag the map to pan or click to move the camera. Use **3D View** to focus on a selected object.
3. Open **Mission > General information**. Set two starts. In **Objects** filter by Player starts. Check that each player stands above ground with space to move. Use **Tools > Markers** to reposition a slot.
4. Under **Library**, filter by Units and choose a soldier. Click the terrain. Record its SSN and select its team in **Info**.
5. Choose **Tools > Markers**. Select a waypoint, an unused route and the loop option. Place at least two points in order. Press Esc. Enable Waypoints under Show and check that the line avoids obstacles. Assign the route to the soldier in Info. Inspect the movement orders in **Mission > Events**. A route alone does not guarantee the actor will start moving.
6. Use **File > Save project**. Run **Validate** and **Tools > Test mission opening**. Enter the soldier's SSN to watch it. Test both starts, then use **Playtest** to check collision and sight lines. In solo, invoke Playtest again after an edit and press F6 in the client.
7. Copy the whole project to the second machine. Each tester needs the same game data and client build. Use **Co-op** to host or join. Check a death, a revive and any shared objectives.

## Edit an object

Select one object or box-select a group in **Scene tools**. **Ctrl+C** copies it. **Ctrl+V** places each copy two metres farther east. To place it somewhere else, aim at the ground and press **Ctrl+Shift+V**. Grid snapping applies to the center of the group. **Ctrl+D** duplicates the current selection without changing the clipboard.

Each paste is one undo step. Copies get new serial numbers and keep their orders. Check script references and vehicle assignments before playtesting. Copy up to 256 objects together or one marker at a time. Opening a mission clears the editor clipboard. Text fields still use normal text copy and paste.

Double-click a library object to orbit its preview. To replace a placed building select it in Info and choose **Replace**. Check foundation height after using the terrain brush. A replacement keeps the original serial number. Review events that depend on its previous type.

For a new paint scheme, inspect the [texture coordinates](ASSETS.md), paint a copy and export PNG. Choose **Edit PBR copy** for metallic and roughness settings. Save the static model as GLB. Under **Assets > Project assets**, import the GLB and any source maps you want to retain, then save the project. Exported files are independent of the game archives. Use [Mod manager](MODS.md) to bind a GLB or PNG and run the native playtest.

## Animation and dialogue

Try the [turntable lesson](ANIMATION.md) on a vehicle. Save the track, then save the project. A rigid keyframe track can move a model or one material group in the preview. For a camera sequence that plays in the native game, use **Mission > Cinematics and voices** instead. Prepare a 16-bit PCM WAV in **Assets > Sound editor** and click **Add to project** before assigning it to a shot or event.

## Workspace

Use **Window > Customize layout** to adjust the split, minimap and tool positions. Store one of three presets. Close a detached panel to bring it back, or choose **Reset layout**. Customize the keyboard and dark mode under **Tools > Preferences and shortcuts**. These settings are per workspace.

Keep the project folder together. The BMS and WAC contain ordinary mission data. The native client uses the terrain, cinematic and voice extensions. The editor stores models, textures and preview animations in `mission.studio`. Only import files you have permission to use. See the [MCP guide](MCP.md) for automated editing and verification.

## Paint ground textures

Open **Tools > Terrain and water**. Select **Texture**, click a layer and choose **Use preset** or **Import...**. A square, seamless image works best. PNG, JPEG and WebP files up to 16 MiB are resized to 128 by 128 RGB pixels. The repeat distance sets the width of one tile in metres. Press **Set repeat** to apply it across the layer.

Drag to paint. Try a round brush with strength 0.35 and hardness 20 for a soft transition. Use a square brush with strength 1 and hardness 100 for hard edges. Each drag is one undo step. Higher numbered layers cover lower ones. **Erase layer** thins just the selected texture. **Paint** adds a solid base color beneath all three textures. **Clear color** removes only that tint. **Restore** resets all layers, color and elevation inside the brush.

Replacing a tile updates every stroke on that layer. **Remove** also deletes its coverage. The three textures and their metre-spaced masks travel in the project's `.land` file. Keep it beside the BMS. Current native playtests read both original and layered project files. Older editors and the retail game cannot read layered terrain. Ground painting changes appearance only. Use the height tools to change the ground surface.
