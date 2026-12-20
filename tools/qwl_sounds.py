#!/usr/bin/env python3
"""The UI's sounds, synthesized: our own, after the character of Overwatch's
menu (measured from a recording, not copied). Writes 16-bit mono WAVs to
<art>/sound/qwl/ (<art>: a game folder's qwleague/) — the client plays them
as qwl/<name>.wav (QWL_SND_*).

  python3 tools/qwl_sounds.py <art> [<art> ...]
  python3 tools/qwl_sounds.py --check <art>

Each <art> written records what it was made from (sound/qwl/built.from: this
script and tools/sounds, a file's sha1 each); --check refuses (1, and what
changed) a folder built from other than what's here now, or never built
whole: tools/package-win.sh runs it, so a release never packs sounds a
change didn't rebuild (a new one written to the game folder only, so far
unheard by anyone else).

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
  dm       ...a friend's message you can't see (its toast): not synthesized —
           a clean modern UI click (ElevenLabs, tools/sounds/dm-source.wav),
           its long quiet tail cut short and eased out
  voice_join   someone coming into your voice channel: not synthesized — a
           soft, pleasant UI swell (ElevenLabs, tools/sounds/voice-join-
           source.wav), from its hit (its quiet rise cut) to its long tail's
           end; yours too
  voice_leave  ...someone going (or you): the join's sound four semitones
           down, forwards, so its hit is as prompt

The match flow's (measured off a recording of Overwatch's lobby, 60 fps, its
audio's onsets and spectrum lined up with the frames; voice chat over it, so
what's measured is where the hits land and what band they sit in):
  - a phase's band (VOTE FOR A MAP) lands with a low swell and a bright
    swish, the screen dimming under it; the ban's (red) is darker and heavier
  - the vote's last five seconds tick once a second, very high (~15 kHz)
  - the bans revealed: a low drone swells from the empty slots on; each ban
    lands on a bright burst (6-14 kHz) over a punch, about every half second
    and quickening (0.53, 0.27, 0.26 s); the drone drops out and, after a
    beat, the last lands on a heavier hit, a sub boom under it
  - VS: a swell out of the black into a bright crack and a long low tail,
    the sides sweeping in after it

  clock    one of the vote's last five seconds: a very high clock tick
  rise     the draw's slots up: a sub drone and a noise riser swelling, the
           drone's pulse quickening, cut off at its height (the last map
           lands after it)
  reveal   a map drawn landing: a boom (reveal-source.wav)
  reveal_last  ...the last: the same boom, louder
  vs       VS: a riser out of the black into a slam (crack, sub drop,
           burst, shimmer, a low power chord), a long tail
  intro    VS born of the blast: not synthesized — a cinematic hit
           (ElevenLabs, tools/sounds/intro-source.wav), its silent start
           cut (it comes in as VS does), its tail eased out — in stereo
  vs_bass  under it, in the background: a cinematic sub-bass hit (ElevenLabs,
           tools/sounds/vs-bass-source.wav), its tail eased out — in stereo,
           well under the intro
  queue    the search started (a mode pressed): not synthesized — a
           cinematic swell (ElevenLabs, tools/sounds/queue-source.wav), its
           tail ended before the click at its end
  voice_vote  the announcer, as the lobby's band lands: "vote for your maps"
           (ElevenLabs, tools/sounds/vote-source.wav: its take sped up 15%,
           its pitch kept — ffmpeg's rubberband=tempo=1.15:pitch=1), its
           silence either side cut
  vote_hit under it, in the background: a cinematic hit (ElevenLabs,
           tools/sounds/vote-music-source.wav), its slow swell in cut (it
           starts on the hit), drawn out in a big dark hall and an echo
  ready    a match found, the ready check up: the web's ready-check sound
           (Quad, tools/sounds/ready-source.wav, from the frontend's
           static/sounds/ready-check-sound.mp3), as it is
  enter    ENTERING GAME up after the draw: a cinematic ambient hit
           (ElevenLabs, tools/sounds/enter-source.wav), as it is — in
           stereo (the engine keeps sound/qwl's stereo; its width is half
           its detail, summed to mono it went flat)
  victory  the series won, VICTORY born of its burst of light: a cinematic
           hit (ElevenLabs, tools/sounds/victory-source.wav), its silent
           start cut (it comes in as the light is born), its tail eased
           out — in stereo, as loud as the intro
  defeat   ...lost, DEFEAT: the same, its own (defeat-source.wav)
  sting_bass  under either: vs_bass, brought up as loud as them
  potg     the announcer as PLAY OF THE GAME comes in: "play of the game"
           (ElevenLabs, tools/sounds/potg-source.wav), as a map's announcer
           (below); vs_bass under it
  rankup_rise  a promotion's wind-up, the light drawn in to the emblem: the
           web's (frontend/static/sfx/rank-up-start.mp3, as
           tools/sounds/rankup-rise-source.wav), as it is — in stereo, as loud
           as the intro
  rankup   ...its blast, the new tier landing: the web's rank-up.mp3
           (rankup-source.wav), the same way

The splash's (qwl_splash.c), on its own beats, not one timed file: a frame
that stalls as the client starts would slip a single file off the slam.
  splash_rise  the pieces drifting in: a cinematic sub-bass riser (ElevenLabs,
           tools/sounds/splash-rise-source.wav), cut so its height lands
           SPLASH_LOCK in (when the pieces lock) — in stereo, well under the
           hit
  splash_hit   ...the lock: an epic cinematic boom (ElevenLabs,
           splash-boom-source.wav) from its slam (its swell in cut: the riser's
           that), its long tail ended — in stereo, its peaks as the intro's
           (SPLASH_LOUD: why not as loud)
  ...and under the riser, a whole reveal in one take
           (splash-whole-source.wav) up to its own slam, that slam's moment
           on the lock (the slam itself is the boom's)

The vote's bed, under the lobby's map vote (an arranged match's veto too)
in place of the screen's ambience (qwl_host.c's QWL_Ambience_Frame):
  vote_bed  a sports-broadcast bed (ElevenLabs, tools/sounds/vote-bed-
           source.wav, 30 s): all of it once, its swell in included, then
           round again from the point after its first hit that lines up with
           its end (its phrases are about 8 s, its hits not quite evenly
           spaced: searched near VOTE_BED_LOOP), its last VOTE_BED_XF s
           crossfaded into the run-up to that point, so the end runs on into
           it without a seam; in stereo, written with the loop's start as its
           cue point

The countdown to a game (KTX's, once all are ready):
  braam    everyone ready, the countdown begun: a dark cinematic braam
           (ElevenLabs, tools/sounds/braam-source.wav) as it is, in stereo
  start_3, start_2, start_1  the announcer counting them, "three", "two",
           "one" (ElevenLabs, tools/sounds/start-<n>-source.wav: its takes
           said them too slowly for a second each, so the sources are those
           quickened without a change of pitch — ffmpeg's atempo, 1.35, 1.1
           and 1.75 — till each word takes about half a second), each as a
           map's announcer is — its silent start cut, so the word lands as
           the client plays it, on KTX's second — and ended START_END in,
           before the next

After a map of a series, its score (qwl_match_series.c):
  series_up  the map's winner's score going up: a cinematic boom with its own
           wind-up (ElevenLabs, tools/sounds/series-up-source.wav), in one
           take — cut so its boom lands SERIES_UP_AT in (the client's
           SE_UP_AT: it plays from the view's start), its tail eased out,
           in stereo

The announcer saying the map's name after VS, one a map: map/<map>.wav
(ElevenLabs, tools/sounds/maps/<map>.wav), its silent start cut (the voice
comes in as it's played), its hall's tail eased out. A map without one has
which map of the series it is said instead, "map one" to "map nine":
mapno/map<n>.wav (tools/sounds/mapno/, made alike; Sound_Map).

The game's, for orb mode (KTX's orb.c): the server names orb_launch, orb_hum
and orb_teleport (a server with orb mode on as the map loads), the client
plays orb_burst; no other client has them:
  orb_launch  orb mode's orb thrown (KTX orb.c): an eerie bass swell, a nod
           to the Vore's (ElevenLabs, tools/sounds/orb-launch-source.wav), its
           long quiet tail cut short and eased out
  orb_hum     ...the orb itself, while it's out (KTX loops it on the orb, the
           client keeping it on the orb as it flies): a soft sci-fi electric
           bass (ElevenLabs, tools/sounds/orb-hum-source.wav) made a seamless
           loop, as the ambience is
  orb_burst   ...a stuck orb run out, bursting (the client plays it, for the
           blob explosion KTX sends): a deep electric bass hit (ElevenLabs,
           tools/sounds/orb-burst-source.wav), its tail cut short and eased
           out
  orb_teleport ...a player teleporting to their orb, where they left and
           where they land (KTX plays it at both, for the teleporter's): an
           electronic sci-fi blast (ElevenLabs,
           tools/sounds/orb-teleport-source.wav), its long tail cut short
"""

