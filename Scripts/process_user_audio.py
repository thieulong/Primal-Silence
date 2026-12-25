#!/usr/bin/env python3
"""
Milestone 10 Precision Audio Pipeline:
Preprocess, Zero-Delay Onset-Crop, Spectral-Flux Slice, Equal-Loudness Normalize,
and Import ALL 23 user MP3s from Sounds/Player/ and Sounds/Raptor/ into UE5
(/Game/Audio/Player/ & /Game/Audio/Raptor/), pruning stale unused slices.

Targets:
  - Format: 44.1 kHz 16-bit mono WAV
  - Footstep / Running WAVs: -16.0 dBFS active integrated RMS, -1.5 dBFS peak ceiling
  - Raptor Vocal WAVs:       -12.0 dBFS active integrated RMS, -1.0 dBFS peak ceiling
  - Onset cropping:          5 ms hop spectral-flux / HF energy onset, 0-5 ms lead-in
  - Tail fade:               15 ms raised-cosine fade-out (2 ms click-free fade-in)

Usage:
  1. Preprocess & slice into /tmp/ps_user_audio_staging/{Player,Raptor}/:
       python3 Scripts/process_user_audio.py

  2. Import WAVs into Content/Audio/{Player,Raptor}/ as USoundWave .uassets,
     assign SA_PS_Spatial3D attenuation, set bLooping=True on Raptor_Rumble_Loop,
     delete stale unused assets, save all assets, and clean up staging dir:
       /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
         /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
         -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/process_user_audio.py" \
         -unattended -nop4 -nosplash
"""

import array
import json
import math
import os
import shutil
import subprocess
import sys
import tempfile
import wave

SAMPLE_RATE = 44100

# Strict equal-loudness targets
FOOTSTEP_TARGET_RMS_DBFS = -16.0
FOOTSTEP_PEAK_CEILING_DBFS = -1.5

VOCAL_TARGET_RMS_DBFS = -12.0
VOCAL_PEAK_CEILING_DBFS = -1.0

LAB_SFX_TARGET_RMS_DBFS = -14.0
LAB_SFX_PEAK_CEILING_DBFS = -1.0

# Zero-delay onset & smooth tail fade constants
ONSET_HOP_SEC = 0.005       # 5 ms hop for spectral-flux / HF energy onset envelope
ONSET_WIN_SEC = 0.010       # 10 ms analysis window
ONSET_LEAD_IN_SEC = 0.003   # 3 ms pre-onset lead-in (strictly within 0-5 ms)
MICRO_FADE_IN_SEC = 0.002   # 2 ms anti-click fade-in (zero perceptible delay)
TAIL_FADE_OUT_SEC = 0.015   # 15 ms smooth tail fade-out

STAGING_DIR = "/tmp/ps_user_audio_staging"
SUMMARY_JSON = os.path.join(STAGING_DIR, "summary.json")

# All 13 Player MP3s -> /Game/Audio/Player/ (footstep/running target: -16.0 dBFS RMS, -1.5 dBFS peak)
# Tuple: (mp3_name, asset_base, mode, count, min_dur, max_dur, loudness_class)
PLAYER_SPECS = [
    ("footstep-asphalt.mp3",       "Player_Footstep_Asphalt",        "single", 1, 0.28, 0.45, "step"),
    ("footstep-concrete.mp3",      "Player_Footstep_Concrete",       "single", 1, 0.28, 0.45, "step"),
    ("footstep-glass.mp3",         "Player_Footstep_Glass",          "slice",  3, 0.30, 0.45, "step"),
    ("footstep-grass.mp3",         "Player_Footstep_Grass",          "slice",  3, 0.30, 0.45, "step"),
    ("footstep-hall.mp3",          "Player_Footstep_Hall",           "slice",  3, 0.30, 0.45, "step"),
    ("footstep-water.mp3",         "Player_Footstep_Water",          "slice",  3, 0.30, 0.45, "step"),
    ("running-asphalt.mp3",        "Player_Running_Asphalt",         "slice",  3, 0.30, 0.45, "step"),
    ("running-concrete.mp3",       "Player_Running_Concrete",        "slice",  3, 0.30, 0.45, "step"),
    ("running-dirt.mp3",           "Player_Running_Dirt",            "slice",  3, 0.30, 0.45, "step"),
    ("running-grass.mp3",          "Player_Running_Grass",           "slice",  3, 0.30, 0.42, "step"),
    ("running-gravel.mp3",         "Player_Running_Gravel",          "slice",  3, 0.30, 0.45, "step"),
    ("running-water.mp3",          "Player_Running_Water",           "slice",  3, 0.30, 0.45, "step"),
    ("running_crawling-metal.mp3", "Player_Running_Crawling_Metal",  "slice",  3, 0.30, 0.45, "step"),
]

