#!/usr/bin/env python3
"""
Milestone 12.2 Spectrogram-Processed Rolling Shutter Door Audio Pipeline.

Inspects Sounds/Lab/metal-door.mp3's RMS + high-frequency spectral envelope,
extracts ONLY the clean metallic latch and continuous opening slide/scrape
(excluding the trailing stop/slam), and generates + imports 3 clean 44.1 kHz
16-bit mono WAV assets into /Game/Audio/SFX/Lab/:
  1. Lab_Shutter_LatchStart    (0.30s crisp metallic latch/catch on grab/release)
  2. Lab_Shutter_PullUp_Loop   (1.3x time-stretched seamless crossfaded loop)
  3. Lab_Shutter_PullDown_Loop (reversed + 0.92x pitched seamless crossfaded loop)

Usage:
  1. Preprocess into /tmp/ps_shutter_audio_staging/:
       python3 Scripts/process_shutter_audio.py

  2. Import into /Game/Audio/SFX/Lab/ via UE 5.9 headless Python:
       /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
         /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
         -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/process_shutter_audio.py" \
         -unattended -nop4 -nosplash
"""

import array
import math
import os
import shutil
import struct
import subprocess
import tempfile
import wave

SAMPLE_RATE = 44100
TARGET_RMS_DBFS = -14.0
PEAK_CEILING_DBFS = -1.0

PROJECT_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SOURCE_MP3 = os.path.join(PROJECT_ROOT, "Sounds", "Lab", "metal-door.mp3")
STAGING_DIR = "/tmp/ps_shutter_audio_staging"
FFMPEG_BIN = shutil.which("ffmpeg") or "/opt/homebrew/bin/ffmpeg"

LOOPING_ASSETS = {
    "Lab_Shutter_PullUp_Loop",
    "Lab_Shutter_PullDown_Loop",
}