import functools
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

def source(name, stereo=False):
    """A source in tools/sounds: mono, or (stereo) its two sides as columns."""
    src = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sounds', name)
    with wave.open(src) as w:
        assert w.getframerate() == SR and w.getnchannels() == (2 if stereo else 1) and w.getsampwidth() == 2
        x = np.frombuffer(w.readframes(w.getnframes()), dtype='<i2').astype(np.float64) / 32768
        return x.reshape(-1, 2) if stereo else x

def seamless_loop(x, overlap):
    """x as a loop: its last `overlap` seconds crossfaded (equal power) into
    its first, the loop starting after them - so its end runs on into its
    start without a seam."""
    f = int(overlap * SR)
    a = np.linspace(0, np.pi / 2, f)
    loop = x[f:].copy()
    loop[-f:] = x[-f:] * np.cos(a) + x[:f] * np.sin(a)
    return loop

def driven_hit(name, end, tail, drive):
    """A hit that starts on its first sample: the source to `end` seconds
    (eased in over 2 ms so it doesn't click), its last `tail` seconds eased
    out (squared: it dies away rather than stopping), driven by `drive` into
    saturation - its body brought up near its peaks."""
    x = source(name)[:int(end * SR)].copy()
    x[:int(0.002 * SR)] *= np.linspace(0, 1, int(0.002 * SR))
    x[-int(tail * SR):] *= np.linspace(1, 0, int(tail * SR)) ** 2
    return np.tanh(drive * x / np.abs(x).max())

def snd_orb_launch():
    """To 2.4 s, where its tail is down some 50 dB; driven so it carries in a
    fight."""
    return driven_hit('orb-launch-source.wav', 2.4, 0.9, 2.2)

def snd_orb_burst():
    """To 1.3 s, where it's down some 55 dB; driven as loud as an explosion
    should be."""
    return driven_hit('orb-burst-source.wav', 1.3, 0.4, 1.8)

def snd_orb_teleport():
    """To 1.6 s (it's down some 30 dB by 1.5), its last 0.4 s eased out: its
    long tail cut, as it plays at both ends of the teleport; driven hard, its
    body brought up some 6 dB to the launch's and the burst's level: that an
    orb was used is to be heard across a fight, not only seen."""
    return driven_hit('orb-teleport-source.wav', 1.6, 0.4, 2.5)

def snd_dm():
    """To 1.2 s, where it's down some 35 dB (its last 0.4 s eased out)."""
    x = source('dm-source.wav')[:int(1.2 * SR)].copy()
    x[-int(0.4 * SR):] *= np.linspace(1, 0, int(0.4 * SR)) ** 2
    return x

