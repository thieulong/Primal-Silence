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
    n = int(SAMPLE_RATE * 1.6)
    noise = [0.0] * n
    growl = [0.0] * n
    for i in range(n):
        t = i / SAMPLE_RATE
        # Initial predatory throat click (0..0.08s)
        click = math.sin(TWO_PI * 1150.0 * t) * math.exp(-t * 55.0) * 0.7
        # Sibilant rising-then-fading hiss
        env = (1.0 - math.exp(-t * 14.0)) * math.exp(-max(0.0, t - 0.85) * 3.8)
        mod = 0.75 + 0.25 * math.sin(TWO_PI * 22.0 * t)
        noise[i] = random.uniform(-1.0, 1.0) * env * mod + click
        growl[i] = math.sin(TWO_PI * (118.0 - 25.0 * t) * t + 1.8 * math.sin(TWO_PI * 34.0 * t)) * env * 0.55
    sibilant = bandpass(noise, 1800.0, 6200.0)
    mid = bandpass(noise, 650.0, 1900.0)
    mix = [sibilant[i] * 0.85 + mid[i] * 0.55 + growl[i] * 0.50 for i in range(n)]
    mix = add_reverb(mix, [(29, 0.35), (67, 0.22)], decay=0.6)
    return normalize(apply_fade(soft_clip(mix, 1.9), 0.004, 0.10), 0.92)


def gen_raptor_chase_shriek():
    n = int(SAMPLE_RATE * 1.5)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        u = t / 1.5
        # Piercing bird-of-prey / velociraptor FM shriek sweeping down into a guttural snarl
        base_f = 1350.0 * math.exp(-u * 1.35) + 320.0 + 180.0 * math.sin(TWO_PI * 8.5 * t)
        phase += TWO_PI * base_f / SAMPLE_RATE
        fm = math.sin(TWO_PI * (base_f * 0.47) * t) * (2.6 - 1.2 * u)
        rasp = 0.7 + 0.3 * math.sin(TWO_PI * 64.0 * t)
        env = (1.0 - math.exp(-t * 32.0)) * math.exp(-max(0.0, t - 0.85) * 4.2)
        scream = math.sin(phase + fm) * rasp * 0.75
        breath = random.uniform(-0.55, 0.55) * env
        out[i] = (scream + breath) * env
    out = bandpass(out, 280.0, 5800.0)
    out = add_reverb(out, [(33, 0.42), (74, 0.30), (138, 0.20)], decay=0.7)
    return normalize(apply_fade(soft_clip(out, 2.5), 0.004, 0.12), 0.96)


def gen_raptor_flinch_recoil():
    n = int(SAMPLE_RATE * 1.2)
    out = [0.0] * n
    phase = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Startled high yelp dropping rapidly + frantic claw skitter
        f = 1120.0 * math.exp(-t * 3.8) + 210.0 + 90.0 * math.sin(TWO_PI * 24.0 * t)
        phase += TWO_PI * f / SAMPLE_RATE
        env = (1.0 - math.exp(-t * 40.0)) * math.exp(-t * 2.9)
        yelp = math.sin(phase + 1.8 * math.sin(TWO_PI * 85.0 * t)) * env * 0.8
        # 4 quick claw skitters
        skitter = 0.0
        for st in (0.18, 0.34, 0.52, 0.74):
            dt = t - st
            if 0.0 <= dt < 0.06:
                skitter += random.uniform(-0.8, 0.8) * math.exp(-dt * 55.0) * 0.55
        out[i] = yelp + skitter
    out = add_reverb(out, [(24, 0.32), (55, 0.20)], decay=0.55)
    return normalize(apply_fade(soft_clip(out, 2.1), 0.003, 0.08), 0.92)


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
    n = int(SAMPLE_RATE * 1.8)
    out = [0.0] * n
    p1 = 0.0
    p2 = 0.0
    for i in range(n):
        t = i / SAMPLE_RATE
        # Massive sub-bass impact + dissonant tritone horror brass/shriek + feral lunge roar
        sub = math.sin(TWO_PI * (88.0 * math.exp(-t * 6.0) + 26.0) * t) * math.exp(-t * 3.2) * 1.3
        f1 = 980.0 * math.exp(-t * 0.9) + 290.0 + 140.0 * math.sin(TWO_PI * 19.0 * t)
        f2 = f1 * 1.414  # dissonant tritone
        p1 += TWO_PI * f1 / SAMPLE_RATE
        p2 += TWO_PI * f2 / SAMPLE_RATE
        env = (1.0 - math.exp(-t * 65.0)) * math.exp(-max(0.0, t - 0.95) * 3.8)
        shriek = (math.sin(p1 + 3.0 * math.sin(p2 * 0.5)) + 0.65 * math.sin(p2)) * env * 0.85
        crunch = random.uniform(-1.0, 1.0) * math.exp(-t * 5.0) * 0.75
        out[i] = sub + shriek + crunch
    out = add_reverb(out, [(29, 0.45), (67, 0.35), (131, 0.25)], decay=0.75)
    return normalize(apply_fade(soft_clip(out, 3.0), 0.001, 0.14), 0.98)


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


def synthesize_all_wavs(output_dir=STAGING_DIR):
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
        "AMB_Lab_HumDrone": gen_amb_lab_hum_drone,
        "AMB_Distant_Drip": gen_amb_distant_drip,
    }

    total_bytes = 0
    for name, fn in generators.items():
        wav_path = os.path.join(output_dir, f"{name}.wav")
        samples = fn()
        write_wav(wav_path, samples)
        sz = os.path.getsize(wav_path)
        total_bytes += sz
        print(f"[Synth] {name}.wav ({len(samples)/SAMPLE_RATE:.2f}s, {sz/1024:.1f} KB)")

    print(f"[Synth] Done: {len(generators)} WAVs in {output_dir} ({total_bytes / (1024*1024):.2f} MB total)")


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
    for wf in wav_files:
        asset_name = os.path.splitext(wf)[0]
        task = unreal.AssetImportTask()
        task.filename = os.path.join(staging_dir, wf)
        task.destination_path = dest_path
        task.destination_name = asset_name
        task.replace_existing = True
        task.automated = True
        task.save = True
        tasks.append(task)

    asset_tools.import_asset_tasks(tasks)

    # Configure looping flag on looping SoundWaves
    for name in sorted(LOOPING_ASSETS):
        asset_path = f"{dest_path}/{name}"
        sw = unreal.EditorAssetLibrary.load_asset(asset_path)
        if sw:
            sw.set_editor_property("looping", True)
            unreal.EditorAssetLibrary.save_loaded_asset(sw, only_if_is_dirty=False)
            unreal.log(f"[PSAudioImport] Set bLooping=True on {asset_path}")
        else:
            unreal.log_warning(f"[PSAudioImport] Failed to load looping SoundWave: {asset_path}")

    # Create or update SA_PS_Spatial3D SoundAttenuation asset
    sa_name = "SA_PS_Spatial3D"
    sa_path = f"{dest_path}/{sa_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(sa_path):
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

    unreal.log(f"[PSAudioImport] Imported {len(wav_files)} SoundWaves and saved {sa_path}")


if __name__ == "__main__":
    try:
        import unreal  # noqa: F401
        IS_UNREAL = True
    except ImportError:
        IS_UNREAL = False

    if IS_UNREAL:
        if not os.path.isdir(STAGING_DIR) or not any(f.endswith(".wav") for f in os.listdir(STAGING_DIR)):
            synthesize_all_wavs(STAGING_DIR)
        import_into_unreal(STAGING_DIR)
    else:
        synthesize_all_wavs(STAGING_DIR)
