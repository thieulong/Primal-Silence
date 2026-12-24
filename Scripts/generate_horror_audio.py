#!/usr/bin/env python3
"""
Procedural Horror Audio Synthesizer & UE5 Asset Importer for Primal Silence (Sector B).

Usage:
  1. Synthesize 23 44.1kHz 16-bit mono WAVs into /tmp/ps_audio_staging/:
       python3 Scripts/generate_horror_audio.py

  2. Import WAVs into Content/Audio/ as USoundWave .uassets + create SA_PS_Spatial3D.uasset:
       UnrealEditor-Cmd PrimalSilence.uproject -ExecutePythonScript=Scripts/generate_horror_audio.py -unattended -nop4 -nosplash
"""

import math
import os
import random
import struct
import wave

SAMPLE_RATE = 44100
TWO_PI = 2.0 * math.pi
STAGING_DIR = "/tmp/ps_audio_staging"

LOOPING_ASSETS = {
    "SFX_Flare_BurnLoop",
    "SFX_Heartbeat_Loop",
    "SFX_Raptor_BreathSniff",
    "SFX_Raptor_Breath_Close",
    "AMB_Lab_HumDrone",
}


# ---------------------------------------------------------------------------
# DSP Building Blocks (stdlib only)
# ---------------------------------------------------------------------------

def clamp(x, lo=-1.0, hi=1.0):
    if x < lo:
        return lo
    if x > hi:
        return hi
    return x


def soft_clip(samples, drive=1.5):
    inv = 1.0 / math.tanh(drive)
    return [math.tanh(s * drive) * inv for s in samples]


def normalize(samples, peak=0.92):
    m = max((abs(s) for s in samples), default=0.0)
    if m < 1e-9:
        return samples
    scale = peak / m
    return [s * scale for s in samples]


def lowpass(samples, cutoff_hz):
    rc = 1.0 / (TWO_PI * max(10.0, cutoff_hz))
    dt = 1.0 / SAMPLE_RATE
    alpha = dt / (rc + dt)
    out = [0.0] * len(samples)
    y = 0.0
    for i, x in enumerate(samples):
        y += alpha * (x - y)
        out[i] = y
    return out


def highpass(samples, cutoff_hz):
    rc = 1.0 / (TWO_PI * max(10.0, cutoff_hz))
    dt = 1.0 / SAMPLE_RATE
    alpha = rc / (rc + dt)
    out = [0.0] * len(samples)
    y = 0.0
    prev_x = 0.0
    for i, x in enumerate(samples):
        y = alpha * (y + x - prev_x)
        prev_x = x
        out[i] = y
    return out


def bandpass(samples, low_hz, high_hz):
    return lowpass(highpass(samples, low_hz), high_hz)


def biquad_bandpass(samples, center_hz, q=4.0):
    """2nd-order constant-peak-gain biquad bandpass filter for vocal tract formants."""
    w0 = TWO_PI * clamp(center_hz, 20.0, SAMPLE_RATE * 0.45) / SAMPLE_RATE
    cos_w0 = math.cos(w0)
    sin_w0 = math.sin(w0)
    alpha = sin_w0 / (2.0 * max(0.25, q))
    b0 = alpha
    b2 = -alpha
    a0 = 1.0 + alpha
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha
    ib0 = b0 / a0
    ib2 = b2 / a0
    ia1 = a1 / a0
    ia2 = a2 / a0

    n = len(samples)
    out = [0.0] * n
    x1 = x2 = y1 = y2 = 0.0
    for i in range(n):
        x0 = samples[i]
        y0 = ib0 * x0 + ib2 * x2 - ia1 * y1 - ia2 * y2
        out[i] = y0
        x2 = x1
        x1 = x0
        y2 = y1
        y1 = y0
    return out


def svf_bandpass_dynamic(samples, freq_fn, q=3.5):
    """Time-varying TPT state-variable bandpass filter for sweeping vocal formants."""
    n = len(samples)
    out = [0.0] * n
    ic1eq = 0.0
    ic2eq = 0.0
    k = 1.0 / max(0.3, q)
    inv_sr = 1.0 / SAMPLE_RATE
    for i in range(n):
        t = i * inv_sr
        fc = clamp(freq_fn(t), 35.0, SAMPLE_RATE * 0.42)
        g = math.tan(math.pi * fc * inv_sr)
        a1 = 1.0 / (1.0 + g * (g + k))
        a2 = g * a1
        a3 = g * a2
        v3 = samples[i] - ic2eq
        v1 = a1 * ic1eq + a2 * v3
        v2 = ic2eq + a2 * ic1eq + a3 * v3
        ic1eq = 2.0 * v1 - ic1eq
        ic2eq = 2.0 * v2 - ic2eq
        # Normalized bandpass output (k * v1 gives 0 dB peak gain at resonance)
        out[i] = v1 * k
    return out


def formant_bank(samples, formants):
    """Parallel trachea & chest cavity formant filter bank: [(freq_hz, q, gain), ...]."""
    n = len(samples)
    out = [0.0] * n
    for freq_hz, q, gain in formants:
        band = biquad_bandpass(samples, freq_hz, q)
        for i in range(n):
            out[i] += band[i] * gain
    return out


def glottal_pulse_train(n, f0_fn, jitter=0.055, shimmer=0.18, subharmonic=0.28, drive=2.2):
    """
    Organic sub-bass vocal fold pulse train (Rosenberg-like asymmetric glottal wave).
    Includes cycle-to-cycle pitch jitter, amplitude shimmer, subharmonic roughness,
    and nonlinear glottal waveshaping -- zero pure sine waves.
    """
    out = [0.0] * n
    phase = random.random()
    inv_sr = 1.0 / SAMPLE_RATE
    cycle_jitter = 1.0
    cycle_shimmer = 1.0
    cycle_idx = 0
    open_ratio = 0.44
    peak_ratio = 0.30
    dc_est = 0.0

    for i in range(n):
        t = i * inv_sr
        f0 = max(25.0, f0_fn(t)) * cycle_jitter
        phase += f0 * inv_sr
        if phase >= 1.0:
            phase -= int(phase)
            cycle_idx += 1
            # Organic cycle-to-cycle pitch jitter and shimmer
            cycle_jitter = 1.0 + random.uniform(-jitter, jitter)
            alt = 1.0 if (cycle_idx & 1) == 0 else (1.0 - subharmonic)
            cycle_shimmer = alt * (1.0 + random.uniform(-shimmer, shimmer))
            open_ratio = clamp(0.44 + random.uniform(-0.06, 0.06), 0.32, 0.58)
            peak_ratio = open_ratio * 0.68

        if phase < peak_ratio:
            u = phase / peak_ratio
            # Smooth glottal opening
            val = 0.5 * (1.0 - math.cos(math.pi * u))
        elif phase < open_ratio:
            u = (phase - peak_ratio) / max(1e-4, (open_ratio - peak_ratio))
            # Steep glottal closure (generates rich harmonic bite)
            val = math.cos(0.5 * math.pi * u) ** 1.4
        else:
            val = 0.0

        # Remove slow DC offset and apply harsh glottal waveshaping
        dc_est += 0.002 * (val - dc_est)
        shaped = math.tanh((val - dc_est) * drive * cycle_shimmer)
        out[i] = shaped
    return out


def make_rattle_mod(n, rate_fn, depth=0.55, jitter=0.14):
    """Organic 18-35 Hz glottal rattle / guttural chuff amplitude modulator."""
    out = [1.0] * n
    phase = random.random()
    inv_sr = 1.0 / SAMPLE_RATE
    rate_jit = 1.0
    for i in range(n):
        t = i * inv_sr
        r = max(5.0, rate_fn(t)) * rate_jit
        phase += r * inv_sr
        if phase >= 1.0:
            phase -= int(phase)
            rate_jit = 1.0 + random.uniform(-jitter, jitter)
        # Asymmetric guttural chuff pulse
        pulse = (0.5 - 0.5 * math.cos(TWO_PI * phase)) ** 1.5
        out[i] = (1.0 - depth) + depth * pulse
    return out


def add_reverb(samples, taps, decay=0.35):
    n = len(samples)
    out = list(samples)
    for delay_ms, gain in taps:
        d = int(SAMPLE_RATE * delay_ms / 1000.0)
        g = gain * decay
        for i in range(d, n):
            out[i] += samples[i - d] * g
    return out


def apply_fade(samples, fade_in_s=0.004, fade_out_s=0.015):
    n = len(samples)
    fi = min(n, int(fade_in_s * SAMPLE_RATE))
    fo = min(n, int(fade_out_s * SAMPLE_RATE))
    for i in range(fi):
        samples[i] *= i / max(1, fi)
    for i in range(fo):
        samples[n - 1 - i] *= i / max(1, fo)
    return samples