# All 10 Raptor MP3s -> /Game/Audio/Raptor/
# Footstep/running: -16.0 dBFS RMS, -1.5 dBFS peak
# Vocals:           -12.0 dBFS RMS, -1.0 dBFS peak
RAPTOR_SPECS = [
    ("footstep.mp3",   "Raptor_Footstep",    "slice",     3, 0.30, 0.45, "step"),
    ("running.mp3",    "Raptor_Running",     "slice",     3, 0.30, 0.45, "step"),
    ("groan.mp3",      "Raptor_Groan",       "vocal",     1, 0.0,  0.0,  "vocal"),
    ("growl.mp3",      "Raptor_Growl",       "vocal",     1, 0.0,  0.0,  "vocal"),
    ("hiss.mp3",       "Raptor_Hiss",        "hiss_crop", 1, 1.20, 1.80, "vocal"),
    ("rumble.mp3",     "Raptor_Rumble",      "rumble",    1, 3.40, 4.20, "vocal"),
    ("scream.mp3",     "Raptor_Scream",      "vocal",     1, 0.0,  0.0,  "vocal"),
    ("screech.mp3",    "Raptor_Screech",     "vocal",     1, 0.0,  0.0,  "vocal"),
    ("soft-growl.mp3", "Raptor_Soft_Growl",  "vocal",     1, 0.0,  0.0,  "vocal"),
    ("squeal.mp3",     "Raptor_Squeal",      "vocal",     1, 0.0,  0.0,  "vocal"),
]

# All 5 Lab Door & Glass SFX MP3s -> /Game/Audio/SFX/Lab/
LAB_SPECS = [
    ("glass-door.mp3",        "Lab_Glass_Door",        "vocal", 1, 0.0, 0.0, "lab_sfx"),
    ("metal-door.mp3",        "Lab_Metal_Door",        "vocal", 1, 0.0, 0.0, "lab_sfx"),
    ("plastic_wood-door.mp3", "Lab_Plastic_Wood_Door", "vocal", 1, 0.0, 0.0, "lab_sfx"),
    ("glass-breaking.mp3",    "Lab_Glass_Breaking",    "vocal", 1, 0.0, 0.0, "lab_sfx"),
    ("glass-shattered.mp3",   "Lab_Glass_Shattered",   "vocal", 1, 0.0, 0.0, "lab_sfx"),
]

LOOPING_ASSETS = {"Raptor_Rumble_Loop"}


# ---------------------------------------------------------------------------
# Audio I/O & Precision DSP Helpers (stdlib + macOS afconvert)
# ---------------------------------------------------------------------------

def decode_mp3_to_floats(mp3_path, max_seconds=None):
    """Decode any MP3 to 44.1 kHz 16-bit mono float samples in [-1, 1] using afconvert."""
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        tmp_wav = tf.name
    try:
        cmd = [
            "afconvert",
            "-f", "WAVE",
            "-d", f"LEI16@{SAMPLE_RATE}",
            "-c", "1",
            mp3_path,
            tmp_wav,
        ]
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        with wave.open(tmp_wav, "rb") as wf:
            n_frames = wf.getnframes()
            raw_dur = n_frames / float(SAMPLE_RATE)
            if max_seconds is not None:
                n_frames = min(n_frames, int(max_seconds * SAMPLE_RATE))
            raw_bytes = wf.readframes(n_frames)
        pcm = array.array("h")
        pcm.frombytes(raw_bytes)
        if sys.byteorder != "little":
            pcm.byteswap()
        inv = 1.0 / 32768.0
        samples = [s * inv for s in pcm]
        return samples, raw_dur
    finally:
        if os.path.exists(tmp_wav):
            os.remove(tmp_wav)


