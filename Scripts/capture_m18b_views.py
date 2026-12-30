"""
Milestone 18B Read-Only Visual QA Screenshot Capture for /Game/Maps/ResearchFacility.

Captures 4 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 55_M18B_S1_LightBlue_BrightFlicker.png
  2. 56_M18B_Tunnel_RedFog_SealedJoints.png
  3. 57_M18B_S2_NativeDark_CardReader_Door.png
  4. 58_M18B_BloodPools_HandprintTrails_ClawVariety.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import os
import struct
import time
import zlib

import unreal

TARGET_MAP = "/Game/Maps/ResearchFacility"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)


def _chunk(ctype, data):
    return struct.pack(">I", len(data)) + ctype + data + struct.pack(">I", zlib.crc32(ctype + data) & 0xFFFFFFFF)


def strip_alpha(png_path):
    with open(png_path, "rb") as f:
        raw = f.read()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        return
    pos = 8
    w = h = bd = ct = 0
    idat = []
    while pos < len(raw):
        ln = struct.unpack(">I", raw[pos:pos + 4])[0]
        t = raw[pos + 4:pos + 8]
        d = raw[pos + 8:pos + 8 + ln]
        pos += 12 + ln
        if t == b"IHDR":
            w, h, bd, ct = struct.unpack(">IIBB", d[:10])
        elif t == b"IDAT":
            idat.append(d)
        elif t == b"IEND":
            break
    if ct != 6 or bd != 8:
        return
    dec = zlib.decompress(b"".join(idat))
    bpp = 4
    stride = w * bpp
    prev = bytearray(stride)
    out_rows = bytearray()
    idx = 0
    for _ in range(h):
        flt = dec[idx]
        idx += 1
        row = bytearray(dec[idx:idx + stride])
        idx += stride
        if flt == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif flt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev[i]) & 0xFF
        elif flt == 3:
            for i in range(stride):
                row[i] = (row[i] + (((row[i - bpp] if i >= bpp else 0) + prev[i]) >> 1)) & 0xFF
        elif flt == 4:
            for i in range(stride):
                l = row[i - bpp] if i >= bpp else 0
                u = prev[i]
                ul = prev[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth(l, u, ul)) & 0xFF
        prev = row
        out_rows.append(0)
        rgb = bytearray(w * 3)
        rgb[0::3] = row[0::4]
        rgb[1::3] = row[1::4]
        rgb[2::3] = row[2::4]
        out_rows.extend(rgb)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    with open(png_path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", zlib.compress(bytes(out_rows), 6)) + _chunk(b"IEND", b""))


def capture(world, cap, rt, fname, loc, rot, fov=78.0, exposure_bias=2.2):
    cap.set_actor_location_and_rotation(loc, rot, False, False)
    comp = cap.capture_component2d
    comp.projection_type = unreal.CameraProjectionMode.PERSPECTIVE
    comp.fov_angle = float(fov)
    comp.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    comp.capture_every_frame = False
    comp.capture_on_movement = False
    comp.always_persist_rendering_state = True
    comp.texture_target = rt

    pps = comp.post_process_settings
    pps.override_auto_exposure_method = True
    pps.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps.override_auto_exposure_bias = True
    pps.auto_exposure_bias = exposure_bias
    pps.override_auto_exposure_min_brightness = True
    pps.auto_exposure_min_brightness = 0.35
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = 0.35
    pps.override_auto_exposure_speed_up = True
    pps.auto_exposure_speed_up = 20.0
    pps.override_auto_exposure_speed_down = True
    pps.auto_exposure_speed_down = 20.0
    pps.override_bloom_intensity = True
    pps.bloom_intensity = 0.30
    comp.post_process_settings = pps

    for _ in range(8):
        comp.capture_scene()
    time.sleep(1.5)
    for _ in range(6):
        comp.capture_scene()

    out_path = os.path.join(OUTPUT_DIR, fname)
    unreal.RenderingLibrary.export_render_target(world, rt, OUTPUT_DIR, fname)
    if os.path.exists(out_path):
        strip_alpha(out_path)
        unreal.log(f"[M18B_QA] Captured {out_path}")
    else:
        unreal.log_error(f"[M18B_QA] Missing output: {out_path}")


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    level_sub.load_level(TARGET_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    mel = unreal.MaterialEditingLibrary
    for mp in (
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodSplatter_B",
        "/Game/Materials/Decals/M_PS_BloodTrail",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
    ):
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass

    rt = unreal.RenderingLibrary.create_render_target2d(world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(2415.0, -5580.0, 165.0), unreal.Rotator(pitch=-4.0, yaw=90.0, roll=0.0))

    # Diagnostic: count visible StaticMeshActors near S1 CentralHub (2415, -5580)
    near_s1 = []
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        loc = a.get_actor_location()
        if abs(loc.x - 2415.0) < 600.0 and abs(loc.y - (-5580.0)) < 600.0 and abs(loc.z) < 500.0:
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            if smc:
                sm = smc.get_editor_property("static_mesh")
                near_s1.append((a.get_actor_label(), sm.get_name() if sm else "None", bool(smc.is_visible()), bool(a.is_hidden_ed())))
    unreal.log(f"[M18B_QA] S1 CentralHub StaticMeshActors ({len(near_s1)}): {near_s1[:12]}")

    # Warmup GPU & mesh streaming before first capture
    cap.capture_component2d.texture_target = rt
    for _ in range(6):
        cap.capture_component2d.capture_scene()
    time.sleep(2.0)

    # 1. S1 Interior (Central Hub looking North into S1 NorthHall 08): light-blue ambience + bright flicker + flat floor
    capture(
        world, cap, rt, "55_M18B_S1_LightBlue_BrightFlicker.png",
        unreal.Vector(2415.0, -5580.0, 165.0),
        unreal.Rotator(pitch=-4.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=2.4,
    )

    # 2. Tunnel 09-15: Red lighting + localized red foggy atmosphere + sealed connector joints
    capture(
        world, cap, rt, "56_M18B_Tunnel_RedFog_SealedJoints.png",
        unreal.Vector(2390.0, -2920.0, 165.0),
        unreal.Rotator(pitch=-3.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=2.8,
    )

    # 3. Season 2 Native Dark Lighting + OMNY Card Reader + Exit Door
    capture(
        world, cap, rt, "57_M18B_S2_NativeDark_CardReader_Door.png",
        unreal.Vector(3920.0, 5660.0, 152.0),
        unreal.Rotator(pitch=-4.0, yaw=84.0, roll=0.0),
        fov=72.0, exposure_bias=1.8,
    )

    # 4. Dark Organic Blood Pools + 3-7m Handprint Drag Trail near S2 Exit Door approach + Varied Claw Marks
    capture(
        world, cap, rt, "58_M18B_BloodPools_HandprintTrails_ClawVariety.png",
        unreal.Vector(3920.0, 5450.0, 152.0),
        unreal.Rotator(pitch=-38.0, yaw=82.0, roll=0.0),
        fov=74.0, exposure_bias=2.2,
    )

    actor_sub.destroy_actor(cap)
    unreal.log("[M18B_QA] ALL 4 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
