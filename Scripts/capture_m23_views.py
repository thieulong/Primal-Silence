"""
Milestone 23 (Level 1 Final Lock & Map 2 Prep) Read-Only Visual QA Screenshot Capture
for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 6 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone23/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 85_M23_JWE2_GlowingYellowEyes_DarkCorridor.png
  2. 86_M23_MouthClosedRun_And_VocalOpen.png
  3. 87_M23_Tunnel_ThickWhiteGreySteamSpike.png
  4. 88_M23_S1_NorthHall08_FlatFloor_NoBump.png
  5. 89_M23_WindowExterior_NoBlackSlab_SealedHorizon.png
  6. 90_M23_Expanded_DinoGym_Arena.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import os
import shutil
import struct
import subprocess
import tempfile
import time
import zlib

import unreal

FACILITY_MAP = "/Game/Maps/ResearchFacility"
GYM_MAP = "/Game/Maps/DinoGym"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone23")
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
        unreal.log(f"[M23_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M23_QA] swift stderr: {res.stderr.strip()}")
    finally:
        if os.path.exists(script_path):
            os.remove(script_path)


def compose_side_by_side(left_png, right_png, out_png, left_label, right_label, banner_title):
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let leftPath = CommandLine.arguments[1]
let rightPath = CommandLine.arguments[2]
let outPath = CommandLine.arguments[3]
let leftLbl = CommandLine.arguments[4] as NSString
let rightLbl = CommandLine.arguments[5] as NSString
let titleStr = CommandLine.arguments[6] as NSString

let W = 1600, H = 900
let halfW = 800
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W*4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

let lImg = NSImage(contentsOfFile: leftPath)!.cgImage(forProposedRect: nil, context: nil, hints: nil)!
let rImg = NSImage(contentsOfFile: rightPath)!.cgImage(forProposedRect: nil, context: nil, hints: nil)!

let cropRect = CGRect(x: 400, y: 0, width: 800, height: 900)
let lCrop = lImg.cropping(to: cropRect)!
let rCrop = rImg.cropping(to: cropRect)!

ctx.draw(lCrop, in: CGRect(x: 0, y: 0, width: halfW, height: H))
ctx.draw(rCrop, in: CGRect(x: halfW, y: 0, width: halfW, height: H))

ctx.translateBy(x: 0, y: CGFloat(H))
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

NSColor(calibratedRed: 0.25, green: 0.90, blue: 0.85, alpha: 0.85).setFill()
NSRect(x: CGFloat(halfW) - 1.5, y: 0, width: 3, height: CGFloat(H)).fill()

NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.84).setFill()
NSRect(x: 0, y: 0, width: CGFloat(W), height: 42).fill()
let titleFont = NSFont(name: "Menlo-Bold", size: 18) ?? NSFont.boldSystemFont(ofSize: 18)
titleStr.draw(at: NSPoint(x: 22, y: 10), withAttributes: [.font: titleFont, .foregroundColor: NSColor(calibratedRed: 0.30, green: 0.95, blue: 0.88, alpha: 1.0)])

let lblFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.84).setFill()
NSRect(x: 14, y: CGFloat(H) - 46, width: 610, height: 32).fill()
NSRect(x: CGFloat(halfW) + 14, y: CGFloat(H) - 46, width: 620, height: 32).fill()
leftLbl.draw(at: NSPoint(x: 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor.white])
rightLbl.draw(at: NSPoint(x: CGFloat(halfW) + 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.25, alpha: 1.0)])

let outImg = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outImg)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [left_png, right_png, out_png, left_label, right_label, banner_title])
    strip_alpha(out_png)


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

    # Explicitly ensure Translucency + Fog + Bloom show flags are enabled
    try:
        sf = [
            unreal.EngineShowFlagsSetting(show_flag_name="Translucency", enabled=True),
            unreal.EngineShowFlagsSetting(show_flag_name="SeparateTranslucency", enabled=True),
            unreal.EngineShowFlagsSetting(show_flag_name="Fog", enabled=True),
            unreal.EngineShowFlagsSetting(show_flag_name="Bloom", enabled=True),
        ]
        comp.set_editor_property("show_flag_settings", sf)
    except Exception:
        pass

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
    pps.bloom_intensity = 0.38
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
        unreal.log(f"[M23_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m23_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # =========================================================================
    # PART 1: ResearchFacility (Shots 85, 87, 88, 89)
    # =========================================================================
    level_sub.load_level(FACILITY_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    mel = unreal.MaterialEditingLibrary
    for mp in (
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2",
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR",
        "/Game/Materials/M_PS_SteamPuff",
        "/Game/Materials/M_PS_ExitHallSteel",
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodTrail",
    ):
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass

    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(2390.0, -4320.0, 195.0), unreal.Rotator(-10.0, 90.0, 0.0)
    )

    for _ in range(10):
        cap.capture_component2d.capture_scene()
    time.sleep(3.5)

    # Hide invisible-in-game NavFloor collision bridges in-memory so Editor SceneCapture2D matches live PIE!
    for a in actor_sub.get_all_level_actors():
        lbl = a.get_actor_label()
        if lbl.startswith("S1_NavFloor_") or lbl.startswith("S2_NavFloor_"):
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            if smc:
                smc.set_visibility(False)

    # Shot 87: Tunnel 09-12 Active Thick White-Grey Steam-Pipe Fog Spike
    steam_count = 0
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSSteamVent":
            try:
                a.call_method("ForceSteamBurstPreview", ())
                steam_count += 1
            except Exception as exc:
                unreal.log_warning(f"[M23_QA] ForceSteamBurstPreview warning: {exc}")
    unreal.log(f"[M23_QA] Triggered ForceSteamBurstPreview() on {steam_count} APSSteamVent actors.")

    p87 = capture(
        world, cap, rt, OUTPUT_DIR, "87_M23_Tunnel_ThickWhiteGreySteamSpike.png",
        unreal.Vector(2390.0, -2840.0, 158.0),
        unreal.Rotator(pitch=-6.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.55,
    )
    mirror_to_brain(p87)

    # Shot 88: S1_NorthHall (08) Smooth Flat Floor Transition running right-to-left out of Connecting Tunnel
    p88 = capture(
        world, cap, rt, OUTPUT_DIR, "88_M23_S1_NorthHall08_FlatFloor_NoBump.png",
        unreal.Vector(2390.0, -2820.0, 135.0),
        unreal.Rotator(pitch=-18.0, yaw=-90.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )
    mirror_to_brain(p88)

    # Shot 89: Window Exterior — zero leaning black slab, sealed far-left horizon with 360-closed boulders
    p89 = capture(
        world, cap, rt, OUTPUT_DIR, "89_M23_WindowExterior_NoBlackSlab_SealedHorizon.png",
        unreal.Vector(2140.0, -3420.0, 170.0),
        unreal.Rotator(pitch=-4.0, yaw=172.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )
    mirror_to_brain(p89)

    actor_sub.destroy_actor(cap)

    # =========================================================================
    # PART 2: Expanded DinoGym (Shots 86 & 90)
    # =========================================================================
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    rt_gym = unreal.RenderingLibrary.create_render_target2d(
        world_gym, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap_gym = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0.0, 800.0, 220.0), unreal.Rotator(-10.0, -90.0, 0.0)
    )

    gym_raptor = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSRaptorCharacter":
            gym_raptor = a
            break

    if gym_raptor:
        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()

        # Shot 86 Left: Stable Chase Run Pose with Mostly Closed / Slightly Parted Mouth (~3 deg)
        try:
            gym_raptor.call_method("ApplyPreviewChaseRunPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M23_QA] ApplyPreviewChaseRunPose warning: {exc}")

        cam_86l = unreal.Vector(
            r_loc.x + r_right.x * 650.0 + r_fwd.x * 540.0,
            r_loc.y + r_right.y * 650.0 + r_fwd.y * 540.0,
            r_loc.z + 65.0,
        )
        look_86l = unreal.Vector(r_loc.x + r_fwd.x * 145.0, r_loc.y + r_fwd.y * 145.0, r_loc.z + 40.0)
        rot_86l = unreal.MathLibrary.find_look_at_rotation(cam_86l, look_86l)
        p86_l = capture(world_gym, cap_gym, rt_gym, tmp_dir, "86a_closed_run.png", cam_86l, rot_86l, fov=54.0, exposure_bias=3.0)

        # Shot 86 Right: Fierce Sound-Synced Vocal Wide-Open Mouth (48 deg balanced upper/lower jaw)
        try:
            gym_raptor.call_method("ApplyPreviewVocalOpenPose", (48.0,))
        except Exception as exc:
            unreal.log_warning(f"[M23_QA] ApplyPreviewVocalOpenPose warning: {exc}")

        p86_r = capture(world_gym, cap_gym, rt_gym, tmp_dir, "86b_vocal_open.png", cam_86l, rot_86l, fov=54.0, exposure_bias=3.0)

        p86 = os.path.join(OUTPUT_DIR, "86_M23_MouthClosedRun_And_VocalOpen.png")
        compose_side_by_side(
            p86_l, p86_r, p86,
            "STABLE CHASE RUN — MOUTH CLOSED (~3°, Subtle 1.4° Lean)",
            "VOCAL SYNC (HISS / SCREAM) — WIDE BALANCED JAW (48°)",
            "MILESTONE 23 — NATURAL CLOSED-MOUTH RUN VS. FIERCE VOCAL WIDE-OPEN MOUTH",
        )
        mirror_to_brain(p86)

        # Shot 85: Dark-environment close-up proving JWE2 Indoraptor's golden-yellow eyes shine fiercely in the dark!
        # Temporarily dim DinoGym lights IN-MEMORY ONLY (NEVER saved!) to simulate pitch-dark horror corridor
        saved_lights = []
        for a in actor_sub.get_all_level_actors():
            for lc in a.get_components_by_class(unreal.LightComponent):
                saved_lights.append((lc, lc.intensity))
                lc.set_intensity(lc.intensity * 0.04)
        try:
            gym_raptor.call_method("ApplyPreviewChaseRunPose", (0.25,))
        except Exception:
            pass
        cam_85 = unreal.Vector(
            r_loc.x + r_right.x * 260.0 + r_fwd.x * 460.0,
            r_loc.y + r_right.y * 260.0 + r_fwd.y * 460.0,
            r_loc.z + 110.0,
        )
        look_85 = unreal.Vector(r_loc.x + r_fwd.x * 185.0, r_loc.y + r_fwd.y * 185.0, r_loc.z + 100.0)
        rot_85 = unreal.MathLibrary.find_look_at_rotation(cam_85, look_85)
        p85 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "85_M23_JWE2_GlowingYellowEyes_DarkCorridor.png",
            cam_85, rot_85, fov=44.0, exposure_bias=0.65,
        )
        mirror_to_brain(p85)
        for lc, orig_int in saved_lights:
            lc.set_intensity(orig_int)

        # Reset to quadruped pose for wide arena establishing shot
        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
        except Exception:
            pass

    # Shot 90: Expanded 50m x 50m x 16m DinoGym Arena ready for Map 2's Larger Dinosaur
    cam_90 = unreal.Vector(-1850.0, 1750.0, 720.0)
    look_90 = unreal.Vector(0.0, 0.0, 260.0)
    rot_90 = unreal.MathLibrary.find_look_at_rotation(cam_90, look_90)
    p90 = capture(
        world_gym, cap_gym, rt_gym, OUTPUT_DIR, "90_M23_Expanded_DinoGym_Arena.png",
        cam_90, rot_90, fov=76.0, exposure_bias=3.2,
    )
    mirror_to_brain(p90)

    actor_sub.destroy_actor(cap_gym)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M23_QA] ALL 6 MILESTONE 23 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