def decode_to_floats(input_path):
    """Decode any audio file to 44.1 kHz 16-bit mono float samples in [-1, 1]."""
    with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as tf:
        tmp_wav = tf.name
    try:
        subprocess.run(
            [
                "afconvert",
                "-f", "WAVE",
                "-d", f"LEI16@{SAMPLE_RATE}",
                "-c", "1",
                input_path,
                tmp_wav,
            ],
            check=True,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        return read_wav_floats(tmp_wav)
    finally:
        if os.path.exists(tmp_wav):
            os.unlink(tmp_wav)


def read_wav_floats(wav_path):
    with wave.open(wav_path, "rb") as w:
        n = w.getnframes()
        raw = w.readframes(n)
    ints = array.array("h")
    ints.frombytes(raw)
    return [s / 32768.0 for s in ints]


def write_wav_floats(wav_path, samples):
    os.makedirs(os.path.dirname(wav_path), exist_ok=True)
    ints = array.array("h", [max(-32767, min(32767, int(round(s * 32767.0)))) for s in samples])
    with wave.open(wav_path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SAMPLE_RATE)
        w.writeframes(ints.tobytes())


def compute_rms_db(samples):
    if not samples:
        return -120.0
    mean_sq = sum(s * s for s in samples) / len(samples)
    return 20.0 * math.log10(max(math.sqrt(mean_sq), 1e-7))


def compute_peak_db(samples):
    if not samples:
        return -120.0
    pk = max(abs(s) for s in samples)
    return 20.0 * math.log10(max(pk, 1e-7))


def normalize_samples(samples, target_rms_db=TARGET_RMS_DBFS, peak_ceiling_db=PEAK_CEILING_DBFS):
    if not samples:
        return samples
    # Remove DC offset
    dc = sum(samples) / len(samples)
    out = [s - dc for s in samples]
    rms_db = compute_rms_db(out)
    gain_db = target_rms_db - rms_db
    peak_db = compute_peak_db(out)
    if peak_db + gain_db > peak_ceiling_db:
        gain_db = peak_ceiling_db - peak_db
    gain = 10.0 ** (gain_db / 20.0)
    return [max(-0.999, min(0.999, s * gain)) for s in out]


def apply_edge_fades(samples, fade_in_sec=0.004, fade_out_sec=0.025):
    out = list(samples)
    n = len(out)
    fi = min(int(fade_in_sec * SAMPLE_RATE), n // 3)
    fo = min(int(fade_out_sec * SAMPLE_RATE), n // 3)
    for i in range(fi):
        w = 0.5 * (1.0 - math.cos(math.pi * i / max(1, fi)))
        out[i] *= w
    for i in range(fo):
        w = 0.5 * (1.0 - math.cos(math.pi * i / max(1, fo)))
        out[n - 1 - i] *= w
    return out


def make_seamless_crossfade_loop(samples, crossfade_sec=0.25):
    """Equal-power raised-cosine crossfade wrapping tail into head for click-free seamless looping."""
    n = len(samples)
    xf = min(int(crossfade_sec * SAMPLE_RATE), n // 3)
    if xf < 64:
        return list(samples)
    body_len = n - xf
    out = list(samples[:body_len])
    for i in range(xf):
        t = i / float(xf)
        fade_in = math.sin(0.5 * math.pi * t)
        fade_out = math.cos(0.5 * math.pi * t)
        out[i] = samples[i] * fade_in + samples[body_len + i] * fade_out
    return out


def analyze_metal_door_regions(samples):
    """
    Analyze 50 ms RMS + high-frequency spectral-diff envelope to locate:
      1. Initial metallic latch/catch transient (~0.30s)
      2. Cleanest continuous metallic slide/scrape region (excluding trailing stop/slam)
    """
    hop = int(0.05 * SAMPLE_RATE)
    n_frames = max(1, len(samples) // hop)
    rms_dbs = []
    hf_dbs = []
    for f in range(n_frames):
        chunk = samples[f * hop : (f + 1) * hop]
        rms = math.sqrt(sum(x * x for x in chunk) / max(1, len(chunk)))
        hf = math.sqrt(
            sum((chunk[j] - chunk[j - 1]) ** 2 for j in range(1, len(chunk)))
            / max(1, len(chunk) - 1)
        )
        rms_dbs.append(20.0 * math.log10(max(rms, 1e-7)))
        hf_dbs.append(20.0 * math.log10(max(hf, 1e-7)))

    max_rms = max(rms_dbs)

    # 1. Latch start: first sustained rise > -34 dB with crisp HF catch
    latch_start_sec = 0.62
    for f, rdb in enumerate(rms_dbs):
        if rdb > -34.0 and hf_dbs[f] > -48.0:
            latch_start_sec = max(0.0, f * 0.05 - 0.01)
            break
    latch_end_sec = min(len(samples) / float(SAMPLE_RATE), latch_start_sec + 0.30)

    # 2. Sustained metallic slide/scrape: contiguous frames within 4.5 dB of peak RMS
    #    Strictly before the trailing deceleration / slam (> 4.0s).
    active_thresh = max_rms - 4.5
    best_start, best_end = int(2.35 / 0.05), int(3.55 / 0.05)
    cur_start = None
    best_len = 0
    for f, rdb in enumerate(rms_dbs):
        if f * 0.05 > 3.95:
            break
        if rdb >= active_thresh:
            if cur_start is None:
                cur_start = f
            if (f - cur_start + 1) > best_len:
                best_len = f - cur_start + 1
                best_start = cur_start
                best_end = f + 1
        else:
            cur_start = None

    scrape_start_sec = best_start * 0.05
    scrape_end_sec = best_end * 0.05
    print(
        f"[ShutterAudio] Spectrogram analysis: latch=[{latch_start_sec:.2f}s..{latch_end_sec:.2f}s], "
        f"scrape=[{scrape_start_sec:.2f}s..{scrape_end_sec:.2f}s] (peak RMS {max_rms:.1f} dB)"
    )
    return (latch_start_sec, latch_end_sec), (scrape_start_sec, scrape_end_sec)


def ffmpeg_filter_wav(in_wav, out_wav, audio_filter):
    subprocess.run(
        [
            FFMPEG_BIN,
            "-y",
            "-loglevel", "error",
            "-i", in_wav,
            "-af", audio_filter,
            "-ar", str(SAMPLE_RATE),
            "-ac", "1",
            "-sample_fmt", "s16",
            out_wav,
        ],
        check=True,
    )


def generate_shutter_wavs():
    if not os.path.exists(SOURCE_MP3):
        raise FileNotFoundError(f"Missing source MP3: {SOURCE_MP3}")

    os.makedirs(STAGING_DIR, exist_ok=True)
    samples = decode_to_floats(SOURCE_MP3)
    (latch_s, latch_e), (scrape_s, scrape_e) = analyze_metal_door_regions(samples)

    # 1. Lab_Shutter_LatchStart (0.30s crisp catch/latch)
    latch_raw = samples[int(latch_s * SAMPLE_RATE) : int(latch_e * SAMPLE_RATE)]
    latch_proc = normalize_samples(apply_edge_fades(latch_raw, 0.003, 0.030))
    latch_wav = os.path.join(STAGING_DIR, "Lab_Shutter_LatchStart.wav")
    write_wav_floats(latch_wav, latch_proc)

    # Extract clean scrape segment to temp wav for ffmpeg DSP
    scrape_raw = samples[int(scrape_s * SAMPLE_RATE) : int(scrape_e * SAMPLE_RATE)]
    scrape_tmp = os.path.join(STAGING_DIR, "_scrape_raw.wav")
    write_wav_floats(scrape_tmp, scrape_raw)

    # 2. Lab_Shutter_PullUp_Loop: 1.3x time-stretched (atempo = 1/1.3 = 0.769231), seamless crossfaded loop
    up_stretched_tmp = os.path.join(STAGING_DIR, "_scrape_up_stretched.wav")
    ffmpeg_filter_wav(scrape_tmp, up_stretched_tmp, "atempo=0.76923077")
    up_samples = read_wav_floats(up_stretched_tmp)
    up_loop = normalize_samples(make_seamless_crossfade_loop(up_samples, crossfade_sec=0.25))
    up_wav = os.path.join(STAGING_DIR, "Lab_Shutter_PullUp_Loop.wav")
    write_wav_floats(up_wav, up_loop)

    # 3. Lab_Shutter_PullDown_Loop: reversed + 0.92x pitched (heavier lowering feel), seamless crossfaded loop
    down_tmp = os.path.join(STAGING_DIR, "_scrape_down_pitched.wav")
    ffmpeg_filter_wav(
        scrape_tmp,
        down_tmp,
        f"areverse,asetrate={int(round(SAMPLE_RATE * 0.92))},aresample={SAMPLE_RATE}",
    )
    down_samples = read_wav_floats(down_tmp)
    down_loop = normalize_samples(make_seamless_crossfade_loop(down_samples, crossfade_sec=0.25))
    down_wav = os.path.join(STAGING_DIR, "Lab_Shutter_PullDown_Loop.wav")
    write_wav_floats(down_wav, down_loop)

    # Remove intermediate temp files
    for p in (scrape_tmp, up_stretched_tmp, down_tmp):
        if os.path.exists(p):
            os.unlink(p)

    outputs = [
        ("Lab_Shutter_LatchStart", latch_wav, latch_proc),
        ("Lab_Shutter_PullUp_Loop", up_wav, up_loop),
        ("Lab_Shutter_PullDown_Loop", down_wav, down_loop),
    ]
    for name, path, data in outputs:
        print(
            f"[ShutterAudio] Generated {name}.wav: dur={len(data)/SAMPLE_RATE:.3f}s, "
            f"RMS={compute_rms_db(data):.1f} dBFS, Peak={compute_peak_db(data):.1f} dBFS"
        )
    return [p for _, p, _ in outputs]


def import_into_unreal(wav_paths):
    import unreal

    dest_path = "/Game/Audio/SFX/Lab"
    attenuation = unreal.EditorAssetLibrary.load_asset("/Game/Audio/SA_PS_Spatial3D.SA_PS_Spatial3D")

    tasks = []
    for wav_path in wav_paths:
        asset_name = os.path.splitext(os.path.basename(wav_path))[0]
        task = unreal.AssetImportTask()
        task.set_editor_property("automated", True)
        task.set_editor_property("destination_path", dest_path)
        task.set_editor_property("destination_name", asset_name)
        task.set_editor_property("filename", wav_path)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for wav_path in wav_paths:
        asset_name = os.path.splitext(os.path.basename(wav_path))[0]
        obj_path = f"{dest_path}/{asset_name}.{asset_name}"
        sound = unreal.EditorAssetLibrary.load_asset(obj_path)
        if not sound:
            unreal.log_error(f"[ShutterAudio] Failed to load imported asset: {obj_path}")
            continue

        is_loop = asset_name in LOOPING_ASSETS
        sound.set_editor_property("looping", is_loop)
        if attenuation:
            sound.set_editor_property("attenuation_settings", attenuation)

        unreal.EditorAssetLibrary.save_asset(obj_path, only_if_is_dirty=False)
        unreal.log(f"[ShutterAudio] Imported & saved {obj_path} (looping={is_loop})")

    if os.path.exists(STAGING_DIR):
        shutil.rmtree(STAGING_DIR, ignore_errors=True)
        unreal.log(f"[ShutterAudio] Cleaned staging dir: {STAGING_DIR}")


def main():
    wav_paths = generate_shutter_wavs()
    try:
        import unreal  # noqa: F401
        in_unreal = True
    except ImportError:
        in_unreal = False

    if in_unreal:
        import_into_unreal(wav_paths)
    else:
        print(f"[ShutterAudio] Staged {len(wav_paths)} WAVs in {STAGING_DIR}. Run inside UnrealEditor-Cmd to import.")


if __name__ == "__main__":
    main()