VOICE_JOIN_FROM = -20.0   # the voice join: from where it first rises this far under its peak (dB: its hit)...
VOICE_JOIN_END = 1.15     # ...to this, its last VOICE_JOIN_EASE eased out (s)
VOICE_JOIN_EASE = 0.35
VOICE_JOIN_IN = 0.005     # ...its first this eased in (no click where it's cut)
VOICE_LEAVE_DOWN = 4      # the leave: the join this many semitones down

def snd_voice_join():
    """From its hit to VOICE_JOIN_END, its tail eased out."""
    x = source('voice-join-source.wav')
    start = int(np.argmax(np.abs(x) > np.abs(x).max() * 10 ** (VOICE_JOIN_FROM / 20)))
    x = x[start:int(VOICE_JOIN_END * SR)].copy()
    x[-int(VOICE_JOIN_EASE * SR):] *= np.linspace(1, 0, int(VOICE_JOIN_EASE * SR)) ** 2
    x[:int(VOICE_JOIN_IN * SR)] *= np.linspace(0, 1, int(VOICE_JOIN_IN * SR))
    return x

def snd_voice_leave():
    """The join VOICE_LEAVE_DOWN semitones down (resampled: longer by as much)."""
    x = snd_voice_join()
    k = 2 ** (VOICE_LEAVE_DOWN / 12)
    return np.interp(np.arange(int(len(x) * k)) / k, np.arange(len(x)), x)

def snd_orb_hum():
    """The source as a loop over its last 0.5 s: some 1.4 s."""
    return seamless_loop(source('orb-hum-source.wav'), 0.5)

def snd_ambience():
    """The source as a loop over its last 3 s."""
    return seamless_loop(source('ambience-source.wav'), 3.0)

VOTE_BED_LOOP = 5.96  # the vote's bed loops back to about here (as far past its first hit as its end is past its last)...
VOTE_BED_SEARCH = 0.3 # ...the best match within this either side...
VOTE_BED_XF = 1.5     # ...its end crossfaded into the run-up to it over this

def snd_vote_bed():
    """The source whole, then a loop back to the point near VOTE_BED_LOOP
    whose run-up sounds most like its end: (the samples, the loop's start)."""
    x = source('vote-bed-source.wav', stereo=True).copy()
    f, mono = int(VOTE_BED_XF * SR), x.mean(axis=1)
    tail = mono[-f:]
    def likeness(at):
        run = mono[at - f:at]
        return np.dot(tail, run) / (np.linalg.norm(tail) * np.linalg.norm(run) + 1e-9)
    lo, hi = int((VOTE_BED_LOOP - VOTE_BED_SEARCH) * SR), int((VOTE_BED_LOOP + VOTE_BED_SEARCH) * SR)
    start = max(range(lo, hi, int(0.001 * SR)), key=likeness)
    a = np.linspace(0, np.pi / 2, f).reshape(-1, 1)
    x[-f:] = x[-f:] * np.cos(a) + x[start - f:start] * np.sin(a)
    return x, start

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

# ---------------------------------------------------------------------------
# the match flow's

def sweep(dur, f0, f1, q=0.6, seed=0, curve=1.0):
    """Noise through a band-pass whose centre glides f0 -> f1 Hz over dur
    (exponentially; `curve` > 1 lingers low, then rushes up)."""
    rng = np.random.default_rng(seed)
    n = int(dur * SR)
    x = rng.standard_normal(n)
    u = np.linspace(0, 1, n) ** curve
    fc = f0 * (f1 / f0) ** u
    f = 2 * np.sin(np.pi * np.minimum(fc, 8000) / SR)
    out = np.empty(n)
    low = bp = 0.0
    for i in range(n):              # a state-variable filter, its cutoff moving every sample
        low += f[i] * bp
        hp = x[i] - low - q * bp
        bp += f[i] * hp
        out[i] = bp
    return out / (np.abs(out).max() + 1e-9)

def ending(dur):
    """1, easing to 0 over the last fifth of dur: what's still sounding when
    a part's length runs out goes, rather than stopping (a click)."""
    u = np.linspace(0, 1, int(dur * SR))
    return np.clip((1 - u) / 0.2, 0, 1) ** 2

def env(dur, attack, tau):
    """Up over `attack` (eased), then dying away with tau, gone by dur."""
    t = t_(dur)
    return np.minimum(1, t / max(attack, 1e-4)) ** 2 * np.exp(-np.maximum(0, t - attack) / tau) * ending(dur)

def ring(freq, tau, dur, glide=0.0):
    """A tone (tone()) gone by its end."""
    return tone(freq, tau, dur, glide) * ending(dur)

def swell(dur, power=2.5):
    """Rising from nothing to full over dur, slowly at first."""
    return np.linspace(0, 1, int(dur * SR)) ** power

def boom(f0, f1, tau, dur):
    """A sub's drop: a sine gliding f0 -> f1 Hz, its edge eased (no click)."""
    t = t_(dur)
    f = f0 * (f1 / f0) ** np.minimum(1, t / (dur * 0.6))
    return np.sin(2 * np.pi * np.cumsum(f) / SR) * np.exp(-t / tau) * np.minimum(1, t / 0.004) * ending(dur)

def saw(freq, dur, top=12):
    """A saw, its harmonics only up to `top` (a brass-like stab's body)."""
    t = t_(dur)
    return sum(np.sin(2 * np.pi * freq * k * t) / k for k in range(1, top + 1))

def snd_clock():
    """A very high clock tick: a click up top (7-16 kHz), a little pitched
    tock under it, a soft echo."""
    out = np.zeros(int(0.12 * SR))
    at(out, transient(7000, 16000, 0.0012, 81), 0.0, 1.0)
    at(out, ring(3200, 0.007, 0.04), 0.0, 0.25)
    at(out, transient(8000, 16000, 0.0010, 82), 0.024, 0.22)
    return out

