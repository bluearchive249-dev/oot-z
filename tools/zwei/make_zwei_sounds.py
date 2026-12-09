# Copyright (c) 2026 Grimsfrost. All rights reserved. No copying, editing or additions, by people or AI tools, without the author's written consent. See AI-POLICY.md.
# oot-z: Zwei's sound effects, synthesized (no samples from anywhere): 32 kHz stereo 16-bit WAVs for zwei_sounds/.
# Variants are name_1, name_2...: the game picks one at random each time.
#   gunshot    meaty: a hard crack, a chest-deep thump, a roar of gas, a room tail; saturated
#   casing     a brass casing tinkling on the ground, bouncing
#   reload     the magazine out, a fresh one slammed in, the slide racked
#   step       boots on dirt: a heel thud, gravel crunching under it
#   punch      a fist into a body: a wet slap and a thump
#   heavy      a big blow (the kicks, the knee): deeper, with a crunch of bone
#   gore       wet and squelching, for the blood
#   whoosh     a fast swing through the air
#   slam       the execution's landing: a huge low boom and rubble
# python3 tools/zwei/make_zwei_sounds.py <out dir>
import os, sys, wave
import numpy as np

SR = 32000
rng = np.random.default_rng(64)


def t(sec):
    return np.arange(int(sec * SR)) / SR


def env(x, attack, decay):
    n = len(x)
    tt = np.arange(n) / SR
    a = np.clip(tt / max(attack, 1e-4), 0, 1)
    return x * a * np.exp(-tt / decay)


def lowpass(x, fc):
    # one-pole, twice
    a = np.exp(-2 * np.pi * fc / SR)
    for _ in range(2):
        y = np.zeros_like(x)
        acc = 0.0
        for i in range(len(x)):
            acc = (1 - a) * x[i] + a * acc
            y[i] = acc
        x = y
    return x


def highpass(x, fc):
    return x - lowpass(x, fc)


def bandpass(x, lo, hi):
    return lowpass(highpass(x, lo), hi)


def noise(sec):
    return rng.standard_normal(int(sec * SR))


def sweep(f0, f1, sec, k=8.0):
    tt = t(sec)
    f = f1 + (f0 - f1) * np.exp(-tt * k)
    return np.sin(2 * np.pi * np.cumsum(f) / SR)


def pad(x, n):
    return np.pad(x, (0, max(0, n - len(x))))


def mix(*parts):
    n = max(len(p) for p in parts)
    return sum(pad(p, n) for p in parts)


def room(x, wet=0.25, length=0.35):
    # a few early echoes and a dark tail
    out = pad(x, len(x) + int(length * SR))
    for d, g in ((0.023, 0.5), (0.041, 0.35), (0.067, 0.25), (0.097, 0.18)):
        k = int(d * SR)
        out[k:k + len(x)] += x * g * wet * 2
    tail = lowpass(env(noise(length), 0.005, length / 3.5), 1800) * np.max(np.abs(x)) * wet * 0.6
    out[:len(tail)] += tail
    return out


def finish(x, gain_db=-1.0, drive=1.0, width=0.0):
    if drive > 1.0:
        x = np.tanh(x * drive) / np.tanh(drive)
    x = x / (np.max(np.abs(x)) + 1e-9) * 10 ** (gain_db / 20)
    # stereo: a touch of width from a few-sample offset
    d = int(width * SR)
    l = x
    r = np.concatenate([np.zeros(d), x])[:len(x)] if d > 0 else x
    fade = np.ones(len(x))
    m = min(len(x), 160)
    fade[-m:] = np.linspace(1, 0, m)
    return np.stack([l * fade, r * fade], 1)


def save(path, st):
    data = (np.clip(st, -1, 1) * 32767).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(data.tobytes())


def gunshot(v):
    crack = env(highpass(noise(0.012), 2500), 0.0002, 0.004) * 1.4
    thump = env(sweep(150 + v * 15, 42, 0.35, 14), 0.001, 0.09) * 1.5
    gas = env(lowpass(noise(0.45), 3200 - v * 300), 0.001, 0.05 + 0.01 * v) * 1.1
    body = env(bandpass(noise(0.2), 600, 2200), 0.0005, 0.025)
    x = mix(crack, thump, gas, body)
    return finish(room(x, wet=0.35, length=0.6), -0.5, drive=2.6, width=0.0006)


def casing(v):
    out = np.zeros(int(0.8 * SR))
    start = 0.0
    amp = 1.0
    freqs = np.array([3120, 4730, 6890, 8460]) * (1 + 0.04 * v)
    for bounce in range(4):
        tt = t(0.25)
        ring = sum(np.sin(2 * np.pi * f * tt + rng.uniform(0, 6)) * np.exp(-tt * (18 + 9 * i)) / (i + 1)
                   for i, f in enumerate(freqs))
        ring = ring * amp
        k = int(start * SR)
        seg = ring[:len(out) - k]
        out[k:k + len(seg)] += seg
        start += 0.09 * (0.75 ** bounce) + 0.01 * v
        amp *= 0.55
    return finish(out, -9.0, width=0.0003)


def click(sec=0.05, hp=2000, decay=0.006, tone=0.0):
    x = env(highpass(noise(sec), hp), 0.0002, decay)
    if tone:
        tt = t(sec)
        x = x + np.sin(2 * np.pi * tone * tt) * np.exp(-tt / (decay * 2)) * 0.6
    return x


