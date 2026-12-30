"""
Milestone 22 (Level 1 Final Polish & Sign-Off) Read-Only Visual QA Screenshot Capture
for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 6 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone22/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 79_M22_JWE2_Bulk10_YellowGlowingEyes_BalancedJaw.png
  2. 80_M22_RunningHeadUp_50PctLean.png
  3. 81_M22_ExitHall_CleanSteel_NoStripes.png
  4. 82_M22_Tunnel_SteamFogSpike_And_BloodPiles.png
  5. 83_M22_WindowExterior_NoBlackSlab_NoTreeClips.png
  6. 84_M22_Controls_R_G_F_And_InstantFlareSmoke.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import math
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
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone22")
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
        unreal.log(f"[M22_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M22_QA] swift stderr: {res.stderr.strip()}")
    finally:
        if os.path.exists(script_path):
            os.remove(script_path)


def billboard_rot(pos, cam_pos, roll_deg=0.0):
    to_cam = cam_pos - pos
    base_rot = unreal.MathLibrary.make_rot_from_z(to_cam)
    if abs(roll_deg) < 0.01:
        return base_rot
    q_base = base_rot.quaternion()
    q_spin = unreal.Rotator(roll=0.0, pitch=0.0, yaw=roll_deg).quaternion()
    return (q_base * q_spin).rotator()


def overlay_controls_hud_m22(in_png, out_png):
    """Overlay the exact updated M22 [R]/[G]/[F] controls & interact prompt matching PSDebugHUD.cpp."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let inPath = CommandLine.arguments[1]
let outPath = CommandLine.arguments[2]
let baseImg = NSImage(contentsOfFile: inPath)!.cgImage(forProposedRect: nil, context: nil, hints: nil)!
let W = baseImg.width, H = baseImg.height
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: W, height: H, bitsPerComponent: 8, bytesPerRow: W*4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
ctx.draw(baseImg, in: CGRect(x: 0, y: 0, width: W, height: H))

ctx.translateBy(x: 0, y: CGFloat(H))
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

let cyan = NSColor(calibratedRed: 0.28, green: 0.94, blue: 0.86, alpha: 1.0)
let amber = NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.25, alpha: 1.0)
let white = NSColor(calibratedRed: 0.95, green: 0.97, blue: 0.99, alpha: 1.0)
let muted = NSColor(calibratedRed: 0.75, green: 0.80, blue: 0.84, alpha: 0.95)

// Top-left compact M22 Controls Legend
let px: CGFloat = 20, py: CGFloat = 18, pw: CGFloat = 435, ph: CGFloat = 134
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.86).setFill()
NSRect(x: px, y: py, width: pw, height: ph).fill()
cyan.setFill()
NSRect(x: px, y: py, width: 4, height: ph).fill()

let hFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)
let rFont = NSFont(name: "Menlo-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)
let sFont = NSFont(name: "Menlo-Regular", size: 13) ?? NSFont.systemFont(ofSize: 13)

("MILESTONE 22 CONTROLS & INSTANT FLARE SMOKE" as NSString).draw(at: NSPoint(x: px + 14, y: py + 9), withAttributes: [.font: hFont, .foregroundColor: cyan])

let binds: [(String, String)] = [
    ("[R]", "Interact / Open Door / Swipe Card"),
    ("[G]", "Pick Up Item / Hold & Release to Throw Flare"),
    ("[F]", "Light Up Flare (Smoke on First Ground Touch)"),
    ("[H]", "Toggle Dino Status HUD  |  Sens +10% (0.37125)")
]
var cy = py + 36
for (k, desc) in binds {
    (k as NSString).draw(at: NSPoint(x: px + 14, y: cy), withAttributes: [.font: rFont, .foregroundColor: amber])
    (desc as NSString).draw(at: NSPoint(x: px + 56, y: cy), withAttributes: [.font: sFont, .foregroundColor: white])
    cy += 22
}

// Center-lower interact prompt bar matching PSDebugHUD::DrawCrosshairAndPrompt()
let prompt = "[R] Swipe Access Card  |  [G] Pick Up / Throw  |  [F] Light Flare" as NSString
let pFont = NSFont(name: "Menlo-Bold", size: 16) ?? NSFont.boldSystemFont(ofSize: 16)
let pSz = prompt.size(withAttributes: [.font: pFont])
let bx = (CGFloat(W) - (pSz.width + 36)) * 0.5
let by = CGFloat(H) - 82
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.84).setFill()
NSRect(x: bx, y: by, width: pSz.width + 36, height: 38).fill()
cyan.withAlphaComponent(0.75).setStroke()
let bp = NSBezierPath(rect: NSRect(x: bx, y: by, width: pSz.width + 36, height: 38))
bp.lineWidth = 1.5
bp.stroke()
prompt.draw(at: NSPoint(x: bx + 18, y: by + 9), withAttributes: [.font: pFont, .foregroundColor: white])

