"""
Milestone 18A — Full Audio Suite Preprocessor & UE 5.9 Importer.

Processes raw .mp3 recordings from Sounds/Player/, Sounds/Raptor/, and Sounds/Lab/
into clean 44.1 kHz 16-bit mono WAV files (onset-cropped, loudness-normalized,
click-free fades) and imports them as USoundWave assets into Unreal Engine.

Run via:
  UnrealEditor-Cmd PrimalSilence.uproject -ExecutePythonScript="Scripts/import_m18a_audio.py" -unattended -nop4 -nosplash -stdout
"""

import math
import os
import shutil
import struct
import subprocess
import tempfile
import wave

import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
FFMPEG_BIN = "/opt/homebrew/bin/ffmpeg"
SAMPLE_RATE = 44100


def decode_mp3_to_pcm(mp3_path, start_sec=None, duration_sec=None):
    """Decode an .mp3 to normalized float samples [-1, 1] at 44.1 kHz mono."""
    if not os.path.exists(mp3_path):
        raise FileNotFoundError(f"Missing audio source: {mp3_path}")

    cmd = [FFMPEG_BIN, "-hide_banner", "-loglevel", "error"]
    if start_sec is not None:
        cmd += ["-ss", f"{start_sec:.3f}"]
    cmd += ["-i", mp3_path]
    if duration_sec is not None:
        cmd += ["-t", f"{duration_sec:.3f}"]
    cmd += ["-ac", "1", "-ar", str(SAMPLE_RATE), "-f", "s16le", "pipe:1"]

    raw = subprocess.check_output(cmd)
    count = len(raw) // 2
    ints = struct.unpack(f"<{count}h", raw)
    return [s / 32768.0 for s in ints]


def trim_silence(samples, onset_thresh=0.025, trail_thresh=0.008, pre_pad_ms=4.0, post_pad_ms=35.0):
    """Crop leading dead air tightly to transient onset and trim trailing silence."""
    if not samples:
        return samples
    peak = max(abs(x) for x in samples)
    if peak < 1e-6:
        return samples

    onset_level = peak * onset_thresh
    trail_level = peak * trail_thresh

    start_idx = 0
    for i, s in enumerate(samples):
        if abs(s) >= onset_level:
            start_idx = i
            break

    end_idx = len(samples)
    for i in range(len(samples) - 1, start_idx, -1):
        if abs(samples[i]) >= trail_level:
            end_idx = i + 1
            break

    pre_pad = int(SAMPLE_RATE * (pre_pad_ms / 1000.0))
    post_pad = int(SAMPLE_RATE * (post_pad_ms / 1000.0))
    start_idx = max(0, start_idx - pre_pad)
    end_idx = min(len(samples), end_idx + post_pad)
    return samples[start_idx:end_idx]