RISE_SECS = 2.4   # (the client's DR_RISE_T)

def snd_rise():
    """The draw's slots up, swelling to the last map: a sub drone (45 Hz and
    its octave) under a noise riser (300 Hz -> 5 kHz), both from nothing,
    the drone pulsing ever faster (4 -> 13 a second), a slow glide (110 ->
    220 Hz) climbing in it; cut off at its height (40 ms) for what lands."""
    t = t_(RISE_SECS)
    pulse_hz = 4 + 9 * (t / RISE_SECS) ** 2
    pulse = 0.65 + 0.35 * np.sin(2 * np.pi * np.cumsum(pulse_hz) / SR)
    drone = (np.sin(2 * np.pi * 45 * t) + 0.45 * np.sin(2 * np.pi * 90 * t)) * pulse * swell(RISE_SECS, 1.6)
    riser = sweep(RISE_SECS, 300, 5000, seed=91, curve=1.6) * swell(RISE_SECS, 3.0)
    glide = np.sin(2 * np.pi * np.cumsum(110 * 2 ** (t / RISE_SECS)) / SR) * swell(RISE_SECS, 2.0)
    out = drone + 0.55 * riser + 0.12 * glide
    out[-int(0.04 * SR):] *= np.linspace(1, 0, int(0.04 * SR))
    return np.tanh(1.3 * out / np.abs(out).max())

# The reveal's boom, after Overwatch's BAN RESULTS hits (the reference video,
# 1:43-1:45): heavy, dense, deep, a hall faint behind it. Its crunch eased (the
# low-mids a few dB down), its sub well up...
REVEAL_EQ = ((30, 7), (60, 8), (110, 5), (175, 0), (350, -4), (700, -5), (1400, -6), (2800, -4), (5600, -2), (11000, 0))
REVEAL_DRIVE = 2.0   # ...driven (tanh) for weight...
REVEAL_HOLD = 0.12   # ...full this long, then dying...
REVEAL_DIE = 0.5     # ...20 dB over this, gone by...
REVEAL_SECS = 1.0
REVEAL_HALL = (1.6, 2.0, 0.35)  # ...in a hall, subtle (reverb's secs, dark_secs, wet)...
REVEAL_TAIL = 2.2    # ...cut at this. The client plays it up (qwl_menu_common.c's SND_REVEAL_GAIN)

def eq(x, pts):
    """x through a curve of (Hz, dB) points, straight between them on a log
    scale (flat past its ends)."""
    lf = np.log(np.maximum(np.fft.rfftfreq(len(x), 1 / SR), 1))
    g = np.interp(lf, [np.log(f) for f, _ in pts], [d for _, d in pts])
    return np.fft.irfft(np.fft.rfft(x) * 10 ** (g / 20), len(x))

@functools.lru_cache(maxsize=None)
def _reveal():
    x = eq(source('reveal-source.wav'), REVEAL_EQ)
    x = np.tanh(REVEAL_DRIVE * x / np.abs(x).max())
    t = np.arange(len(x)) / SR
    x = (x * np.where(t < REVEAL_HOLD, 1, 10 ** (-(t - REVEAL_HOLD) / REVEAL_DIE)))[:int(REVEAL_SECS * SR)]
    x[-int(0.15 * SR):] *= np.linspace(1, 0, int(0.15 * SR)) ** 2
    y = reverb(x, *REVEAL_HALL)[:int(REVEAL_TAIL * SR)]
    y[-int(0.6 * SR):] *= np.linspace(1, 0, int(0.6 * SR)) ** 2
    y.flags.writeable = False   # (shared: reveal and reveal_last)
    return y

def snd_reveal():
    """A map drawn landing: the boom (tools/sounds/reveal-source.wav: ElevenLabs'
    massive cartoon boom, pitched down a third without slowing it — ffmpeg's
    rubberband=pitch=0.8) through REVEAL_EQ, driven, cut short (REVEAL_HOLD,
    _DIE, _SECS), then in a hall (REVEAL_HALL) to REVEAL_TAIL."""
    return _reveal().copy()

LAST_HIT = 0.14   # (the client's DR_LAST_LEAD)

def snd_reveal_last():
    """The last map: the same boom (the client plays it louder), LAST_HIT in
    (it cues it that long before it lands)."""
    return np.concatenate([np.zeros(int(LAST_HIT * SR)), snd_reveal()])

VS_HIT = 0.33   # (the client's IN_SND_LEAD)

def snd_vs():
    """VS: a riser out of the black (noise 500 Hz -> 8 kHz and a reverse swell
    under it, 0.33 s), then the slam — a crack, a sub drop (70 -> 28 Hz,
    driven), a burst, a shimmer (inharmonic, 3-9 kHz), a low power chord (A1
    E2 A2) — and a long tail."""
    out = np.zeros(int(3.0 * SR))
    rng = np.random.default_rng(121)
    at(out, sweep(VS_HIT, 500, 8000, seed=122, curve=2.2) * swell(VS_HIT, 3.0), 0.0, 0.55)
    at(out, band(rng.standard_normal(int(VS_HIT * SR)), 40, 400) * swell(VS_HIT, 4.0), 0.0, 0.5)
    at(out, transient(1500, 15000, 0.007, 123), VS_HIT, 1.0)
    at(out, np.tanh(2.0 * boom(70, 28, 0.6, 2.2)), VS_HIT, 1.0)
    at(out, band(rng.standard_normal(int(1.2 * SR)), 1500, 11000) * env(1.2, 0.006, 0.3), VS_HIT, 0.8)
    shimmer = sum(ring(f, 0.8 - 0.08 * i, 2.0, -0.015) * g for i, (f, g) in enumerate(((3170, 0.2), (4410, 0.16), (5730, 0.13), (7390, 0.1), (8920, 0.07))))
    at(out, shimmer, VS_HIT + 0.004, 1.0)
    chord = band(saw(55.0, 2.4) + saw(82.4, 2.4) + 0.8 * saw(110.0, 2.4), 35, 1200) * env(2.4, 0.01, 0.75)
    at(out, chord, VS_HIT, 0.22)
    at(out, band(rng.standard_normal(int(2.6 * SR)), 25, 260) * env(2.6, 0.05, 0.8), VS_HIT, 0.5)
    return np.tanh(1.8 * out / np.abs(out).max())