def make_seamless_loop(samples, xfade_s=0.18):
    """Crossfades the tail into the head for click-free looping."""
    xf = min(len(samples) // 4, int(xfade_s * SAMPLE_RATE))
    if xf <= 1:
        return samples
    core_len = len(samples) - xf
    out = samples[:core_len]
    for i in range(xf):
        t = i / float(xf)
        # Equal-power crossfade
        w_in = math.sin(t * math.pi * 0.5)
        w_out = math.cos(t * math.pi * 0.5)
        out[i] = out[i] * w_in + samples[core_len + i] * w_out
    return out


def write_wav(path, samples):
    n = len(samples)
    pcm = bytearray(n * 2)
    for i, s in enumerate(samples):
        val = int(clamp(s, -1.0, 1.0) * 32767.0)
        struct.pack_into("<h", pcm, i * 2, val)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(pcm)


# ---------------------------------------------------------------------------
# 23 Procedural Horror Sound Generators
# ---------------------------------------------------------------------------

def gen_footstep(duration, thump_hz, grit_gain, impact_drive, volume=0.88):
    n = int(SAMPLE_RATE * duration)
    raw = [0.0] * n
    grit = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Heel impact + toe tap
        f = thump_hz * math.exp(-t * 16.0) + 38.0
        heel = math.sin(TWO_PI * f * t) * math.exp(-t * 28.0)
        toe_t = max(0.0, t - 0.055)
        toe = math.sin(TWO_PI * (thump_hz * 1.35) * toe_t) * math.exp(-toe_t * 36.0) * (0.45 if t > 0.055 else 0.0)
        raw[i] = heel + toe
        env_g = math.exp(-t * 22.0) + (0.6 * math.exp(-toe_t * 28.0) if t > 0.055 else 0.0)
        grit[i] = random.uniform(-1.0, 1.0) * env_g
    grit = bandpass(grit, 700.0, 4200.0)
    mix = [raw[i] + grit[i] * grit_gain for i in range(n)]
    mix = add_reverb(mix, [(19, 0.25), (43, 0.16)], decay=0.5)
    mix = soft_clip(mix, impact_drive)
    return normalize(apply_fade(mix, 0.002, 0.02), volume)


def gen_flare_strike():
    n = int(SAMPLE_RATE * 0.85)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Cap friction scratch (0..0.14s)
        scratch = 0.0
        if t < 0.16:
            s_env = math.sin(math.pi * t / 0.16)
            scratch = random.uniform(-1.0, 1.0) * s_env * 0.55
        # Ignition pop + flare hiss (0.12..0.85s)
        pop = 0.0
        hiss = 0.0
        if t >= 0.11:
            pt = t - 0.11
            pop = math.sin(TWO_PI * (240.0 * math.exp(-pt * 24.0) + 60.0) * pt) * math.exp(-pt * 26.0) * 1.2
            h_env = (1.0 - math.exp(-pt * 35.0)) * math.exp(-pt * 2.8)
            crackle = 1.6 if random.random() < 0.015 else 1.0
            hiss = random.uniform(-1.0, 1.0) * h_env * crackle * 0.75
        out[i] = scratch + pop + hiss
    bright = highpass(out, 1100.0)
    low = lowpass(out, 600.0)
    mix = [bright[i] * 0.8 + low[i] * 0.7 for i in range(n)]
    return normalize(apply_fade(soft_clip(mix, 1.6), 0.003, 0.05), 0.90)


def gen_flare_burn_loop():
    xf = 0.25
    n = int(SAMPLE_RATE * (4.0 + xf))
    noise = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Flickering magnesium chemical sputter
        mod = 0.72 + 0.18 * math.sin(TWO_PI * 3.5 * t) + 0.12 * math.sin(TWO_PI * 11.3 * t + 1.1)
        pop = random.uniform(1.8, 3.2) if random.random() < 0.004 else 1.0
        noise[i] = random.uniform(-1.0, 1.0) * mod * pop
    hiss = bandpass(noise, 1400.0, 7500.0)
    body = bandpass(noise, 260.0, 950.0)
    mix = [hiss[i] * 0.78 + body[i] * 0.42 for i in range(n)]
    mix = make_seamless_loop(soft_clip(mix, 1.4), xf)
    return normalize(mix, 0.78)


def gen_tracker_beep():
    n = int(SAMPLE_RATE * 0.22)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        env = math.exp(-t * 22.0) * (1.0 - math.exp(-t * 400.0))
        sig = (
            math.sin(TWO_PI * 1920.0 * t) * 0.75
            + math.sin(TWO_PI * 3840.0 * t) * 0.25
            + math.sin(TWO_PI * 960.0 * t) * 0.15
        )
        out[i] = sig * env
    return normalize(apply_fade(out, 0.001, 0.01), 0.85)


def gen_heartbeat_loop():
    xf = 0.15
    dur = 1.15
    n = int(SAMPLE_RATE * (dur + xf))
    out = [0.0] * n
    for i in range(n):
        t = (i / SAMPLE_RATE) % dur
        # Lub at t=0.05, Dub at t=0.31
        val = 0.0
        for onset, f0, amp, dec in [(0.05, 58.0, 1.0, 16.0), (0.31, 46.0, 0.72, 18.0)]:
            dt = t - onset
            if 0.0 <= dt < 0.28:
                f = f0 * math.exp(-dt * 6.0) + 28.0
                env = (1.0 - math.exp(-dt * 95.0)) * math.exp(-dt * dec)
                val += math.sin(TWO_PI * f * dt) * env * amp
                val += random.uniform(-0.18, 0.18) * env * amp
        out[i] = val
    out = lowpass(out, 160.0)
    out = make_seamless_loop(soft_clip(out, 1.8), xf)
    return normalize(out, 0.90)


def gen_shutter_creak_slow():
    n = int(SAMPLE_RATE * 1.8)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Stick-slip metallic groan
        slip = 0.5 + 0.5 * math.sin(TWO_PI * (4.2 + 2.5 * math.sin(TWO_PI * 0.7 * t)) * t)
        freq = 165.0 + 75.0 * math.sin(TWO_PI * 0.85 * t) + 22.0 * math.sin(TWO_PI * 19.0 * t)
        phase += TWO_PI * freq / SAMPLE_RATE
        env = math.sin(math.pi * t / 1.8) ** 0.7
        sig = (
            math.sin(phase) * 0.55
            + math.sin(phase * 2.73) * 0.30
            + math.sin(phase * 4.19) * 0.18
            + random.uniform(-0.22, 0.22) * slip
        )
        out[i] = sig * env * (0.45 + 0.55 * slip)
    out = bandpass(out, 130.0, 2600.0)
    out = add_reverb(out, [(31, 0.35), (67, 0.22)], decay=0.6)
    return normalize(apply_fade(soft_clip(out, 1.7), 0.02, 0.08), 0.86)


def gen_shutter_screech_loud():
    n = int(SAMPLE_RATE * 1.4)
    out = [0.0] * n
    p1 = 0.0
    p2 = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        f1 = 780.0 + 420.0 * math.sin(TWO_PI * 1.3 * t) + 190.0 * math.sin(TWO_PI * 31.0 * t)
        f2 = 1640.0 + 310.0 * math.cos(TWO_PI * 2.1 * t)
        p1 += TWO_PI * f1 / SAMPLE_RATE
        p2 += TWO_PI * f2 / SAMPLE_RATE
        env = (1.0 - math.exp(-t * 28.0)) * math.exp(-max(0.0, t - 0.9) * 5.0)
        sig = (
            math.sin(p1 + 2.2 * math.sin(p2 * 0.5)) * 0.6
            + math.sin(p2) * 0.35
            + random.uniform(-0.45, 0.45)
        )
        out[i] = sig * env
    out = bandpass(out, 480.0, 5200.0)
    out = add_reverb(out, [(27, 0.4), (58, 0.28), (112, 0.18)], decay=0.65)
    return normalize(apply_fade(soft_clip(out, 2.2), 0.005, 0.08), 0.94)


def gen_slam_door_bang():
    n = int(SAMPLE_RATE * 1.3)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Heavy steel impact + metallic ring + latch rattle
        sub = math.sin(TWO_PI * (92.0 * math.exp(-t * 9.0) + 32.0) * t) * math.exp(-t * 7.5) * 1.3
        ring = (
            math.sin(TWO_PI * 218.0 * t) * 0.45
            + math.sin(TWO_PI * 389.0 * t) * 0.35
            + math.sin(TWO_PI * 641.0 * t) * 0.22
        ) * math.exp(-t * 9.5)
        burst = random.uniform(-1.0, 1.0) * math.exp(-t * 24.0) * 1.1
        rattle = 0.0
        if 0.09 < t < 0.38:
            rt = t - 0.09
            rattle = random.uniform(-0.4, 0.4) * abs(math.sin(TWO_PI * 24.0 * rt)) * math.exp(-rt * 8.0)
        out[i] = sub + ring + burst + rattle
    out = add_reverb(out, [(37, 0.45), (79, 0.32), (143, 0.22), (231, 0.14)], decay=0.75)
    return normalize(apply_fade(soft_clip(out, 2.4), 0.001, 0.08), 0.96)


def gen_glass_shatter():
    n = int(SAMPLE_RATE * 1.2)
    out = [0.0] * n
    # Initial impact crack
    for i in range(min(n, int(SAMPLE_RATE * 0.12))):
        t = i / SAMPLE_RATE
        out[i] += random.uniform(-1.0, 1.0) * math.exp(-t * 45.0) * 1.2
    # 28 cascading glass shards
    for s_idx in range(28):
        onset = int(SAMPLE_RATE * (0.01 + (s_idx / 28.0) ** 1.5 * 0.72 + random.uniform(0.0, 0.04)))
        f1 = random.uniform(2200.0, 6800.0)
        f2 = f1 * random.uniform(1.31, 1.77)
        amp = random.uniform(0.18, 0.55) * (1.0 - 0.55 * (s_idx / 28.0))
        dec = random.uniform(24.0, 52.0)
        length = min(n - onset, int(SAMPLE_RATE * 0.18))
        for j in range(max(0, length)):
            t = j / SAMPLE_RATE
            e = math.exp(-t * dec) * amp
            out[onset + j] += (math.sin(TWO_PI * f1 * t) + 0.5 * math.sin(TWO_PI * f2 * t)) * e
    out = highpass(out, 900.0)
    out = add_reverb(out, [(23, 0.32), (51, 0.20)], decay=0.55)
    return normalize(apply_fade(soft_clip(out, 1.6), 0.001, 0.06), 0.92)


def gen_breaker_clunk_hum():
    n = int(SAMPLE_RATE * 2.4)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Heavy breaker lever clunk (0..0.18s)
        clunk = 0.0
        if t < 0.22:
            clunk = (
                math.sin(TWO_PI * (140.0 * math.exp(-t * 18.0) + 52.0) * t) * math.exp(-t * 18.0) * 1.3
                + random.uniform(-0.8, 0.8) * math.exp(-t * 36.0)
            )
        # Electrical arc snap (0.14..0.34s)
        arc = 0.0
        if 0.12 <= t < 0.38:
            at = t - 0.12
            arc = random.uniform(-1.0, 1.0) * math.exp(-at * 14.0) * (0.5 + 0.5 * math.sin(TWO_PI * 120.0 * at)) * 0.75
        # Rising industrial transformer hum (0.15..2.4s)
        hum = 0.0
        if t >= 0.14:
            ht = t - 0.14
            ramp = 1.0 - math.exp(-ht * 2.4)
            tail = math.exp(-max(0.0, t - 1.85) * 4.0)
            f_base = 54.0 + 6.0 * ramp
            hum = (
                math.sin(TWO_PI * f_base * ht) * 0.55
                + math.sin(TWO_PI * f_base * 2.0 * ht) * 0.32
                + math.sin(TWO_PI * f_base * 3.0 * ht) * 0.16
            ) * ramp * tail * 0.85
        out[i] = clunk + arc + hum
    out = add_reverb(out, [(29, 0.30), (63, 0.18)], decay=0.5)
    return normalize(apply_fade(soft_clip(out, 1.8), 0.002, 0.12), 0.90)


def gen_extraction_grind_15s():
    dur = 15.0
    n = int(SAMPLE_RATE * dur)
    out = [0.0] * n
    p_motor = 0.0
    p_scrape = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        prog = t / dur
        # Straining hydraulic motor + gear teeth clanks + pneumatic hiss
        f_motor = 46.0 + 28.0 * prog + 6.0 * math.sin(TWO_PI * 1.4 * t)
        p_motor += TWO_PI * f_motor / SAMPLE_RATE
        f_scrape = 260.0 + 180.0 * prog + 65.0 * math.sin(TWO_PI * 6.5 * t)
        p_scrape += TWO_PI * f_scrape / SAMPLE_RATE

        motor = (
            math.sin(p_motor) * 0.55
            + math.sin(p_motor * 2.01) * 0.35
            + math.sin(p_motor * 3.03) * 0.20
        )
        scrape = math.sin(p_scrape + 1.4 * math.sin(p_motor * 2.0)) * 0.28

        # Rhythmic heavy gear clanks every 0.75s
        cycle = t % 0.75
        clank = 0.0
        if cycle < 0.14:
            clank = (
                math.sin(TWO_PI * (180.0 * math.exp(-cycle * 16.0) + 60.0) * cycle)
                + random.uniform(-0.7, 0.7)
            ) * math.exp(-cycle * 22.0) * 0.65

        # Warning klaxon undertone pulse every 2.5s
        k_cyc = t % 2.5
        klaxon = 0.0
        if k_cyc < 0.45:
            klaxon = math.sin(TWO_PI * 440.0 * t) * math.sin(math.pi * k_cyc / 0.45) * 0.18

        grit = random.uniform(-0.32, 0.32) * (0.6 + 0.4 * prog)
        env = min(1.0, t / 0.35) * min(1.0, (dur - t) / 0.45)
        out[i] = (motor + scrape + clank + klaxon + grit) * env

    out = lowpass(out, 3600.0)
    return normalize(soft_clip(out, 2.0), 0.90)


def gen_extraction_open():
    n = int(SAMPLE_RATE * 2.2)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Heavy lock disengagement thud + pneumatic air release hiss
        thud = math.sin(TWO_PI * (84.0 * math.exp(-t * 8.0) + 30.0) * t) * math.exp(-t * 6.0) * 1.2
        hiss_env = (1.0 - math.exp(-max(0.0, t - 0.12) * 18.0)) * math.exp(-max(0.0, t - 0.12) * 2.1) if t >= 0.12 else 0.0
        hiss = random.uniform(-1.0, 1.0) * hiss_env * 0.75
        chime = math.sin(TWO_PI * 520.0 * t) * math.exp(-max(0.0, t - 0.08) * 3.5) * (0.28 if t >= 0.08 else 0.0)
        out[i] = thud + hiss + chime
    out = add_reverb(out, [(41, 0.40), (89, 0.28), (157, 0.18)], decay=0.65)
    return normalize(apply_fade(soft_clip(out, 1.8), 0.002, 0.15), 0.92)


def gen_raptor_step():
    n = int(SAMPLE_RATE * 0.30)
    raw = [0.0] * n
    claw = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Muscular pad thud
        thud = math.sin(TWO_PI * (105.0 * math.exp(-t * 18.0) + 42.0) * t) * math.exp(-t * 22.0)
        # Sharp sickle-claw click on concrete at t=0.025s
        ct = t - 0.025
        c_sig = 0.0
        if ct >= 0.0:
            c_sig = (
                math.sin(TWO_PI * 2450.0 * ct) * 0.6
                + math.sin(TWO_PI * 4120.0 * ct) * 0.4
                + random.uniform(-0.8, 0.8)
            ) * math.exp(-ct * 68.0)
        raw[i] = thud * 0.9
        claw[i] = c_sig
    claw = highpass(claw, 1400.0)
    mix = [raw[i] + claw[i] * 0.85 for i in range(n)]
    mix = add_reverb(mix, [(21, 0.28), (47, 0.16)], decay=0.5)
    return normalize(apply_fade(soft_clip(mix, 1.7), 0.001, 0.02), 0.90)


def gen_raptor_breath_sniff():
    xf = 0.25
    dur = 3.2
    n = int(SAMPLE_RATE * (dur + xf))
    raw = [0.0] * n
    for i in range(n):
        t = (i / SAMPLE_RATE) % dur
        # Two sharp nostril sniffs (0.15..0.55, 0.70..1.05) + deep raspy exhale (1.35..2.75)
        breath = 0.0
        for s0, s1, amp in [(0.15, 0.50, 0.75), (0.68, 1.02, 0.85)]:
            if s0 <= t < s1:
                u = (t - s0) / (s1 - s0)
                env = math.sin(math.pi * u) ** 1.3
                breath += random.uniform(-1.0, 1.0) * env * amp
        if 1.30 <= t < 2.85:
            u = (t - 1.30) / 1.55
            env = math.sin(math.pi * u) ** 0.85
            rattle = 0.65 + 0.35 * math.sin(TWO_PI * 28.0 * t)
            throat = math.sin(TWO_PI * (78.0 - 18.0 * u) * t) * 0.35
            breath += (random.uniform(-0.9, 0.9) * rattle + throat) * env * 0.8
        raw[i] = breath
    filtered = bandpass(raw, 220.0, 2900.0)
    sub = lowpass(raw, 260.0)
    mix = [filtered[i] * 0.8 + sub[i] * 0.55 for i in range(n)]
    mix = make_seamless_loop(soft_clip(mix, 1.5), xf)
    return normalize(mix, 0.82)


def gen_raptor_lockon_hiss():
    """
    ~1.8s: Low guttural chest rumble (70-110 Hz) layered with raspy breathy air-hiss
    bursts and subtle organic clicking throat clicks -- eerie, menacing, zero whistle.
    """
    dur = 1.8
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # 1. Sub-bass vocal fold chest rumble (72-108 Hz) with organic pitch jitter
    glottal = glottal_pulse_train(
        n,
        f0_fn=lambda t: 102.0 - 24.0 * (t / dur) + 7.5 * math.sin(TWO_PI * 1.9 * t),
        jitter=0.065,
        shimmer=0.22,
        subharmonic=0.34,
        drive=2.4,
    )
    rattle = make_rattle_mod(n, lambda t: 21.0 + 7.0 * (t / dur), depth=0.58, jitter=0.18)

    chest_src = [0.0] * n
    breath_src = [0.0] * n
    click_src = [0.0] * n

    # Throat click onset times (subtle organic cartilaginous clicks before & during hiss)
    click_times = (0.04, 0.11, 0.19, 0.42, 0.96, 1.38)

    for i in range(n):
        t = i * inv_sr
        u = t / dur
        # Swelling predatory chest rumble envelope
        rumble_env = (1.0 - math.exp(-t * 9.0)) * math.exp(-max(0.0, t - 1.15) * 3.4)
        chest_src[i] = (glottal[i] * 0.85 + random.uniform(-0.35, 0.35)) * rumble_env * rattle[i]

        # Two overlapping raspy breathy air-hiss bursts (0.14..0.85s and 0.72..1.65s)
        b1 = math.sin(math.pi * clamp((t - 0.14) / 0.72, 0.0, 1.0)) ** 1.2 if 0.14 <= t <= 0.86 else 0.0
        b2 = math.sin(math.pi * clamp((t - 0.68) / 0.96, 0.0, 1.0)) ** 0.95 if 0.68 <= t <= 1.64 else 0.0
        hiss_env = clamp(b1 * 0.85 + b2 * 1.0, 0.0, 1.0)
        # Turbulent air rush modulated by glottal chuff
        breath_src[i] = random.uniform(-1.0, 1.0) * hiss_env * (0.55 + 0.45 * rattle[i])

        # Subtle organic throat clicks (short damped broadband noise impulses, zero sine whistle)
        c_val = 0.0
        for ct in click_times:
            dt = t - ct
            if 0.0 <= dt < 0.016:
                c_val += random.uniform(-1.0, 1.0) * math.exp(-dt * 260.0) * (1.0 - math.exp(-dt * 1800.0))
        click_src[i] = c_val

    # Shape vocal fold rumble through trachea & chest cavity formants
    chest_formants = formant_bank(chest_src, [
        (140.0, 2.8, 1.35),
        (380.0, 3.2, 0.85),
        (820.0, 3.6, 0.42),
    ])
    sub_body = lowpass(chest_src, 130.0)

    # Shape breath turbulence through throat/mouth formants + high-passed air rush
    hiss_formants = formant_bank(breath_src, [
        (380.0, 2.2, 0.35),
        (820.0, 2.6, 0.72),
        (2100.0, 2.4, 0.88),
    ])
    air_rush = bandpass(breath_src, 2200.0, 5600.0)

    # Shape throat clicks through cartilaginous trachea resonance (no high whistle)
    clicks = formant_bank(click_src, [
        (680.0, 4.5, 0.75),
        (1450.0, 5.0, 0.55),
    ])

    mix = [
        sub_body[i] * 0.42
        + chest_formants[i] * 0.85
        + hiss_formants[i] * 1.45
        + air_rush[i] * 0.95
        + clicks[i] * 1.10
        for i in range(n)
    ]
    mix = add_reverb(mix, [(29, 0.34), (67, 0.22), (118, 0.12)], decay=0.58)
    return normalize(apply_fade(soft_clip(mix, 1.9), 0.006, 0.12), 0.92)


def gen_raptor_chase_shriek():
    """
    ~1.4s: Explosive deep throaty predator snarl/roar-bark -- sudden sub-bass chest punch
    (65-140 Hz) + harsh raspy mid-growl (300-900 Hz formant sweep downward) + ragged
    breathy hiss tail. Zero electronic siren.
    """
    dur = 1.4
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Primary sub-bass vocal fold pulse train (bursting at ~132 Hz, plunging to ~66 Hz)
    glottal_main = glottal_pulse_train(
        n,
        f0_fn=lambda t: 66.0 + 68.0 * math.exp(-t * 2.8) + 8.0 * math.sin(TWO_PI * 5.2 * t),
        jitter=0.075,
        shimmer=0.25,
        subharmonic=0.42,
        drive=2.8,
    )
    # Ventricular / false vocal fold sub-growl layer (55-92 Hz) for thick predatory roar
    glottal_sub = glottal_pulse_train(
        n,
        f0_fn=lambda t: 56.0 + 36.0 * math.exp(-t * 2.4),
        jitter=0.09,
        shimmer=0.28,
        subharmonic=0.48,
        drive=2.5,
    )
    rattle = make_rattle_mod(n, lambda t: 32.0 - 11.0 * (t / dur), depth=0.62, jitter=0.20)

    roar_src = [0.0] * n
    punch_src = [0.0] * n
    breath_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Explosive bark/roar attack, sustained snarl body, rapid vocal cutoff around 0.95s
        roar_env = (1.0 - math.exp(-t * 55.0)) * math.exp(-max(0.0, t - 0.62) * 3.8)
        # Sudden chest punch transient at onset (0..0.22s)
        punch_env = (1.0 - math.exp(-t * 140.0)) * math.exp(-t * 11.5)
        punch_src[i] = (glottal_sub[i] * 1.1 + random.uniform(-0.85, 0.85)) * punch_env

        # Harsh vocal fold + turbulent throat noise mixture
        vocal = (glottal_main[i] * 0.72 + glottal_sub[i] * 0.48 + random.uniform(-0.48, 0.48))
        roar_src[i] = vocal * roar_env * rattle[i]

        # Ragged breathy hiss tail carrying from mid-roar through 1.4s
        hiss_env = (1.0 - math.exp(-t * 18.0)) * math.exp(-max(0.0, t - 0.85) * 3.6)
        tail_boost = 0.55 + 0.65 * clamp((t - 0.45) / 0.45, 0.0, 1.0)
        breath_src[i] = random.uniform(-1.0, 1.0) * hiss_env * tail_boost * (0.5 + 0.5 * rattle[i])

    # Dynamic downward formant sweep (880 Hz -> 310 Hz) simulating jaw opening into deep snarl
    mid_growl_sweep = svf_bandpass_dynamic(
        roar_src,
        freq_fn=lambda t: 310.0 + 580.0 * math.exp(-t * 2.3),
        q=3.2,
    )
    # Secondary rasp formant sweep (2100 Hz -> 820 Hz)
    rasp_sweep = svf_bandpass_dynamic(
        roar_src,
        freq_fn=lambda t: 820.0 + 1300.0 * math.exp(-t * 2.6),
        q=2.8,
    )
    # Fixed chest & trachea cavity resonance
    chest_cav = formant_bank(roar_src, [
        (140.0, 2.6, 1.45),
        (380.0, 3.0, 0.90),
        (820.0, 3.4, 0.55),
    ])
    chest_punch = lowpass(punch_src, 145.0)

    # Breath tail formants + high-passed air rush
    breath_body = formant_bank(breath_src, [
        (820.0, 2.2, 0.65),
        (2100.0, 2.0, 0.82),
    ])
    breath_air = bandpass(breath_src, 2200.0, 5400.0)

    mix = [
        chest_punch[i] * 0.65
        + chest_cav[i] * 0.85
        + mid_growl_sweep[i] * 1.75
        + rasp_sweep[i] * 1.35
        + breath_body[i] * 1.25
        + breath_air[i] * 0.85
        for i in range(n)
    ]
    mix = add_reverb(mix, [(31, 0.40), (71, 0.28), (132, 0.18)], decay=0.65)
    return normalize(apply_fade(soft_clip(mix, 2.4), 0.003, 0.10), 0.96)


def gen_raptor_flinch_recoil():
    """
    ~1.1s: Sharp startled guttural snort/hiss-grunt recoiling downward in pitch
    with heavy breath expulsion and multi-formant (240/620/1450 Hz) throat rasp.
    """
    dur = 1.1
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Startled vocal fold grunt plunging rapidly from 128 Hz -> 56 Hz
    glottal = glottal_pulse_train(
        n,
        f0_fn=lambda t: 56.0 + 72.0 * math.exp(-t * 5.0),
        jitter=0.085,
        shimmer=0.26,
        subharmonic=0.42,
        drive=2.7,
    )
    glottal_sub = glottal_pulse_train(
        n,
        f0_fn=lambda t: 55.0 + 28.0 * math.exp(-t * 4.5),
        jitter=0.09,
        shimmer=0.28,
        subharmonic=0.46,
        drive=2.5,
    )
    rattle = make_rattle_mod(n, lambda t: 32.0 - 11.0 * (t / dur), depth=0.64, jitter=0.22)

    grunt_src = [0.0] * n
    snort_breath = [0.0] * n
    scuff_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Sharp startled guttural grunt (0..0.50s)
        g_env = (1.0 - math.exp(-t * 90.0)) * math.exp(-t * 5.2)
        grunt_src[i] = (
            glottal[i] * 0.72
            + glottal_sub[i] * 0.42
            + random.uniform(-0.52, 0.52)
        ) * g_env * rattle[i]

        # Heavy startled breath expulsion / snort-hiss
        b1 = (1.0 - math.exp(-t * 95.0)) * math.exp(-t * 6.8)
        b2 = (
            math.sin(math.pi * clamp((t - 0.17) / 0.80, 0.0, 1.0)) ** 1.15
            if 0.17 <= t <= 0.97
            else 0.0
        )
        snort_breath[i] = random.uniform(-1.0, 1.0) * (b1 * 0.95 + b2 * 0.82) * (0.50 + 0.50 * rattle[i])

        # Heavy scrambling claw/foot recoil scuffs on concrete
        sc = 0.0
        for st, amp in ((0.19, 0.78), (0.40, 0.65), (0.63, 0.48)):
            dt = t - st
            if 0.0 <= dt < 0.075:
                sc += random.uniform(-1.0, 1.0) * math.exp(-dt * 42.0) * amp
        scuff_src[i] = sc

    # Downward vocal tract sweep for startled recoil grunt
    grunt_sweep = svf_bandpass_dynamic(
        grunt_src,
        freq_fn=lambda t: 280.0 + 640.0 * math.exp(-t * 4.4),
        q=3.0,
    )
    grunt_formants = formant_bank(grunt_src, [
        (240.0, 2.6, 1.35),
        (620.0, 3.0, 0.95),
        (1450.0, 3.2, 0.62),
    ])
    sub_chest = lowpass(grunt_src, 130.0)

    # Heavy breath expulsion through nasal/throat formants + high-passed air rush
    breath_formants = formant_bank(snort_breath, [
        (240.0, 2.2, 0.42),
        (620.0, 2.5, 0.82),
        (1450.0, 2.4, 0.92),
    ])
    breath_air = bandpass(snort_breath, 1900.0, 5400.0)

    scuff_low = lowpass(scuff_src, 280.0)
    scuff_grit = bandpass(scuff_src, 1400.0, 4400.0)

    mix = [
        sub_chest[i] * 0.52
        + grunt_formants[i] * 0.95
        + grunt_sweep[i] * 0.95
        + breath_formants[i] * 0.82
        + breath_air[i] * 0.55
        + scuff_low[i] * 0.48
        + scuff_grit[i] * 0.42
        for i in range(n)
    ]
    mix = add_reverb(mix, [(24, 0.30), (54, 0.19)], decay=0.52)
    return normalize(apply_fade(soft_clip(mix, 2.15), 0.003, 0.09), 0.93)


def gen_raptor_door_ram():
    n = int(SAMPLE_RATE * 1.1)
    out = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Heavy meaty impact + steel bulkhead boom + frustrated growl
        boom = math.sin(TWO_PI * (78.0 * math.exp(-t * 10.0) + 30.0) * t) * math.exp(-t * 8.0) * 1.4
        metal = (
            math.sin(TWO_PI * 195.0 * t) * 0.45
            + math.sin(TWO_PI * 342.0 * t) * 0.30
        ) * math.exp(-t * 10.0)
        crash = random.uniform(-1.0, 1.0) * math.exp(-t * 22.0) * 0.95
        snarl = 0.0
        if t >= 0.08:
            st = t - 0.08
            snarl = math.sin(TWO_PI * (145.0 - 30.0 * st) * st + 2.0 * math.sin(TWO_PI * 42.0 * st)) * math.exp(-st * 3.5) * 0.45
        out[i] = boom + metal + crash + snarl
    out = add_reverb(out, [(31, 0.40), (69, 0.25)], decay=0.65)
    return normalize(apply_fade(soft_clip(out, 2.4), 0.001, 0.08), 0.96)


def gen_raptor_capture_jumpscare():
    """
    ~1.6s: Visceral close-range deep predator lunge-roar & jaw snap -- heavy sub-bass
    impact (55-120 Hz), layered raspy snarl, wet jaw-snap transient, and terrifying
    low resonant growl.
    """
    dur = 1.6
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Primary deep lunge-roar vocal fold pulse train (118 Hz plunging to 58 Hz)
    glottal_a = glottal_pulse_train(
        n,
        f0_fn=lambda t: 58.0 + 60.0 * math.exp(-t * 2.1) + 6.5 * math.sin(TWO_PI * 4.3 * t),
        jitter=0.08,
        shimmer=0.28,
        subharmonic=0.45,
        drive=3.0,
    )
    # Deeper sub-harmonic ventricular growl (55-82 Hz) for overwhelming close-range dread
    glottal_b = glottal_pulse_train(
        n,
        f0_fn=lambda t: 55.0 + 27.0 * math.exp(-t * 1.8),
        jitter=0.095,
        shimmer=0.30,
        subharmonic=0.50,
        drive=2.8,
    )
    rattle = make_rattle_mod(n, lambda t: 28.0 - 9.0 * (t / dur), depth=0.65, jitter=0.22)

    impact_src = [0.0] * n
    snarl_src = [0.0] * n
    jaw_bone = [0.0] * n
    jaw_wet = [0.0] * n
    breath_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # 1. Heavy sub-bass lunge impact (0..0.45s)
        imp_env = (1.0 - math.exp(-t * 180.0)) * math.exp(-t * 6.5)
        impact_src[i] = (glottal_b[i] * 1.2 + random.uniform(-0.9, 0.9)) * imp_env

        # 2. Layered ferocious raspy snarl + terrifying low resonant growl tail
        snarl_env = (1.0 - math.exp(-t * 65.0)) * math.exp(-max(0.0, t - 0.92) * 3.4)
        snarl_src[i] = (
            glottal_a[i] * 0.70
            + glottal_b[i] * 0.58
            + random.uniform(-0.55, 0.55)
        ) * snarl_env * rattle[i]

        # 3. Wet jaw-snap transient at t=0.13s (main bite) + t=0.168s (tooth clack)
        jb = 0.0
        jw = 0.0
        for jt, amp in ((0.13, 1.35), (0.168, 0.72)):
            dt = t - jt
            if 0.0 <= dt < 0.06:
                jb += random.uniform(-1.0, 1.0) * math.exp(-dt * 95.0) * amp
            if 0.0 <= dt < 0.14:
                # Rapid wet splatter micro-transients
                splat = 1.8 if random.random() < 0.09 else 0.65
                jw += random.uniform(-1.0, 1.0) * math.exp(-dt * 26.0) * splat * amp
        jaw_bone[i] = jb
        jaw_wet[i] = jw

        # 4. Close-range ragged predatory breath rush
        b_env = (1.0 - math.exp(-t * 24.0)) * math.exp(-max(0.0, t - 0.95) * 3.2)
        breath_src[i] = random.uniform(-1.0, 1.0) * b_env * (0.48 + 0.52 * rattle[i])

    # Sub-bass chest impact & low resonant floor
    sub_impact = lowpass(impact_src, 125.0)
    sub_growl = lowpass(snarl_src, 145.0)

    # Full trachea & chest cavity multi-formant bank (240/620/1450 Hz + upper rasp)
    snarl_formants = formant_bank(snarl_src, [
        (240.0, 2.5, 1.55),
        (620.0, 2.9, 1.15),
        (1450.0, 3.0, 0.85),
        (2350.0, 2.6, 0.42),
    ])
    # Sweeping jaw/mouth cavity roar (940 Hz -> 260 Hz)
    roar_sweep = svf_bandpass_dynamic(
        snarl_src,
        freq_fn=lambda t: 260.0 + 680.0 * math.exp(-t * 2.0),
        q=3.0,
    )

    # Jaw-snap bone crack + wet fleshy snap
    snap_crack = bandpass(jaw_bone, 480.0, 3100.0)
    snap_thud = lowpass(jaw_bone, 280.0)
    snap_wet = bandpass(jaw_wet, 1600.0, 5600.0)

    # Breath turbulence
    breath_air = bandpass(breath_src, 1800.0, 5200.0)

    mix = [
        sub_impact[i] * 0.55
        + sub_growl[i] * 0.35
        + snarl_formants[i] * 1.15
        + roar_sweep[i] * 1.85
        + snap_crack[i] * 2.60
        + snap_thud[i] * 1.00
        + snap_wet[i] * 1.80
        + breath_air[i] * 1.10
        for i in range(n)
    ]
    mix = add_reverb(mix, [(27, 0.42), (63, 0.30), (124, 0.20)], decay=0.68)
    return normalize(apply_fade(soft_clip(mix, 2.2), 0.001, 0.12), 0.98)


def gen_raptor_clawstep_walk():
    """
    ~0.22s: Crisp hard keratin claw-click transient on wet concrete
    (2.4-5.5 kHz sharp tap + subtle damp pad thud at 140 Hz). Zero pure sine tones.
    """
    dur = 0.22
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    pad_src = [0.0] * n
    claw_src = [0.0] * n
    wet_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Subtle damp fleshy pad thud on concrete (0.0..0.09s)
        pad_env = (1.0 - math.exp(-t * 160.0)) * math.exp(-t * 34.0)
        pad_src[i] = random.uniform(-1.0, 1.0) * pad_env

        # Crisp keratin sickle-claw click (t=0.010s) + lighter secondary toe tap (t=0.038s)
        c = 0.0
        for ct, amp, dec in ((0.010, 1.0, 175.0), (0.038, 0.46, 220.0)):
            dt = t - ct
            if 0.0 <= dt < 0.035:
                c += random.uniform(-1.0, 1.0) * (1.0 - math.exp(-dt * 2400.0)) * math.exp(-dt * dec) * amp
        claw_src[i] = c

        # Subtle wet concrete micro-splash/grit tail (0.008..0.11s)
        if t >= 0.008:
            wt = t - 0.008
            splat = 1.65 if random.random() < 0.06 else 0.70
            wet_src[i] = random.uniform(-1.0, 1.0) * math.exp(-wt * 36.0) * splat

    pad_thud = formant_bank(pad_src, [
        (140.0, 2.2, 1.40),
        (82.0, 1.8, 0.65),
    ])
    pad_low = lowpass(pad_src, 190.0)

    # Hard keratin click resonances in 2.4-5.5 kHz
    claw_click = formant_bank(claw_src, [
        (2650.0, 4.2, 1.15),
        (3850.0, 4.6, 1.05),
        (5150.0, 4.2, 0.78),
    ])
    claw_band = bandpass(claw_src, 2400.0, 5500.0)
    wet_grit = bandpass(wet_src, 1800.0, 5200.0)

    mix = [
        pad_thud[i] * 0.72
        + pad_low[i] * 0.42
        + claw_click[i] * 1.45
        + claw_band[i] * 0.95
        + wet_grit[i] * 0.32
        for i in range(n)
    ]
    mix = add_reverb(mix, [(17, 0.26), (39, 0.16)], decay=0.48)
    return normalize(apply_fade(soft_clip(mix, 1.65), 0.001, 0.018), 0.88)


def gen_raptor_clawstep_run():
    """
    ~0.28s: Heavy rapid claw scrape + weighty concrete foot-thud
    (70-160 Hz punch + gritty 1.8-4.8 kHz claw drag). Zero pure sine tones.
    """
    dur = 0.28
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    thud_src = [0.0] * n
    scrape_src = [0.0] * n
    flick_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Weighty predator foot-thud punch (0.0..0.14s)
        thud_env = (1.0 - math.exp(-t * 210.0)) * math.exp(-t * 24.0)
        thud_src[i] = random.uniform(-1.0, 1.0) * thud_env

        # Hard initial claw strike + gritty concrete claw-drag scrape (0.006..0.18s)
        sc = 0.0
        if 0.006 <= t < 0.045:
            dt = t - 0.006
            sc += random.uniform(-1.0, 1.0) * math.exp(-dt * 120.0) * 1.35
        if 0.020 <= t < 0.175:
            u = (t - 0.020) / 0.155
            drag_env = math.sin(math.pi * u) ** 0.75
            # Irregular concrete grain roughness during claw skid
            grain = 1.9 if random.random() < 0.12 else 0.72
            sc += random.uniform(-1.0, 1.0) * drag_env * grain * 0.95
        scrape_src[i] = sc

        # Rapid push-off claw flick on concrete at t=0.165s
        ft = t - 0.165
        if 0.0 <= ft < 0.032:
            flick_src[i] = random.uniform(-1.0, 1.0) * math.exp(-ft * 165.0) * 0.85

    # 70-160 Hz weighty concrete punch
    thud_punch = formant_bank(thud_src, [
        (82.0, 2.0, 1.45),
        (142.0, 2.4, 1.15),
    ])
    thud_sub = lowpass(thud_src, 160.0)

    # 1.8-4.8 kHz gritty claw drag + keratin bite
    scrape_formants = formant_bank(scrape_src, [
        (2100.0, 3.4, 1.10),
        (3350.0, 3.8, 1.05),
        (4550.0, 3.6, 0.75),
    ])
    scrape_band = bandpass(scrape_src, 1800.0, 4800.0)
    flick_band = bandpass(flick_src, 2200.0, 5000.0)

    mix = [
        thud_punch[i] * 1.05
        + thud_sub[i] * 0.78
        + scrape_formants[i] * 1.15
        + scrape_band[i] * 1.05
        + flick_band[i] * 0.85
        for i in range(n)
    ]
    mix = add_reverb(mix, [(21, 0.30), (47, 0.18), (83, 0.10)], decay=0.55)
    return normalize(apply_fade(soft_clip(mix, 1.95), 0.001, 0.022), 0.94)


def gen_raptor_breath_close():
    """
    ~3.2s seamless loop (bLooping=True): Deep, wet, raspy rhythmic close-range
    breathing & low throat rumble (65-120 Hz chest resonance + wet exhale turbulence)
    for eerie stalking within 10m. Zero pure sine tones.
    """
    xf = 0.25
    dur = 3.2
    n = int(SAMPLE_RATE * (dur + xf))
    inv_sr = 1.0 / SAMPLE_RATE

    # Deep sub-bass chest/throat rumble during exhale (65-115 Hz)
    glottal = glottal_pulse_train(
        n,
        f0_fn=lambda t: 94.0 - 22.0 * ((t % dur) / dur) + 12.0 * math.sin(TWO_PI * (t % dur) / dur),
        jitter=0.07,
        shimmer=0.24,
        subharmonic=0.38,
        drive=2.3,
    )
    rattle = make_rattle_mod(n, lambda t: 21.0 + 4.5 * math.sin(TWO_PI * 0.65 * t), depth=0.58, jitter=0.18)

    inhale_src = [0.0] * n
    exhale_turb = [0.0] * n
    chest_src = [0.0] * n
    wet_src = [0.0] * n

    for i in range(n):
        t = (i * inv_sr) % dur
        # Phase 1: Deep wet raspy nostril/trachea inhale (0.08..1.24s)
        if 0.08 <= t < 1.24:
            u = (t - 0.08) / 1.16
            in_env = (math.sin(math.pi * u) ** 1.15)
            inhale_src[i] = random.uniform(-1.0, 1.0) * in_env * (0.68 + 0.32 * rattle[i])
            if random.random() < 0.007:
                wet_src[i] += random.uniform(-1.0, 1.0) * in_env * 2.2

        # Phase 2: Heavy close-range wet exhale + low chest rumble (1.36..3.02s)
        if 1.36 <= t < 3.02:
            u = (t - 1.36) / 1.66
            ex_env = (math.sin(math.pi * u) ** 0.85)
            chest_src[i] = (glottal[i] * 0.85 + random.uniform(-0.32, 0.32)) * ex_env * rattle[i]
            exhale_turb[i] = random.uniform(-1.0, 1.0) * ex_env * (0.48 + 0.52 * rattle[i])
            if random.random() < 0.011:
                wet_src[i] += random.uniform(-1.0, 1.0) * ex_env * 2.4

    # 65-120 Hz chest resonance + throat formants
    chest_sub = lowpass(chest_src, 120.0)
    chest_formants = formant_bank(chest_src, [
        (92.0, 2.4, 1.45),
        (240.0, 2.8, 0.82),
        (620.0, 3.0, 0.45),
    ])

    inhale_f = formant_bank(inhale_src, [
        (320.0, 2.2, 0.55),
        (780.0, 2.5, 0.82),
        (1950.0, 2.4, 0.72),
    ])
    exhale_f = formant_bank(exhale_turb, [
        (240.0, 2.2, 0.52),
        (620.0, 2.4, 0.85),
        (1450.0, 2.2, 0.90),
    ])
    exhale_air = bandpass(exhale_turb, 1600.0, 4400.0)
    wet_bubbles = bandpass(wet_src, 950.0, 3400.0)

    mix = [
        chest_sub[i] * 0.62
        + chest_formants[i] * 0.92
        + inhale_f[i] * 0.78
        + exhale_f[i] * 1.15
        + exhale_air[i] * 0.62
        + wet_bubbles[i] * 0.58
        for i in range(n)
    ]
    mix = make_seamless_loop(soft_clip(mix, 1.6), xf)
    return normalize(mix, 0.86)


def gen_raptor_ambient_hiss():
    """
    ~1.3s: Low searching breathy hiss + subtle predatory throat clicks.
    Zero pure sine tones.
    """
    dur = 1.3
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    glottal = glottal_pulse_train(
        n,
        f0_fn=lambda t: 88.0 - 16.0 * (t / dur),
        jitter=0.07,
        shimmer=0.22,
        subharmonic=0.35,
        drive=2.1,
    )
    rattle = make_rattle_mod(n, lambda t: 20.0 + 5.0 * (t / dur), depth=0.52, jitter=0.18)

    hiss_src = [0.0] * n
    low_src = [0.0] * n
    click_src = [0.0] * n
    click_times = (0.05, 0.14, 0.27, 0.72, 1.04)

    for i in range(n):
        t = i * inv_sr
        # Subtle low searching chest undertone
        low_env = (1.0 - math.exp(-t * 10.0)) * math.exp(-max(0.0, t - 0.75) * 3.8)
        low_src[i] = (glottal[i] * 0.75 + random.uniform(-0.30, 0.30)) * low_env * rattle[i]

        # Breathy searching hiss wave (0.10..1.18s)
        h1 = math.sin(math.pi * clamp((t - 0.08) / 0.56, 0.0, 1.0)) ** 1.1 if 0.08 <= t <= 0.64 else 0.0
        h2 = math.sin(math.pi * clamp((t - 0.44) / 0.76, 0.0, 1.0)) ** 1.0 if 0.44 <= t <= 1.20 else 0.0
        h_env = clamp(h1 * 0.80 + h2 * 0.95, 0.0, 1.0)
        hiss_src[i] = random.uniform(-1.0, 1.0) * h_env * (0.58 + 0.42 * rattle[i])

        # Subtle predatory throat clicks (damped broadband impulses)
        c = 0.0
        for ct in click_times:
            dt = t - ct
            if 0.0 <= dt < 0.015:
                c += random.uniform(-1.0, 1.0) * math.exp(-dt * 280.0) * (1.0 - math.exp(-dt * 1900.0))
        click_src[i] = c

    low_chest = formant_bank(low_src, [
        (125.0, 2.6, 1.15),
        (260.0, 3.0, 0.68),
    ])
    hiss_formants = formant_bank(hiss_src, [
        (320.0, 2.2, 0.38),
        (780.0, 2.6, 0.78),
        (1950.0, 2.4, 0.92),
    ])
    hiss_air = bandpass(hiss_src, 2000.0, 5200.0)
    clicks = formant_bank(click_src, [
        (720.0, 4.6, 0.85),
        (1650.0, 5.0, 0.65),
    ])

    mix = [
        low_chest[i] * 0.62
        + hiss_formants[i] * 1.35
        + hiss_air[i] * 0.88
        + clicks[i] * 1.15
        for i in range(n)
    ]
    mix = add_reverb(mix, [(26, 0.32), (61, 0.20)], decay=0.52)
    return normalize(apply_fade(soft_clip(mix, 1.75), 0.006, 0.10), 0.88)


def gen_raptor_search_snarl():
    """
    ~1.5s: Low guttural searching huff-snarl (80-260 Hz raspy growl bursts).
    Zero pure sine tones.
    """
    dur = 1.5
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Two-burst low guttural vocal fold growl (82-152 Hz)
    glottal_a = glottal_pulse_train(
        n,
        f0_fn=lambda t: 118.0 - 28.0 * (t / dur) + 18.0 * math.sin(TWO_PI * 1.5 * t),
        jitter=0.08,
        shimmer=0.25,
        subharmonic=0.44,
        drive=2.7,
    )
    glottal_b = glottal_pulse_train(
        n,
        f0_fn=lambda t: 82.0 + 16.0 * math.exp(-t * 2.0),
        jitter=0.09,
        shimmer=0.26,
        subharmonic=0.48,
        drive=2.5,
    )
    rattle = make_rattle_mod(n, lambda t: 25.0 - 4.0 * (t / dur), depth=0.64, jitter=0.20)

    growl_src = [0.0] * n
    huff_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Two rhythmic searching huff-snarl bursts: 0.04..0.68s and 0.60..1.40s
        e1 = math.sin(math.pi * clamp((t - 0.04) / 0.64, 0.0, 1.0)) ** 0.85 if 0.04 <= t <= 0.68 else 0.0
        e2 = math.sin(math.pi * clamp((t - 0.60) / 0.80, 0.0, 1.0)) ** 0.80 if 0.60 <= t <= 1.40 else 0.0
        env = clamp(e1 * 0.92 + e2 * 1.0, 0.0, 1.0)

        growl_src[i] = (
            glottal_a[i] * 0.68
            + glottal_b[i] * 0.52
            + random.uniform(-0.46, 0.46)
        ) * env * rattle[i]

        # Heavy nasal huff bursts at the onset of each snarl
        h1 = (1.0 - math.exp(-max(0.0, t - 0.03) * 65.0)) * math.exp(-max(0.0, t - 0.03) * 5.2) if t >= 0.03 else 0.0
        h2 = (1.0 - math.exp(-max(0.0, t - 0.59) * 55.0)) * math.exp(-max(0.0, t - 0.59) * 4.2) if t >= 0.59 else 0.0
        huff_src[i] = random.uniform(-1.0, 1.0) * (h1 * 0.85 + h2 * 0.95) * (0.52 + 0.48 * rattle[i])

    # Strong 80-260 Hz guttural growl body + raspy throat formants
    growl_low = formant_bank(growl_src, [
        (115.0, 2.2, 1.50),
        (225.0, 2.6, 1.35),
        (620.0, 3.0, 0.85),
        (1450.0, 3.2, 0.48),
    ])
    growl_sweep = svf_bandpass_dynamic(
        growl_src,
        freq_fn=lambda t: 210.0 + 280.0 * (0.5 + 0.5 * math.sin(TWO_PI * 1.45 * t)),
        q=2.8,
    )
    sub_floor = lowpass(growl_src, 145.0)
    huff_f = formant_bank(huff_src, [
        (340.0, 2.2, 0.55),
        (820.0, 2.5, 0.82),
        (1850.0, 2.4, 0.72),
    ])
    huff_air = bandpass(huff_src, 1900.0, 4800.0)

    mix = [
        sub_floor[i] * 0.55
        + growl_low[i] * 1.05
        + growl_sweep[i] * 1.15
        + huff_f[i] * 0.88
        + huff_air[i] * 0.52
        for i in range(n)
    ]
    mix = add_reverb(mix, [(29, 0.34), (67, 0.22), (115, 0.12)], decay=0.58)
    return normalize(apply_fade(soft_clip(mix, 2.1), 0.005, 0.10), 0.92)


def gen_raptor_curious_click():
    """
    ~0.9s: Distinct reptilian throat clicks & low inquisitive chuff for
    SuspiciousLockOn head-tilt. Zero pure sine tones.
    """
    dur = 0.90
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Low inquisitive throat chuff/murmur (slight upward inflection 82 -> 114 Hz)
    glottal = glottal_pulse_train(
        n,
        f0_fn=lambda t: 82.0 + 32.0 * clamp((t - 0.44) / 0.36, 0.0, 1.0),
        jitter=0.065,
        shimmer=0.20,
        subharmonic=0.32,
        drive=2.2,
    )
    rattle = make_rattle_mod(n, lambda t: 24.0 + 6.0 * (t / dur), depth=0.55, jitter=0.16)

    click_src = [0.0] * n
    chuff_src = [0.0] * n
    air_src = [0.0] * n

    # Distinctive 4-click reptilian cadence before head-tilt chuff
    clicks_spec = (
        (0.055, 0.95, 240.0),
        (0.165, 1.15, 210.0),
        (0.300, 0.85, 250.0),
        (0.415, 1.05, 225.0),
    )

    for i in range(n):
        t = i * inv_sr
        c = 0.0
        for ct, amp, dec in clicks_spec:
            dt = t - ct
            if 0.0 <= dt < 0.024:
                c += random.uniform(-1.0, 1.0) * (1.0 - math.exp(-dt * 2200.0)) * math.exp(-dt * dec) * amp
        click_src[i] = c

        # Low inquisitive chuff/murmur (0.45..0.84s)
        if 0.45 <= t < 0.84:
            u = (t - 0.45) / 0.39
            env = math.sin(math.pi * u) ** 0.9
            chuff_src[i] = (glottal[i] * 0.82 + random.uniform(-0.35, 0.35)) * env * rattle[i]
            air_src[i] = random.uniform(-1.0, 1.0) * env * (0.55 + 0.45 * rattle[i])

    # Hollow woody/cartilaginous reptilian trachea clicks
    clicks_res = formant_bank(click_src, [
        (520.0, 5.2, 1.10),
        (1180.0, 5.6, 1.25),
        (2350.0, 5.0, 0.78),
    ])
    chuff_formants = formant_bank(chuff_src, [
        (220.0, 2.8, 1.25),
        (580.0, 3.2, 0.85),
        (1350.0, 3.4, 0.48),
    ])
    chuff_air = bandpass(air_src, 1200.0, 3800.0)

    mix = [
        clicks_res[i] * 1.45
        + chuff_formants[i] * 0.95
        + chuff_air[i] * 0.58
        for i in range(n)
    ]
    mix = add_reverb(mix, [(22, 0.28), (51, 0.16)], decay=0.48)
    return normalize(apply_fade(soft_clip(mix, 1.7), 0.002, 0.06), 0.90)


def gen_raptor_chase_roar_a():
    """
    ~1.6s: Terrifying Chase Roar Variant A -- deep sub-bass (55-130 Hz) + raspy
    multi-formant (240/620/1450 Hz) bellowing roar with guttural glottal rattle
    (20-32 Hz) and ragged exhale tail. Zero pure sine/FM siren tones.
    """
    dur = 1.6
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Primary vocal fold bellow plunging 128 Hz -> 58 Hz
    glottal_main = glottal_pulse_train(
        n,
        f0_fn=lambda t: 58.0 + 70.0 * math.exp(-t * 2.1) + 7.0 * math.sin(TWO_PI * 4.2 * t),
        jitter=0.08,
        shimmer=0.26,
        subharmonic=0.45,
        drive=2.9,
    )
    # Ventricular false-fold sub-bass rumble (55-88 Hz)
    glottal_sub = glottal_pulse_train(
        n,
        f0_fn=lambda t: 55.0 + 33.0 * math.exp(-t * 1.9),
        jitter=0.095,
        shimmer=0.28,
        subharmonic=0.50,
        drive=2.7,
    )
    rattle = make_rattle_mod(n, lambda t: 31.0 - 10.5 * (t / dur), depth=0.65, jitter=0.20)

    punch_src = [0.0] * n
    roar_src = [0.0] * n
    exhale_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Explosive chest punch onset (0..0.28s)
        punch_env = (1.0 - math.exp(-t * 150.0)) * math.exp(-t * 9.5)
        punch_src[i] = (glottal_sub[i] * 1.15 + random.uniform(-0.85, 0.85)) * punch_env

        # Sustained bellowing roar body (0..1.15s)
        roar_env = (1.0 - math.exp(-t * 50.0)) * math.exp(-max(0.0, t - 0.78) * 3.5)
        roar_src[i] = (
            glottal_main[i] * 0.72
            + glottal_sub[i] * 0.55
            + random.uniform(-0.52, 0.52)
        ) * roar_env * rattle[i]

        # Ragged breathy exhale tail (0.55..1.60s)
        ex_env = (1.0 - math.exp(-t * 16.0)) * math.exp(-max(0.0, t - 0.96) * 3.4)
        tail_w = 0.45 + 0.75 * clamp((t - 0.55) / 0.45, 0.0, 1.0)
        exhale_src[i] = random.uniform(-1.0, 1.0) * ex_env * tail_w * (0.48 + 0.52 * rattle[i])

    sub_bass = lowpass(punch_src, 130.0)
    sub_body = lowpass(roar_src, 125.0)

    # Core multi-formant bank: 240 / 620 / 1450 Hz
    roar_formants = formant_bank(roar_src, [
        (240.0, 2.5, 1.55),
        (620.0, 2.9, 1.25),
        (1450.0, 3.0, 0.92),
    ])
    # Sweeping jaw-opening resonance (960 Hz -> 310 Hz)
    jaw_sweep = svf_bandpass_dynamic(
        roar_src,
        freq_fn=lambda t: 310.0 + 650.0 * math.exp(-t * 2.1),
        q=3.1,
    )

    exhale_f = formant_bank(exhale_src, [
        (620.0, 2.2, 0.62),
        (1450.0, 2.2, 0.85),
    ])
    exhale_air = bandpass(exhale_src, 1800.0, 5200.0)

    mix = [
        sub_bass[i] * 0.62
        + sub_body[i] * 0.42
        + roar_formants[i] * 1.15
        + jaw_sweep[i] * 1.65
        + exhale_f[i] * 1.05
        + exhale_air[i] * 0.82
        for i in range(n)
    ]
    mix = add_reverb(mix, [(31, 0.40), (71, 0.28), (134, 0.18)], decay=0.66)
    return normalize(apply_fade(soft_clip(mix, 2.35), 0.002, 0.11), 0.96)


def gen_raptor_chase_roar_b():
    """
    ~1.5s: Terrifying Chase Roar Variant B -- distinct two-stage aggressive bark
    into furious raspy roar (55-130 Hz sub-bass + 240/620/1450 Hz multi-formants
    + 22-32 Hz guttural glottal rattle + ragged exhale tail). Zero pure sine tones.
    """
    dur = 1.5
    n = int(SAMPLE_RATE * dur)
    inv_sr = 1.0 / SAMPLE_RATE

    # Two-stage pitch contour: sharp bark (125 Hz) -> surging ferocious roar (130 -> 60 Hz)
    def f0_variant_b(t):
        if t < 0.24:
            return 95.0 + 32.0 * math.exp(-t * 7.0)
        u = t - 0.24
        return 60.0 + 70.0 * math.exp(-u * 2.4) + 6.5 * math.sin(TWO_PI * 5.8 * u)

    glottal_main = glottal_pulse_train(
        n,
        f0_fn=f0_variant_b,
        jitter=0.085,
        shimmer=0.28,
        subharmonic=0.46,
        drive=3.0,
    )
    glottal_sub = glottal_pulse_train(
        n,
        f0_fn=lambda t: 56.0 + 34.0 * math.exp(-max(0.0, t - 0.22) * 2.2),
        jitter=0.095,
        shimmer=0.30,
        subharmonic=0.50,
        drive=2.8,
    )
    rattle = make_rattle_mod(n, lambda t: 32.0 - 9.5 * (t / dur), depth=0.68, jitter=0.22)

    roar_src = [0.0] * n
    punch_src = [0.0] * n
    exhale_src = [0.0] * n

    for i in range(n):
        t = i * inv_sr
        # Stage 1: sharp aggressive bark (0.0..0.26s)
        bark_env = (1.0 - math.exp(-t * 130.0)) * math.exp(-t * 9.0) if t < 0.30 else 0.0
        # Stage 2: surging ferocious sustained roar (0.20..1.08s)
        surge_env = (
            (1.0 - math.exp(-(t - 0.20) * 45.0)) * math.exp(-max(0.0, t - 0.72) * 3.9)
            if t >= 0.20
            else 0.0
        )
        env = clamp(bark_env * 0.92 + surge_env * 1.05, 0.0, 1.1)

        punch_src[i] = (glottal_sub[i] * 1.1 + random.uniform(-0.8, 0.8)) * (
            bark_env * 0.85 + ((1.0 - math.exp(-max(0.0, t - 0.20) * 110.0)) * math.exp(-max(0.0, t - 0.20) * 8.0) if t >= 0.20 else 0.0)
        )
        roar_src[i] = (
            glottal_main[i] * 0.74
            + glottal_sub[i] * 0.52
            + random.uniform(-0.56, 0.56)
        ) * env * rattle[i]

        # Ragged hissing exhale tail (0.65..1.50s)
        ex_env = (1.0 - math.exp(-max(0.0, t - 0.22) * 18.0)) * math.exp(-max(0.0, t - 0.90) * 3.8) if t >= 0.22 else 0.0
        tail_w = 0.40 + 0.80 * clamp((t - 0.62) / 0.38, 0.0, 1.0)
        exhale_src[i] = random.uniform(-1.0, 1.0) * ex_env * tail_w * (0.45 + 0.55 * rattle[i])

    sub_punch = lowpass(punch_src, 130.0)
    sub_body = lowpass(roar_src, 125.0)

    # Multi-formant bank (240 / 620 / 1450 Hz) with brighter aggressive rasp
    roar_formants = formant_bank(roar_src, [
        (240.0, 2.4, 1.45),
        (620.0, 2.8, 1.32),
        (1450.0, 2.9, 1.08),
        (2200.0, 2.6, 0.45),
    ])
    # Sweeping snarl cavity formant
    snarl_sweep = svf_bandpass_dynamic(
        roar_src,
        freq_fn=lambda t: 360.0 + 720.0 * math.exp(-max(0.0, t - 0.20) * 2.5),
        q=3.0,
    )

    exhale_f = formant_bank(exhale_src, [
        (620.0, 2.2, 0.58),
        (1450.0, 2.2, 0.88),
    ])
    exhale_air = bandpass(exhale_src, 1950.0, 5400.0)

    mix = [
        sub_punch[i] * 0.58
        + sub_body[i] * 0.40
        + roar_formants[i] * 1.18
        + snarl_sweep[i] * 1.55
        + exhale_f[i] * 1.00
        + exhale_air[i] * 0.88
        for i in range(n)
    ]
    mix = add_reverb(mix, [(28, 0.38), (65, 0.26), (126, 0.16)], decay=0.64)
    return normalize(apply_fade(soft_clip(mix, 2.4), 0.002, 0.10), 0.96)


def gen_amb_lab_hum_drone():
    xf = 0.5
    dur = 8.0
    n = int(SAMPLE_RATE * (dur + xf))
    raw_air = [random.uniform(-1.0, 1.0) for _ in range(n)]
    air = bandpass(raw_air, 65.0, 420.0)
    out = [0.0] * n
    # Use integer cycles over dur=8.0s for perfect harmonic seamless looping!
    for i in range(n):
        t = i / SAMPLE_RATE
        # Fundamental 56 Hz (448 cycles / 8s), 112 Hz, 168 Hz + slow eerie beating (56.25 Hz = 450 cycles / 8s)
        hum = (
            math.sin(TWO_PI * 56.0 * t) * 0.42
            + math.sin(TWO_PI * 56.25 * t) * 0.30
            + math.sin(TWO_PI * 112.0 * t) * 0.22
            + math.sin(TWO_PI * 168.0 * t) * 0.10
            + math.sin(TWO_PI * 28.0 * t) * 0.28
        )
        # Subtle ghostly metallic resonance swell
        swell = 0.5 + 0.5 * math.sin(TWO_PI * 0.25 * t)
        shimmer = math.sin(TWO_PI * 224.0 * t) * 0.05 * swell
        out[i] = hum + shimmer + air[i] * 0.45
    out = lowpass(out, 650.0)
    out = make_seamless_loop(soft_clip(out, 1.3), xf)
    return normalize(out, 0.72)


def gen_amb_distant_drip():
    n = int(SAMPLE_RATE * 0.9)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Classic water droplet upward frequency chirp
        if t < 0.09:
            f = 780.0 + 1850.0 * (t / 0.09) ** 1.4
            phase += TWO_PI * f / SAMPLE_RATE
            env = math.sin(math.pi * t / 0.09) * math.exp(-t * 18.0)
            out[i] = math.sin(phase) * env
    # Cavernous Sector B pipe echo
    out = add_reverb(out, [(73, 0.55), (151, 0.40), (247, 0.28), (389, 0.18), (541, 0.10)], decay=0.85)
    return normalize(apply_fade(out, 0.001, 0.08), 0.85)


def synthesize_all_wavs(output_dir=STAGING_DIR, only_names=None):
    random.seed(42)
    os.makedirs(output_dir, exist_ok=True)

    generators = {
        "SFX_Footstep_Walk": lambda: gen_footstep(0.28, 125.0, 0.42, 1.6, 0.86),
        "SFX_Footstep_Sprint": lambda: gen_footstep(0.25, 145.0, 0.65, 2.2, 0.94),
        "SFX_Footstep_Crouch": lambda: gen_footstep(0.22, 88.0, 0.22, 1.2, 0.65),
        "SFX_Flare_Strike": gen_flare_strike,
        "SFX_Flare_BurnLoop": gen_flare_burn_loop,
        "SFX_Tracker_Beep": gen_tracker_beep,
        "SFX_Heartbeat_Loop": gen_heartbeat_loop,
        "SFX_Shutter_CreakSlow": gen_shutter_creak_slow,
        "SFX_Shutter_ScreechLoud": gen_shutter_screech_loud,
        "SFX_SlamDoor_Bang": gen_slam_door_bang,
        "SFX_Glass_Shatter": gen_glass_shatter,
        "SFX_Breaker_ClunkHum": gen_breaker_clunk_hum,
        "SFX_Extraction_Grind15s": gen_extraction_grind_15s,
        "SFX_Extraction_Open": gen_extraction_open,
        "SFX_Raptor_Step": gen_raptor_step,
        "SFX_Raptor_BreathSniff": gen_raptor_breath_sniff,
        "SFX_Raptor_LockOnHiss": gen_raptor_lockon_hiss,
        "SFX_Raptor_ChaseShriek": gen_raptor_chase_shriek,
        "SFX_Raptor_FlinchRecoil": gen_raptor_flinch_recoil,
        "SFX_Raptor_DoorRam": gen_raptor_door_ram,
        "SFX_Raptor_CaptureJumpScare": gen_raptor_capture_jumpscare,
        "SFX_Raptor_ClawStep_Walk": gen_raptor_clawstep_walk,
        "SFX_Raptor_ClawStep_Run": gen_raptor_clawstep_run,
        "SFX_Raptor_Breath_Close": gen_raptor_breath_close,
        "SFX_Raptor_AmbientHiss": gen_raptor_ambient_hiss,
        "SFX_Raptor_SearchSnarl": gen_raptor_search_snarl,
        "SFX_Raptor_CuriousClick": gen_raptor_curious_click,
        "SFX_Raptor_ChaseRoar_A": gen_raptor_chase_roar_a,
        "SFX_Raptor_ChaseRoar_B": gen_raptor_chase_roar_b,
        "AMB_Lab_HumDrone": gen_amb_lab_hum_drone,
        "AMB_Distant_Drip": gen_amb_distant_drip,
    }

    target_set = set(only_names) if only_names else None
    total_bytes = 0
    count = 0
    for name, fn in generators.items():
        if target_set is not None and name not in target_set:
            continue
        wav_path = os.path.join(output_dir, f"{name}.wav")
        samples = fn()
        write_wav(wav_path, samples)
        sz = os.path.getsize(wav_path)
        total_bytes += sz
        count += 1
        print(f"[Synth] {name}.wav ({len(samples)/SAMPLE_RATE:.2f}s, {sz/1024:.1f} KB)")

    print(f"[Synth] Done: {count} WAVs in {output_dir} ({total_bytes / (1024*1024):.2f} MB total)")


# ---------------------------------------------------------------------------
# Unreal Engine Python Importer (runs when invoked via UnrealEditor-Cmd)
# ---------------------------------------------------------------------------

def import_into_unreal(staging_dir=STAGING_DIR):
    import unreal

    dest_path = "/Game/Audio"
    if not unreal.EditorAssetLibrary.does_directory_exist(dest_path):
        unreal.EditorAssetLibrary.make_directory(dest_path)

    wav_files = sorted(f for f in os.listdir(staging_dir) if f.lower().endswith(".wav"))
    if not wav_files:
        raise RuntimeError(f"No WAV files found in {staging_dir}")

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    tasks = []
    imported_names = []
    for wf in wav_files:
        asset_name = os.path.splitext(wf)[0]
        imported_names.append(asset_name)
        task = unreal.AssetImportTask()
        task.filename = os.path.join(staging_dir, wf)
        task.destination_path = dest_path
        task.destination_name = asset_name
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)

    asset_tools.import_asset_tasks(tasks)

    # Explicitly configure bLooping on every imported SoundWave
    for name in imported_names:
        asset_path = f"{dest_path}/{name}"
        sw = unreal.EditorAssetLibrary.load_asset(asset_path)
        if sw:
            should_loop = name in LOOPING_ASSETS
            sw.set_editor_property("looping", should_loop)
            unreal.EditorAssetLibrary.save_loaded_asset(sw, only_if_is_dirty=False)
            unreal.log(f"[PSAudioImport] Set bLooping={should_loop} on {asset_path}")
        else:
            unreal.log_warning(f"[PSAudioImport] Failed to load SoundWave: {asset_path}")

    # Create or update SA_PS_Spatial3D SoundAttenuation asset (skip re-saving if doing a targeted subset re-import and it already exists)
    sa_name = "SA_PS_Spatial3D"
    sa_path = f"{dest_path}/{sa_name}"
    sa_exists = unreal.EditorAssetLibrary.does_asset_exist(sa_path)
    if (not sa_exists) or len(wav_files) >= 10:
        if sa_exists:
            sa = unreal.EditorAssetLibrary.load_asset(sa_path)
        else:
            factory = unreal.SoundAttenuationFactory()
            sa = asset_tools.create_asset(sa_name, dest_path, unreal.SoundAttenuation, factory)

        if not sa:
            raise RuntimeError(f"Failed to create/load {sa_path}")

        settings = sa.get_editor_property("attenuation")
        settings.set_editor_property("attenuate", True)
        settings.set_editor_property("spatialize", True)
        settings.set_editor_property("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND)
        settings.set_editor_property("attenuation_shape", unreal.AttenuationShape.SPHERE)
        settings.set_editor_property("attenuation_shape_extents", unreal.Vector(300.0, 0.0, 0.0))
        settings.set_editor_property("falloff_distance", 3200.0)
        settings.set_editor_property("enable_occlusion", True)
        settings.set_editor_property("use_complex_collision_for_occlusion", False)
        settings.set_editor_property("occlusion_low_pass_filter_frequency", 1800.0)
        settings.set_editor_property("occlusion_volume_attenuation", 0.45)
        settings.set_editor_property("occlusion_interpolation_time", 0.15)
        sa.set_editor_property("attenuation", settings)
        unreal.EditorAssetLibrary.save_loaded_asset(sa, only_if_is_dirty=False)
        unreal.log(f"[PSAudioImport] Saved {sa_path}")

    unreal.log(f"[PSAudioImport] Imported {len(wav_files)} SoundWaves into {dest_path}")


if __name__ == "__main__":
    import sys

    try:
        import unreal  # noqa: F401
        IS_UNREAL = True
    except ImportError:
        IS_UNREAL = False

    only_arg = None
    if "--only" in sys.argv:
        idx = sys.argv.index("--only")
        only_arg = [a for a in sys.argv[idx + 1:] if not a.startswith("-")]
    elif os.environ.get("PS_AUDIO_ONLY"):
        only_arg = [x.strip() for x in os.environ["PS_AUDIO_ONLY"].split(",") if x.strip()]

    if IS_UNREAL:
        if not os.path.isdir(STAGING_DIR) or not any(f.endswith(".wav") for f in os.listdir(STAGING_DIR)):
            synthesize_all_wavs(STAGING_DIR, only_names=only_arg)
        import_into_unreal(STAGING_DIR)
    else:
        synthesize_all_wavs(STAGING_DIR, only_names=only_arg)