def reload():
    out = np.zeros(int(1.05 * SR))

    def at(sec, x, g=1.0):
        k = int(sec * SR)
        seg = x[:len(out) - k]
        out[k:k + len(seg)] += seg * g

    at(0.00, click(0.06, 1800, 0.008, 1400), 0.9)                                 # release catch
    at(0.03, env(bandpass(noise(0.18), 900, 3500), 0.01, 0.05), 0.4)             # mag sliding out
    at(0.38, env(bandpass(noise(0.12), 700, 3000), 0.01, 0.04), 0.4)             # new mag sliding in
    at(0.47, mix(click(0.08, 900, 0.012, 900), env(sweep(180, 70, 0.1, 30), 0.001, 0.03) * 0.8), 1.2)  # slammed in
    at(0.72, env(bandpass(noise(0.1), 1200, 5000), 0.005, 0.03), 0.5)            # slide back
    at(0.80, mix(click(0.08, 1500, 0.01, 2100), env(sweep(220, 90, 0.1, 30), 0.001, 0.02) * 0.6), 1.3)  # slide home
    return finish(room(out, 0.12, 0.25), -3.0, drive=1.5, width=0.0003)


def step(v, hard=False):
    thud = env(sweep(110 + 10 * v, 55, 0.12, 30), 0.002, 0.03) * (1.2 if hard else 0.9)
    grains = np.zeros(int(0.16 * SR))
    for _ in range(28 if hard else 18):
        k = int(rng.uniform(0, 0.09) * SR)
        g = click(0.012, 1500 + rng.uniform(0, 2500), rng.uniform(0.0008, 0.0025))
        seg = g[:len(grains) - k]
        grains[k:k + len(seg)] += seg * rng.uniform(0.2, 0.7) * np.exp(-k / SR / 0.05)
    scuff = env(bandpass(noise(0.12), 400, 2500), 0.004, 0.03) * 0.5
    return finish(mix(thud, grains, scuff), -6.0 if not hard else -4.5, drive=1.3, width=0.0002)


def punch(v, heavy=False):
    slap = env(bandpass(noise(0.08), 800, 5000), 0.0004, 0.012 if not heavy else 0.02) * 1.2
    thump = env(sweep(160 + 20 * v, 50, 0.25, 18), 0.001, 0.06 if not heavy else 0.11) * (1.3 if heavy else 1.0)
    wet = env(lowpass(noise(0.15), 900) * (1 + 0.6 * np.sin(2 * np.pi * 37 * t(0.15))), 0.002, 0.04) * 0.6
    parts = [slap, thump, wet]
    if heavy:
        crunch = np.zeros(int(0.12 * SR))
        for _ in range(14):
            k = int(rng.uniform(0, 0.05) * SR)
            g = click(0.01, 2500, rng.uniform(0.0006, 0.0015))
            seg = g[:len(crunch) - k]
            crunch[k:k + len(seg)] += seg * rng.uniform(0.4, 0.9)
        parts.append(crunch)
    return finish(room(mix(*parts), 0.18, 0.25), -1.0, drive=2.0 if heavy else 1.6, width=0.0004)


def gore(v):
    out = np.zeros(int(0.5 * SR))
    for _ in range(9 + 3 * v):
        k = int(rng.uniform(0, 0.25) * SR)
        f = rng.uniform(180, 520)
        tt = t(0.07)
        pop = np.sin(2 * np.pi * (f + 900 * tt) * tt) * np.exp(-tt / rng.uniform(0.01, 0.025))
        seg = pop[:len(out) - k]
        out[k:k + len(seg)] += seg * rng.uniform(0.3, 1.0)
    squelch = env(lowpass(noise(0.45), 700) * (1 + np.sin(2 * np.pi * 9 * t(0.45))), 0.01, 0.12)
    return finish(mix(out, squelch * 0.9), -3.0, drive=1.4, width=0.0005)


def whoosh(v):
    n = noise(0.3)
    tt = t(0.3)
    am = np.exp(-((tt - 0.11) / 0.06) ** 2)
    x = bandpass(n, 500 + 200 * v, 2600) * am
    return finish(x, -8.0, width=0.0008)


def slam():
    boom = env(sweep(90, 28, 1.2, 4), 0.002, 0.35) * 1.6
    crack = env(highpass(noise(0.03), 1500), 0.0002, 0.008)
    rubble = env(lowpass(noise(1.2), 1800), 0.01, 0.3) * 0.7
    x = mix(boom, crack, rubble)
    return finish(room(x, 0.4, 0.9), -0.5, drive=2.4, width=0.0008)


def main(out):
    os.makedirs(out, exist_ok=True)
    for v in range(4):
        save(os.path.join(out, "gunshot_%d.wav" % (v + 1)), gunshot(v))
    for v in range(3):
        save(os.path.join(out, "casing_%d.wav" % (v + 1)), casing(v))
    save(os.path.join(out, "reload.wav"), reload())
    for v in range(6):
        save(os.path.join(out, "step_%d.wav" % (v + 1)), step(v))
        save(os.path.join(out, "run_%d.wav" % (v + 1)), step(v, hard=True))
    for v in range(4):
        save(os.path.join(out, "punch_%d.wav" % (v + 1)), punch(v))
        save(os.path.join(out, "heavy_%d.wav" % (v + 1)), punch(v, heavy=True))
    for v in range(3):
        save(os.path.join(out, "gore_%d.wav" % (v + 1)), gore(v))
        save(os.path.join(out, "whoosh_%d.wav" % (v + 1)), whoosh(v))
    save(os.path.join(out, "slam.wav"), slam())


if __name__ == "__main__":
    main(sys.argv[1])