def write_wav_mono16(wav_path, samples):
    """Write float samples in [-1, 1] as 44.1 kHz 16-bit mono WAV."""
    os.makedirs(os.path.dirname(wav_path), exist_ok=True)
    pcm = array.array("h")
    for s in samples:
        if s > 1.0:
            s = 1.0
        elif s < -1.0:
            s = -1.0
        pcm.append(int(round(s * 32767.0)))
    if sys.byteorder != "little":
        pcm.byteswap()
    with wave.open(wav_path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        wf.writeframes(pcm.tobytes())


def compute_onset_envelopes(samples, hop_sec=ONSET_HOP_SEC, win_sec=ONSET_WIN_SEC):
    """
    Compute 5 ms hop full-band RMS, high-frequency (1st-order HPF) RMS,
    and positive spectral-flux onset envelope.
    """
    n = len(samples)
    hop = max(1, int(round(SAMPLE_RATE * hop_sec)))
    win = max(hop, int(round(SAMPLE_RATE * win_sec)))
    if n == 0:
        return [], [], [], hop

    # First-order high-pass filter y[i] = x[i] - 0.92 * x[i-1] to isolate crisp transients
    hf = [0.0] * n
    prev = samples[0]
    for i in range(1, n):
        cur = samples[i]
        hf[i] = cur - 0.92 * prev
        prev = cur

    rms_full = []
    rms_hf = []
    for start in range(0, n, hop):
        end = min(n, start + win)
        count = float(max(1, end - start))
        acc_f = 0.0
        acc_h = 0.0
        for i in range(start, end):
            vf = samples[i]
            vh = hf[i]
            acc_f += vf * vf
            acc_h += vh * vh
        rms_full.append(math.sqrt(acc_f / count))
        rms_hf.append(math.sqrt(acc_h / count))

    num_frames = len(rms_full)
    flux = [0.0] * num_frames
    if num_frames > 0:
        flux[0] = rms_hf[0] * 1.5 + rms_full[0] * 0.5
    for i in range(1, num_frames):
        dh = max(0.0, rms_hf[i] - rms_hf[i - 1])
        df = max(0.0, rms_full[i] - rms_full[i - 1])
        flux[i] = dh * 2.2 + df * 1.4

    return rms_full, rms_hf, flux, hop


def refine_onset_sample(samples, approx_start_sample, search_window_sec=0.040):
    """
    Refine a coarse frame-level onset to 1 ms precision and back up by
    ONSET_LEAD_IN_SEC (3 ms, within 0-5 ms) right before the transient attack.
    """
    n = len(samples)
    if n == 0:
        return 0

    win_n = int(search_window_sec * SAMPLE_RATE)
    lo = max(0, approx_start_sample - int(0.015 * SAMPLE_RATE))
    hi = min(n, approx_start_sample + win_n)
    if hi <= lo:
        return max(0, approx_start_sample)

    # Compute 1 ms micro-RMS envelope in [lo, hi)
    step = max(1, int(0.001 * SAMPLE_RATE))  # 1 ms = 44 samples
    micro = []
    for s in range(lo, hi, step):
        e = min(hi, s + step * 2)
        acc = 0.0
        for i in range(s, e):
            v = samples[i]
            acc += v * v
        micro.append((s, math.sqrt(acc / float(max(1, e - s)))))

    if not micro:
        return max(0, approx_start_sample)

    local_peak = max(v for _, v in micro)
    if local_peak < 1e-6:
        return max(0, approx_start_sample)

    # Threshold at 12% of local attack peak (crisp onset crossing)
    thresh = local_peak * 0.12
    onset_s = micro[0][0]
    for s, val in micro:
        if val >= thresh:
            onset_s = s
            break

    lead_samples = int(round(ONSET_LEAD_IN_SEC * SAMPLE_RATE))
    return max(0, onset_s - lead_samples)


def crop_zero_delay_onset(samples, min_dur=None, max_dur=None, tail_thresh_db=-44.0):
    """
    Zero-delay onset crop for a single event or vocal:
    - Finds first true transient/sound onset via 5 ms spectral-flux + RMS envelope
    - Refines to 1 ms and crops 3 ms (0-5 ms) right before the transient attack
    - Trims trailing silence cleanly
    """
    n = len(samples)
    if n < 100:
        return samples

    rms_full, _, flux, hop = compute_onset_envelopes(samples)
    peak_rms = max(rms_full, default=0.0)
    peak_flux = max(flux, default=0.0)
    if peak_rms < 1e-6:
        return samples

    # Find first frame where either flux or RMS crosses onset threshold
    rms_thresh = max(10.0 ** (-44.0 / 20.0), peak_rms * 0.08)
    flux_thresh = peak_flux * 0.14

    start_frame = 0
    for i in range(len(rms_full)):
        if flux[i] >= flux_thresh or rms_full[i] >= rms_thresh:
            start_frame = i
            break

    start_sample = refine_onset_sample(samples, start_frame * hop, search_window_sec=0.030)

    # Trim trailing silence
    tail_thresh = max(10.0 ** (tail_thresh_db / 20.0), peak_rms * 0.015)
    end_frame = len(rms_full) - 1
    for i in range(len(rms_full) - 1, start_frame, -1):
        if rms_full[i] >= tail_thresh:
            end_frame = i
            break
    end_sample = min(n, (end_frame + 1) * hop + int(0.025 * SAMPLE_RATE))

    if max_dur is not None and max_dur > 0.0:
        max_len = int(round(max_dur * SAMPLE_RATE))
        if (end_sample - start_sample) > max_len:
            end_sample = start_sample + max_len

    if min_dur is not None and min_dur > 0.0:
        min_len = int(round(min_dur * SAMPLE_RATE))
        if (end_sample - start_sample) < min_len:
            end_sample = min(n, start_sample + min_len)

    if end_sample <= start_sample:
        return samples
    return samples[start_sample:end_sample]


def apply_fade(samples, fade_in_sec=MICRO_FADE_IN_SEC, fade_out_sec=TAIL_FADE_OUT_SEC):
    """Apply click-free micro fade-in (2 ms) and smooth raised-cosine tail fade-out (15 ms)."""
    n = len(samples)
    if n == 0:
        return samples
    out = list(samples)
    fi = min(int(round(fade_in_sec * SAMPLE_RATE)), n // 4)
    fo = min(int(round(fade_out_sec * SAMPLE_RATE)), n // 3)
    for i in range(fi):
        g = 0.5 * (1.0 - math.cos(math.pi * i / float(max(1, fi))))
        out[i] *= g
    for i in range(fo):
        g = 0.5 * (1.0 - math.cos(math.pi * i / float(max(1, fo))))
        out[n - 1 - i] *= g
    return out


def measure_active_rms(samples):
    """
    Measure active integrated RMS ignoring silence (frames above max(-48 dBFS, peak - 30 dB)).
    Returns (active_rms_linear, active_rms_dbfs, peak_dbfs).
    """
    if not samples:
        return 0.0, -99.0, -99.0

    peak = max((abs(s) for s in samples), default=0.0)
    if peak < 1e-7:
        return 0.0, -99.0, -99.0

    hop = max(1, int(0.010 * SAMPLE_RATE))
    win = max(hop, int(0.020 * SAMPLE_RATE))
    frame_sq = []
    for start in range(0, len(samples), hop):
        end = min(len(samples), start + win)
        acc = 0.0
        for i in range(start, end):
            v = samples[i]
            acc += v * v
        frame_sq.append(acc / float(max(1, end - start)))

    abs_gate_sq = (10.0 ** (-48.0 / 20.0)) ** 2
    rel_gate_sq = (peak * (10.0 ** (-30.0 / 20.0))) ** 2
    gate_sq = max(abs_gate_sq, rel_gate_sq)

    active = [sq for sq in frame_sq if sq >= gate_sq]
    if active:
        rms = math.sqrt(sum(active) / float(len(active)))
    else:
        rms = math.sqrt(sum(s * s for s in samples) / float(len(samples)))

    rms_db = 20.0 * math.log10(max(1e-9, rms))
    peak_db = 20.0 * math.log10(max(1e-9, peak))
    return rms, rms_db, peak_db


def normalize_equal_loudness(samples, target_rms_dbfs, peak_ceiling_dbfs):
    """
    Strict equal-loudness normalization:
    Iteratively scales active integrated RMS to exact target_rms_dbfs while
    soft-knee limiting peaks strictly <= peak_ceiling_dbfs so every clip
    lands tightly on target loudness with zero clipping.
    """
    if not samples:
        return samples, -99.0, -99.0

    # Remove DC offset
    mean = sum(samples) / float(len(samples))
    out = [s - mean for s in samples] if abs(mean) > 1e-5 else list(samples)

    target_rms = 10.0 ** (target_rms_dbfs / 20.0)
    peak_ceiling = 10.0 ** (peak_ceiling_dbfs / 20.0)
    knee = peak_ceiling * 0.78
    headroom = max(1e-6, peak_ceiling - knee)

    # Up to 10 convergence passes so even high-crest-factor splashes land tightly on target RMS
    for _ in range(10):
        rms, rms_db, _ = measure_active_rms(out)
        if rms < 1e-7:
            return out, -99.0, -99.0

        if abs(rms_db - target_rms_dbfs) <= 0.15:
            break

        gain = target_rms / rms
        gain = min(gain, 18.0)

        scaled = [s * gain for s in out]
        new_peak = max((abs(s) for s in scaled), default=0.0)
        if new_peak > peak_ceiling:
            limited = []
            for s in scaled:
                a = abs(s)
                if a <= knee:
                    limited.append(s)
                else:
                    over = (a - knee) / headroom
                    shaped = knee + headroom * math.tanh(over)
                    limited.append(math.copysign(shaped, s))
            out = limited
        else:
            out = scaled

    # Final hard ceiling guard
    final_peak = max((abs(s) for s in out), default=0.0)
    if final_peak > peak_ceiling:
        scale = peak_ceiling / final_peak
        out = [s * scale for s in out]

    _, rms_db, peak_db = measure_active_rms(out)
    return out, rms_db, peak_db


def smart_onset_slice(samples, target_count=3, min_dur=0.30, max_dur=0.45):
    """
    Analyze 5 ms hop spectral-flux + HF energy onset envelope on a multi-step
    recording and extract the cleanest `target_count` isolated single-step slices
    (0.30-0.45s each, 0-5 ms onset lead-in, 15 ms tail fade).
    """
    n = len(samples)
    total_dur = n / float(SAMPLE_RATE)
    desired_dur = 0.5 * (min_dur + max_dur)

    rms_full, rms_hf, flux, hop = compute_onset_envelopes(samples)
    num_frames = len(flux)
    if num_frames < 20:
        seg = crop_zero_delay_onset(samples, min_dur=min_dur, max_dur=max_dur)
        return [apply_fade(seg)]

    # Combine positive spectral flux with local energy contrast (prefers clean isolated impacts)
    score = [0.0] * num_frames
    for i in range(2, num_frames - 2):
        pre_lo = max(0, i - 10)
        pre_bg = sum(rms_full[pre_lo:i]) / float(max(1, i - pre_lo))
        contrast = rms_full[i] / max(pre_bg, 0.015)
        score[i] = flux[i] * (0.7 + 0.3 * min(contrast, 4.0)) + rms_hf[i] * 0.25

    # Local maxima over +/- 3 frames (+/- 15 ms)
    max_sc = max(score, default=0.0)
    floor = max_sc * 0.18
    candidates = []
    for i in range(3, num_frames - 3):
        v = score[i]
        if v >= floor and v == max(score[i - 3:i + 4]):
            candidates.append((v, i))

    min_gap_sec = min(0.55, max(min_dur * 0.85, (total_dur * 0.65) / float(max(1, target_count))))
    min_gap_frames = max(int(round(min_dur * 0.85 / ONSET_HOP_SEC)), int(round(min_gap_sec / ONSET_HOP_SEC)))

    candidates.sort(key=lambda x: x[0], reverse=True)
    selected_frames = []
    for _, idx in candidates:
        t_sec = idx * ONSET_HOP_SEC
        if t_sec > total_dur - min_dur * 0.85:
            continue
        if all(abs(idx - existing) >= min_gap_frames for existing in selected_frames):
            selected_frames.append(idx)
            if len(selected_frames) >= target_count:
                break

    # Fallback: divide usable recording into target_count zones and pick strongest onset in each
    if len(selected_frames) < target_count:
        selected_frames = []
        usable_dur = max(min_dur, total_dur - min_dur * 0.75)
        zone_len = usable_dur / float(target_count)
        for z in range(target_count):
            z_start = int(round((z * zone_len) / ONSET_HOP_SEC))
            z_end = min(num_frames - 1, int(round(((z + 1) * zone_len) / ONSET_HOP_SEC)))
            if z_end <= z_start:
                selected_frames.append(min(num_frames - 1, z_start))
            else:
                best_i = max(range(z_start, z_end), key=lambda k: score[k])
                selected_frames.append(best_i)

    selected_frames.sort()

    slices = []
    for idx_pos, pk_frame in enumerate(selected_frames):
        # Walk back up to 8 frames (40 ms) to find local energy trough just before attack
        search_lo = max(0, pk_frame - 8)
        trough_frame = pk_frame
        trough_val = rms_full[pk_frame]
        for f in range(pk_frame - 1, search_lo - 1, -1):
            if rms_full[f] <= trough_val:
                trough_val = rms_full[f]
                trough_frame = f
            elif trough_frame < pk_frame - 1:
                break

        # Refine to 1 ms precision with 3 ms (0-5 ms) pre-onset lead-in
        start_sample = refine_onset_sample(samples, trough_frame * hop, search_window_sec=0.045)

        slice_dur = desired_dur
        if idx_pos + 1 < len(selected_frames):
            next_start = max(0, (selected_frames[idx_pos + 1] - 4) * hop)
            gap_sec = (next_start - start_sample) / float(SAMPLE_RATE)
            if min_dur <= gap_sec < slice_dur:
                slice_dur = gap_sec

        slice_len = int(round(slice_dur * SAMPLE_RATE))
        end_sample = min(n, start_sample + slice_len)
        if (end_sample - start_sample) < int(round(min_dur * SAMPLE_RATE)):
            start_sample = max(0, end_sample - int(round(min_dur * SAMPLE_RATE)))

        seg = samples[start_sample:end_sample]
        seg = apply_fade(seg, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)
        slices.append(seg)

    return slices


def crop_hiss_attack(samples, min_dur=1.20, max_dur=1.80):
    """
    Locate the sharpest, scariest high-frequency hiss attack segment (~1.2-1.8s)
    in Raptor/hiss.mp3 and crop with 0-5 ms onset lead-in and 15 ms tail fade.
    """
    n = len(samples)
    target_dur = 1.50
    if n <= int(round(max_dur * SAMPLE_RATE)):
        seg = crop_zero_delay_onset(samples, min_dur=min_dur, max_dur=max_dur)
        return apply_fade(seg, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)

    rms_full, rms_hf, flux, hop = compute_onset_envelopes(samples)
    num_frames = len(rms_hf)
    win_frames = max(1, int(round(target_dur / ONSET_HOP_SEC)))

    # Score every candidate start frame by initial HF attack sharpness + sustained 1.5s HF intensity
    best_score = -1.0
    best_start_frame = 0
    limit = max(1, num_frames - win_frames)
    # Prefix sum of HF energy for fast O(N) window scoring
    prefix_hf = [0.0] * (num_frames + 1)
    for i in range(num_frames):
        prefix_hf[i + 1] = prefix_hf[i] + rms_hf[i]

    attack_frames = max(1, int(round(0.25 / ONSET_HOP_SEC)))
    for i in range(limit):
        # Sharpness of attack in first 0.25s + sustained hiss body over 1.5s
        attack_flux = max(flux[i:min(num_frames, i + attack_frames)], default=0.0)
        body_hf = (prefix_hf[i + win_frames] - prefix_hf[i]) / float(win_frames)
        # Prefer segments where energy rises sharply at i (not mid-hiss)
        pre_hf = (prefix_hf[i] - prefix_hf[max(0, i - 12)]) / float(max(1, min(i, 12)))
        onset_bonus = 1.0 + min(2.0, body_hf / max(pre_hf, 0.01)) * 0.35
        sc = (attack_flux * 1.4 + body_hf * 2.0) * onset_bonus
        if sc > best_score:
            best_score = sc
            best_start_frame = i

    start_sample = refine_onset_sample(samples, best_start_frame * hop, search_window_sec=0.080)
    end_sample = min(n, start_sample + int(round(target_dur * SAMPLE_RATE)))

    # Extend slightly up to max_dur if hiss is still loud at target_dur, or trim if silent
    max_end = min(n, start_sample + int(round(max_dur * SAMPLE_RATE)))
    min_end = min(n, start_sample + int(round(min_dur * SAMPLE_RATE)))
    end_sample = max(min_end, min(max_end, end_sample))

    seg = samples[start_sample:end_sample]
    return apply_fade(seg, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)


def make_seamless_rumble_loop(samples, target_min_dur=3.4, target_max_dur=4.2):
    """
    Build a seamless ~3.5-4.2s crossfaded loop from rumble.mp3 using equal-power
    overlap-add tiling and wrap-around tail-to-head crossfading.
    """
    trimmed = crop_zero_delay_onset(samples, tail_thresh_db=-38.0)
    edge_cut = min(int(0.10 * SAMPLE_RATE), len(trimmed) // 8)
    core = trimmed[edge_cut:len(trimmed) - edge_cut] if len(trimmed) > edge_cut * 4 else trimmed

    xfade_sec = 0.35
    xfade_n = min(int(xfade_sec * SAMPLE_RATE), len(core) // 3)

    combined = list(core)
    while len(combined) < int((target_min_dur + xfade_sec) * SAMPLE_RATE):
        overlap = min(xfade_n, len(combined) // 2, len(core) // 2)
        head_part = combined[:-overlap]
        tail_a = combined[-overlap:]
        head_b = core[:overlap]
        blended = []
        for i in range(overlap):
            u = i / float(max(1, overlap - 1))
            wa = math.cos(0.5 * math.pi * u)
            wb = math.sin(0.5 * math.pi * u)
            blended.append(tail_a[i] * wa + head_b[i] * wb)
        combined = head_part + blended + core[overlap:]

    max_len = int((target_max_dur + xfade_sec) * SAMPLE_RATE)
    if len(combined) > max_len:
        combined = combined[:max_len]

    wrap = min(xfade_n, len(combined) // 4)
    loop_len = len(combined) - wrap
    out = combined[:loop_len]
    for i in range(wrap):
        u = i / float(max(1, wrap - 1))
        w_head = math.sin(0.5 * math.pi * u)
        w_tail = math.cos(0.5 * math.pi * u)
        out[i] = out[i] * w_head + combined[loop_len + i] * w_tail

    return out


# ---------------------------------------------------------------------------
# Main Preprocessing Pipeline
# ---------------------------------------------------------------------------

def preprocess_all(project_dir, only_lab=False):
    sounds_dir = os.path.join(project_dir, "Sounds")
    if os.path.exists(STAGING_DIR):
        shutil.rmtree(STAGING_DIR)
    os.makedirs(os.path.join(STAGING_DIR, "Lab"), exist_ok=True)
    if not only_lab:
        os.makedirs(os.path.join(STAGING_DIR, "Player"), exist_ok=True)
        os.makedirs(os.path.join(STAGING_DIR, "Raptor"), exist_ok=True)

    summary = []
    cat_list = (("Lab", LAB_SPECS),) if only_lab else (("Player", PLAYER_SPECS), ("Raptor", RAPTOR_SPECS), ("Lab", LAB_SPECS))

    for category, specs in cat_list:
        for mp3_name, asset_base, mode, count, min_d, max_d, loudness_class in specs:
            mp3_path = os.path.join(sounds_dir, category, mp3_name)
            if not os.path.isfile(mp3_path):
                raise FileNotFoundError(f"Missing source MP3: {mp3_path}")

            if loudness_class == "step":
                target_rms_db = FOOTSTEP_TARGET_RMS_DBFS
                peak_ceil_db = FOOTSTEP_PEAK_CEILING_DBFS
            elif loudness_class == "lab_sfx":
                target_rms_db = LAB_SFX_TARGET_RMS_DBFS
                peak_ceil_db = LAB_SFX_PEAK_CEILING_DBFS
            else:
                target_rms_db = VOCAL_TARGET_RMS_DBFS
                peak_ceil_db = VOCAL_PEAK_CEILING_DBFS

            # For very long files (like 137s running-water.mp3), decode first 35s for fast slicing
            max_sec = 35.0 if mode == "slice" else None
            samples, raw_dur = decode_mp3_to_floats(mp3_path, max_seconds=max_sec)

            outputs = []
            if mode == "single":
                seg = crop_zero_delay_onset(samples, min_dur=min_d, max_dur=max_d)
                seg = apply_fade(seg, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)
                seg, rms_db, peak_db = normalize_equal_loudness(seg, target_rms_db, peak_ceil_db)
                write_wav_mono16(os.path.join(STAGING_DIR, category, f"{asset_base}.wav"), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "slice":
                slices = smart_onset_slice(samples, target_count=count, min_dur=min_d, max_dur=max_d)
                for idx, seg in enumerate(slices, start=1):
                    seg, rms_db, peak_db = normalize_equal_loudness(seg, target_rms_db, peak_ceil_db)
                    name = f"{asset_base}_{idx:02d}"
                    write_wav_mono16(os.path.join(STAGING_DIR, category, f"{name}.wav"), seg)
                    outputs.append((name, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "vocal":
                seg = crop_zero_delay_onset(samples)
                seg = apply_fade(seg, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)
                seg, rms_db, peak_db = normalize_equal_loudness(seg, target_rms_db, peak_ceil_db)
                write_wav_mono16(os.path.join(STAGING_DIR, category, f"{asset_base}.wav"), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "hiss_crop":
                seg = crop_hiss_attack(samples, min_dur=min_d, max_dur=max_d)
                seg, rms_db, peak_db = normalize_equal_loudness(seg, target_rms_db, peak_ceil_db)
                write_wav_mono16(os.path.join(STAGING_DIR, category, f"{asset_base}.wav"), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "rumble":
                # 1. Cleanly onset-cropped & normalized one-shot Raptor_Rumble
                oneshot = crop_zero_delay_onset(samples)
                oneshot = apply_fade(oneshot, MICRO_FADE_IN_SEC, TAIL_FADE_OUT_SEC)
                oneshot, rms_db, peak_db = normalize_equal_loudness(oneshot, target_rms_db, peak_ceil_db)
                write_wav_mono16(os.path.join(STAGING_DIR, category, f"{asset_base}.wav"), oneshot)
                outputs.append((asset_base, len(oneshot) / float(SAMPLE_RATE), rms_db, peak_db))

                # 2. Seamless crossfaded loop Raptor_Rumble_Loop (bLooping=True in UE)
                loop_seg = make_seamless_rumble_loop(samples, target_min_dur=min_d, target_max_dur=max_d)
                loop_seg, l_rms_db, l_peak_db = normalize_equal_loudness(loop_seg, target_rms_db, peak_ceil_db)
                loop_name = f"{asset_base}_Loop"
                write_wav_mono16(os.path.join(STAGING_DIR, category, f"{loop_name}.wav"), loop_seg)
                outputs.append((loop_name, len(loop_seg) / float(SAMPLE_RATE), l_rms_db, l_peak_db))

            summary.append({
                "category": category,
                "source": mp3_name,
                "raw_dur": round(raw_dur, 2),
                "mode": mode,
                "loudness_class": loudness_class,
                "count": len(outputs),
                "outputs": [
                    {
                        "name": o[0],
                        "dur": round(o[1], 3),
                        "rms_db": round(o[2], 2),
                        "peak_db": round(o[3], 2),
                    }
                    for o in outputs
                ],
            })

    with open(SUMMARY_JSON, "w", encoding="utf-8") as jf:
        json.dump(summary, jf, indent=2)

    total_wavs = sum(item["count"] for item in summary)
    print(f"\n[Preprocess] Processed {len(summary)} MP3s -> {total_wavs} clean 44.1kHz 16-bit mono WAVs in {STAGING_DIR}\n")
    print("| Category | Source MP3 | Raw (s) | Slices | Output Assets | Durations (s) | Active RMS (dBFS) | Peak (dBFS) |")
    print("|---|---|---:|---:|---|---|---|---|")
    for item in summary:
        names = ", ".join(o["name"] for o in item["outputs"])
        durs = ", ".join(f"{o['dur']:.2f}s" for o in item["outputs"])
        rms_vals = ", ".join(f"{o['rms_db']:.1f}" for o in item["outputs"])
        pk_vals = ", ".join(f"{o['peak_db']:.1f}" for o in item["outputs"])
        print(f"| {item['category']} | `{item['source']}` | {item['raw_dur']:.2f} | {item['count']} | {names} | {durs} | {rms_vals} | {pk_vals} |")
    return summary


# ---------------------------------------------------------------------------
# Unreal Engine Python Importer (runs when invoked via UnrealEditor-Cmd)
# ---------------------------------------------------------------------------

def import_into_unreal():
    import unreal

    only_lab = os.environ.get("PS_ONLY_LAB_AUDIO", "0") == "1"
    project_dir = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    if only_lab:
        if not os.path.isdir(os.path.join(STAGING_DIR, "Lab")):
            unreal.log("[PSUserAudioImport] Lab staging directory missing; running preprocess_all(only_lab=True)...")
            preprocess_all(project_dir, only_lab=True)
        categories = (("Lab", "/Game/Audio/SFX/Lab", os.path.join("Content", "Audio", "SFX", "Lab")),)
    else:
        if (not os.path.isdir(os.path.join(STAGING_DIR, "Player"))
                or not os.path.isdir(os.path.join(STAGING_DIR, "Raptor"))
                or not os.path.isdir(os.path.join(STAGING_DIR, "Lab"))):
            unreal.log("[PSUserAudioImport] Staging directory missing; running preprocess_all() first...")
            preprocess_all(project_dir, only_lab=False)
        categories = (
            ("Player", "/Game/Audio/Player", os.path.join("Content", "Audio", "Player")),
            ("Raptor", "/Game/Audio/Raptor", os.path.join("Content", "Audio", "Raptor")),
            ("Lab", "/Game/Audio/SFX/Lab", os.path.join("Content", "Audio", "SFX", "Lab")),
        )

    sa_path = "/Game/Audio/SA_PS_Spatial3D"
    sa = unreal.EditorAssetLibrary.load_asset(sa_path)
    if not sa:
        unreal.log_warning(f"[PSUserAudioImport] Could not load {sa_path}; attenuation_settings will remain default.")

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    total_imported = 0
    total_deleted = 0

    for category, dest_path, rel_disk_dir in categories:
        src_dir = os.path.join(STAGING_DIR, category)
        if not unreal.EditorAssetLibrary.does_directory_exist(dest_path):
            unreal.EditorAssetLibrary.make_directory(dest_path)

        wav_files = sorted(f for f in os.listdir(src_dir) if f.lower().endswith(".wav"))
        if not wav_files:
            raise RuntimeError(f"No WAV files found in {src_dir}")

        expected_names = set()
        tasks = []
        imported_names = []
        for wf in wav_files:
            asset_name = os.path.splitext(wf)[0]
            expected_names.add(asset_name)
            imported_names.append(asset_name)
            task = unreal.AssetImportTask()
            task.filename = os.path.join(src_dir, wf)
            task.destination_path = dest_path
            task.destination_name = asset_name
            task.replace_existing = True
            task.automated = True
            task.save = True
            tasks.append(task)

        asset_tools.import_asset_tasks(tasks)

        for name in imported_names:
            asset_path = f"{dest_path}/{name}"
            sw = unreal.EditorAssetLibrary.load_asset(asset_path)
            if sw:
                should_loop = name in LOOPING_ASSETS
                sw.set_editor_property("looping", should_loop)
                if sa:
                    try:
                        sw.set_editor_property("attenuation_settings", sa)
                    except Exception as exc:
                        unreal.log_warning(f"[PSUserAudioImport] Could not set attenuation_settings on {asset_path}: {exc}")
                unreal.EditorAssetLibrary.save_loaded_asset(sw, only_if_is_dirty=False)
                total_imported += 1
                unreal.log(f"[PSUserAudioImport] Imported & saved {asset_path} (bLooping={should_loop})")
            else:
                unreal.log_warning(f"[PSUserAudioImport] Failed to load SoundWave: {asset_path}")

        # Delete stale unused slices/assets in this category folder (check both AssetRegistry & disk)
        disk_dir = os.path.join(project_dir, rel_disk_dir)
        stale_bases = set()
        for full_asset_path in unreal.EditorAssetLibrary.list_assets(dest_path, recursive=False, include_folder=False):
            base = full_asset_path.split("/")[-1].split(".")[0]
            if base not in expected_names:
                stale_bases.add(base)
        if os.path.isdir(disk_dir):
            for fname in os.listdir(disk_dir):
                if fname.endswith(".uasset"):
                    base = os.path.splitext(fname)[0]
                    if base not in expected_names:
                        stale_bases.add(base)

        for base in sorted(stale_bases):
            pkg_path = f"{dest_path}/{base}"
            disk_path = os.path.join(disk_dir, f"{base}.uasset")
            deleted = unreal.EditorAssetLibrary.delete_asset(pkg_path)
            if not deleted and os.path.isfile(disk_path):
                os.remove(disk_path)
                deleted = True
            if deleted:
                total_deleted += 1
                unreal.log(f"[PSUserAudioImport] Deleted stale asset: {pkg_path}")
            else:
                unreal.log_warning(f"[PSUserAudioImport] Failed to delete stale asset: {pkg_path}")

    # Clean up staging directory after successful UE import
    if os.path.isdir(STAGING_DIR):
        shutil.rmtree(STAGING_DIR)
        unreal.log(f"[PSUserAudioImport] Cleaned up staging directory: {STAGING_DIR}")

    unreal.log(f"[PSUserAudioImport] Complete: {total_imported} SoundWave assets imported & saved, {total_deleted} stale assets removed.")


def main():
    try:
        import unreal  # noqa: F401
        in_unreal = True
    except ImportError:
        in_unreal = False

    if in_unreal:
        import_into_unreal()
    else:
        script_dir = os.path.dirname(os.path.abspath(__file__))
        project_dir = os.path.dirname(script_dir)
        preprocess_all(project_dir)


if __name__ == "__main__":
    main()
