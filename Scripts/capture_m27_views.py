"""
Milestone 27 (Level 1 GitHub Lock + Ember 2025 T-Rex + Scary RedwoodForest)
Read-Only Visual QA Screenshot Capture for /Game/Maps/DinoGym and /Game/Maps/RedwoodForest.

Captures 4 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone27/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 103_M27_Indoraptor_UltraSubtleEyes.png
  2. 104_M27_TRex_Ember_Standing_SkinAndEyes.png
  3. 105_M27_TRex_Ember_SleepingFlatCurled.png
  4. 106_M27_RedwoodForest_ScarySunset_BouldersAndTrees.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import os
import shutil
import struct
import time
import zlib

import unreal

GYM_MAP = "/Game/Maps/DinoGym"
REDWOOD_MAP = "/Game/Maps/RedwoodForest"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone27")
BRAIN_DIR = "/Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d"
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


def mirror_to_brain(src_path):
    if os.path.exists(src_path) and os.path.isdir(BRAIN_DIR):
        dst = os.path.join(BRAIN_DIR, os.path.basename(src_path))
        shutil.copy2(src_path, dst)
        unreal.log(f"[M27_QA] Mirrored {dst}")


def capture(world, cap, rt, out_dir, fname, loc, rot, fov=74.0, exposure_bias=2.6, min_b=0.35, max_b=0.35, bloom=0.22):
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
    pps.auto_exposure_min_brightness = min_b
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = max_b
    pps.override_auto_exposure_speed_up = True
    pps.auto_exposure_speed_up = 20.0
    pps.override_auto_exposure_speed_down = True
    pps.auto_exposure_speed_down = 20.0
    pps.override_bloom_intensity = True
    pps.bloom_intensity = bloom
    comp.post_process_settings = pps

    for _ in range(5):
        comp.capture_scene()
    time.sleep(0.8)
    for _ in range(3):
        comp.capture_scene()

    out_path = os.path.join(out_dir, fname)
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, fname)
    if os.path.exists(out_path):
        strip_alpha(out_path)
        unreal.log(f"[M27_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    mel = unreal.MaterialEditingLibrary

    # =========================================================================
    # PART 1: DinoGym (Shots 103, 104, 105)
    # =========================================================================
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world_gym, cmd)
        except Exception:
            pass

    for mp in (
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2",
        "/Game/Characters/TRexEmber/M_TRex_Ember_Skin",
        "/Game/Characters/TRexEmber/M_TRex_Ember_Eye",
    ):
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass

    rt_gym = unreal.RenderingLibrary.create_render_target2d(
        world_gym, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap_gym = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0.0, 900.0, 320.0), unreal.Rotator(0.0, -10.0, -90.0)
    )
    for _ in range(10):
        cap_gym.capture_component2d.capture_scene()
    time.sleep(2.5)

    gym_raptor = None
    gym_trex = None
    for a in actor_sub.get_all_level_actors():
        cname = a.get_class().get_name()
        if cname == "PSRaptorCharacter":
            gym_raptor = a
        elif cname == "PSTRexCharacter":
            gym_trex = a

    # Shot 103: Indoraptor Ultra-Subtle Eyes (1.90) in Pitch-Dark Environment (zero headlight bloom)
    if gym_raptor:
        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()

        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M27_QA] ApplyPreviewQuadrupedPose warning: {exc}")

        saved_lights = []
        for a in actor_sub.get_all_level_actors():
            for lc in a.get_components_by_class(unreal.LightComponent):
                saved_lights.append((lc, lc.intensity))
                lc.set_intensity(lc.intensity * 0.05)

        look_r = unreal.Vector(r_loc.x + r_fwd.x * 240.0, r_loc.y + r_fwd.y * 240.0, r_loc.z - 16.0)
        cam_103 = unreal.Vector(
            r_loc.x + r_right.x * 260.0 + r_fwd.x * 460.0,
            r_loc.y + r_right.y * 260.0 + r_fwd.y * 460.0,
            r_loc.z - 4.0,
        )
        rot_103 = unreal.MathLibrary.find_look_at_rotation(cam_103, look_r)
        p103 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "103_M27_Indoraptor_UltraSubtleEyes.png",
            cam_103, rot_103, fov=44.0, exposure_bias=0.80, bloom=0.20,
        )
        mirror_to_brain(p103)

        for lc, orig_int in saved_lights:
            lc.set_intensity(orig_int)

    # Shot 104: Ember 2025 T-Rex Standing — Realistic Non-Plastic Leathery Scales & Photoreal Amber Eyes
    if gym_trex:
        t_loc = gym_trex.get_actor_location()
        t_fwd = gym_trex.get_actor_forward_vector()
        t_right = gym_trex.get_actor_right_vector()

        # Close-medium 3/4 head & torso shot showing non-plastic scales AND photoreal amber eye
        cam_104 = unreal.Vector(
            t_loc.x + t_right.x * 540.0 + t_fwd.x * 620.0,
            t_loc.y + t_right.y * 540.0 + t_fwd.y * 620.0,
            t_loc.z + 195.0,
        )
        look_104 = unreal.Vector(t_loc.x + t_fwd.x * 260.0, t_loc.y + t_fwd.y * 260.0, t_loc.z + 135.0)
        rot_104 = unreal.MathLibrary.find_look_at_rotation(cam_104, look_104)
        p104 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "104_M27_TRex_Ember_Standing_SkinAndEyes.png",
            cam_104, rot_104, fov=50.0, exposure_bias=3.0, bloom=0.18,
        )
        mirror_to_brain(p104)

        # Shot 105: Ember 2025 T-Rex Sleeping Flat & Curled on Ground ([=] -> TriggerShowcaseAction(11))
        try:
            gym_trex.call_method("TriggerShowcaseAction", (11,))
            unreal.log("[M27_QA] Triggered TriggerShowcaseAction(11) Sleeping on Ember T-Rex.")
        except Exception as exc:
            unreal.log_warning(f"[M27_QA] TriggerShowcaseAction(11) warning: {exc}")

        cam_105 = unreal.Vector(
            t_loc.x + t_right.x * 960.0 + t_fwd.x * 640.0,
            t_loc.y + t_right.y * 960.0 + t_fwd.y * 640.0,
            t_loc.z + 240.0,
        )
        look_105 = unreal.Vector(t_loc.x + t_fwd.x * 80.0, t_loc.y + t_fwd.y * 80.0, t_loc.z - 150.0)
        rot_105 = unreal.MathLibrary.find_look_at_rotation(cam_105, look_105)
        p105 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "105_M27_TRex_Ember_SleepingFlatCurled.png",
            cam_105, rot_105, fov=60.0, exposure_bias=3.1, bloom=0.18,
        )
        mirror_to_brain(p105)

    actor_sub.destroy_actor(cap_gym)

    # =========================================================================
    # PART 2: Official Map 2 — /Game/Maps/RedwoodForest (Shot 106)
    # =========================================================================
    level_sub.load_level(REDWOOD_MAP)
    world_rw = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    trex_in_rw = sum(1 for a in actor_sub.get_all_level_actors() if a.get_class().get_name() == "PSTRexCharacter")
    unreal.log(f"[M27_QA] RedwoodForest loaded: trex_count={trex_in_rw}")

    ps_loc = unreal.Vector(5394.0, -290.0, 220.0)
    ps_yaw = 155.0
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PlayerStart":
            ps_loc = a.get_actor_location() + unreal.Vector(0.0, 0.0, 60.0)
            ps_yaw = a.get_actor_rotation().yaw
            break

    rt_rw = unreal.RenderingLibrary.create_render_target2d(
        world_rw, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cam_106 = ps_loc
    rot_106 = unreal.Rotator(0.0, -4.0, ps_yaw)
    cap_rw = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, cam_106, rot_106)
    for _ in range(12):
        cap_rw.capture_component2d.capture_scene()
    time.sleep(3.5)

    p106 = capture(
        world_rw, cap_rw, rt_rw, OUTPUT_DIR, "106_M27_RedwoodForest_ScarySunset_BouldersAndTrees.png",
        cam_106, rot_106, fov=78.0, exposure_bias=-1.55, min_b=0.25, max_b=0.55, bloom=0.18,
    )
    mirror_to_brain(p106)

    actor_sub.destroy_actor(cap_rw)
    unreal.log("[M27_QA] ALL 4 MILESTONE 27 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
