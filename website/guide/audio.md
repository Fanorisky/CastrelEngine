# Sound and music

Castrel plays WAV and Ogg Vorbis files and can make simple tones by itself. Up to 32 sounds play at once.

<LiveSample id="sound" />

## Quick sounds

`tone(frequency, seconds)` needs no file. It is handy while a game is young.

<LiveSample id="piano" />

`audio.load` reads a sound file. `play()` returns at once.

```rook
import game
import game.audio as audio

class Coins extends App {
    var chime: audio.Sound = audio.Sound(0)

    override fn init() { this.chime = audio.load("chime.wav") }

    override fn update(dt: Float) {
        if pressed("space") {
            let voice = this.chime.playAt(0.6)
            voice.setPitch(0.9 + random() * 0.2)
        }
    }

    override fn draw() { clear(0x171633) }
}

fn main() { run(Coins(), 320, 180, "Coins", 3) }
```

A small random change of pitch keeps repeated sounds from getting tiring.

## Voices

Each `play` call returns a `Voice`, which controls that one playing sound.

| Method | Effect |
| --- | --- |
| `setVolume(v)` | 0 is silent, 1 is full |
| `setPitch(v)` | 0.125 to 8. Higher is faster and higher |
| `setPan(v)` | -1 is left, 0 center, 1 right |
| `setLoop(on)` | Repeat until stopped |
| `pause()`, `resume()`, `stop()` | Control playback |
| `seek(seconds)`, `position()` | Jump, or read the time |
| `fade(volume, seconds)` | Change the volume over time |
| `fadeOut(seconds)` | Fade to silence and stop |
| `active()` | True while it plays or is paused |

Calls on a voice that has ended do nothing, so you need no check.

All sound stops while another window has the focus and goes on from the same place, unless the game turns off [`pauseOnBlur`](/guide/game-loop#configure-the-window-and-loop).

To place a sound in a 2D world, set the pan from the distance to the camera, for example `clamp((x - view.center.x) / 160, -1, 1)`.

## Music

`audio.stream` opens a long file. On desktop and Android it is read bit by bit while it plays. Browsers load it completely, so keep music files small there.

```rook
import game
import game.audio as audio

class Radio extends App {
    var songs: [audio.Music] = []
    var playing: audio.Voice = audio.Voice(0)

    override fn init() {
        this.songs = [audio.stream("theme.wav"), audio.stream("chime.wav")]
        this.playing = this.songs[0].playAt(0.5)
    }

    override fn update(dt: Float) {
        if pressed("n") {
            this.playing = this.songs[1].crossfade(this.playing, 2, 0.5)
        }
    }

    override fn draw() { clear(0x171633) }
}

fn main() { run(Radio(), 320, 180, "Radio", 3) }
```

Music loops by itself. `crossfade(previous, seconds, volume)` fades the old song out while the new one fades in.

## Volume settings

Every sound belongs to a bus. Sounds use `SFX`, music uses `MUSIC`, and `UI` is free for menu sounds. `MASTER` controls all of them.

```rook
import game
import game.audio as audio

class Mixer extends App {
    var music: audio.AudioBus = audio.AudioBus(audio.MUSIC)
    var effects: audio.AudioBus = audio.AudioBus(audio.SFX)
    var click: audio.Sound = audio.Sound(0)

    override fn init() {
        this.click = audio.load("chime.wav")
        this.music.setVolume(0.7)
        this.effects.setVolume(0.9)
    }

    override fn update(dt: Float) {
        if pressed("m") { this.music.pause() }
        if pressed("u") { this.click.playOn(audio.UI, 0.5, false) }
    }

    override fn draw() { clear(0x171633) }
}

fn main() { run(Mixer(), 320, 180, "Mixer", 3) }
```

Create one `AudioBus` per bus and keep it, for example next to the [settings](/guide/save-data#settings-and-records). Each object remembers its own volume.

## Good to know

- When all 32 voices are busy, a new sound replaces the oldest short effect. Music goes last.
- Files must be mono or stereo. For the widest support, use Ogg Vorbis or 16-bit WAV.
- Browsers stay silent until the first click or key press.
- Without a sound device the game keeps running in silence. Headless runs are silent too, but voices advance, so [tests](/guide/testing) can check them.
