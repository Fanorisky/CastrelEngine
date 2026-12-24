# Showcase

Explore the games and demos included in the Castrel repository. Run these commands from the repository root with the Castrel SDK on your PATH.

## Moonkeep

![Moonkeep platform game](/generated/gameplay.png)

A 2D platformer that shows how to structure a complete game: a scene stack, shared assets, one action map for keyboard, gamepad and touch, looping music, saved records and recorded input replays.

```sh
rook run examples/moonkeep
```

## Castrel Workshop

![Castrel Workshop interface](/generated/workshop.png)

A UI and particle editor with keyboard and gamepad navigation.

```sh
rook run examples/workshop
```

## Cloudstep Observatory

![Cloudstep Observatory 3D scene](/generated/cloudstep.png)

A static glTF scene with PBR materials, lighting and OpenGL post-processing.

```sh
rook run examples/gltf-gallery --renderer gl
```

## Neon Relay

A rhythm game using typed events, scheduled tasks and audio. Follow the [walkthrough](/reference/relay).

```sh
rook run examples/relay
```