def highpass(x, fc, order=2):
    """x with what's under fc Hz rolled off (a Butterworth's slope)."""
    f = np.fft.rfftfreq(len(x), 1 / SR)
    return np.fft.irfft(np.fft.rfft(x) / np.sqrt(1 + (fc / np.maximum(f, 1e-3)) ** (2 * order)), len(x))

def loudness(x):
    """How loud x is heard: A-weighted, its loudest 0.4 s (all of it if
    shorter), in dBFS."""
    f2 = np.fft.rfftfreq(len(x), 1 / SR) ** 2
    a = 12194 ** 2 * f2 ** 2 / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194 ** 2) + 1e-30)
    y = np.fft.irfft(np.fft.rfft(x) * a * 10 ** (2 / 20), len(x)) ** 2
    win = int(0.4 * SR)
    ms = y.mean() if len(y) <= win else np.convolve(y, np.ones(win) / win, 'valid').max()
    return 10 * np.log10(ms + 1e-20)

def limit(x, ceiling_db, look=0.003, release=0.08):
    """x with its peaks held under ceiling_db by turning it down just ahead
    of them (look) and back up after (release): no clipping."""
    c, n = 10 ** (ceiling_db / 20), int(look * SR)
    need = np.minimum(1, c / np.maximum(np.abs(x), 1e-9))
    g = np.lib.stride_tricks.sliding_window_view(np.concatenate([need, np.ones(n)]), n + 1).min(axis=1)[:len(x)]
    k, out, s = np.exp(-1 / (release * SR)), np.empty_like(g), 1.0
    for i, v in enumerate(g):
        s = v if v < s else v + (s - v) * k
        out[i] = s
    out = np.minimum(out, np.convolve(out, np.ones(n) / n)[:len(x)])   # eased down over the look-ahead
    y = x * out
    return y * min(1, c / (np.abs(y).max() + 1e-9))

PEAK_DB = -0.3      # queue's peak (the limiter's ceiling)
QUEUE_LOUD = -15.0  # queue: as loud as it's heard (A-weighted, its loudest 0.4 s), about a rocket's

def snd_queue():
    """The source to 4.6 s (where its tail's all but gone; eased out over the
    last 0.4 s: the source ends on a click), clean: what's under 45 Hz
    eased off (headroom the ear never hears), brought up to QUEUE_LOUD and
    its peaks limited (no clipping) to fit."""
    x = source('queue-source.wav')[:int(4.6 * SR)].copy()
    x[-int(0.4 * SR):] *= np.linspace(1, 0, int(0.4 * SR)) ** 2
    x = highpass(x, 45)
    return limit(x * 10 ** ((QUEUE_LOUD - loudness(x)) / 20), PEAK_DB)

def snd_voice_vote():
    """The source from 0.08 s (the voice comes in at 0.1) to 2.35 s (it's
    done by 2.23; eased out over the last 0.1 s)."""
    x = source('vote-source.wav')[int(0.08 * SR):int(2.35 * SR)].copy()
    x[-int(0.1 * SR):] *= np.linspace(1, 0, int(0.1 * SR))
    return x

def snd_ready():
    """The web's ready check (Quad), as it is."""
    return source('ready-source.wav').copy()

def snd_enter():
    """The cinematic ambient hit under ENTERING GAME, as it is (stereo)."""
    return source('enter-source.wav', stereo=True).copy()

INTRO_LOUD = -14.0     # intro: as loud as it's heard (as queue's QUEUE_LOUD), its peaks limited to fit...
ANNOUNCE_LOUD = -14.0  # ...and every map's announcer, alike whatever its take's level

def loud_limited(x, target_db, passes=4):
    """x brought up to target_db (loudness) and its peaks limited to
    PEAK_DB, again till it holds (the limiter takes some back); stereo: both
    sides by the same gain."""
    for _ in range(passes):
        x = x * 10 ** ((target_db - loudness(x.mean(axis=1) if x.ndim > 1 else x)) / 20)
        if x.ndim == 1: x = limit(x, PEAK_DB)
        else:
            env = np.abs(x).max(axis=1)   # (the louder side's gain, both sides)
            x = x * (limit(env, PEAK_DB) / np.maximum(env, 1e-9)).reshape(-1, 1)
    return x

def snd_intro():
    """The source from 0.1 s (it comes in there) to 2.6 s (its tail's down
    some 50 dB by 2.4; eased out over the last 0.4 s), stereo, brought up to
    INTRO_LOUD."""
    x = source('intro-source.wav', stereo=True)[int(0.1 * SR):int(2.6 * SR)].copy()
    x[-int(0.4 * SR):] *= (np.linspace(1, 0, int(0.4 * SR)) ** 2).reshape(-1, 1)
    return loud_limited(x, INTRO_LOUD)

SPLASH_LOCK = 1.1       # the splash's lock, seconds into its model (qwl_splash.c's SP_LOCK)
SPLASH_RISE_PEAK = 1.17 # the riser's height, seconds into its take
SPLASH_LEAD = 0.005     # the slam's first transient this far into splash_hit...
SPLASH_HIT_AT = 0.345 - SPLASH_LEAD   # ...so its take is cut here (its slam climbing from 0.345 s, out of a swell)
SPLASH_HIT_END = 4.2    # ...and ended here, eased out over its last SPLASH_HIT_FADE (its tail's -45 dB by 4 s)
SPLASH_HIT_FADE = 1.0
SPLASH_WHOLE_HIT = 0.91 # the whole reveal's slam, seconds into its take (its treble jumping, its level past
                        # half its peak; its riser's loud right up to it, so no plain threshold finds it)
