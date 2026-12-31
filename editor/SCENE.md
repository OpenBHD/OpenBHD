# Scene tools

Open **Scene > Scene tools**. Drag the title bar to move the panel. Use **Top View** before opening it for precise overhead placement. Right drag and middle drag retain their usual camera controls.

## Select and move

Drag a box over the object origins. A box includes objects behind buildings if their layers are enabled. Shift adds to the selection. Ctrl toggles individual objects or a box. Search the tree by model, type, group or SSN. Check individual rows, click a serial number to focus it, or Shift-click a category to add all its matches.

Choose **Move selection** and drag on terrain. For exact offsets, enter east, north and lift in metres and press **Apply**. Turn rotates clockwise around the selection center. Scale changes horizontal spacing while each model keeps its size. **Duplicate** uses the same offsets and assigns fresh serial numbers. With unchanged fields it shifts the copies two metres east.

## Store a compound

Select scenery, people or vehicles. Enter a unique name with letters, digits, hyphens or underscores, then click **Store**. Save the project to keep the collection. Choose **Place** and click the ground. The horizontal center and lowest origin anchor the group. Turn, Scale and Lift apply to each copy.

A project can store 32 compounds. One edit can affect 256 objects. Marker records can move but cannot be duplicated in groups. Copies inherit routes and group assignments. Check scripts, vehicle seating and collision clearance before playtesting.

## Lay out roads or fences

Filter static models, then choose a piece. Set the distance between origins in metres. Use the angle offset if a model faces across the line. Click **Draw** and mark successive bends on the ground. Yellow squares indicate control points and blue marks show actual spacing. **Back** removes the last bend. **Place line** commits all pieces as one undo step.

Spacing continues through bends. The endpoint is excluded so the following line can start there. The editor places individual rigid models at terrain or water height. It does not reshape meshes or clear intervening objects. Use Esc to return to box selection, then Esc again to close the panel.
