#!/usr/bin/env python3
"""
Preprocess, Transient-Slice, Normalize, and Import all 21 user MP3s from
Sounds/Player/ and Sounds/Raptor/ into UE5 (/Game/Audio/Player/ & /Game/Audio/Raptor/).

Usage:
  1. Preprocess & slice into /tmp/ps_user_audio_staging/{Player,Raptor}/:
       python3 Scripts/process_user_audio.py

  2. Import WAVs into Content/Audio/{Player,Raptor}/ as USoundWave .uassets,
     assign SA_PS_Spatial3D attenuation, set bLooping=True on Raptor_Rumble_Loop,
     save all assets, and clean up /tmp/ps_user_audio_staging/:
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
TARGET_RMS_DBFS = -14.0
PEAK_CEILING_DBFS = -1.5
TARGET_RMS = 10.0 ** (TARGET_RMS_DBFS / 20.0)       # ~0.1995
PEAK_CEILING = 10.0 ** (PEAK_CEILING_DBFS / 20.0)   # ~0.8414
FADE_SEC = 0.010  # 10 ms fade-in/out

STAGING_DIR = "/tmp/ps_user_audio_staging"
SUMMARY_JSON = os.path.join(STAGING_DIR, "summary.json")

# Specification for all 21 user MP3s:
#   mode: "single" (trim cleanly), "slice" (transient slice into N 0.35-0.55s variants),
#         "vocal" (trim & normalize full vocal), "loop" (seamless ~3.5-4.5s crossfaded loop)
PLAYER_SPECS = [
    ("footstep-asphalt.mp3",       "Player_Footstep_Asphalt",        "single", 1, 0.35, 0.50),
    ("footstep-concrete.mp3",      "Player_Footstep_Concrete",       "single", 1, 0.35, 0.50),
    ("footstep-generic.mp3",       "Player_Footstep_Generic",        "single", 1, 0.35, 0.50),
    ("footstep-hall.mp3",          "Player_Footstep_Hall",           "slice",  5, 0.42, 0.52),
    ("footstep-water.mp3",         "Player_Footstep_Water",          "slice",  5, 0.42, 0.54),
    ("footstep-grass.mp3",         "Player_Footstep_Grass",          "slice",  4, 0.40, 0.50),
    ("running-3.mp3",              "Player_Running_3",               "slice",  5, 0.36, 0.46),
    ("running-asphalt.mp3",        "Player_Running_Asphalt",         "slice",  5, 0.36, 0.46),
    ("running-gravel.mp3",         "Player_Running_Gravel",          "slice",  5, 0.36, 0.46),
    ("running-water.mp3",          "Player_Running_Water",           "slice",  5, 0.38, 0.50),
    ("running_crawling-metal.mp3", "Player_Running_Crawling_Metal",  "slice",  5, 0.40, 0.52),
    ("running-dirt.mp3",           "Player_Running_Dirt",            "slice",  4, 0.36, 0.46),
    ("running-grass.mp3",          "Player_Running_Grass",           "slice",  4, 0.36, 0.46),
]

RAPTOR_SPECS = [
    ("footstep.mp3",     "Raptor_Footstep",     "slice", 5, 0.42, 0.54),
    ("running.mp3",      "Raptor_Running",      "slice", 5, 0.36, 0.48),
    ("roar.mp3",         "Raptor_Roar",         "vocal", 1, 0.0,  0.0),
    ("growl.mp3",        "Raptor_Growl",        "vocal", 1, 0.0,  0.0),
    ("growl-random.mp3", "Raptor_Growl_Random", "vocal", 1, 0.0,  0.0),
    ("groan.mp3",        "Raptor_Groan",        "vocal", 1, 0.0,  0.0),
    ("squeal.mp3",       "Raptor_Squeal",       "vocal", 1, 0.0,  0.0),
    ("rumble.mp3",       "Raptor_Rumble_Loop",  "loop",  1, 3.4,  4.4),
]

LOOPING_ASSETS = {"Raptor_Rumble_Loop"}


# ---------------------------------------------------------------------------
# Audio I/O & DSP Helpers (stdlib + macOS afconvert)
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


def frame_rms_envelope(samples, hop_sec=0.010, win_sec=0.020):
    """Compute short-time RMS energy envelope."""
    n = len(samples)
    hop = max(1, int(SAMPLE_RATE * hop_sec))
    win = max(hop, int(SAMPLE_RATE * win_sec))
    env = []
    for start in range(0, n, hop):
        end = min(n, start + win)
        acc = 0.0
        for i in range(start, end):
            v = samples[i]
            acc += v * v
        env.append(math.sqrt(acc / max(1, end - start)))
    return env, hop


def trim_silence(samples, threshold_db=-40.0, pre_pad=0.015, post_pad=0.025):
    """Strip leading and trailing silence below threshold_db (relative to peak or absolute)."""
    if not samples:
        return samples
    peak = max((abs(s) for s in samples), default=0.0)
    if peak < 1e-6:
        return samples
    abs_thresh = 10.0 ** (threshold_db / 20.0)
    rel_thresh = peak * 0.015
    thresh = max(abs_thresh * 0.5, min(abs_thresh, rel_thresh))

    env, hop = frame_rms_envelope(samples, hop_sec=0.005, win_sec=0.015)
    first_idx = 0
    for idx, val in enumerate(env):
        if val >= thresh:
            first_idx = idx
            break
    last_idx = len(env) - 1
    for idx in range(len(env) - 1, -1, -1):
        if env[idx] >= thresh:
            last_idx = idx
            break

    start_s = max(0, first_idx * hop - int(pre_pad * SAMPLE_RATE))
    end_s = min(len(samples), (last_idx + 1) * hop + int(post_pad * SAMPLE_RATE))
    if end_s <= start_s:
        return samples
    return samples[start_s:end_s]


def apply_fade(samples, fade_in_sec=FADE_SEC, fade_out_sec=FADE_SEC):
    """Apply smooth raised-cosine fade-in and fade-out to eliminate clicks."""
    n = len(samples)
    if n == 0:
        return samples
    out = list(samples)
    fi = min(int(fade_in_sec * SAMPLE_RATE), n // 3)
    fo = min(int(fade_out_sec * SAMPLE_RATE), n // 3)
    for i in range(fi):
        g = 0.5 * (1.0 - math.cos(math.pi * i / float(max(1, fi))))
        out[i] *= g
    for i in range(fo):
        g = 0.5 * (1.0 - math.cos(math.pi * i / float(max(1, fo))))
        out[n - 1 - i] *= g
    return out


def normalize_loudness(samples, target_rms=TARGET_RMS, peak_ceiling=PEAK_CEILING):
    """
    Loudness-normalize to target RMS (-14 dBFS / ~-14 LUFS) with soft-knee limiting
    so peaks never exceed peak_ceiling (-1.5 dBFS).
    """
    if not samples:
        return samples, -99.0, -99.0

    # Remove DC offset
    mean = sum(samples) / float(len(samples))
    if abs(mean) > 1e-5:
        samples = [s - mean for s in samples]

    # Active-frame RMS (ignore frames below -48 dBFS)
    env, _ = frame_rms_envelope(samples, hop_sec=0.010, win_sec=0.020)
    gate = 10.0 ** (-48.0 / 20.0)
    active = [e * e for e in env if e >= gate]
    if active:
        rms = math.sqrt(sum(active) / float(len(active)))
    else:
        rms = math.sqrt(sum(s * s for s in samples) / float(len(samples)))

    peak = max((abs(s) for s in samples), default=0.0)
    if rms < 1e-7 or peak < 1e-7:
        return samples, -99.0, -99.0

    gain = target_rms / rms
    # Cap excessive gain on very quiet/sparse clips so noise floor isn't blown up
    gain = min(gain, 16.0)

    scaled = [s * gain for s in samples]
    new_peak = peak * gain

    if new_peak > peak_ceiling:
        # Soft-knee limiter above knee = 0.72 * peak_ceiling
        knee = peak_ceiling * 0.72
        headroom = peak_ceiling - knee
        limited = []
        for s in scaled:
            a = abs(s)
            if a <= knee:
                limited.append(s)
            else:
                over = (a - knee) / max(1e-6, headroom)
                shaped = knee + headroom * math.tanh(over)
                limited.append(math.copysign(shaped, s))
        scaled = limited

    # Final hard safety scale to guarantee peak <= peak_ceiling
    final_peak = max((abs(s) for s in scaled), default=0.0)
    if final_peak > peak_ceiling:
        scale = peak_ceiling / final_peak
        scaled = [s * scale for s in scaled]
        final_peak = peak_ceiling

    final_rms = math.sqrt(sum(s * s for s in scaled) / float(len(scaled)))
    rms_db = 20.0 * math.log10(max(1e-9, final_rms))
    peak_db = 20.0 * math.log10(max(1e-9, final_peak))
    return scaled, rms_db, peak_db


def smart_transient_slice(samples, target_count, min_dur=0.35, max_dur=0.55):
    """
    Detect distinct step transients in a long footstep/running recording and
    extract `target_count` clean single-step slices of duration [min_dur, max_dur].
    """
    n = len(samples)
    total_dur = n / float(SAMPLE_RATE)
    desired_dur = 0.5 * (min_dur + max_dur)

    env, hop = frame_rms_envelope(samples, hop_sec=0.010, win_sec=0.020)
    num_frames = len(env)
    if num_frames < 10:
        return [samples]

    # Compute positive onset flux (energy rise) + local energy
    flux = [0.0] * num_frames
    for i in range(1, num_frames):
        diff = env[i] - env[i - 1]
        flux[i] = max(0.0, diff) * 1.6 + env[i] * 0.4

    # Smooth flux slightly (3-frame moving average)
    smooth = [0.0] * num_frames
    for i in range(num_frames):
        lo = max(0, i - 1)
        hi = min(num_frames, i + 2)
        smooth[i] = sum(flux[lo:hi]) / float(hi - lo)

    # Find local maxima above noise floor
    max_s = max(smooth)
    floor = max_s * 0.20
    candidates = []
    for i in range(2, num_frames - 2):
        v = smooth[i]
        if v >= floor and v >= smooth[i - 1] and v >= smooth[i + 1] and v >= smooth[i - 2] and v >= smooth[i + 2]:
            candidates.append((v, i))

    # Minimum spacing between selected peaks (in frames, 1 frame = 10ms)
    # Prefer wider spacing when the recording is long so variants sound distinct
    min_gap_sec = min(0.55, max(0.32, (total_dur * 0.72) / float(max(1, target_count))))
    min_gap_frames = max(int(min_dur * 0.80 / 0.010), int(min_gap_sec / 0.010))

    # Greedy peak selection: highest score first with minimum separation
    candidates.sort(key=lambda x: x[0], reverse=True)
    selected_frames = []
    for score, idx in candidates:
        t_sec = idx * 0.010
        # Keep away from the very tail where a full slice won't fit
        if t_sec > total_dur - min_dur * 0.75:
            continue
        if all(abs(idx - existing) >= min_gap_frames for existing in selected_frames):
            selected_frames.append(idx)
            if len(selected_frames) >= target_count:
                break

    # If fewer peaks than target_count (e.g. short or dense continuous recording),
    # divide recording into target_count equal zones and pick strongest local peak in each
    if len(selected_frames) < target_count:
        selected_frames = []
        usable_dur = max(min_dur, total_dur - min_dur * 0.5)
        zone_len = usable_dur / float(target_count)
        for z in range(target_count):
            z_start = int((z * zone_len) / 0.010)
            z_end = min(num_frames - 1, int(((z + 1) * zone_len) / 0.010))
            if z_end <= z_start:
                selected_frames.append(min(num_frames - 1, z_start))
            else:
                best_i = max(range(z_start, z_end), key=lambda k: smooth[k])
                selected_frames.append(best_i)

    selected_frames.sort()

    # Extract each slice: walk back slightly from peak to capture crisp onset attack
    slices = []
    for idx_pos, pk_frame in enumerate(selected_frames):
        # Walk back up to 8 frames (80ms) to find local trough before peak
        search_lo = max(0, pk_frame - 8)
        trough_frame = pk_frame
        trough_val = env[pk_frame]
        for f in range(pk_frame - 1, search_lo - 1, -1):
            if env[f] <= trough_val:
                trough_val = env[f]
                trough_frame = f
            else:
                # Stop once energy starts rising again behind the trough
                if trough_frame < pk_frame - 1:
                    break
        start_sample = max(0, trough_frame * hop - int(0.012 * SAMPLE_RATE))

        # Determine slice end: target desired_dur, clamped to [min_dur, max_dur]
        # Avoid bleeding into the next selected transient if very close
        slice_dur = desired_dur
        if idx_pos + 1 < len(selected_frames):
            next_start = max(0, (selected_frames[idx_pos + 1] - 3) * hop)
            gap_sec = (next_start - start_sample) / float(SAMPLE_RATE)
            if min_dur <= gap_sec < slice_dur:
                slice_dur = gap_sec

        slice_len = int(slice_dur * SAMPLE_RATE)
        end_sample = min(n, start_sample + slice_len)
        # If near end of file, shift start back to preserve min_dur
        if (end_sample - start_sample) < int(min_dur * SAMPLE_RATE):
            start_sample = max(0, end_sample - int(min_dur * SAMPLE_RATE))

        seg = samples[start_sample:end_sample]
        seg = apply_fade(seg, FADE_SEC, FADE_SEC)
        slices.append(seg)

    return slices


def make_seamless_rumble_loop(samples, target_min_dur=3.4, target_max_dur=4.4):
    """
    Build a seamless ~3.5-4.2s crossfaded loop from rumble.mp3 using equal-power
    overlap-add tiling and wrap-around tail-to-head crossfading.
    """
    trimmed = trim_silence(samples, threshold_db=-38.0, pre_pad=0.02, post_pad=0.02)
    # Trim soft attack/decay edges slightly so the body stays steady
    edge_cut = min(int(0.10 * SAMPLE_RATE), len(trimmed) // 8)
    core = trimmed[edge_cut:len(trimmed) - edge_cut] if len(trimmed) > edge_cut * 4 else trimmed

    xfade_sec = 0.35
    xfade_n = min(int(xfade_sec * SAMPLE_RATE), len(core) // 3)

    # Tile core until length >= target_min_dur + xfade_sec
    combined = list(core)
    while len(combined) < int((target_min_dur + xfade_sec) * SAMPLE_RATE):
        overlap = min(xfade_n, len(combined) // 2, len(core) // 2)
        head_part = combined[:-overlap]
        tail_a = combined[-overlap:]
        head_b = core[:overlap]
        blended = []
        for i in range(overlap):
            u = i / float(max(1, overlap - 1))
            # Equal-power crossfade
            wa = math.cos(0.5 * math.pi * u)
            wb = math.sin(0.5 * math.pi * u)
            blended.append(tail_a[i] * wa + head_b[i] * wb)
        combined = head_part + blended + core[overlap:]

    # Trim to at most target_max_dur + xfade_sec before wrap
    max_len = int((target_max_dur + xfade_sec) * SAMPLE_RATE)
    if len(combined) > max_len:
        combined = combined[:max_len]

    # Wrap-around seamless loop: fold last `xfade_n` samples onto first `xfade_n` samples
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

def preprocess_all(project_dir):
    sounds_dir = os.path.join(project_dir, "Sounds")
    if os.path.exists(STAGING_DIR):
        shutil.rmtree(STAGING_DIR)
    os.makedirs(os.path.join(STAGING_DIR, "Player"), exist_ok=True)
    os.makedirs(os.path.join(STAGING_DIR, "Raptor"), exist_ok=True)

    summary = []

    for category, specs in (("Player", PLAYER_SPECS), ("Raptor", RAPTOR_SPECS)):
        for mp3_name, asset_base, mode, count, min_d, max_d in specs:
            mp3_path = os.path.join(sounds_dir, category, mp3_name)
            if not os.path.isfile(mp3_path):
                raise FileNotFoundError(f"Missing source MP3: {mp3_path}")

            # For very long files (like 137s running-water.mp3), decode first 35s for fast slicing
            max_sec = 35.0 if mode == "slice" else None
            samples, raw_dur = decode_mp3_to_floats(mp3_path, max_seconds=max_sec)

            outputs = []
            if mode == "single":
                seg = trim_silence(samples, threshold_db=-42.0, pre_pad=0.010, post_pad=0.020)
                if len(seg) > int(max_d * SAMPLE_RATE):
                    seg = seg[:int(max_d * SAMPLE_RATE)]
                seg = apply_fade(seg, FADE_SEC, FADE_SEC)
                seg, rms_db, peak_db = normalize_loudness(seg)
                wav_name = f"{asset_base}.wav"
                write_wav_mono16(os.path.join(STAGING_DIR, category, wav_name), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "slice":
                trimmed = trim_silence(samples, threshold_db=-44.0, pre_pad=0.020, post_pad=0.020)
                slices = smart_transient_slice(trimmed, count, min_dur=min_d, max_dur=max_d)
                for idx, seg in enumerate(slices, start=1):
                    seg, rms_db, peak_db = normalize_loudness(seg)
                    name = f"{asset_base}_{idx:02d}"
                    wav_name = f"{name}.wav"
                    write_wav_mono16(os.path.join(STAGING_DIR, category, wav_name), seg)
                    outputs.append((name, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "vocal":
                seg = trim_silence(samples, threshold_db=-42.0, pre_pad=0.015, post_pad=0.035)
                seg = apply_fade(seg, FADE_SEC, FADE_SEC)
                seg, rms_db, peak_db = normalize_loudness(seg)
                wav_name = f"{asset_base}.wav"
                write_wav_mono16(os.path.join(STAGING_DIR, category, wav_name), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            elif mode == "loop":
                seg = make_seamless_rumble_loop(samples, target_min_dur=min_d, target_max_dur=max_d)
                seg, rms_db, peak_db = normalize_loudness(seg)
                wav_name = f"{asset_base}.wav"
                write_wav_mono16(os.path.join(STAGING_DIR, category, wav_name), seg)
                outputs.append((asset_base, len(seg) / float(SAMPLE_RATE), rms_db, peak_db))

            summary.append({
                "category": category,
                "source": mp3_name,
                "raw_dur": round(raw_dur, 2),
                "mode": mode,
                "count": len(outputs),
                "outputs": [
                    {
                        "name": o[0],
                        "dur": round(o[1], 2),
                        "rms_db": round(o[2], 1),
                        "peak_db": round(o[3], 1),
                    }
                    for o in outputs
                ],
            })

    with open(SUMMARY_JSON, "w", encoding="utf-8") as jf:
        json.dump(summary, jf, indent=2)

    total_wavs = sum(item["count"] for item in summary)
    print(f"\n[Preprocess] Processed {len(summary)} MP3s -> {total_wavs} clean 44.1kHz 16-bit mono WAVs in {STAGING_DIR}\n")
    print(f"{'Category':<8} {'Source MP3':<28} {'Raw(s)':>7} {'Mode':<7} {'Count':>5}  {'Slice Durations (s)'}")
    print("-" * 100)
    for item in summary:
        durs = ", ".join(f"{o['dur']:.2f}s" for o in item["outputs"])
        print(f"{item['category']:<8} {item['source']:<28} {item['raw_dur']:>7.2f} {item['mode']:<7} {item['count']:>5}  {durs}")
    return summary


# ---------------------------------------------------------------------------
# Unreal Engine Python Importer (runs when invoked via UnrealEditor-Cmd)
# ---------------------------------------------------------------------------

def import_into_unreal():
    import unreal

    project_dir = os.path.normpath(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
    if not os.path.isdir(os.path.join(STAGING_DIR, "Player")) or not os.path.isdir(os.path.join(STAGING_DIR, "Raptor")):
        unreal.log("[PSUserAudioImport] Staging directory missing; running preprocess_all() first...")
        preprocess_all(project_dir)

    sa_path = "/Game/Audio/SA_PS_Spatial3D"
    sa = unreal.EditorAssetLibrary.load_asset(sa_path)
    if not sa:
        unreal.log_warning(f"[PSUserAudioImport] Could not load {sa_path}; attenuation_settings will remain default.")

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    total_imported = 0

    for category in ("Player", "Raptor"):
        src_dir = os.path.join(STAGING_DIR, category)
        dest_path = f"/Game/Audio/{category}"
        if not unreal.EditorAssetLibrary.does_directory_exist(dest_path):
            unreal.EditorAssetLibrary.make_directory(dest_path)

        wav_files = sorted(f for f in os.listdir(src_dir) if f.lower().endswith(".wav"))
        if not wav_files:
            raise RuntimeError(f"No WAV files found in {src_dir}")

        tasks = []
        imported_names = []
        for wf in wav_files:
            asset_name = os.path.splitext(wf)[0]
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

    # Clean up staging directory after successful UE import
    if os.path.isdir(STAGING_DIR):
        shutil.rmtree(STAGING_DIR)
        unreal.log(f"[PSUserAudioImport] Cleaned up staging directory: {STAGING_DIR}")

    unreal.log(f"[PSUserAudioImport] Complete: {total_imported} SoundWave assets imported and saved.")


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
