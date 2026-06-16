# Release checklist

Go through this list before players see your game. Each point has cost someone a bad review.

## The game

- [ ] Someone who has never seen it understands the first minute without your help.
- [ ] It pauses when the player leaves, and nothing is lost when the system closes it. Save in [`pause`](/guide/game-loop#when-each-method-runs).
- [ ] Every control shown on screen fits the [device in the player's hands](/guide/platforms#ask-where-the-game-runs).
- [ ] Sound can be turned down, with music and effects apart. See [buses](/guide/audio).
- [ ] No important information depends on color or sound alone.
- [ ] It starts without a network connection, and says so when something needs one.

## Speed

- [ ] You played it on the slowest device you want to support, for ten minutes. Phones slow down when they get warm.
- [ ] [`--render-stats`](/guide/performance#measure) shows no surprise in the number of draws.
- [ ] Heavy effects use [`quality.Adaptive`](/guide/performance#sharpness-that-adapts) or can be turned off.
- [ ] Unused files are gone from `assets`. Players download all of them.

## Tests

```sh
rook check .
rook test .
rook run . --headless --frames 2000 --input tests/level1.input
```

- [ ] The rules have [tests](/guide/testing), and a replay finishes at least one level.
- [ ] The tests pass on the target with `rook test --target android` or `--target web`.
- [ ] A save file from the last version still loads.

## Android

- [ ] `id` is your own and final. `versionCode` is higher than in every earlier upload.
- [ ] `icon.png` looks right in a round and in a square shape.
- [ ] Text and buttons stay inside the [safe area](/guide/window#keep-clear-of-the-notch) on a phone with a notch.
- [ ] The [Back button](/guide/device#the-back-button) does what players expect.
- [ ] After switching to another app and back, all pictures are there. See [`gfx.restored()`](/guide/effects#render-to-a-texture).
- [ ] The key and its password are stored in two safe places.
- [ ] `permissions` lists only what the game uses.

## Web

- [ ] It runs in Firefox, Chrome and Safari, and on a phone.
- [ ] It runs with `?compat` at the end of the address, which older browsers need.
- [ ] A hint tells players to click first, because sound starts only then.
- [ ] The page is served over `https://`, and all servers it talks to are too.

## Desktop

- [ ] The bundle starts on a computer that never had Castrel installed.
- [ ] You did not build with `--cpu-native`.
- [ ] It works with a keyboard alone, and with a gamepad if you say so.
- [ ] Fullscreen can be turned on and off.

## Licenses

- [ ] The [notices](https://github.com/Fanorisky/CastrelEngine/blob/main/THIRD_PARTY_NOTICES.md) of Castrel and its libraries come with the game. Web builds have them in `licenses`.
- [ ] You may use every font, sound and picture in the way you do, and the credits name whoever asks for it.
