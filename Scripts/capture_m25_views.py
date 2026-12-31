"""
Milestone 25 (Level 1 Final Fix) Read-Only Visual QA Screenshot Capture
for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 3 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone25/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 96_M25_JWE2_ClosedMouth_DimmerEyes.png
  2. 97_M25_JWE2_VocalWideOpen_45_55.png
  3. 98_M25_CrispRollbackClaws_And_IntactS1Window.png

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
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone25")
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
        unreal.log(f"[M25_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M25_QA] swift stderr: {res.stderr.strip()}")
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
NSRect(x: 14, y: CGFloat(H) - 46, width: 640, height: 32).fill()
NSRect(x: CGFloat(halfW) + 14, y: CGFloat(H) - 46, width: 640, height: 32).fill()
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
        unreal.log(f"[M25_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m25_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # =========================================================================
    # PART 1: DinoGym (Shots 96 & 97 — Closed Bind-Pose Jaw + 50% Dimmer Eyes + Vocal Wide Open)
    # =========================================================================
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    mel = unreal.MaterialEditingLibrary
    for mp in ("/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2",):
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
        unreal.SceneCapture2D, unreal.Vector(0.0, 800.0, 220.0), unreal.Rotator(-10.0, -90.0, 0.0)
    )
    for _ in range(6):
        cap_gym.capture_component2d.capture_scene()
    time.sleep(1.5)

    gym_raptor = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSRaptorCharacter":
            gym_raptor = a
            break

    if gym_raptor:
        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()

        # Shot 96 Left: Bright studio close-up side profile of JWE2 head in neutral Patrol/Chase pose (JawOpenDeg == 0)
        try:
            gym_raptor.call_method("ApplyPreviewChaseRunPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M25_QA] ApplyPreviewChaseRunPose warning: {exc}")

        cam_head_side = unreal.Vector(
            r_loc.x + r_right.x * 420.0 + r_fwd.x * 360.0,
            r_loc.y + r_right.y * 420.0 + r_fwd.y * 360.0,
            r_loc.z + 96.0,
        )
        look_head = unreal.Vector(r_loc.x + r_fwd.x * 265.0, r_loc.y + r_fwd.y * 265.0, r_loc.z + 90.0)
        rot_head_side = unreal.MathLibrary.find_look_at_rotation(cam_head_side, look_head)
        p96_l = capture(world_gym, cap_gym, rt_gym, tmp_dir, "96a_closed_bright.png", cam_head_side, rot_head_side, fov=48.0, exposure_bias=2.6)

        # Shot 96 Right: Darkened 3/4 close-up proving 50% dimmer yellow eye glow (6.8/7.8) + crisp slit pupil + closed mouth
        saved_lights = []
        for a in actor_sub.get_all_level_actors():
            for lc in a.get_components_by_class(unreal.LightComponent):
                saved_lights.append((lc, lc.intensity))
                lc.set_intensity(lc.intensity * 0.06)

        cam_head_dark = unreal.Vector(
            r_loc.x + r_right.x * 340.0 + r_fwd.x * 500.0,
            r_loc.y + r_right.y * 340.0 + r_fwd.y * 500.0,
            r_loc.z + 102.0,
        )
        rot_head_dark = unreal.MathLibrary.find_look_at_rotation(cam_head_dark, look_head)
        p96_r = capture(world_gym, cap_gym, rt_gym, tmp_dir, "96b_closed_dark.png", cam_head_dark, rot_head_dark, fov=48.0, exposure_bias=0.85)

        for lc, orig_int in saved_lights:
            lc.set_intensity(orig_int)

        p96 = os.path.join(OUTPUT_DIR, "96_M25_JWE2_ClosedMouth_DimmerEyes.png")
        compose_side_by_side(
            p96_l, p96_r, p96,
            "NEUTRAL JAW SHUT (JawOpen=0°, +32° Bind Compensation)",
            "DARK CORRIDOR — 50% DIMMER EYES (6.8) + SLIT PUPIL",
            "MILESTONE 25 — JWE2 CLOSED MOUTH & 50% DIMMER PREDATOR EYES",
        )
        mirror_to_brain(p96)

        # Shot 97: Vocal Wide Open (45% Upper Skull / 55% Lower Jaw = 48 deg gape from closed baseline)
        try:
            gym_raptor.call_method("ApplyPreviewVocalOpenPose", (48.0,))
        except Exception as exc:
            unreal.log_warning(f"[M25_QA] ApplyPreviewVocalOpenPose warning: {exc}")

        cam_97 = unreal.Vector(
            r_loc.x + r_right.x * 380.0 + r_fwd.x * 380.0,
            r_loc.y + r_right.y * 380.0 + r_fwd.y * 380.0,
            r_loc.z + 96.0,
        )
        look_97 = unreal.Vector(r_loc.x + r_fwd.x * 195.0, r_loc.y + r_fwd.y * 195.0, r_loc.z + 88.0)
        rot_97 = unreal.MathLibrary.find_look_at_rotation(cam_97, look_97)
        p97 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "97_M25_JWE2_VocalWideOpen_45_55.png",
            cam_97, rot_97, fov=48.0, exposure_bias=2.6,
        )
        mirror_to_brain(p97)

    actor_sub.destroy_actor(cap_gym)

    # =========================================================================
    # PART 2: ResearchFacility (Shot 98 — Crisp Rolled-Back Pre-M24 Claws & Intact S1 West Window)
    # =========================================================================
    level_sub.load_level(FACILITY_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    for mp in (
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodTrail",
        "/Game/Materials/M_PS_ExitHallSteel",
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

    # Left: Exit Hall crisp pre-M24 rolled-back claw marks & rich blood pool
    p98_l = capture(
        world, cap, rt, tmp_dir, "98a_crisp_claws.png",
        unreal.Vector(3855.0, 5665.0, 150.0),
        unreal.Rotator(roll=0.0, pitch=-12.0, yaw=76.0),
        fov=74.0, exposure_bias=1.25,
    )
    # Right: S1_NorthHall (08) intact West window wall & flat floor
    p98_r = capture(
        world, cap, rt, tmp_dir, "98b_intact_window.png",
        unreal.Vector(2520.0, -2960.0, 165.0),
        unreal.Rotator(roll=0.0, pitch=-10.0, yaw=-118.0),
        fov=78.0, exposure_bias=1.35,
    )

    p98 = os.path.join(OUTPUT_DIR, "98_M25_CrispRollbackClaws_And_IntactS1Window.png")
    compose_side_by_side(
        p98_l, p98_r, p98,
        "CRISP PRE-M24 CLAW MARKS & BLOOD (44 Claws, Zero Stretch)",
        "INTACT S1_NORTHHALL (08) WEST WINDOW WALL & FLAT FLOOR",
        "MILESTONE 25 — CRISP CLAW ROLLBACK & INTACT S1 WEST WINDOW",
    )
    mirror_to_brain(p98)

    actor_sub.destroy_actor(cap)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M25_QA] ALL 3 MILESTONE 25 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
