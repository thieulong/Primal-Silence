#!/usr/bin/env python3
"""
Milestone 16 Flare Audio Import Pipeline.

Uses ffmpeg (/opt/homebrew/bin/ffmpeg) to onset-crop leading silence, trim trailing
silence, and loudness-normalize 4 player flare SFX MP3s to 44.1 kHz 16-bit mono WAVs,
then imports them via UnrealEditor-Cmd into /Game/Audio/Player/ with SA_PS_Spatial3D:
  - Sounds/Player/flare-drop.mp3   -> /Game/Audio/Player/Player_Flare_Drop
  - Sounds/Player/flare-metal.mp3  -> /Game/Audio/Player/Player_Flare_Tap_Metal
  - Sounds/Player/flare-ground.mp3 -> /Game/Audio/Player/Player_Flare_Tap_Ground
  - Sounds/Player/flare-object.mp3 -> /Game/Audio/Player/Player_Flare_Tap_Object

Usage:
  /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_flare_sfx.py" \
    -unattended -nop4 -nosplash
"""

import array
import math
import os
import shutil
import subprocess
import wave

SAMPLE_RATE = 44100
TARGET_RMS_DBFS = -14.0
PEAK_CEILING_DBFS = -1.0

PROJECT_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SOUNDS_DIR = os.path.join(PROJECT_ROOT, "Sounds", "Player")
STAGING_DIR = "/tmp/ps_flare_sfx_staging"
DEST_UE_PATH = "/Game/Audio/Player"
ATTENUATION_PATH = "/Game/Audio/SA_PS_Spatial3D.SA_PS_Spatial3D"
FFMPEG_BIN = "/opt/homebrew/bin/ffmpeg" if os.path.exists("/opt/homebrew/bin/ffmpeg") else shutil.which("ffmpeg")

FLARE_AUDIO_MAP = [
    ("flare-drop.mp3", "Player_Flare_Drop"),
    ("flare-metal.mp3", "Player_Flare_Tap_Metal"),
    ("flare-ground.mp3", "Player_Flare_Tap_Ground"),
    ("flare-object.mp3", "Player_Flare_Tap_Object"),
]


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
    dc = sum(samples) / len(samples)
    out = [s - dc for s in samples]
    rms_db = compute_rms_db(out)
    gain_db = target_rms_db - rms_db
    peak_db = compute_peak_db(out)
    if peak_db + gain_db > peak_ceiling_db:
        gain_db = peak_ceiling_db - peak_db
    gain = 10.0 ** (gain_db / 20.0)
    return [max(-0.999, min(0.999, s * gain)) for s in out]