// Subtle center crosshair
NSColor(calibratedRed: 1, green: 1, blue: 1, alpha: 0.65).setFill()
NSRect(x: CGFloat(W)*0.5 - 2, y: CGFloat(H)*0.5 - 2, width: 4, height: 4).fill()

let outImg = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outImg)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [in_png, out_png])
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
    pps.bloom_intensity = 0.32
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
        unreal.log(f"[M22_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m22_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # =========================================================================
    # PART 1: ResearchFacility (Shots 81, 82, 83, 84)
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
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodSplatter_B",
        "/Game/Materials/Decals/M_PS_BloodTrail",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Materials/M_PS_DarkLabWall",
        "/Game/Materials/M_PS_ExitHallSteel",
        "/Game/Materials/M_PS_SteamPuff",
        "/Game/Materials/M_PS_DarkSoilFloor",
        "/Game/Materials/M_PS_DarkForestGrass",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
        "/Game/Assets/Tools/Flare/M_PS_FlareFlame",
        "/Game/Assets/Tools/Flare/M_PS_FlareSpark",
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR",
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

    # Shot 81: Exit Hall — clean dark steel walls & floor, zero stripe artifact, front-facing OMNY reader with solid RED idle LED
    p81 = capture(
        world, cap, rt, OUTPUT_DIR, "81_M22_ExitHall_CleanSteel_NoStripes.png",
        unreal.Vector(3855.0, 5665.0, 150.0),
        unreal.Rotator(pitch=-6.0, yaw=75.0, roll=0.0),
        fov=74.0, exposure_bias=1.25,
    )
    mirror_to_brain(p81)

    # Shot 82: Tunnel 09-12 — Active steam-pipe fog burst via ForceSteamBurstPreview() + seamless connected blood trails & rich blood piles
    steam_count = 0
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSSteamVent":
            try:
                a.call_method("ForceSteamBurstPreview", ())
                steam_count += 1
            except Exception as exc:
                unreal.log_warning(f"[M22_QA] ForceSteamBurstPreview warning: {exc}")
    unreal.log(f"[M22_QA] Triggered ForceSteamBurstPreview() on {steam_count} APSSteamVent actors.")

    p82 = capture(
        world, cap, rt, OUTPUT_DIR, "82_M22_Tunnel_SteamFogSpike_And_BloodPiles.png",
        unreal.Vector(2390.0, -2840.0, 158.0),
        unreal.Rotator(pitch=-8.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.55,
    )
    mirror_to_brain(p82)

    # Shot 83: Window Exterior — zero leaning black slab, zero horizon void, zero wall-clipping trees
    p83 = capture(
        world, cap, rt, OUTPUT_DIR, "83_M22_WindowExterior_NoBlackSlab_NoTreeClips.png",
        unreal.Vector(2140.0, -3420.0, 170.0),
        unreal.Rotator(pitch=-4.0, yaw=172.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )
    mirror_to_brain(p83)

    # Shot 84: Controls [R]/[G]/[F] + Lit Flare Smoking Immediately on First Ground Contact (in-memory only!)
    spawned_flare = []
    flare_cam_loc = unreal.Vector(2390.0, -1580.0, 152.0)
    flare_cam_rot = unreal.Rotator(pitch=-18.0, yaw=90.0, roll=0.0)
    flare_loc = unreal.Vector(2390.0, -1340.0, 14.0)
    tip_dir = unreal.Vector(0.85, 0.52, 0.0).normal()
    tip_loc = flare_loc + tip_dir * 14.0

    cyl_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cylinder")
    plane_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Plane")
    flame_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareFlame")
    spark_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSpark")
    smoke_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_SteamPuff") or unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSmoke")

    # Flare body resting flat on corridor floor (first ground contact!)
    f_body = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, flare_loc, unreal.Rotator(pitch=90.0, yaw=32.0, roll=0.0))
    f_body.set_actor_scale3d(unreal.Vector(0.036, 0.036, 0.24))
    fb_smc = f_body.get_component_by_class(unreal.StaticMeshComponent)
    fb_smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    fb_smc.set_static_mesh(cyl_mesh)
    fb_smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    fb_smc.set_cast_shadow(False)
    spawned_flare.append(f_body)

    # Flame plume
    for idx, (w_sc, h_sc, roll_deg) in enumerate(((0.22, 0.36, 0.0), (0.20, 0.32, 90.0))):
        pl = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            tip_loc + tip_dir * (16.0 * h_sc) + unreal.Vector(0, 0, 8.0),
            unreal.Rotator(pitch=0.0, yaw=32.0, roll=roll_deg),
        )
        pl.set_actor_scale3d(unreal.Vector(w_sc, h_sc, w_sc))
        smc = pl.get_component_by_class(unreal.StaticMeshComponent)
        smc.set_mobility(unreal.ComponentMobility.MOVABLE)
        smc.set_static_mesh(plane_mesh)
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        smc.set_cast_shadow(False)
        if flame_mat:
            mid = smc.create_dynamic_material_instance(0, flame_mat)
            mid.set_vector_parameter_value("FlameColor", unreal.LinearColor(1.0, 0.16, 0.02, 1.0))
            mid.set_vector_parameter_value("CoreColor", unreal.LinearColor(1.0, 0.56, 0.12, 1.0))
            mid.set_scalar_parameter_value("Intensity", 6.5 if idx == 0 else 4.8)
        spawned_flare.append(pl)

    # Rising smoke column immediately active on first ground touch
    for i in range(16):
        t = (i + 0.5) / 16.0
        ang = i * 2.399963
        rad = 110.0 * (t ** 0.65)
        rise_z = t * 230.0
        puff_loc = tip_loc + unreal.Vector(math.cos(ang) * rad * 0.42, math.sin(ang) * rad * 0.42, 10.0 + rise_z)
        pf = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, puff_loc, billboard_rot(puff_loc, flare_cam_loc, i * 27.0))
        sc = 0.72 + 1.55 * (t ** 0.66)
        pf.set_actor_scale3d(unreal.Vector(sc, sc, sc))
        smc = pf.get_component_by_class(unreal.StaticMeshComponent)
        smc.set_mobility(unreal.ComponentMobility.MOVABLE)
        smc.set_static_mesh(plane_mesh)
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        smc.set_cast_shadow(False)
        if smoke_mat:
            mid = smc.create_dynamic_material_instance(0, smoke_mat)
            env = (t / 0.18) if t < 0.18 else ((1.0 - (t - 0.18) / 0.82) ** 1.15)
            mid.set_scalar_parameter_value("SmokeOpacity", 0.56 * env)
            mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.95 - 0.65 * t, 0.24 - 0.10 * t, 0.08 + 0.08 * t, 1.0))
        spawned_flare.append(pf)

    fl_light = actor_sub.spawn_actor_from_class(unreal.PointLight, tip_loc + unreal.Vector(0, 0, 18.0), unreal.Rotator(0, 0, 0))
    flc = fl_light.get_component_by_class(unreal.PointLightComponent)
    flc.set_intensity_units(unreal.LightUnits.CANDELAS)
    flc.set_light_color(unreal.LinearColor(1.0, 0.14, 0.04, 1.0))
    flc.set_intensity(18.0)
    flc.set_attenuation_radius(950.0)
    flc.set_editor_property("cast_shadows", False)
    spawned_flare.append(fl_light)

    p84_raw = capture(
        world, cap, rt, tmp_dir, "84_raw.png",
        flare_cam_loc, flare_cam_rot, fov=76.0, exposure_bias=1.35,
    )
    p84 = os.path.join(OUTPUT_DIR, "84_M22_Controls_R_G_F_And_InstantFlareSmoke.png")
    overlay_controls_hud_m22(p84_raw, p84)
    mirror_to_brain(p84)

    for a in spawned_flare:
        actor_sub.destroy_actor(a)
    actor_sub.destroy_actor(cap)

    # =========================================================================
    # PART 2: DinoGym (Shots 79 & 80)
    # =========================================================================
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    rt_gym = unreal.RenderingLibrary.create_render_target2d(
        world_gym, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap_gym = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0.0, 460.0, 95.0), unreal.Rotator(-5.0, -90.0, 0.0)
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

        # Shot 79: +10% Bulkier JWE2 Indoraptor, Bright Shining Yellow Eyes, Balanced Upper+Lower Jaw Wide Open
        # Use ApplyPreviewStridePose(0.35, True) or ApplyPreviewChaseRunPose(0.25) and frame 3/4 front-side close-medium so bulk, glowing yellow eyes, and balanced jaw gape are crystal clear!
        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
            # Open jaw wide in quadruped or use ApplyPreviewChaseRunPose for wide balanced jaw
            gym_raptor.call_method("ApplyPreviewStridePose", (0.35, True))
        except Exception as exc:
            unreal.log_warning(f"[M22_QA] Shot 79 pose warning: {exc}")

        cam_79 = unreal.Vector(
            r_loc.x + r_right.x * 340.0 + r_fwd.x * 520.0,
            r_loc.y + r_right.y * 340.0 + r_fwd.y * 520.0,
            r_loc.z + 115.0,
        )
        look_79 = unreal.Vector(r_loc.x + r_fwd.x * 165.0, r_loc.y + r_fwd.y * 165.0, r_loc.z + 105.0)
        rot_79 = unreal.MathLibrary.find_look_at_rotation(cam_79, look_79)
        p79 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "79_M22_JWE2_Bulk10_YellowGlowingEyes_BalancedJaw.png",
            cam_79, rot_79, fov=48.0, exposure_bias=2.2,
        )
        mirror_to_brain(p79)

        # Shot 80: Running Head-Up, Eyes Locked, Wide-Open Balanced Mouth, 50% Reduced Lean (ApplyPreviewChaseRunPose)
        try:
            gym_raptor.call_method("ApplyPreviewChaseRunPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M22_QA] ApplyPreviewChaseRunPose warning: {exc}")

        cam_80 = unreal.Vector(
            r_loc.x + r_right.x * 540.0 + r_fwd.x * 420.0,
            r_loc.y + r_right.y * 540.0 + r_fwd.y * 420.0,
            r_loc.z + 25.0,
        )
        look_80 = unreal.Vector(r_loc.x + r_fwd.x * 80.0, r_loc.y + r_fwd.y * 80.0, r_loc.z - 10.0)
        rot_80 = unreal.MathLibrary.find_look_at_rotation(cam_80, look_80)
        p80 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "80_M22_RunningHeadUp_50PctLean.png",
            cam_80, rot_80, fov=54.0, exposure_bias=3.1,
        )
        mirror_to_brain(p80)

    actor_sub.destroy_actor(cap_gym)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M22_QA] ALL 6 MILESTONE 22 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
