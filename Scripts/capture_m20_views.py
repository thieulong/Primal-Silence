"""
Milestone 20 Read-Only Visual QA Screenshot Capture for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 5 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 68_M20_Tunnel14_16_ClearDarkRedSpinningLights.png
  2. 69_M20_ExitDoor_NoSnow_OMNYCardReaderRedLED.png
  3. 70_M20_UltraLongPureBloodTrail_And_Pools.png
  4. 71_M20_DarkFacility_LargeRegionFlicker.png
  5. 72_M20_Indoraptor_Quadruped_GroundedHands.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import os
import struct
import time
import zlib

import unreal

FACILITY_MAP = "/Game/Maps/ResearchFacility"
GYM_MAP = "/Game/Maps/DinoGym"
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


def capture(world, cap, rt, out_dir, fname, loc, rot, fov=76.0, exposure_bias=1.35):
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
    pps.bloom_intensity = 0.28
    comp.post_process_settings = pps

    for _ in range(4):
        comp.capture_scene()
    time.sleep(0.8)
    for _ in range(3):
        comp.capture_scene()

    out_path = os.path.join(out_dir, fname)
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, fname)
    if os.path.exists(out_path):
        strip_alpha(out_path)
        unreal.log(f"[M20_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # --- PART 1: ResearchFacility (Shots 68, 69, 70, 71) ---
    level_sub.load_level(FACILITY_MAP)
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
        "/Game/Materials/M_PS_DarkLabWall",
        "/Game/Materials/M_PS_DarkSoilFloor",
        "/Game/Materials/M_PS_DarkForestGrass",
    ):
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass

    rt = unreal.RenderingLibrary.create_render_target2d(world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(2390.0, -4320.0, 195.0), unreal.Rotator(-10.0, 90.0, 0.0))

    # Warm up Season 1 & Season 2 static meshes/textures before capturing
    for _ in range(10):
        cap.capture_component2d.capture_scene()
    time.sleep(3.5)

    # 1. Shot 68: Tunnel 14-16 Clear Sightline + Dark Earthy Ground + Deep Red & Spinning Red Beacons
    capture(
        world, cap, rt, OUTPUT_DIR, "68_M20_Tunnel14_16_ClearDarkRedSpinningLights.png",
        unreal.Vector(3970.0, 520.0, 160.0),
        unreal.Rotator(pitch=-8.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )

    # 2. Shot 69: Exit Door (LOCKED / IDLE) — Zero White/Snow Floor, Imported OMNY Card Reader Mounted with Solid RED LED
    capture(
        world, cap, rt, OUTPUT_DIR, "69_M20_ExitDoor_NoSnow_OMNYCardReaderRedLED.png",
        unreal.Vector(3850.0, 5660.0, 152.0),
        unreal.Rotator(pitch=-8.0, yaw=76.0, roll=0.0),
        fov=74.0, exposure_bias=1.05,
    )

    # 3. Shot 70: Ultra-Long Pure Blood Drag Trail (10-18m, ZERO handprints) + Rich Dark Blood Pools
    capture(
        world, cap, rt, OUTPUT_DIR, "70_M20_UltraLongPureBloodTrail_And_Pools.png",
        unreal.Vector(2390.0, -1420.0, 185.0),
        unreal.Rotator(pitch=-24.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.25,
    )

    # 4. Shot 71: Darker Overall Facility Atmosphere Lit by Large-Region Flickering Corridor Light (PS_DynFlicker_05_S2_Light_A12)
    capture(
        world, cap, rt, OUTPUT_DIR, "71_M20_DarkFacility_LargeRegionFlicker.png",
        unreal.Vector(2390.0, -1100.0, 170.0),
        unreal.Rotator(pitch=-5.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.15,
    )

    actor_sub.destroy_actor(cap)

    # --- PART 2: DinoGym (Shot 72 — Indoraptor Quadruped Grounded Hands Side Profile) ---
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    gym_raptor = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSRaptorCharacter":
            gym_raptor = a
            break

    if gym_raptor:
        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
            unreal.log("[M20_QA] Applied ApplyPreviewQuadrupedPose(0.25) on DinoGym Indoraptor.")
        except Exception as exc:
            unreal.log_warning(f"[M20_QA] ApplyPreviewQuadrupedPose warning: {exc}")

        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()
        # Side profile camera low near floor so both front palms and hind feet on GroundZ are crystal clear
        cam_loc = unreal.Vector(
            r_loc.x + r_right.x * 470.0 + r_fwd.x * 35.0,
            r_loc.y + r_right.y * 470.0 + r_fwd.y * 35.0,
            r_loc.z - 55.0,
        )
        look_target = unreal.Vector(r_loc.x + r_fwd.x * 20.0, r_loc.y + r_fwd.y * 20.0, r_loc.z - 45.0)
        cam_rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, look_target)
    else:
        cam_loc = unreal.Vector(0.0, 460.0, 95.0)
        cam_rot = unreal.Rotator(pitch=-5.0, yaw=-90.0, roll=0.0)

    rt_gym = unreal.RenderingLibrary.create_render_target2d(world_gym, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap_gym = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, cam_loc, cam_rot)
    capture(
        world_gym, cap_gym, rt_gym, OUTPUT_DIR, "72_M20_Indoraptor_Quadruped_GroundedHands.png",
        cam_loc, cam_rot,
        fov=58.0, exposure_bias=3.4,
    )
    actor_sub.destroy_actor(cap_gym)
    unreal.log("[M20_QA] ALL 5 MILESTONE 20 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