def apply_edge_fades(samples, fade_in_sec=0.002, fade_out_sec=0.020):
    out = list(samples)
    n = len(out)
    fi = min(int(fade_in_sec * SAMPLE_RATE), n // 4)
    fo = min(int(fade_out_sec * SAMPLE_RATE), n // 3)
    for i in range(fi):
        w = 0.5 * (1.0 - math.cos(math.pi * i / max(1, fi)))
        out[i] *= w
    for i in range(fo):
        w = 0.5 * (1.0 - math.cos(math.pi * i / max(1, fo)))
        out[n - 1 - i] *= w
    return out


def process_flare_wavs():
    if not FFMPEG_BIN or not os.path.exists(FFMPEG_BIN):
        raise RuntimeError("ffmpeg binary not found at /opt/homebrew/bin/ffmpeg or PATH")

    os.makedirs(STAGING_DIR, exist_ok=True)
    wav_paths = []

    for src_name, asset_name in FLARE_AUDIO_MAP:
        src_path = os.path.join(SOUNDS_DIR, src_name)
        if not os.path.exists(src_path):
            raise FileNotFoundError(f"Missing source audio file: {src_path}")

        raw_wav = os.path.join(STAGING_DIR, f"_{asset_name}_raw.wav")
        out_wav = os.path.join(STAGING_DIR, f"{asset_name}.wav")

        # Onset-crop leading silence & trailing silence via ffmpeg, decode to 44.1 kHz 16-bit mono WAV
        af_chain = (
            "silenceremove=start_periods=1:start_duration=0:start_threshold=-42dB,"
            "areverse,silenceremove=start_periods=1:start_duration=0:start_threshold=-48dB,areverse"
        )
        subprocess.run(
            [
                FFMPEG_BIN,
                "-y",
                "-loglevel", "error",
                "-i", src_path,
                "-af", af_chain,
                "-ar", str(SAMPLE_RATE),
                "-ac", "1",
                "-sample_fmt", "s16",
                raw_wav,
            ],
            check=True,
        )

        samples = read_wav_floats(raw_wav)
        if len(samples) < int(0.05 * SAMPLE_RATE):
            # Fallback without silence trim if clip is ultra-quiet/short
            subprocess.run(
                [
                    FFMPEG_BIN,
                    "-y",
                    "-loglevel", "error",
                    "-i", src_path,
                    "-ar", str(SAMPLE_RATE),
                    "-ac", "1",
                    "-sample_fmt", "s16",
                    raw_wav,
                ],
                check=True,
            )
            samples = read_wav_floats(raw_wav)

        proc_samples = normalize_samples(apply_edge_fades(samples))
        write_wav_floats(out_wav, proc_samples)
        if os.path.exists(raw_wav):
            os.unlink(raw_wav)

        print(
            f"[FlareSFX] Processed {src_name} -> {asset_name}.wav "
            f"(dur={len(proc_samples)/SAMPLE_RATE:.3f}s, "
            f"RMS={compute_rms_db(proc_samples):.1f} dBFS, "
            f"Peak={compute_peak_db(proc_samples):.1f} dBFS)"
        )
        wav_paths.append(out_wav)

    return wav_paths


def import_into_unreal(wav_paths):
    import unreal

    attenuation = unreal.EditorAssetLibrary.load_asset(ATTENUATION_PATH)
    if not attenuation:
        unreal.log_warning(f"[FlareSFX] Could not load attenuation asset: {ATTENUATION_PATH}")

    tasks = []
    for wav_path in wav_paths:
        asset_name = os.path.splitext(os.path.basename(wav_path))[0]
        task = unreal.AssetImportTask()
        task.set_editor_property("automated", True)
        task.set_editor_property("destination_path", DEST_UE_PATH)
        task.set_editor_property("destination_name", asset_name)
        task.set_editor_property("filename", wav_path)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for wav_path in wav_paths:
        asset_name = os.path.splitext(os.path.basename(wav_path))[0]
        obj_path = f"{DEST_UE_PATH}/{asset_name}.{asset_name}"
        sound = unreal.EditorAssetLibrary.load_asset(obj_path)
        if not sound:
            unreal.log_error(f"[FlareSFX] Failed to load imported asset: {obj_path}")
            continue

        sound.set_editor_property("looping", False)
        if attenuation:
            sound.set_editor_property("attenuation_settings", attenuation)

        unreal.EditorAssetLibrary.save_asset(obj_path, only_if_is_dirty=False)
        unreal.log(f"[FlareSFX] Imported & saved {obj_path} (looping=False, spatial3D={attenuation is not None})")

    if os.path.exists(STAGING_DIR):
        shutil.rmtree(STAGING_DIR, ignore_errors=True)
        unreal.log(f"[FlareSFX] Cleaned staging dir: {STAGING_DIR}")


def main():
    wav_paths = process_flare_wavs()
    try:
        import unreal  # noqa: F401
        in_unreal = True
    except ImportError:
        in_unreal = False

    if in_unreal:
        import_into_unreal(wav_paths)
    else:
        print(f"[FlareSFX] Staged {len(wav_paths)} WAVs in {STAGING_DIR}. Run inside UnrealEditor-Cmd to import.")


if __name__ == "__main__":
    main()
