"""Creates every sound and the music. Needs numpy, scipy and ffmpeg."""
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
from scipy.signal import butter, fftconvolve, sosfilt

RATE = 44100
out = Path(sys.argv[1])
rnd = np.random.default_rng(3)


def band(x, low, high):
    return sosfilt(butter(2, (low, high), 'band', fs=RATE, output='sos'), x)


def seconds(n):
    return np.arange(int(n * RATE)) / RATE


def noise(n):
    return rnd.normal(0, 1, (2, int(n * RATE)))


def hall(x, size=2.6, amount=.35):
    t = seconds(size)
    room = np.stack([band(rnd.normal(0, 1, len(t)) * np.exp(-t * 5 / size), 180, 5200) for _ in range(2)])
    room /= np.sqrt((room ** 2).sum(1, keepdims=True))
    x = np.pad(x, ((0, 0), (0, len(t))))
    wet = np.stack([fftconvolve(x[i], room[i])[:x.shape[1]] for i in range(2)])
    return x * (1 - amount) + wet * amount


def loop(x, fade):
    n = int(fade * RATE)
    ramp = np.sqrt(np.linspace(0, 1, n))
    x = x.copy()
    x[:, :n] = x[:, :n] * ramp + x[:, -n:] * ramp[::-1]
    return x[:, :-n]


def save(name, x, level, quality=3):
    x = x / np.abs(x).max() * level
    path = out / (name + '.wav')
    with wave.open(str(path), 'wb') as f:
        f.setnchannels(2), f.setsampwidth(2), f.setframerate(RATE)
        f.writeframes((x.T * 32767).astype('<i2').tobytes())
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', path, '-c:a', 'libvorbis', '-q:a', str(quality), out / (name + '.ogg')], check=True)
    path.unlink()


# A meadow: soft air, leaves and a few far birds.
t = seconds(24)
air = band(noise(24), 240, 1500) * (.5 + .3 * np.sin(2 * np.pi * t / 7.3)) * .5 + band(noise(24), 2500, 7000) * .1 * (.5 + .5 * np.sin(2 * np.pi * t / 5.1))
for _ in range(15):
    start, pan, base = rnd.uniform(1, 20), rnd.uniform(.15, .85), rnd.uniform(2300, 3900)
    for k in range(rnd.integers(2, 6)):
        s = np.arange(int(.13 * RATE)) / RATE
        f = base * (1 + .16 * np.sin(s * rnd.uniform(18, 46) + k))
        call = np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.sin(np.pi * s / .13) ** 2 * .12
        i = int((start + k * .17) * RATE)
        air[0, i:i + len(s)] += call * (1 - pan)
        air[1, i:i + len(s)] += call * pan
save('meadow', loop(hall(air, 1.6, .3)[:, :len(t)], 3), .5)

t = seconds(14)
rush = band(noise(14), 260, 900) * (.7 + .3 * np.sin(2 * np.pi * t / 3.5)) + band(noise(14), 1200, 3800) * .22
save('wind', loop(rush, 2), .6)

# A small bell with a soft string under it.
t = seconds(2.6)
ring = sum(a * np.sin(2 * np.pi * 587.33 * r * t) * np.exp(-t * d) for r, a, d in ((1, 1, 2.2), (2, .5, 3.4), (3.01, .22, 5), (5.4, .1, 9), (.5, .35, 1.8)))
ring *= np.minimum(t / .004, 1)
save('chime', hall(np.stack((ring, ring)), 2.8, .45), .6)

t = seconds(1.9)
turns = np.maximum(np.sin(2 * np.pi * (3 + 4 * t) * t), 0) ** 6
creak = sum(np.sin(2 * np.pi * f * t + 3 * np.sin(2 * np.pi * 21 * t)) for f in (212, 341, 530)) * turns * np.exp(-t * 1.1)
save('creak', hall(np.stack((creak, creak)) + band(noise(1.9), 300, 1400) * turns * .4, 1.2, .3), .5)

t = seconds(1)
save('rustle', hall(band(noise(1), 900, 6000) * np.exp(-t * 6) * (.4 + .6 * (np.sin(t * 70) > .2)), .8, .2), .6)


# Music: a light waltz of soft strings and a plucked, felted piano.
def note(n):
    return 440 * 2 ** ((n - 69) / 12)


beat = .56
bars = 16
total = seconds(bars * 3 * beat + 4)
mix = np.zeros((2, len(total)))


def put(start, wave_, pan, level):
    i = int(start * RATE)
    n = min(len(wave_), mix.shape[1] - i)
    mix[0, i:i + n] += wave_[:n] * level * np.cos(pan * np.pi / 2)
    mix[1, i:i + n] += wave_[:n] * level * np.sin(pan * np.pi / 2)


def piano(n, long, force):
    s, f = seconds(long), note(n)
    body = sum(np.sin(2 * np.pi * f * k * (1 + .0003 * k * k) * s) * np.exp(-s * (.9 + k * .75)) / k ** (2.1 - force * .5) for k in range(1, 9))
    return body * np.minimum(s / .008, 1) * np.minimum((long - s) / .2, 1)


def strings(n, long):
    s, f = seconds(long), note(n)
    x = sum(np.sin(2 * np.pi * f * k * s * (1 + d) + 2 * np.sin(2 * np.pi * 4.6 * s + d * 900) * .02 * k + d * 4000) / k ** 1.9
            for k in range(1, 7) for d in (-.0022, 0, .0019))
    return x * np.minimum(s / 1.1, 1) * np.minimum(np.maximum(long - s, 0) / 1.2, 1)


chords = [(38, 57, 62, 66), (35, 57, 62, 66), (43, 59, 62, 66), (45, 57, 61, 64), (38, 57, 62, 66), (42, 57, 61, 66), (43, 59, 62, 67), (45, 59, 62, 64),
          (35, 59, 62, 66), (42, 57, 61, 66), (43, 59, 62, 67), (38, 57, 62, 66), (40, 59, 62, 67), (45, 57, 61, 67), (38, 57, 62, 66), (38, 57, 62, 64)]
tune = {0: (0, 78), 1.5: (0, 81), 3: (0, 85), 5: (0, 83), 6: (0, 81), 7.5: (0, 78), 9: (0, 76), 12: (0, 78), 13.5: (0, 81), 15: (0, 88), 17: (0, 86), 18: (0, 83), 21: (0, 81),
        24: (0, 86), 25.5: (0, 85), 27: (0, 81), 29: (0, 78), 30: (0, 79), 32: (0, 83), 33: (0, 81), 36: (0, 79), 37.5: (0, 78), 39: (0, 76), 42: (0, 74)}
for bar, (bass, *upper) in enumerate(chords):
    start = bar * 3 * beat
    put(start, piano(bass, 4, .4), .45, .55)
    for i, n in enumerate(upper):
        put(start, strings(n, 3 * beat + 1.3), .25 + i * .25, .05)
        put(start + beat * (1 + (i % 2)), piano(n, 2.4, .15), .35 + i * .15, .13)
for when, (_, n) in tune.items():
    put(when * beat, piano(n, 4.5, .7), .58, .3)
tail = int(4 * RATE)
wet = hall(mix, 3.6, .42)
body = wet[:, :int(bars * 3 * beat * RATE)].copy()
rest = wet[:, body.shape[1]:]
n = min(rest.shape[1], body.shape[1])
body[:, :n] += rest[:, :n]
save('music', body, .7, 4)