def apply_fades(samples, fade_in_ms=6.0, fade_out_ms=25.0):
    n = len(samples)
    if n == 0:
        return samples
    out = list(samples)
    fi = min(n // 3, int(SAMPLE_RATE * (fade_in_ms / 1000.0)))
    fo = min(n // 2, int(SAMPLE_RATE * (fade_out_ms / 1000.0)))
    for i in range(fi):
        out[i] *= i / float(max(1, fi))
    for i in range(fo):
        out[n - 1 - i] *= i / float(max(1, fo))
    return out


def normalize_peak(samples, target_dbfs=-1.5):
    if not samples:
        return samples
    peak = max(abs(x) for x in samples)
    if peak < 1e-6:
        return samples
    target_amp = 10.0 ** (target_dbfs / 20.0)
    gain = target_amp / peak
    return [max(-0.999, min(0.999, x * gain)) for x in samples]


def calc_rms_dbfs(samples):
    if not samples:
        return -120.0
    rms = math.sqrt(sum(x * x for x in samples) / float(len(samples)))
    return 20.0 * math.log10(max(rms, 1e-9))


def calc_peak_dbfs(samples):
    if not samples:
        return -120.0
    peak = max(abs(x) for x in samples)
    return 20.0 * math.log10(max(peak, 1e-9))


def biquad_peaking_eq(samples, freq_hz=110.0, q=0.85, gain_db=6.5):
    """RBJ peaking EQ biquad filter for low-end thump emphasis (60-180 Hz)."""
    if not samples:
        return samples
    a_amp = 10.0 ** (gain_db / 40.0)
    w0 = 2.0 * math.pi * freq_hz / float(SAMPLE_RATE)
    alpha = math.sin(w0) / (2.0 * q)
    cos_w0 = math.cos(w0)

    b0 = 1.0 + alpha * a_amp
    b1 = -2.0 * cos_w0
    b2 = 1.0 - alpha * a_amp
    a0 = 1.0 + alpha / a_amp
    a1 = -2.0 * cos_w0
    a2 = 1.0 - alpha / a_amp

    b0 /= a0
    b1 /= a0
    b2 /= a0
    a1 /= a0
    a2 /= a0

    z1 = 0.0
    z2 = 0.0
    out = []
    for x in samples:
        y = b0 * x + z1
        z1 = b1 * x - a1 * y + z2
        z2 = b2 * x - a2 * y
        out.append(y)
    return out


def soft_knee_compress(
    samples,
    thresh_db=-26.0,
    ratio=6.0,
    knee_db=10.0,
    attack_ms=0.6,
    release_ms=40.0,
    drive=2.1,
):
    """Soft-knee envelope compressor + subtle tanh saturation for +6-8 dB RMS boost."""
    if not samples:
        return samples
    att = math.exp(-1.0 / (SAMPLE_RATE * (attack_ms / 1000.0)))
    rel = math.exp(-1.0 / (SAMPLE_RATE * (release_ms / 1000.0)))
    half_k = knee_db * 0.5
    inv_r_m1 = (1.0 / ratio) - 1.0

    env = 0.0
    out = []
    for x in samples:
        ax = abs(x)
        if ax > env:
            env = att * env + (1.0 - att) * ax
        else:
            env = rel * env + (1.0 - rel) * ax
        if env < 1e-7:
            out.append(x)
            continue
        xdb = 20.0 * math.log10(env)
        if xdb <= thresh_db - half_k:
            ydb = xdb
        elif xdb < thresh_db + half_k:
            d = xdb - thresh_db + half_k
            ydb = xdb + inv_r_m1 * (d * d) / (2.0 * knee_db)
        else:
            ydb = thresh_db + (xdb - thresh_db) / ratio
        gain = 10.0 ** ((ydb - xdb) / 20.0)
        out.append(x * gain)

    out = normalize_peak(out, target_dbfs=-0.2)
    if drive > 1.0:
        norm_tanh = math.tanh(drive)
        out = [math.tanh(x * drive) / norm_tanh for x in out]
    return out


def boost_raptor_footstep(samples):
    """Milestone 19: Heavy low-end thump (60-180 Hz +6.5 dB), soft-knee compression (+6-8 dB RMS), -0.2 dBFS peak."""
    orig_rms = calc_rms_dbfs(samples)
    # Remove any DC offset before low-end boost
    mean_dc = sum(samples) / float(max(1, len(samples)))
    proc = [x - mean_dc for x in samples]
    # 60-180 Hz low-end thump emphasis
    proc = biquad_peaking_eq(proc, freq_hz=110.0, q=0.85, gain_db=6.5)
    proc = normalize_peak(proc, target_dbfs=-0.5)
    # Soft-knee compression for +6-8 dB RMS lift
    proc = soft_knee_compress(
        proc,
        thresh_db=-26.0,
        ratio=6.0,
        knee_db=10.0,
        attack_ms=0.6,
        release_ms=40.0,
        drive=2.1,
    )
    proc = apply_fades(proc, fade_in_ms=3.0, fade_out_ms=20.0)
    proc = normalize_peak(proc, target_dbfs=-0.2)
    new_rms = calc_rms_dbfs(proc)
    new_peak = calc_peak_dbfs(proc)
    return proc, orig_rms, new_rms, new_peak


def trim_vocal_envelope(
    samples,
    win_ms=20.0,
    hop_ms=5.0,
    onset_rel_db=-16.0,
    sustain_ms=60.0,
    trail_rel_db=-24.0,
    pre_pad_ms=30.0,
    post_pad_ms=120.0,
    fade_in_ms=28.0,
    fade_out_ms=100.0,
):
    """
    Milestone 20: Robust sustained RMS-envelope trimmer for Raptor vocalizations.
    Skips leading dead air and quiet mic/room noise floors, trims to (onset - pre_pad_ms),
    applies a crisp fade-in so vocal onset fires in < 50 ms, and trims excess trailing silence.
    Returns (trimmed_samples, raw_onset_ms, trimmed_onset_ms).
    """
    n = len(samples)
    if n == 0:
        return samples, 0.0, 0.0

    win = max(1, int(SAMPLE_RATE * (win_ms / 1000.0)))
    hop = max(1, int(SAMPLE_RATE * (hop_ms / 1000.0)))
    env_db = []
    for pos in range(0, max(1, n - win + 1), hop):
        seg = samples[pos : pos + win]
        rms = math.sqrt(sum(x * x for x in seg) / float(len(seg)))
        env_db.append((pos, 20.0 * math.log10(max(rms, 1e-9))))

    if not env_db:
        return samples, 0.0, 0.0

    max_rms_db = max(db for _, db in env_db)
    onset_thresh_db = max_rms_db + onset_rel_db
    trail_thresh_db = max_rms_db + trail_rel_db
    sustain_hops = max(1, int(round(sustain_ms / hop_ms)))

    onset_idx = 0
    for i in range(len(env_db)):
        end_check = min(len(env_db), i + sustain_hops)
        if all(env_db[j][1] >= onset_thresh_db for j in range(i, end_check)):
            onset_idx = env_db[i][0]
            break

    trail_idx = n
    for i in range(len(env_db) - 1, -1, -1):
        if env_db[i][1] >= trail_thresh_db:
            trail_idx = min(n, env_db[i][0] + win)
            break

    pre_pad = int(SAMPLE_RATE * (pre_pad_ms / 1000.0))
    post_pad = int(SAMPLE_RATE * (post_pad_ms / 1000.0))
    start_idx = max(0, onset_idx - pre_pad)
    end_idx = min(n, max(start_idx + win, trail_idx + post_pad))

    trimmed = list(samples[start_idx:end_idx])
    # Remove any DC offset
    mean_dc = sum(trimmed) / float(max(1, len(trimmed)))
    trimmed = [x - mean_dc for x in trimmed]

    # Use a crisp fade-in (shorter if vocalization already starts at sample 0)
    eff_fade_in = fade_in_ms if start_idx > 0 else min(fade_in_ms, 10.0)
    trimmed = apply_fades(trimmed, fade_in_ms=eff_fade_in, fade_out_ms=fade_out_ms)

    raw_onset_ms = (onset_idx / float(SAMPLE_RATE)) * 1000.0
    trimmed_onset_ms = ((onset_idx - start_idx) / float(SAMPLE_RATE)) * 1000.0
    return trimmed, raw_onset_ms, trimmed_onset_ms


def match_vocal_loudness(samples, target_rms_dbfs=-16.0, target_peak_dbfs=-0.5):
    """Normalize peak to target_peak_dbfs and gently lift RMS if quieter than target_rms_dbfs."""
    proc = normalize_peak(samples, target_dbfs=target_peak_dbfs)
    cur_rms = calc_rms_dbfs(proc)
    if cur_rms < target_rms_dbfs - 0.8:
        # Gentle soft-knee compression to bring RMS up to match Scream/Screech without harsh clipping
        deficit = target_rms_dbfs - cur_rms
        thresh = max(-28.0, -14.0 - deficit * 1.4)
        ratio = min(4.5, 2.0 + deficit * 0.45)
        proc = soft_knee_compress(
            proc,
            thresh_db=thresh,
            ratio=ratio,
            knee_db=8.0,
            attack_ms=3.0,
            release_ms=80.0,
            drive=1.15,
        )
        proc = normalize_peak(proc, target_dbfs=target_peak_dbfs)
    return proc


def make_seamless_loop(samples, crossfade_ms=120.0):
    """Crossfade end into start so looping audio has zero click."""
    cf = int(SAMPLE_RATE * (crossfade_ms / 1000.0))
    if len(samples) <= cf * 3:
        return apply_fades(samples, 10.0, 10.0)
    body = list(samples[:-cf])
    tail = samples[-cf:]
    for i in range(cf):
        t = i / float(cf)
        body[i] = body[i] * t + tail[i] * (1.0 - t)
    return body


def slice_transients(samples, num_slices=3, slice_dur_sec=0.45, min_gap_sec=0.35):
    """Extract clean onset-cropped single-event slices from a multi-step recording."""
    n = len(samples)
    win = int(SAMPLE_RATE * 0.015)  # 15 ms RMS window
    hop = int(SAMPLE_RATE * 0.005)  # 5 ms hop
    energies = []
    for pos in range(0, max(1, n - win), hop):
        seg = samples[pos : pos + win]
        rms = math.sqrt(sum(x * x for x in seg) / float(len(seg)))
        energies.append((pos, rms))

    if not energies:
        return [samples] * num_slices

    max_rms = max(e[1] for e in energies)
    if max_rms < 1e-6:
        return [samples] * num_slices

    # Find local peaks above 35% of max RMS separated by min_gap_sec
    min_gap_samples = int(SAMPLE_RATE * min_gap_sec)
    candidates = []
    for idx in range(1, len(energies) - 1):
        pos, val = energies[idx]
        if val >= max_rms * 0.35 and val >= energies[idx - 1][1] and val >= energies[idx + 1][1]:
            candidates.append((val, pos))
    candidates.sort(reverse=True)

    chosen_starts = []
    for val, pos in candidates:
        if all(abs(pos - c) >= min_gap_samples for c in chosen_starts):
            chosen_starts.append(pos)
            if len(chosen_starts) >= num_slices:
                break
    chosen_starts.sort()

    # Fallback: evenly spaced slices if recording only had 1-2 peaks
    slice_len = int(SAMPLE_RATE * slice_dur_sec)
    if len(chosen_starts) == 0:
        chosen_starts = [0]

    slices = []
    for i in range(num_slices):
        peak_pos = chosen_starts[i % len(chosen_starts)]
        # Walk backwards up to 45 ms to find crisp onset
        back_limit = max(0, peak_pos - int(SAMPLE_RATE * 0.045))
        onset = peak_pos
        thresh = max_rms * 0.12
        for p in range(peak_pos, back_limit, -1):
            if abs(samples[p]) < thresh:
                onset = p
                break
        start = max(0, onset - int(SAMPLE_RATE * 0.003))
        end = min(n, start + slice_len)
        seg = samples[start:end]
        seg = trim_silence(seg, onset_thresh=0.04, trail_thresh=0.015, pre_pad_ms=3.0, post_pad_ms=25.0)
        seg = apply_fades(seg, fade_in_ms=4.0, fade_out_ms=22.0)
        seg = normalize_peak(seg, target_dbfs=-1.0)
        slices.append(seg)
    return slices


def write_wav(path, samples):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(SAMPLE_RATE)
        packed = struct.pack(
            f"<{len(samples)}h",
            *[int(max(-32767, min(32767, round(x * 32767.0)))) for x in samples],
        )
        wf.writeframes(packed)


def import_wav_to_unreal(wav_path, dest_folder, asset_name, looping=False, attenuation_obj=None):
    task = unreal.AssetImportTask()
    task.filename = wav_path
    task.destination_path = dest_folder
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    asset_path = f"{dest_folder}/{asset_name}"
    sound = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not sound:
        unreal.log_error(f"[M18A Audio] FAILED to load imported asset: {asset_path}")
        return False

    try:
        sound.set_editor_property("looping", looping)
    except Exception:
        pass

    if attenuation_obj is not None:
        try:
            sound.set_editor_property("attenuation_settings", attenuation_obj)
        except Exception:
            pass

    unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False)
    dur = sound.get_editor_property("duration") if hasattr(sound, "get_editor_property") else 0.0
    unreal.log(f"[M18A Audio] Imported & saved {asset_path} (dur={dur:.2f}s, loop={looping})")
    return True


def main():
    attenuation = unreal.EditorAssetLibrary.load_asset("/Game/Audio/SA_PS_Spatial3D")
    staging_dir = tempfile.mkdtemp(prefix="ps_m18a_audio_")
    imported = 0
    failed = 0

    try:
        # 1. Player Flare Drop, Roll (loop), and Surface Taps
        player_single_specs = [
            ("Sounds/Player/flare-drop.mp3", "/Game/Audio/Player", "Player_Flare_Drop", False, -1.2),
            ("Sounds/Player/flare-roll.mp3", "/Game/Audio/Player", "Player_Flare_Roll", True, -2.0),
            ("Sounds/Player/flare-metal.mp3", "/Game/Audio/Player", "Player_Flare_Tap_Metal", False, -1.2),
            ("Sounds/Player/flare-ground.mp3", "/Game/Audio/Player", "Player_Flare_Tap_Ground", False, -1.2),
            ("Sounds/Player/flare-object.mp3", "/Game/Audio/Player", "Player_Flare_Tap_Object", False, -1.2),
            ("Sounds/Player/footstep-concrete.mp3", "/Game/Audio/Player", "Player_Footstep_Concrete", False, -1.5),
        ]

        for rel_src, dest_folder, asset_name, is_loop, peak_db in player_single_specs:
            src_path = os.path.join(REPO_ROOT, rel_src)
            samples = decode_mp3_to_pcm(src_path)
            samples = trim_silence(samples, onset_thresh=0.025, trail_thresh=0.010, pre_pad_ms=4.0, post_pad_ms=30.0)
            if is_loop:
                samples = make_seamless_loop(samples, crossfade_ms=120.0)
            else:
                samples = apply_fades(samples, fade_in_ms=4.0, fade_out_ms=22.0)
            samples = normalize_peak(samples, target_dbfs=peak_db)
            if asset_name == "Player_Footstep_Concrete":
                unreal.log(
                    f"[M18A Audio] {asset_name} verified: "
                    f"RMS={calc_rms_dbfs(samples):.2f} dBFS, Peak={calc_peak_dbfs(samples):.2f} dBFS"
                )
            wav_out = os.path.join(staging_dir, f"{asset_name}.wav")
            write_wav(wav_out, samples)
            if import_wav_to_unreal(wav_out, dest_folder, asset_name, looping=is_loop, attenuation_obj=attenuation):
                imported += 1
            else:
                failed += 1

        # 2. Player Metal Hallway / Tunnel / Stairs Footsteps (3 onset-cropped slices)
        metal_samples = decode_mp3_to_pcm(os.path.join(REPO_ROOT, "Sounds/Player/running_crawling-metal.mp3"))
        metal_slices = slice_transients(metal_samples, num_slices=3, slice_dur_sec=0.38, min_gap_sec=0.28)
        for idx, sl in enumerate(metal_slices, start=1):
            asset_name = f"Player_Running_Crawling_Metal_0{idx}"
            wav_out = os.path.join(staging_dir, f"{asset_name}.wav")
            write_wav(wav_out, sl)
            if import_wav_to_unreal(wav_out, "/Game/Audio/Player", asset_name, looping=False, attenuation_obj=attenuation):
                imported += 1
            else:
                failed += 1

        # 3. Raptor Footsteps (Sounds/Raptor/footstep.mp3 -> 3 heavy thump-boosted onset-cropped slices)
        raptor_step_samples = decode_mp3_to_pcm(os.path.join(REPO_ROOT, "Sounds/Raptor/footstep.mp3"))
        raptor_slices = slice_transients(raptor_step_samples, num_slices=3, slice_dur_sec=0.44, min_gap_sec=0.32)
        for idx, sl in enumerate(raptor_slices, start=1):
            asset_name = f"Raptor_Footstep_0{idx}"
            boosted, orig_rms, new_rms, new_peak = boost_raptor_footstep(sl)
            unreal.log(
                f"[M18A Audio] {asset_name} boosted: "
                f"RMS {orig_rms:.2f} -> {new_rms:.2f} dBFS ({new_rms - orig_rms:+.2f} dB), "
                f"Peak={new_peak:.2f} dBFS"
            )
            wav_out = os.path.join(staging_dir, f"{asset_name}.wav")
            write_wav(wav_out, boosted)
            if import_wav_to_unreal(wav_out, "/Game/Audio/Raptor", asset_name, looping=False, attenuation_obj=attenuation):
                imported += 1
            else:
                failed += 1

        # 4. Lab Card Reader & Trimmed Heavy Opening Door SFX
        lab_specs = [
            ("Sounds/Lab/access-granted.mp3", "Lab_Access_Granted", None, None, 5.0, 25.0, -1.5),
            ("Sounds/Lab/error.mp3", "Lab_Error", None, None, 5.0, 25.0, -1.5),
            # Waveform-inspected exact trim window: [1.05s .. 3.85s] (2.80s hydraulic unlock/slide, 15ms in, 180ms out)
            ("Sounds/Lab/heavy-metal-door.mp3", "Lab_Heavy_Metal_Door", 1.05, 2.80, 15.0, 180.0, -1.2),
        ]

        for rel_src, asset_name, ss, dur, fi_ms, fo_ms, peak_db in lab_specs:
            src_path = os.path.join(REPO_ROOT, rel_src)
            samples = decode_mp3_to_pcm(src_path, start_sec=ss, duration_sec=dur)
            if ss is None:
                samples = trim_silence(samples, onset_thresh=0.02, trail_thresh=0.008, pre_pad_ms=5.0, post_pad_ms=35.0)
            samples = apply_fades(samples, fade_in_ms=fi_ms, fade_out_ms=fo_ms)
            samples = normalize_peak(samples, target_dbfs=peak_db)
            if asset_name == "Player_Footstep_Concrete":
                unreal.log(
                    f"[M18A Audio] {asset_name} verified: "
                    f"RMS={calc_rms_dbfs(samples):.2f} dBFS, Peak={calc_peak_dbfs(samples):.2f} dBFS"
                )
            wav_out = os.path.join(staging_dir, f"{asset_name}.wav")
            write_wav(wav_out, samples)
            if import_wav_to_unreal(wav_out, "/Game/Audio/SFX/Lab", asset_name, looping=False, attenuation_obj=attenuation):
                imported += 1
            else:
                failed += 1

        # 5. Milestone 20: Raptor Vocalizations (Raptor_Call, Raptor_Scream, Raptor_Screech)
        # Process Scream & Screech first to establish reference loudness, then match Call to them (-0.5 dBFS peak).
        vocal_specs = [
            # (rel_src, asset_name, onset_rel_db, sustain_ms, trail_rel_db, pre_pad_ms, fade_in_ms, fade_out_ms)
            ("Sounds/Raptor/scream.mp3",  "Raptor_Scream",  -16.0, 40.0, -24.0, 30.0, 25.0, 90.0),
            ("Sounds/Raptor/screech.mp3", "Raptor_Screech", -16.0, 50.0, -24.0, 30.0, 28.0, 110.0),
            ("Sounds/Raptor/call.mp3",    "Raptor_Call",    -16.0, 60.0, -24.0, 30.0, 28.0, 120.0),
        ]

        vocal_trimmed = {}
        for rel_src, asset_name, onset_rel_db, sustain_ms, trail_rel_db, pre_pad_ms, fi_ms, fo_ms in vocal_specs:
            src_path = os.path.join(REPO_ROOT, rel_src)
            raw_samples = decode_mp3_to_pcm(src_path)
            raw_dur = len(raw_samples) / float(SAMPLE_RATE)
            trimmed, raw_onset_ms, trimmed_onset_ms = trim_vocal_envelope(
                raw_samples,
                onset_rel_db=onset_rel_db,
                sustain_ms=sustain_ms,
                trail_rel_db=trail_rel_db,
                pre_pad_ms=pre_pad_ms,
                post_pad_ms=120.0,
                fade_in_ms=fi_ms,
                fade_out_ms=fo_ms,
            )
            vocal_trimmed[asset_name] = (trimmed, raw_dur, raw_onset_ms, trimmed_onset_ms)

        # Target RMS = average of Scream & Screech after -0.5 dBFS peak normalization
        ref_rms_vals = [
            calc_rms_dbfs(normalize_peak(vocal_trimmed[k][0], target_dbfs=-0.5))
            for k in ("Raptor_Scream", "Raptor_Screech")
        ]
        target_vocal_rms = sum(ref_rms_vals) / float(len(ref_rms_vals))
        unreal.log(f"[M18A Audio] M20 Vocal target RMS={target_vocal_rms:.2f} dBFS (Peak=-0.50 dBFS)")

        for _, asset_name, *_ in vocal_specs:
            trimmed, raw_dur, raw_onset_ms, trimmed_onset_ms = vocal_trimmed[asset_name]
            final_samples = match_vocal_loudness(
                trimmed,
                target_rms_dbfs=target_vocal_rms,
                target_peak_dbfs=-0.5,
            )
            final_dur = len(final_samples) / float(SAMPLE_RATE)
            final_rms = calc_rms_dbfs(final_samples)
            final_peak = calc_peak_dbfs(final_samples)
            unreal.log(
                f"[M18A Audio] M20_VOCAL {asset_name}: "
                f"raw_dur={raw_dur:.3f}s, raw_onset={raw_onset_ms:.1f}ms, "
                f"trimmed_onset={trimmed_onset_ms:.1f}ms, dur={final_dur:.3f}s, "
                f"RMS={final_rms:.2f} dBFS, Peak={final_peak:.2f} dBFS"
            )
            wav_out = os.path.join(staging_dir, f"{asset_name}.wav")
            write_wav(wav_out, final_samples)
            if import_wav_to_unreal(wav_out, "/Game/Audio/Raptor", asset_name, looping=False, attenuation_obj=attenuation):
                imported += 1
            else:
                failed += 1

        unreal.log(f"[M18A Audio] COMPLETE: {imported} assets imported & saved, {failed} failed.")
    finally:
        shutil.rmtree(staging_dir, ignore_errors=True)


if __name__ == "__main__":
    main()