SPLASH_WHOLE_DB = 0.0   # the whole reveal against the others: as it came (its level the same as theirs)
SPLASH_LOUD = -26.0     # the slam as loud as it's heard: under INTRO_LOUD, as it's mostly sub-bass,
                        # which the A-weighting barely counts; pushed further, the limiter only crushes
                        # it (7 dB off its peaks at -24, for 1.5 dB more) and it loses its punch

def snd_splash_rise():
    """The source cut to land its height SPLASH_LOCK in (eased in over 50 ms),
    on past it to its end (eased out over 60 ms, under the hit); the whole
    reveal's riser under it, its slam's moment on the lock (ended there, over
    5 ms: the slam is the boom's), stereo."""
    x = source('splash-rise-source.wav', stereo=True)[int((SPLASH_RISE_PEAK - SPLASH_LOCK) * SR):].copy()
    x[:int(0.05 * SR)] *= np.linspace(0, 1, int(0.05 * SR)).reshape(-1, 1)
    x[-int(0.06 * SR):] *= np.linspace(1, 0, int(0.06 * SR)).reshape(-1, 1)
    w = source('splash-whole-source.wav', stereo=True)[:int(SPLASH_WHOLE_HIT * SR)].copy()
    w[-int(0.005 * SR):] *= np.linspace(1, 0, int(0.005 * SR)).reshape(-1, 1)
    start = int(SPLASH_LOCK * SR) - len(w)   # (its slam's moment on the lock)
    x[start:start + len(w)] += w * 10 ** (SPLASH_WHOLE_DB / 20)
    return x

def snd_splash_hit():
    """The boom from its slam to SPLASH_HIT_END (eased in over 5 ms, out over
    SPLASH_HIT_FADE), stereo, brought up to SPLASH_LOUD."""
    x = source('splash-boom-source.wav', stereo=True)[int(SPLASH_HIT_AT * SR):int(SPLASH_HIT_END * SR)].copy()
    x[:int(0.005 * SR)] *= np.linspace(0, 1, int(0.005 * SR)).reshape(-1, 1)
    x[-int(SPLASH_HIT_FADE * SR):] *= (np.linspace(1, 0, int(SPLASH_HIT_FADE * SR)) ** 2).reshape(-1, 1)
    return loud_limited(x, SPLASH_LOUD)

SERIES_UP_HIT = 1.70   # the series' score going up: its take's boom, seconds in (its level jumping threefold in 10 ms)...
SERIES_UP_AT = 1.5     # ...landing this far into the sound (the client's SE_UP_AT)...
SERIES_UP_OUT = 0.8    # ...its tail eased out over this, at its end

def snd_series_up():
    """The source from where its boom lands SERIES_UP_AT in (the start of its
    wind-up, near silent, cut; eased in over 50 ms), on to its end (eased out
    over SERIES_UP_OUT), what's under 25 Hz eased off, stereo."""
    x = source('series-up-source.wav', stereo=True)[int((SERIES_UP_HIT - SERIES_UP_AT) * SR):].copy()
    x[:int(0.05 * SR)] *= np.linspace(0, 1, int(0.05 * SR)).reshape(-1, 1)
    x[-int(SERIES_UP_OUT * SR):] *= (np.linspace(1, 0, int(SERIES_UP_OUT * SR)) ** 2).reshape(-1, 1)
    return np.stack([highpass(x[:, 0], 25), highpass(x[:, 1], 25)], axis=1)

def snd_vs_bass():
    """The source to 5 s (its tail's down some 55 dB by 4.5; eased out over
    the last 0.8 s), what's under 25 Hz eased off (headroom the ear never
    hears), stereo."""
    x = source('vs-bass-source.wav', stereo=True)[:int(5.0 * SR)].copy()
    x[-int(0.8 * SR):] *= (np.linspace(1, 0, int(0.8 * SR)) ** 2).reshape(-1, 1)
    return np.stack([highpass(x[:, 0], 25), highpass(x[:, 1], 25)], axis=1)

ANNOUNCE_ON = -36.0   # an announcer's voice in from where it first gets this far under its peak (dB)...
ANNOUNCE_LEAD = 0.01  # ...this long before it (s)...
ANNOUNCE_END = 3.0    # ...to here (its hall's tail all but gone), eased out over the last 0.4 s

START_END = 0.95      # the countdown's "three", "two", "one": each to here (its word and its hall's tail: some 0.85 s), under the second it has

def announcer(path, end=ANNOUNCE_END):
    """A map's announcer: its silent start cut, its tail eased out (ended
    `end` in), brought up to ANNOUNCE_LOUD."""
    x = source(path)
    on = int(np.argmax(np.abs(x) > np.abs(x).max() * 10 ** (ANNOUNCE_ON / 20)))
    x = x[max(0, on - int(ANNOUNCE_LEAD * SR)):][:int(end * SR)].copy()
    x[-int(0.4 * SR):] *= np.linspace(1, 0, int(0.4 * SR)) ** 2
    return loud_limited(x, ANNOUNCE_LOUD)

STING_ON = -36.0   # the series' sting in from where it first gets this far under its peak (dB)...
STING_END = 2.6    # ...to here (its tail's down some 60 dB by 2.3), eased out over the last 0.4 s

