# Model animation

Open **Assets > Animation editor** with a mission loaded. The editor uses the same models and textures as the 3D view. Select a model with a visible moving part or start with a vehicle to try a full turn.

1. Set **End** to 60 and **FPS** to 30. Frame 0 already has a key for the whole model.
2. Click **End** under the preview. Set the Z rotation to 360 degrees. Changing a property creates a key at the current frame.
3. Click **Start** and choose **Smooth** to ease into the turn. Press **Play**. Drag the ruler to scrub, drag the model to orbit and turn the mouse wheel to zoom.
4. Type a clip name and choose **Save clip**. Save the mission to keep the clip in `mission.studio`. **Export JSON** writes a separate file that you can import into a project containing the same model.

## Editing

Choose a material group under **Track**. Enable **Isolate** to see which triangles belong to that part. Add a key at the start of the motion, then change the pose at a later frame. All triangles sharing the material move together. The part rotates around its bounding box center before the whole model transform runs.

- **Linear** moves at a constant rate. **Smooth** eases in and out. **Hold** keeps a pose until the next key. Motion applies after the selected key. Outside the keyed range, the nearest pose holds.
- **Copy** samples the current pose even between keys. **Paste** inserts or replaces a key on the active track. **Move** changes a key's frame and refuses to overwrite another key.
- Position uses metres. Rotation applies around X, Y and then Z in degrees. Angles preserve full revolutions. Scale is uniform.
- With focus outside a field, use Space to play or pause, the left and right arrows to step, Home and End to jump, and Insert or Delete to edit keys. Ctrl+C, Ctrl+V, Ctrl+Z and Ctrl+Y copy, paste, undo and redo. Ctrl+S saves the clip in the open project.

## Compatibility

Version 1 tracks reference a model type and zero-based material groups in first appearance order. Check group assignments after changing a mesh. Each clip allows 2,048 keys and an end frame up to 3,600 at 1 to 60 FPS. The project stores up to 128 clips within 8 MiB.

These clips preview rigid motion in the editor. They do not contain bone weights or replace retail animations. The game client does not play them.

Run `python3 -B editor/test_animation.py` with Chromium and ChromeDriver for an isolated two-material animation test.
