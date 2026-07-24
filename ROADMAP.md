# Roadmap

What the next versions of Castrel add, in order. There are no dates, and the order can change. The [release notes](CHANGELOG.md) list what is done.

Two rules hold for every item:

- Existing games look and behave as before. A change that would alter a picture is a setting.
- Effects that cost much on a phone are off until a game turns them on.

## 2.3: Sharp 2D

- A canvas mode that draws shapes, text and 3D at the resolution of the screen, while the game keeps its own coordinates
- Smooth edges as a setting for the whole canvas
- Curves, ellipses, arcs and pies, outlines, and fills with gradients or images
- Layers and sorting by height for `Node2D`, with opacity, tint and blending that children inherit
- Rotation, viewports and several cameras for `Camera2D`
- More blend modes, such as screen, erase, lighten and darken
- Letter spacing, line spacing, shadows and a typing effect for text
- Cursors made from images

Done when `circle()` on a 320×180 canvas is smooth on a 1080p screen without changes to the coordinates of the game, and a pixel art game that keeps the current mode is identical in every pixel.

## 2.4: 3D foundations

- High dynamic range with tone mapping, so that bright light keeps its color and bloom has more to work with
- Mipmaps and anisotropic filtering for textures
- Culling, depth, stencil and draw order as settings of a material
- Rays, shapes for hit tests, and 3D objects that react to the pointer
- Meshes made and changed by the game
- Lines and simple shapes inside a scene
- An orbit camera with smooth zoom, panning and limits

Done when a game can pick an object of a scene with the pointer, and a tiled floor does not flicker in the distance.

## 2.5: Light

- Reflections and ambient light from a panorama with high dynamic range
- Shadows of lamps and spotlights
- Shadows of the sun in several steps, for large levels
- Ambient occlusion and reflections in screen space
- Outlines around 3D objects

Done when a lamp no longer shines through a wall, and polished metal shows its surroundings.

## 2.6: Effects, text and sound

- Ready filters for sprites and groups that can be combined: blur, glow, shadow, outline, displacement and color changes
- Masks of any shape
- 2D particles with gradients, animation frames, rotation, more ways to emit, and files to keep them in
- 3D particles moved by the graphics card, and trails
- Text with several colors, fonts, images and links in one paragraph
- Fonts that stay sharp at every size, and bitmap fonts
- Sounds with a place in the world, low-pass filters and reverb
- A limit of voices for each group of sounds, and buses that lower others

Done when a glowing sprite needs no shader of its own, and a sound gets quieter as its source moves away.

## 2.7: Interface and interaction

- 2D objects of any shape that react to hovering, clicks and dragging
- Layouts with smallest and largest sizes, wrapping, and alignment for each child
- Text fields with several lines and undo
- Interfaces described in a file with styles that reload while the game runs, as a package
- Files dropped on the window

Done when a settings screen fits a phone and a wide monitor without sizes computed by the game.

## 2.8: Characters and large worlds

- Shape keys, for example for faces
- Blending between several animations, events inside animations, bones that swing, and animations shared between models
- Characters animated by the graphics card
- More lights, and lights with an area
- Decals
- Large levels that join meshes and load in pieces, with culling on the graphics card

Done when fifty animated characters no longer take processor time for their vertices.

## 2.9: Assets

- Conversion of assets while a game is built, with compressed textures
- Textures that load in steps

Done when the textures of a phone game take a quarter of the memory or less.

## At any time

- A package with smooth noise, triangulation, Voronoi cells, convex hulls and operations on polygons

## Waiting for a game that needs it

- Video

## Not planned

- **Other graphics interfaces.** OpenGL and WebGL2 reach every supported platform.
- **iOS and consoles.** There are no devices to test on.
- **More model formats.** glTF is the format for models.
- **A visual editor.** Castrel stays code first, and levels can come from [LDtk and Tiled](https://fanorisky.github.io/CastrelEngine/guide/level-editors).