def sting(name):
    """VICTORY's or DEFEAT's hit: its silent start cut, its tail eased out,
    stereo, brought up to INTRO_LOUD."""
    x = source(name, stereo=True)
    env = np.abs(x).max(axis=1)
    on = int(np.argmax(env > env.max() * 10 ** (STING_ON / 20)))
    x = x[on:][:int(STING_END * SR)].copy()
    x[-int(0.4 * SR):] *= (np.linspace(1, 0, int(0.4 * SR)) ** 2).reshape(-1, 1)
    return loud_limited(x, INTRO_LOUD)

def web_sfx(name):
    """One of the web's sound effects as it is (its own run-up kept: the
    client cues it as the web does), stereo, its last 0.4 s eased out,
    brought up to INTRO_LOUD."""
    x = source(name, stereo=True).copy()
    x[-int(0.4 * SR):] *= (np.linspace(1, 0, int(0.4 * SR)) ** 2).reshape(-1, 1)
    return loud_limited(x, INTRO_LOUD)

def snd_sting_bass():
    """vs_bass brought up to INTRO_LOUD (under VS it's well under the
    intro; under VICTORY / DEFEAT, as loud as their hit)."""
    return loud_limited(snd_vs_bass(), INTRO_LOUD)

def reverb(x, secs, dark_secs, wet, seed=7):
    """x in a hall: a tail of noise dying away over secs (to -60 dB) and,
    under it, a darker one (lowpassed) lasting dark_secs, 20 ms behind x;
    wet: the tail's level against x. Lengthened for the tail to ring out."""
    rng = np.random.default_rng(seed)
    n = int(max(secs, dark_secs) * SR)
    t = np.arange(n) / SR
    ir = rng.standard_normal(n) * np.exp(-6.9 * t / secs) + band(rng.standard_normal(n), 20, 1800) * 1.6 * np.exp(-6.9 * t / dark_secs)
    ir *= np.minimum(1, t / 0.03)                         # its first reflections building
    ir = np.concatenate([np.zeros(int(0.02 * SR)), ir])
    y = np.concatenate([x, np.zeros(len(ir))])
    tail = np.fft.irfft(np.fft.rfft(y) * np.fft.rfft(ir, len(y)), len(y))
    return y + wet * tail * np.sqrt(np.mean(x ** 2) / (np.mean(tail[:len(x)] ** 2) + 1e-20))

def echo(x, gap, fb, n):
    """x and n echoes of it, gap apart, each fb of the last (and duller)."""
    y = np.concatenate([x, np.zeros(int(gap * n * SR))])
    e = x
    for k in range(1, n + 1):
        e = band(e, 60, 6000) * fb
        at(y, e, gap * k, 1.0)
    return y

def snd_vote_hit():
    """The source from 0.31 s (its swell in cut: on the hit, eased in over
    5 ms) to 3.4 s (it's gone by 3.1), echoed twice 0.38 s apart, then in a
    big dark hall (3.5 s, its low end 5 s), the hall as loud as the hit:
    drawn out to some 6 s."""
    x = source('vote-music-source.wav')[int(0.31 * SR):int(3.4 * SR)].copy()
    x[:int(0.005 * SR)] *= np.linspace(0, 1, int(0.005 * SR))
    x[-int(0.3 * SR):] *= np.linspace(1, 0, int(0.3 * SR))
    y = reverb(echo(x, 0.38, 0.35, 2), 3.5, 5.0, 1.4)
    y = y[:int(6.5 * SR)]
    y[-int(0.5 * SR):] *= np.linspace(1, 0, int(0.5 * SR)) ** 2
    return y

SOUNDS = {'hover': (snd_hover, -28.0), 'tick': (snd_tick, -17.0), 'confirm': (snd_confirm, -12.0),
          'back': (snd_back, -16.0), 'notify': (snd_notify, -14.0), 'dm': (snd_dm, -12.0), 'whoosh': (snd_whoosh, -13.0),
          'voice_join': (snd_voice_join, -8.0), 'voice_leave': (snd_voice_leave, -8.0),
          'clock': (snd_clock, -21.0), 'rise': (snd_rise, -15.0), 'reveal': (snd_reveal, PEAK_DB),
          'reveal_last': (snd_reveal_last, PEAK_DB),
          'vs': (snd_vs, -7.0), 'queue': (snd_queue, PEAK_DB),
          'voice_vote': (snd_voice_vote, -6.0), 'ready': (snd_ready, -1.0),
          'vote_hit': (snd_vote_hit, PEAK_DB), 'enter': (snd_enter, PEAK_DB),
          'intro': (snd_intro, PEAK_DB), 'vs_bass': (snd_vs_bass, -6.0),
          'victory': (functools.partial(sting, 'victory-source.wav'), PEAK_DB),
          'defeat': (functools.partial(sting, 'defeat-source.wav'), PEAK_DB),
          'sting_bass': (snd_sting_bass, PEAK_DB),
          'potg': (functools.partial(announcer, 'potg-source.wav'), PEAK_DB),
          'rankup_rise': (functools.partial(web_sfx, 'rankup-rise-source.wav'), PEAK_DB),
          'rankup': (functools.partial(web_sfx, 'rankup-source.wav'), PEAK_DB),
          'orb_launch': (snd_orb_launch, -1.0), 'orb_burst': (snd_orb_burst, -1.0),
          'orb_teleport': (snd_orb_teleport, -1.0),
          'splash_rise': (snd_splash_rise, -6.0), 'splash_hit': (snd_splash_hit, PEAK_DB),
          'series_up': (snd_series_up, PEAK_DB),
          'braam': (functools.partial(web_sfx, 'braam-source.wav'), PEAK_DB),
          'start_3': (functools.partial(announcer, 'start-3-source.wav', START_END), PEAK_DB),
          'start_2': (functools.partial(announcer, 'start-2-source.wav', START_END), PEAK_DB),
          'start_1': (functools.partial(announcer, 'start-1-source.wav', START_END), PEAK_DB)}   # name: (builder, peak in dBFS)
