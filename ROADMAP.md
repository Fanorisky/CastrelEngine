# Roadmap

What the next versions of Castrel add, in order. There are no dates, and the order can change. The [release notes](CHANGELOG.md) list what is done.

Two rules hold for every item:

- Existing games look and behave as before. A change that would alter a picture is a setting.
- Effects that cost much on a phone are off until a game turns them on.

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
