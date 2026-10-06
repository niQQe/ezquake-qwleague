#!/usr/bin/env python3
"""The UI's sounds, synthesized: our own, after the character of Overwatch's
menu (measured from a recording, not copied). Writes 16-bit mono WAVs to
<gamedir>/sound/qwl/ — the client plays them as qwl/<name>.wav (QWL_SND_*).

  python3 tools/qwl_sounds.py <gamedir> [<gamedir> ...]

What was measured (60 fps video, its audio high-passed above 300 Hz to drop
the menu's music):
  - a page change is a cut, and with it a crisp double tick: two broadband
    transients about 95 ms apart (the second as the content lands), each
    with a soft echo some 30 ms behind it, energy centred around 5-9 kHz
  - a click that confirms is a transient and a short metallic shimmer, its
    partials around 9-12 kHz, gone in about 100 ms

  tick     a click: one bright transient and its echo
  page     a page arriving: a darker tick, then a brighter one 95 ms later
           as its content lands, an airy tail behind
  confirm  play, buy, join, watch: a tick, a low thock for weight, and a
           shimmer of inharmonic partials gliding down a little
  back     cancel, a way back: the tick, lower and duller, twice
  notify   a notification arriving: a soft two-note chime over a tick
"""

import os
import sys
import wave

import numpy as np

SR = 44100

def t_(dur):
    return np.arange(int(dur * SR)) / SR

def band(x, lo, hi):
    """x with only lo..hi Hz left (a brick wall in the frequency domain,
    softened at its edges so it doesn't ring)."""
    n = len(x)
    f = np.fft.rfftfreq(n, 1 / SR)
    g = np.clip((f - lo * 0.8) / (lo * 0.4), 0, 1) * np.clip((hi * 1.2 - f) / (hi * 0.4), 0, 1)
    return np.fft.irfft(np.fft.rfft(x) * g, n)

def transient(lo, hi, tau, seed, dur=0.05):
    """A click: noise in lo..hi Hz, its edge instant, gone in a few tau."""
    rng = np.random.default_rng(seed)
    t = t_(dur)
    x = band(rng.standard_normal(len(t)), lo, hi) * np.exp(-t / tau)
    return x / (np.abs(x).max() + 1e-9)

def tone(freq, tau, dur, glide=0.0):
    """A sine at freq Hz decaying with tau, its pitch gliding by `glide`
    (a fraction) over its length."""
    t = t_(dur)
    f = freq * (1 + glide * t / dur)
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / tau)

def at(out, x, sec, gain):
    i = int(sec * SR)
    out[i:i + len(x)] += gain * x[:max(0, len(out) - i)]

def tick(lo=1500, hi=12000, seed=1):
    """One click, its echo 28 ms behind it (12 dB down)."""
    out = np.zeros(int(0.09 * SR))
    body = transient(lo, hi, 0.0018, seed)
    at(out, body, 0.0, 1.0)
    at(out, transient(lo * 1.2, hi, 0.0015, seed + 1), 0.028, 0.25)
    return out

def snd_tick():
    return tick()

def snd_page():
    out = np.zeros(int(0.32 * SR))
    at(out, tick(900, 7000, 3), 0.0, 0.75)          # the cut, darker
    at(out, tick(2500, 15000, 5), 0.095, 1.0)       # the content landing, brighter
    rng = np.random.default_rng(7)
    air = band(rng.standard_normal(int(0.2 * SR)), 6000, 14000) * np.exp(-t_(0.2) / 0.05)
    at(out, air / np.abs(air).max(), 0.1, 0.06)
    return out

def snd_confirm():
    out = np.zeros(int(0.26 * SR))
    at(out, tick(1800, 13000, 11), 0.0, 0.9)
    at(out, tone(210, 0.022, 0.08, -0.25), 0.0, 0.35)   # the thock
    for f, g in ((8400, 0.22), (9900, 0.17), (11600, 0.13), (13200, 0.09)):
        at(out, tone(f, 0.045, 0.22, -0.03), 0.004, g)
    return out

def snd_back():
    out = np.zeros(int(0.14 * SR))
    at(out, tick(700, 4500, 21), 0.0, 0.8)
    at(out, tick(600, 3800, 23), 0.06, 0.45)
    return out

def snd_notify():
    out = np.zeros(int(0.55 * SR))
    at(out, tick(2000, 12000, 31), 0.0, 0.5)
    for i, f in enumerate((1318.5, 1760.0)):        # E6, then A6
        note = tone(f, 0.16, 0.45) + 0.3 * tone(f * 2, 0.08, 0.45) + 0.12 * tone(f * 3, 0.05, 0.45)
        at(out, note, 0.012 + i * 0.09, 0.32)
    return out

SOUNDS = {'tick': (snd_tick, -7.0), 'page': (snd_page, -6.0), 'confirm': (snd_confirm, -6.0),
          'back': (snd_back, -9.0), 'notify': (snd_notify, -8.0)}   # name: (builder, peak in dBFS)

def write(path, x, peak_db):
    x = x / (np.abs(x).max() + 1e-9) * 10 ** (peak_db / 20)
    fade = min(len(x), int(0.004 * SR))
    x[-fade:] *= np.linspace(1, 0, fade)            # no click at its end
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(pcm.tobytes())

def main():
    if len(sys.argv) < 2:
        print(__doc__.split('\n\n')[1]); return 1
    for game in sys.argv[1:]:
        d = os.path.join(game, 'sound', 'qwl')
        os.makedirs(d, exist_ok=True)
        for name, (build, peak) in SOUNDS.items():
            write(os.path.join(d, name + '.wav'), build(), peak)
        print('wrote %d sounds into %s' % (len(SOUNDS), d))
    return 0

if __name__ == '__main__':
    sys.exit(main())
