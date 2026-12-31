# Model and texture editor

Select an object and choose **Assets > Model viewer**. The list contains the static meshes loaded for the current map. If a marker has no mesh, choose another type from the list. Drag the model to orbit, use the wheel to zoom and press **Fit** to restore the initial distance. Use **Wireframe** to inspect triangle edges.

## Geometry

Choose **Scale**, **Move** or **Rotate**. Enter all three axis values and click **Transform**. Positions use metres, angles use degrees and Z points up. Scaling and rotation use the model bounds centre. **Selected material only** limits changes to faces that use the current tile. **Isolate material** hides other surfaces for inspection.

**Import model** accepts OBJ files and reads positions, texture coordinates and faces. Triangulate concave polygons first. Names such as `tile_23` refer to a tile already used by this model. Unrecognized names use the selected material. **Export OBJ** writes static geometry with UVs. Export the PNG tiles separately. Tile numbers belong to the current world and may differ on another map.

## Texture

Choose **Assets > Texture viewer** or **Enlarge**. Select a tile and enable **UV overlay** to inspect the mapping. Paint or erase by dragging. Shift-click samples a colour. **Import PNG** resizes the image to the 128 by 128 preview tile. **Export PNG** saves that tile with transparency and without the overlay.

## Model imports and PBR

Choose **Import model** to open an uncompressed GLB or glTF 2.0 file with embedded buffers and images. The importer reads the default scene, node transforms, indexed or unindexed triangles, normals and the first UV channel. It also accepts ASCII and binary STL and ASCII PLY with vertex positions followed by faces. These formats use the editor's Z-up axes. Keep models under 32 MiB and 100,000 triangles. Files with external references, sparse accessors or required extensions need to be converted first.

Select **Edit PBR copy** to make a separate material preview from an installed object's current mesh and painted tiles. Set base colour, metallic and roughness per material. **Set** loads a PNG or JPEG up to 4096 by 4096. The colour map uses sRGB. Other maps use linear values. Supply tangent-space normals, roughness in green, metallic in blue and ambient occlusion in the red channel of the separate occlusion slot. The studio preview uses a directional light, ambient shading and a microfacet specular response.

**Export GLB** embeds materials, images and static mesh data for reimport or use in external tools. Export flattens node transforms. Skinning, animation, morph targets, extra UV sets, sampler options and transparency beyond alpha cutout are outside this workflow. To use the export in the native client, import the GLB in Project assets and [bind the model](MODS.md) to a supported type.

## Keeping changes

**Undo** and **Redo** hold up to 16 operations. **Restore** discards pending edits to the current model. **Apply to viewport** changes all visible instances of a type and every model using the edited textures. Reload the world to restore the installed previews.

Export files before closing. These previews use the editor mesh and texture atlas. They do not include original texture resolution, animation, bones, collision volumes or other levels of detail. Applying changes does not alter project files, installed archives or the playable client. OBJ files are for further work in modelling tools and cannot replace a retail 3DI directly.

## Project texture editor

In **Assets** choose **Project assets**. Use **New texture** for a blank image, or import a file and double-click its name. PNG and uncompressed true color TGA support up to 16 megapixels with sides up to 8192 pixels. TGA accepts 24 or 32 bits per pixel. JPEG and blank textures support up to 4096 pixels per side. The project converts JPEG and TGA to PNG.

- Choose a zoom level to inspect pixels. Move over the image for position, color and alpha. Shift-click to pick a color.
- Drag to paint or erase. Opacity applies as the brush moves. Turn on **Wrap at edges** to carry brush marks across a tile boundary. **Offset half** moves seams to the middle. Repeat to restore the alignment on even-sized images.
- Check the luminance histogram after changing exposure or contrast. At 100 percent, exposure, saturation and contrast leave the image unchanged. Zero saturation makes a grayscale image.
- **Height to normal** treats brighter pixels as higher and samples across tile edges. Amount sets strength. The result uses positive Y up. **Extract alpha** converts opacity to grayscale. Both create opaque images.
- Undo with Ctrl+Z and redo with Ctrl+Y. The editor keeps up to 16 changes within a 128 MiB image history budget.
- **Add to project** requires a new PNG name. Save the mission project to keep it on disk. Bind the copy in [Mod manager](MODS.md) or export PNG for a PBR map. Export TGA writes an uncompressed 32-bit copy. Browser image conversion can round partially transparent colors and discard hidden RGB under zero alpha.

This editor works at the dimensions of the imported file. The separate **Texture viewer** edits the installed model's 128 by 128 preview tiles.
