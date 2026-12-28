#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Synthesise PocketOS UI sounds from scratch (no samples, no third-party audio).

Direction: PlayStation 5-inspired audio identity — futuristic, minimalistic,
sophisticated, warm, mellow, atmospheric, and slightly mysterious.

Prioritises warm mid-range electronic tones (240–520 Hz), soft velvety highs
(rolled off gently below 3.8 kHz), subtle low-mid depth (speaker-friendly on
the TrimUI Brick Pro), rounded 4–8 ms attacks, natural releases, and zero
exaggerated pitch sweeps or harsh transients.

Mid/Side layering keeps core tones 100% phase-coherent when core/sfx.c folds
short clips to mono, while preserving lush spatial depth on stereo playback.

Output: 48 kHz 16-bit stereo WAV (the device's dmix format) in
frontend/assets/sounds/.

    python3 scripts/gen-sounds.py            # write all sounds
    python3 scripts/gen-sounds.py --play     # write, then play each (pw-play)
"""
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

SR = 48000
OUT = Path(__file__).resolve().parent.parent / "frontend" / "assets" / "sounds"
rng = np.random.default_rng(53)  # fixed seed: identical files on every run


# ---------------------------------------------------------------- building blocks
def n_of(d):
    return max(1, int(round(SR * d)))


def t_axis(d):
    return np.arange(n_of(d)) / SR


def env(d, attack=0.006, decay=0.18, hold=0.0):
    """Smooth raised-cosine attack + natural exponential release."""
    t = t_axis(d)
    att = max(attack, 1.0 / SR)
    a = 0.5 - 0.5 * np.cos(np.pi * np.clip(t / att, 0.0, 1.0))
    return a * np.exp(-np.maximum(t - att - hold, 0.0) / max(decay, 1e-4))


def ms_stereo(mid, side=None):
    """Build L/R from Mid and Side so (L+R)/2 == mid with zero phase cancellation."""
    if side is None:
        return np.stack([mid, mid], axis=1)
    return np.stack([mid + side, mid - side], axis=1)


def lpf_env(x, f_hi, f_lo, tau):
    """Smooth 2-pole cascaded one-pole low-pass with exponentially settling cutoff.

    Gives a velvety hardware-synth filter contour: gently opens on attack and
    melts into warm fundamental tone over the release.
    """
    n = len(x)
    t = np.arange(n) / SR
    fc = f_lo + (f_hi - f_lo) * np.exp(-t / max(tau, 1e-4))
    a = np.exp(-2.0 * np.pi * fc / SR)
    y1 = np.zeros_like(x)
    y2 = np.zeros_like(x)
    s1 = np.zeros(x.shape[1]) if x.ndim == 2 else 0.0
    s2 = np.zeros(x.shape[1]) if x.ndim == 2 else 0.0
    for i in range(n):
        ai = a[i]
        bi = 1.0 - ai
        s1 = bi * x[i] + ai * s1
        s2 = bi * s1 + ai * s2
        y1[i] = s1
        y2[i] = s2
    return y2


def velvet_tone(freq, d, attack=0.006, decay=0.20, f_hi=2200.0, f_lo=620.0,
                warmth=0.55, width=0.32, drift_cents=0.0):
    """Warm, rounded PS5-style electronic tone with velvety filter envelope.

    Uses softly saturated low-order harmonics passed through a closing 2-pole
    low-pass filter — rich and futuristic, never thin, bright, or piercing.
    """
    t = t_axis(d)
    # Optional imperceptible organic drift (<0.4%), never a pitch sweep
    if abs(drift_cents) > 1e-4:
        r = 2.0 ** (drift_cents / 1200.0)
        k = 1.0 - np.exp(-4.0 * t / max(d, 1e-4))
        ph = 2.0 * np.pi * np.cumsum(freq * (r ** k)) / SR
    else:
        ph = 2.0 * np.pi * freq * t

    e_main = env(d, attack, decay)
    e_h2 = env(d, attack * 1.1, decay * 0.65)
    e_h3 = env(d, attack * 1.2, decay * 0.40)

    # Rich, warm harmonic stack (fundamental + soft octave + gentle 12th + tiny sheen)
    raw = (
        1.00 * np.sin(ph) * e_main
        + (0.36 * warmth) * np.sin(2.0 * ph) * e_h2
        + (0.14 * warmth) * np.sin(3.0 * ph) * e_h3
        + (0.04 * warmth) * np.sin(4.0 * ph) * env(d, attack, decay * 0.25)
    )
    # Subtle analog-style soft saturation before filtering
    mid = np.tanh(raw * 1.15) / np.tanh(1.15)

    # Gentle stereo width in Side: slightly detuned warm octave & unison halo
    side = np.zeros_like(mid)
    if width > 0.0:
        det = 2.0 ** (4.0 / 1200.0)
        s_env = env(d, max(attack * 2.5, 0.015), decay * 0.90)
        side = width * (
            0.42 * np.sin(2.0 * np.pi * (freq * det) * t + 0.8)
            - 0.42 * np.sin(2.0 * np.pi * (freq / det) * t + 1.9)
            + 0.22 * np.sin(2.0 * np.pi * (2.0 * freq * det) * t + 0.5)
        ) * s_env

    st = ms_stereo(mid, side)
    return lpf_env(st, f_hi=f_hi, f_lo=f_lo, tau=decay * 0.55)


def tactile_thump(freq=240.0, d=0.055, attack=0.004, decay=0.018):
    """Velvety, damped low-mid contact body (matte hardware feel, zero click)."""
    t = t_axis(d)
    e = env(d, attack, decay)
    s = (
        0.78 * np.sin(2.0 * np.pi * freq * t)
        + 0.22 * np.sin(2.0 * np.pi * (freq * 2.0) * t) * np.exp(-t / max(decay * 0.5, 1e-4))
    ) * e
    return ms_stereo(s)


def warm_depth(freq, d, attack=0.008, decay=0.18, level=0.45):
    """Subtle low-frequency depth that translates on both small speakers and headphones."""
    t = t_axis(d)
    e = env(d, attack, decay)
    # Blend fundamental with soft 2nd harmonic so small speakers still feel warmth
    s = level * (
        0.65 * np.sin(2.0 * np.pi * freq * t)
        + 0.35 * np.sin(2.0 * np.pi * (freq * 2.0) * t)
    ) * e
    return ms_stereo(s)


def ambient_pad(freq, d, attack=1.2, decay=1.8, cents=5.0):
    """Warm, slightly mysterious atmospheric synth pad (M/S wide, silky)."""
    t = t_axis(d)
    e = env(d, attack, decay)
    r = 2.0 ** (cents / 1200.0)
    # Very slow organic breathing modulation
    breath = 1.0 + 0.05 * np.sin(2.0 * np.pi * 0.55 * t)
    mid = (
        0.70 * np.sin(2.0 * np.pi * freq * t)
        + 0.22 * np.sin(2.0 * np.pi * (2.0 * freq) * t) * breath
        + 0.08 * np.sin(2.0 * np.pi * (3.0 * freq) * t)
    ) * e
    side = (
        0.40 * np.sin(2.0 * np.pi * (freq * r) * t + 0.7)
        - 0.40 * np.sin(2.0 * np.pi * (freq / r) * t + 2.2)
        + 0.16 * np.sin(2.0 * np.pi * (2.0 * freq * r) * t + 1.1)
    ) * e
    return ms_stereo(mid, side)


def silk_air(d, lo=1500, hi=4200, attack=0.18, decay=0.70, gain=0.022):
    """Whisper-soft, warm atmospheric texture (strictly mellow, never hissy)."""
    n = n_of(d)
    f = np.fft.rfftfreq(n, 1.0 / SR)
    center = 0.5 * (lo + hi)
    width = 0.30 * (hi - lo)
    mask = np.exp(-((f - center) / width) ** 2)
    mask[(f < lo * 0.7) | (f > hi * 1.1)] = 0.0
    e = env(d, attack, decay)
    chans = []
    for _ in range(2):
        spec = np.fft.rfft(rng.standard_normal(n)) * mask
        noise = np.fft.irfft(spec, n)
        noise /= np.std(noise) + 1e-9
        chans.append(noise * e * gain)
    return np.stack(chans, axis=1)


def velvet_space(x, size=0.80, mix=0.26, predelay=0.018, damp=2600, lowcut=160):
    """Silky, dark, high-density spatial hall (zero grainy noise tail).

    Uses smooth exponential velvet-noise impulses + warm early reflections
    with a dark 4th-order low-pass roll-off for understated PS5 spatial depth.
    """
    n = n_of(size)
    pd = n_of(predelay)
    out = np.zeros((x.shape[0] + pd + n, 2))
    f = np.fft.rfftfreq(n, 1.0 / SR)
    hp = (f / lowcut) ** 2 / (1.0 + (f / lowcut) ** 2)
    lp = 1.0 / (1.0 + (f / damp) ** 3)
    shape = hp * lp

    t = np.arange(n) / SR
    tail_env = np.exp(-t / max(size / 5.8, 0.03))
    # Smooth onset of reverb tail so it blooms behind the dry tone instead of smearing
    tail_env *= 0.5 - 0.5 * np.cos(np.pi * np.clip(t / 0.018, 0.0, 1.0))

    for ch in range(2):
        # High-density velvet noise: sparse +/-1 impulses smoothed by the dark filter
        ir = np.zeros(n)
        grid = 24  # ~2000 impulses/sec -> silky smooth diffusion
        n_cells = n // grid
        offsets = rng.integers(0, grid, size=n_cells)
        signs = rng.choice([-1.0, 1.0], size=n_cells)
        idx = np.arange(n_cells) * grid + offsets
        ir[idx] = signs * tail_env[idx]
        # Subtle warm early reflections
        for tap_s, tap_g in ((0.013 + 0.003 * ch, 0.35), (0.027 + 0.004 * ch, 0.22)):
            ti = n_of(tap_s)
            if ti < n:
                ir[ti] += tap_g * (1.0 if ch == 0 else -1.0)
        spec = np.fft.rfft(ir) * shape
        ir = np.fft.irfft(spec, n)
        ir /= np.sqrt(np.sum(ir ** 2)) + 1e-9

        m = x.shape[0] + n - 1
        wet = np.fft.irfft(np.fft.rfft(x[:, ch], m) * np.fft.rfft(ir, m), m)
        out[pd:pd + m, ch] += mix * wet
        out[:x.shape[0], ch] += (1.0 - mix * 0.35) * x[:, ch]
    return out


def lowpass_sweep(x, f_start, f_end):
    """Smooth 2-pole low-pass whose cutoff glides upward (for the boot swell)."""
    n = len(x)
    fc = f_start * (f_end / f_start) ** (np.arange(n) / max(n - 1, 1))
    a = np.exp(-2.0 * np.pi * fc / SR)
    y = np.zeros_like(x)
    s1 = np.zeros(2)
    s2 = np.zeros(2)
    for i in range(n):
        ai = a[i]
        bi = 1.0 - ai
        s1 = bi * x[i] + ai * s1
        s2 = bi * s1 + ai * s2
        y[i] = s2
    return y


def filter_band(st, lo=95.0, hi=4200.0):
    """Gentle FFT high-pass + smooth warm low-pass (no piercing highs)."""
    n = st.shape[0]
    f = np.fft.rfftfreq(n, 1.0 / SR)
    hp = (f / lo) ** 4 / (1.0 + (f / lo) ** 4) if lo > 0 else 1.0
    lp = 1.0 / (1.0 + (f / hi) ** 4) if hi > 0 else 1.0
    h = hp * lp
    return np.stack([np.fft.irfft(np.fft.rfft(st[:, c]) * h, n) for c in range(2)], axis=1)


def lay(*parts):
    """Mix (start_seconds, gain, stereo_signal) tuples."""
    n = max(n_of(s) + len(p) for s, _, p in parts)
    out = np.zeros((n, 2))
    for s, g, p in parts:
        i = n_of(s)
        out[i:i + len(p)] += g * p
    return out


def write(name, st, level=0.48, lo=100.0, hi=3800.0):
    st = filter_band(st, lo=lo, hi=hi)
    peak = np.max(np.abs(st)) + 1e-9
    # Subtle warm soft-knee saturation for smooth, rounded dynamics
    st = np.tanh((st / peak) * 1.10) / np.tanh(1.10) * level
    # Trim trailing near-silence
    alive = np.where(np.max(np.abs(st), axis=1) > 3e-4)[0]
    if len(alive):
        st = st[:min(len(st), alive[-1] + n_of(0.018))]
    fade = min(len(st), n_of(0.016))
    st[-fade:] *= np.linspace(1.0, 0.0, fade)[:, None]
    pcm = (np.clip(st, -1.0, 1.0) * 32767.0).astype("<i2")
    OUT.mkdir(parents=True, exist_ok=True)
    p = OUT / f"{name}.wav"
    with wave.open(str(p), "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())
    return p


# ---------------------------------------------------------------- the sound set
# Unified palette: warm, slightly mysterious E minor 9 / suspended (E, F#, G, A, B, D)
# Centered in the comfortable mid-register (240–520 Hz) with velvety highs,
# rounded 4–8 ms attacks, natural releases, and dark spatial presence.
def build():
    files = []

    # navigate (D-pad): understated, velvety low-mid pulse — comfortable after
    # hundreds of presses; felt as soft tactile motion, never chirpy or piercing.
    files.append(write("navigate", velvet_space(lay(
        (0.000, 0.55, tactile_thump(220.0, d=0.045, attack=0.0040, decay=0.015)),
        (0.001, 0.72, velvet_tone(329.63, d=0.095, attack=0.0045, decay=0.032,
                                  f_hi=1500, f_lo=520, warmth=0.45, width=0.22)),
    ), size=0.24, mix=0.16, predelay=0.008, damp=2000, lowcut=180), level=0.30, lo=130, hi=2800))

    # confirm (A): one cohesive, warm blooming electronic tone (E4 + subtle open B4 fifth)
    # over soft low-mid depth — clear, refined, deeply satisfying confirmation.
    files.append(write("confirm", velvet_space(lay(
        (0.000, 0.40, tactile_thump(196.0, d=0.055, attack=0.0045, decay=0.020)),
        (0.000, 0.52, warm_depth(164.81, d=0.28, attack=0.007, decay=0.11)),
        (0.002, 0.85, velvet_tone(329.63, d=0.52, attack=0.0065, decay=0.19,
                                  f_hi=2300, f_lo=680, warmth=0.60, width=0.34)),
        (0.006, 0.44, velvet_tone(493.88, d=0.48, attack=0.010, decay=0.17,
                                  f_hi=2400, f_lo=750, warmth=0.45, width=0.42)),
    ), size=0.72, mix=0.26, predelay=0.016, damp=2600, lowcut=160), level=0.52, lo=100, hi=3600))

    # back (B): calm, slightly darker counterpart a step lower (D4 + subtle A4),
    # settling inward with zero downward pitch sweep.
    files.append(write("back", velvet_space(lay(
        (0.000, 0.36, tactile_thump(174.6, d=0.050, attack=0.0050, decay=0.018)),
        (0.000, 0.48, warm_depth(146.83, d=0.24, attack=0.007, decay=0.09)),
        (0.002, 0.82, velvet_tone(293.66, d=0.44, attack=0.0070, decay=0.15,
                                  f_hi=1650, f_lo=520, warmth=0.50, width=0.28)),
        (0.005, 0.24, velvet_tone(440.00, d=0.36, attack=0.011, decay=0.12,
                                  f_hi=1500, f_lo=550, warmth=0.35, width=0.32)),
    ), size=0.58, mix=0.23, predelay=0.014, damp=2100, lowcut=160), level=0.44, lo=100, hi=3000))

    # toggle_on: quietly illuminating warm suspended tone (F#4 + soft B4 halo).
    files.append(write("toggle_on", velvet_space(lay(
        (0.000, 0.34, tactile_thump(220.0, d=0.045, attack=0.0040, decay=0.016)),
        (0.000, 0.40, warm_depth(185.00, d=0.20, attack=0.006, decay=0.08)),
        (0.002, 0.78, velvet_tone(369.99, d=0.38, attack=0.0060, decay=0.13,
                                  f_hi=2200, f_lo=680, warmth=0.55, width=0.34)),
        (0.006, 0.36, velvet_tone(493.88, d=0.36, attack=0.0090, decay=0.12,
                                  f_hi=2300, f_lo=740, warmth=0.40, width=0.38)),
    ), size=0.54, mix=0.22, predelay=0.013, damp=2500, lowcut=170), level=0.46, lo=110, hi=3500))

    # toggle_off: softer, warmer resting tone (E4), lamp gently dimming.
    files.append(write("toggle_off", velvet_space(lay(
        (0.000, 0.32, tactile_thump(185.0, d=0.045, attack=0.0045, decay=0.016)),
        (0.000, 0.38, warm_depth(164.81, d=0.18, attack=0.006, decay=0.07)),
        (0.002, 0.80, velvet_tone(329.63, d=0.34, attack=0.0065, decay=0.11,
                                  f_hi=1450, f_lo=480, warmth=0.45, width=0.24)),
    ), size=0.48, mix=0.20, predelay=0.012, damp=1900, lowcut=170), level=0.40, lo=110, hi=2700))

    # error: two soft, warm muted pulses (C4 + subtle B3 shadow), second gentler.
    files.append(write("error", velvet_space(lay(
        (0.000, 0.45, warm_depth(130.81, d=0.18, attack=0.006, decay=0.065)),
        (0.000, 0.80, velvet_tone(261.63, d=0.22, attack=0.006, decay=0.072,
                                  f_hi=1250, f_lo=420, warmth=0.55, width=0.20)),
        (0.000, 0.22, velvet_tone(246.94, d=0.18, attack=0.007, decay=0.055,
                                  f_hi=1000, f_lo=380, warmth=0.35, width=0.22)),
        (0.135, 0.34, warm_depth(130.81, d=0.20, attack=0.007, decay=0.072)),
        (0.135, 0.60, velvet_tone(261.63, d=0.26, attack=0.007, decay=0.085,
                                  f_hi=1080, f_lo=390, warmth=0.45, width=0.20)),
        (0.135, 0.16, velvet_tone(246.94, d=0.22, attack=0.008, decay=0.065,
                                  f_hi=900, f_lo=360, warmth=0.30, width=0.20)),
    ), size=0.50, mix=0.20, predelay=0.013, damp=1800, lowcut=150), level=0.48, lo=100, hi=2400))

    # notify (toast, full stereo kept by sfx.c): warm, slightly mysterious E sus2/min9
    # halo blooming smoothly together with dark spatial depth.
    files.append(write("notify", velvet_space(lay(
        (0.000, 0.48, warm_depth(164.81, d=0.80, attack=0.025, decay=0.36)),
        (0.000, 0.68, velvet_tone(329.63, d=1.15, attack=0.018, decay=0.42,
                                  f_hi=1950, f_lo=580, warmth=0.55, width=0.44)),
        (0.022, 0.54, velvet_tone(369.99, d=1.15, attack=0.022, decay=0.44,
                                  f_hi=2100, f_lo=620, warmth=0.50, width=0.48)),
        (0.044, 0.56, velvet_tone(493.88, d=1.25, attack=0.024, decay=0.50,
                                  f_hi=2350, f_lo=680, warmth=0.48, width=0.54)),
        (0.060, 1.00, silk_air(1.15, lo=1600, hi=4000, attack=0.16, decay=0.50, gain=0.024)),
    ), size=1.40, mix=0.34, predelay=0.024, damp=2600, lowcut=150), level=0.52, lo=90, hi=3800))

    # boot (synced to docs/ux/boot-animation.md lamp-test timeline):
    #   0.00 s: warm, atmospheric E min9 ambient pad swells through an opening filter
    #   0.90 s: green key lights -> warm B3 + F#4 electronic tone blooms in the space
    #   1.45 s: "OS" illuminates -> soft D4 + A4 harmonic layer widens the field
    #   2.20 s: yellow key lights -> signature warm E4 + B4 + soft F#5 hero tone
    pad_raw = lay(
        (0.00, 0.55, ambient_pad(82.41, 3.8, attack=1.05, decay=1.65, cents=3.5)),   # E2
        (0.00, 0.58, ambient_pad(164.81, 3.8, attack=1.10, decay=1.70, cents=4.5)),  # E3
        (0.00, 0.48, ambient_pad(246.94, 3.8, attack=1.20, decay=1.75, cents=5.5)),  # B3
        (0.00, 0.36, ambient_pad(369.99, 3.8, attack=1.35, decay=1.75, cents=6.0)),  # F#4
        (0.00, 0.28, ambient_pad(392.00, 3.8, attack=1.45, decay=1.70, cents=6.5)),  # G4
    )
    pad = lowpass_sweep(pad_raw, 220.0, 2400.0)
    files.append(write("boot", velvet_space(lay(
        (0.00, 0.78, pad),
        (0.00, 0.38, warm_depth(164.81, d=3.6, attack=0.95, decay=1.65, level=0.60)),
        # 0.90 s — green key illuminates
        (0.90, 0.46, velvet_tone(246.94, d=1.15, attack=0.014, decay=0.45,
                                 f_hi=1850, f_lo=520, warmth=0.55, width=0.42)),
        (0.91, 0.34, velvet_tone(369.99, d=1.20, attack=0.018, decay=0.48,
                                 f_hi=2100, f_lo=580, warmth=0.48, width=0.48)),
        # 1.45 s — "OS" illuminates
        (1.45, 0.44, velvet_tone(293.66, d=1.25, attack=0.016, decay=0.50,
                                 f_hi=2050, f_lo=560, warmth=0.52, width=0.48)),
        (1.47, 0.34, velvet_tone(440.00, d=1.30, attack=0.020, decay=0.55,
                                 f_hi=2300, f_lo=620, warmth=0.46, width=0.52)),
        # 2.20 s — yellow key hero tone
        (2.20, 0.46, warm_depth(164.81, d=1.60, attack=0.015, decay=0.72)),
        (2.20, 0.70, velvet_tone(329.63, d=1.85, attack=0.012, decay=0.75,
                                 f_hi=2600, f_lo=650, warmth=0.62, width=0.46)),
        (2.21, 0.58, velvet_tone(493.88, d=1.95, attack=0.016, decay=0.82,
                                 f_hi=2800, f_lo=720, warmth=0.52, width=0.54)),
        (2.23, 0.32, velvet_tone(739.99, d=1.80, attack=0.024, decay=0.76,
                                 f_hi=2600, f_lo=780, warmth=0.38, width=0.58)),
        (0.50, 1.00, silk_air(3.3, lo=1500, hi=4000, attack=1.2, decay=1.2, gain=0.028)),
    ), size=1.90, mix=0.34, predelay=0.028, damp=2600, lowcut=120), level=0.66, lo=60, hi=4000))

    # achievement (over a game, retroarch_chime.c): the notify halo a step brighter, two soft notes
    # a fourth apart, so it is heard through a game without standing in front of it. Last: the ones
    # above keep their exact samples (one stream of random numbers).
    files.append(write("achievement", velvet_space(lay(
        (0.000, 0.40, warm_depth(196.00, d=0.70, attack=0.020, decay=0.32)),
        (0.000, 0.62, velvet_tone(392.00, d=0.95, attack=0.012, decay=0.34,
                                  f_hi=2200, f_lo=640, warmth=0.52, width=0.40)),
        (0.130, 0.72, velvet_tone(523.25, d=1.15, attack=0.014, decay=0.46,
                                  f_hi=2500, f_lo=700, warmth=0.48, width=0.50)),
        (0.130, 0.80, silk_air(0.95, lo=1600, hi=4000, attack=0.12, decay=0.42, gain=0.018)),
    ), size=1.10, mix=0.28, predelay=0.020, damp=2700, lowcut=150), level=0.50, lo=95, hi=3900))
    return files


if __name__ == "__main__":
    out = build()
    for f in out:
        print(f"{f.name:16s} {f.stat().st_size // 1024} KiB")
    if "--play" in sys.argv:
        import shutil   # PipeWire, ALSA, PulseAudio (Linux) or afplay (macOS)
        player = next((p for p in ("pw-play", "aplay", "paplay", "afplay") if shutil.which(p)), None)
        if not player:
            sys.exit("--play: no audio player found (pw-play, aplay, paplay or afplay)")
        for f in out:
            print(f"playing {f.name}")
            subprocess.run([player, str(f)], check=False)