LOOPS = {'ambience': (snd_ambience, -28.0), 'orb_hum': (snd_orb_hum, -11.0),
         'vote_bed': (snd_vote_bed, -20.0)}   # name: (builder, average (rms) in dBFS); a builder may give (samples, the loop's start)

def write(path, x, peak_db):
    x = x / (np.abs(x).max() + 1e-9) * 10 ** (peak_db / 20)
    fade = min(len(x), int(0.004 * SR))
    x[-fade:] *= np.linspace(1, 0, fade).reshape(-1, *([1] * (x.ndim - 1)))   # no click at its end
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2')   # (stereo: its sides interleaved)
    with wave.open(path, 'wb') as w:
        w.setnchannels(x.ndim); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(pcm.tobytes())

def write_loop(path, x, rms_db, start=0):
    """x (mono, or stereo as columns) at an average of rms_db, as a WAV the
    engine loops: played from its first sample, then round from `start` on:
    a cue point there and, in an adtl list, its "mark" — the loop's length,
    start to end. (The engine matches the mark to the cue's play position,
    so both are 0; the cue's sample offset is where the loop starts.)"""
    x = x * 10 ** (rms_db / 20) / np.sqrt(np.mean(x ** 2))
    pcm = (np.clip(x, -1, 1) * 32767).astype('<i2').tobytes()   # (stereo: its sides interleaved)
    ch = x.ndim
    n = len(x)
    fmt = struct.pack('<HHIIHH', 1, ch, SR, SR * 2 * ch, 2 * ch, 16)
    cue = struct.pack('<I', 1) + struct.pack('<II4sIII', 0, 0, b'data', 0, 0, start)
    ltxt = struct.pack('<4sIII4sHHHH', b'ltxt', 20, 0, n - start, b'mark', 0, 0, 0, 0)
    adtl = b'adtl' + ltxt
    body = (b'WAVE' + b'fmt ' + struct.pack('<I', len(fmt)) + fmt + b'data' + struct.pack('<I', len(pcm)) + pcm
            + b'cue ' + struct.pack('<I', len(cue)) + cue + b'LIST' + struct.pack('<I', len(adtl)) + adtl)
    with open(path, 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', len(body)) + body)

RECORD = 'built.from'   # in <art>/sound/qwl: what the sounds there were built from


def built_from():
    """What the sounds are built from, as built.from's lines: '<sha1>  <path>'
    for this script and every file under tools/sounds, sorted."""
    import hashlib
    here = os.path.dirname(os.path.abspath(__file__))
    files = [('tools/qwl_sounds.py', os.path.abspath(__file__))] + sorted(
        ('tools/sounds/' + os.path.relpath(os.path.join(d, f), os.path.join(here, 'sounds')).replace(os.sep, '/'),
         os.path.join(d, f)) for d, _, fs in os.walk(os.path.join(here, 'sounds')) for f in fs)
    lines = []
    for rel, path in files:
        with open(path, 'rb') as f: lines.append('%s  %s' % (hashlib.sha1(f.read()).hexdigest(), rel))
    return lines


def check_built(game):
    """--check: 0 when game's sounds were last built whole from what's here now, else 1 and what changed."""
    rec = os.path.join(game, 'sound', 'qwl', RECORD)
    if not os.path.exists(rec):
        print(f'!! {game} has no record of its sounds\' build: build them (tools/qwl_dev.sh sounds)', file=sys.stderr); return 1
    with open(rec) as f: was = set(f.read().splitlines())
    moved = sorted({line.split('  ', 1)[-1] for line in was ^ set(built_from())})
    if not moved: return 0
    print('!! %s\'s sounds are stale, %d of what they were built from changed since: %s%s\n   build them again (tools/qwl_dev.sh sounds)'
          % (game, len(moved), ', '.join(moved[:8]), ' ...' if len(moved) > 8 else ''), file=sys.stderr)
    return 1


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--check':
        return check_built(sys.argv[2])
    if len(sys.argv) < 2 or sys.argv[1].startswith('-'):
        print(__doc__.split('\n\n')[1]); return 1
    made_from = built_from()   # (before the build: a source changed meanwhile makes the record stale, not wrong)
    built = {name: build() for name, (build, _) in {**SOUNDS, **LOOPS}.items()}   # once, for every art folder
    sounds_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sounds')
    lines = {sub: {f[:-4]: announcer(os.path.join(src, f)) for f in sorted(os.listdir(os.path.join(sounds_dir, src))) if f.endswith('.wav')}
             for sub, src in (('map', 'maps'), ('mapno', 'mapno'))}   # (the folder in sound/qwl: its sources' in tools/sounds)
    for game in sys.argv[1:]:
        d = os.path.join(game, 'sound', 'qwl')
        os.makedirs(d, exist_ok=True)
        for name, (_, peak) in SOUNDS.items():
            write(os.path.join(d, name + '.wav'), built[name].copy(), peak)
        for name, (_, rms) in LOOPS.items():
            x, start = built[name] if isinstance(built[name], tuple) else (built[name], 0)
            write_loop(os.path.join(d, name + '.wav'), x.copy(), rms, start)
        for sub, said in lines.items():
            os.makedirs(os.path.join(d, sub), exist_ok=True)
            for name, x in said.items():
                write(os.path.join(d, sub, name + '.wav'), x.copy(), PEAK_DB)
        with open(os.path.join(d, RECORD + '.tmp'), 'w') as f: f.write('\n'.join(made_from) + '\n')
        os.replace(os.path.join(d, RECORD + '.tmp'), os.path.join(d, RECORD))
        print('wrote %d sounds, %d maps\' announcers and %d map numbers into %s'
              % (len(SOUNDS) + len(LOOPS), len(lines['map']), len(lines['mapno']), d))
    return 0

if __name__ == '__main__':
    sys.exit(main())
