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


# The sea: slow swells of low noise, with hiss when a wave breaks.
t = seconds(26)
sea = np.zeros((2, len(t)))
for period, phase, pan in ((8.7, 0, .3), (6.1, 2, .7), (11.3, 4, .5)):
    swell = (.5 + .5 * np.sin(2 * np.pi * t / period + phase)) ** 3
    low, hiss = band(noise(26), 60, 420), band(noise(26), 900, 5200)
    late = np.roll(swell, int(.7 * RATE)) ** 1.6
    part = low * (.35 + swell) + hiss * late * .34
    sea += part * np.array([[1 - pan], [pan]])
save('sea', loop(sea, 3), .6)

t = seconds(22)
wind = np.zeros((2, len(t)))
for center, rate, phase in ((330, .13, 0), (520, .21, 1), (810, .17, 3)):
    gust = (.5 + .5 * np.sin(2 * np.pi * rate * t + phase) * np.sin(2 * np.pi * .06 * t + phase)) ** 2
    wind += band(noise(22), center * .8, center * 1.25) * gust
rain = band(noise(22), 2600, 9500) * .22
save('storm', loop(wind + rain, 3), .5)

for k in range(2):
    t = seconds(6)
    crack = band(noise(6), 300, 4200) * np.exp(-t * 9) * (1 - k * .6)
    roll = band(noise(6), 28, 170) * np.exp(-t * .85) * (.55 + .45 * np.sin(t * (9 + k * 3) + np.sin(t * 5) * 2)) * np.minimum(t * (12 - k * 9), 1)
    save(f'thunder{k + 1}', hall(crack * .5 + roll * 3, 3), .9)

# A ship's horn: two low reeds.
t = seconds(3.2)
shape = np.minimum(t / .18, 1) * np.minimum(np.maximum(2.3 - t, 0) / .35, 1)
horn = sum(np.sin(2 * np.pi * f * n * t + .6 * np.sin(2 * np.pi * 5 * t) * .06) / n ** 1.25 for f in (116.5, 138.6) for n in range(1, 13))
horn = band(horn + .03 * noise(3.2)[0], 90, 1500) * shape
save('horn', hall(np.stack((horn, horn)), 3.4, .55), .7)

# The harbor bell.
t = seconds(3.6)
bell = np.zeros(len(t))
for start, force in ((0, 1), (.62, .75)):
    s = np.maximum(t - start, 0)
    bell += (t >= start) * force * sum(a * np.sin(2 * np.pi * 523 * r * s) * np.exp(-s * d) for r, a, d in
                                       ((.5, .5, .8), (1, 1, 1.2), (1.19, .6, 1.6), (1.5, .35, 2), (2, .6, 2.4), (2.74, .3, 3.4), (4.1, .16, 6)))
save('bell', hall(np.stack((bell, bell)), 2.8, .4), .6)

# Wood on rock.
t = seconds(3)
crash = np.zeros(len(t))
for start in np.sort(rnd.uniform(0, 1.1, 26)):
    s = np.maximum(t - start, 0)
    f = rnd.uniform(90, 620)
    crash += (t >= start) * np.exp(-start * 1.6) * np.sin(2 * np.pi * f * s) * np.exp(-s * rnd.uniform(18, 60))
splash = band(noise(3), 400, 5200) * np.exp(-((t - .5) / .5) ** 2) * .5
save('wreck', hall(np.stack((crash, crash)) * 2 + splash, 2, .3), .85)

t = seconds(.5)
click = np.sin(2 * np.pi * 210 * t) * np.exp(-t * 60) + band(noise(.5)[0], 1200, 5000) * np.exp(-t * 90) * .5
save('lamp', hall(np.stack((click, click)), 1.2, .3), .5)


# Music: a slow minor waltz of soft strings and a plucked, felted piano.
def note(n):
    return 440 * 2 ** ((n - 69) / 12)


beat = .72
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


chords = [(38, 57, 62, 65), (38, 57, 62, 65), (34, 58, 62, 65), (34, 58, 62, 67), (36, 55, 60, 64), (36, 55, 60, 65), (33, 57, 61, 64), (33, 55, 61, 64),
          (38, 57, 62, 65), (41, 57, 60, 65), (34, 58, 62, 65), (31, 55, 58, 62), (36, 55, 60, 64), (33, 57, 61, 64), (38, 57, 62, 65), (38, 57, 62, 64)]
tune = {0: (0, 74), 1.5: (0, 77), 3: (0, 76), 5: (0, 74), 6: (0, 70), 9: (0, 69), 12: (0, 72), 13.5: (0, 76), 15: (0, 74), 18: (0, 73), 21: (0, 69),
        24: (0, 74), 25.5: (0, 77), 27: (0, 81), 29: (0, 79), 30: (0, 77), 33: (0, 74), 36: (0, 72), 37.5: (0, 76), 39: (0, 73), 42: (0, 74)}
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
