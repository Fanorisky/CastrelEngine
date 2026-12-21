# Cloudstep Observatory

Cloudstep Observatory demonstrates Castrel's 3D world, scene graph, static glTF import, PBR materials, lighting, environment maps, particle billboards, and optional post-processing. The generated Cloudstep model contains 153 nodes and reuses four indexed meshes. Base color, surface, normal, emissive, and occlusion texture data is embedded in the GLB.

## Run

From the Castrel Engine checkout, use the compiler built with Castrel's platform modules.

```sh
rook run examples/gltf-gallery
```

The project uses the software 3D preview by default in headless mode. OpenGL enables shadows and the post-processing toggle. The software renderer displays scene geometry, base textures, lighting, fog, and particles. GPU shadows and post-processing need OpenGL.

## Controls

- Use the arrow keys or the first gamepad's D-pad to orbit. A left-stick horizontal axis also orbits.
- Drag with the primary mouse button to look around.
- Use the mouse wheel, Equals, or Minus to adjust zoom.
- Press Space or gamepad A to pause or resume automatic orbit.
- Press F to toggle OpenGL post-processing.
- Press I to toggle the renderer statistics overlay.
- Press Escape or gamepad B to quit.

## Replay

From the repository root, render a checked-in input trace to a PNG.

```sh
rook run examples/gltf-gallery --headless --renderer gl --frames 42 \\
  --input examples/gltf-gallery/orbit.input --screenshot build/cloudstep.png
```

The `gltf_gallery` CTest target compares Rook source, CastleVM bytecode, optimized native, and checked native output on the software and OpenGL renderers. Static glTF nodes are used for this scene.

## Regenerate assets

The generator requires Python 3 and Pillow. It creates the GLB and the panorama.

```sh
python3 examples/gltf-gallery/build_asset.py
```

The bundled DejaVu Sans font is unmodified. Keep `assets/DejaVu-LICENSE.txt` alongside it when redistributing this example.
