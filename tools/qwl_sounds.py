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

  hover    the pointer coming onto something to press: the click's tick,
           gentler and a little quieter
  whoosh   a page arriving: not synthesized — a soft cinematic whoosh
           (ElevenLabs, tools/sounds/whoosh-source.wav), its silent start and
           slow swell cut so its peak lands with the page's content, its tail
           ended, full and heavy (its low end lifted, a thump under its peak,
           gently saturated), a beat behind the click
  ambience the screen's background: not synthesized — a soft ambient rumble
           (tools/sounds/ambience-source.wav) made a seamless loop (its end
           crossfaded into its start) and brought well down; written with
           the cue point and its "mark" length the engine loops on
  tick     a click, a page change too: a gentle, high transient and its echo
  confirm  play, buy, join, watch: a tick, a low thock for weight, and a
           shimmer of inharmonic partials gliding down a little
  back     cancel, a way back: the tick, lower and duller, twice
  notify   a notification arriving: a soft two-note chime over a tick
"""

import os
import struct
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
    """A click: gentle and high — its low end cut (from 3 kHz), its edge a
    little rounder than a bare transient, its echo soft."""
    out = np.zeros(int(0.09 * SR))
    at(out, transient(3000, 14000, 0.0022, 1), 0.0, 1.0)
    at(out, transient(3600, 14000, 0.0018, 2), 0.026, 0.2)
    return out

def snd_hover():
    """The click's tick, gentler: its top trimmed (to 7 kHz), its edge a
    little rounder, its echo softer."""
    out = np.zeros(int(0.09 * SR))
    at(out, transient(1200, 7000, 0.0024, 51), 0.0, 1.0)
    at(out, transient(1400, 7000, 0.0020, 52), 0.028, 0.18)
    return out

def shelf(x, below, db):
    """x with everything under `below` Hz lifted by `db` (eased across an
    octave, not a step)."""
    f = np.fft.rfftfreq(len(x), 1 / SR)
    g = 1 + (10 ** (db / 20) - 1) * np.clip((2 * below - f) / below, 0, 1)
    return np.fft.irfft(np.fft.rfft(x) * g, len(x))

def snd_whoosh():
    """The source, from 0.5 s (its swell already rising; eased in over 15 ms
    so the cut doesn't click) to 1.45 s (where it's all but gone; eased out
    over the last 80 ms); full and heavy: its low end lifted (+9 dB under
    300 Hz), a low thump where it peaks (the page landing), the whole driven
    gently into saturation (harmonics: what reads as body on small
    speakers); 70 ms of quiet ahead of it so it follows the click rather
    than sitting on it."""
    x = source('whoosh-source.wav')[int(0.5 * SR):int(1.45 * SR)].copy()
    x[:int(0.015 * SR)] *= np.linspace(0, 1, int(0.015 * SR))
    x[-int(0.08 * SR):] *= np.linspace(1, 0, int(0.08 * SR))
    x = shelf(x, 300, 9.0)
    thump = tone(75, 0.11, 0.45, -0.2) * np.minimum(1, t_(0.45) / 0.012)   # eased in: a swell, not a hit
    at(x, thump, 0.21, 0.55 * np.abs(x).max())
    x = np.tanh(1.8 * x / np.abs(x).max())
    return np.concatenate([np.zeros(int(0.07 * SR)), x])

def source(name):
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sounds', name)
    with wave.open(src) as w:
        assert w.getframerate() == SR and w.getnchannels() == 1 and w.getsampwidth() == 2
        return np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').astype(np.float64) / 32768

def snd_ambience():
    """The source as a loop: its last 3 s crossfaded (equal power) into its
    first 3, the loop starting after them — so its end runs on into its
    start without a seam."""
    x = source('ambience-source.wav')
    f = int(3.0 * SR)
    a = np.linspace(0, np.pi / 2, f)
    loop = x[f:].copy()
    loop[-f:] = x[-f:] * np.cos(a) + x[:f] * np.sin(a)
    return loop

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

SOUNDS = {'hover': (snd_hover, -28.0), 'tick': (snd_tick, -17.0), 'confirm': (snd_confirm, -12.0),
          'back': (snd_back, -16.0), 'notify': (snd_notify, -14.0), 'whoosh': (snd_whoosh, -13.0)}   # name: (builder, peak in dBFS)
LOOPS = {'ambience': (snd_ambience, -28.0)}   # name: (builder, average (rms) in dBFS)

def write(path, x, peak_db):
    x = x / (np.abs(x).max() + 1e-9) * 10 ** (peak_db / 20)
    fade = min(len(x), int(0.004 * SR))
    x[-fade:] *= np.linspace(1, 0, fade)            # no click at its end
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(pcm.tobytes())

def write_loop(path, x, rms_db):
    """x at an average of rms_db, as a WAV the engine loops: a cue point at
    its start and, in an adtl list, its "mark" — the loop's length. (The
    engine matches the mark to the cue's play position, so both are 0.)"""
    x = x * 10 ** (rms_db / 20) / np.sqrt(np.mean(x ** 2))
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()
    n = len(x)
    fmt = struct.pack('<HHIIHH', 1, 1, SR, SR * 2, 2, 16)
    cue = struct.pack('<I', 1) + struct.pack('<II4sIII', 0, 0, b'data', 0, 0, 0)
    ltxt = struct.pack('<4sIII4sHHHH', b'ltxt', 20, 0, n, b'mark', 0, 0, 0, 0)
    adtl = b'adtl' + ltxt
    body = (b'WAVE' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(pcm)) + pcm
            + b'cue ' + struct.pack('<I', len(cue)) + cue + b'LIST' + struct.pack('<I', len(adtl)) + adtl)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', len(body)) + body)

def main():
    if len(sys.argv) < 2:
        print(__doc__.split('\n\n')[1]); return 1
    for game in sys.argv[1:]:
        d = os.path.join(game, 'sound', 'qwl')
        os.makedirs(d, exist_ok=True)
        for name, (build, peak) in SOUNDS.items():
            write(os.path.join(d, name + '.wav'), build(), peak)
        for name, (build, rms) in LOOPS.items():
            write_loop(os.path.join(d, name + '.wav'), build(), rms)
        print('wrote %d sounds into %s' % (len(SOUNDS) + len(LOOPS), d))
    return 0

if __name__ == '__main__':
    sys.exit(main())
