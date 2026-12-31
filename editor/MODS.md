# Mod manager

Use **Assets > Mod manager** for mission-specific world models and textures. It builds a loose mission for the x64 client. Game archives stay untouched.

## Replace a vehicle

1. Select a vehicle. Note its numeric type in Info. For a first test, choose the Humvee type 1276 on BH01.
2. In **Assets > Model viewer**, choose **Edit PBR copy**. Edit a material and export the static GLB. You can also use your own model. See [model formats](ASSETS.md).
3. Import the GLB through **Assets > Project assets**. For a texture-only change, import a PNG instead. Use 8-bit RGB or RGBA, noninterlaced, up to 2048 pixels on either axis. Convert external assets to an embedded GLB with the model viewer before binding them.
4. Open **Assets > Mod manager**. Select the object type, choose the model and click **Set**. A texture override applies the same image to every face. Leave Texture at Model textures to preserve separate embedded materials.
5. Click **Check**. Inspect the active type count, effective load order and any conflicting assignments. Click **Apply** to keep the configuration in memory. Save the project.
6. Click **Playtest** to see the result. In an existing solo playtest press F6 after updating. For a comparison, disable the configuration, apply it and repeat the playtest. Re-enable it before exporting.

The editor viewport keeps the installed placement meshes. Verify results with **Mission debugger**, **Test mission opening** or the client. Classic mode uses base colour. Enhanced rendering also reads normal, roughness, metal and occlusion data. Original collision, seats and movement remain in use. Replacement shapes are static. Animated rig changes, custom collision, new first-person arms and new object IDs are outside this format.

## Dependencies

Save a project with a three-part version such as 1.2.0. Other projects in the workspace can reference that exact version. Add dependencies under **Dependencies in load order**. Move entries up or down to change priority. Dependencies load before their parent and shared dependencies load once. A later binding replaces the entire earlier binding for that type. Local replacements load last.

A dependency supplies visual overrides only. Mission objects, scripts, voices and terrain come from the active project. Missing, disabled, cyclic and mismatched dependencies stop compilation. After updating a dependency's version, remove and add it again in dependent projects. A disabled root project plays without overrides.

## Distribution checklist

1. Validate the mission and run the debugger. Check replacement bounds, seats, shadow placement and collision in the client. Test each player start.
2. Save the enabled project. Use **Export ZIP**. The package contains the loose mission, compiled visual overrides if any, terrain, film, referenced dialogue, manifest and play instructions. Source models, unused recordings, preview animations and editor settings stay in the workspace.
3. Extract to a new folder. Follow Play.txt using the matching client and your installed game. On Linux set GAME to the installation path before running the Wine command.
4. Use identical extracted files for all LAN players. The host does not transfer assets. The original 32-bit client does not read these extensions.
5. Read the contents before distributing a package. A campaign copy or exported game mesh may include original game data. Share only material you have permission to distribute.

For an editable backup keep the entire project folder and the source folders of its dependencies. The playable ZIP is a compiled build.
