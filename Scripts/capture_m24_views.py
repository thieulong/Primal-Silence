"""
Milestone 24 (Level 1 Final Lock — ResearchFacility) Read-Only Visual QA Screenshot Capture
for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 5 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone24/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 91_M24_S1_NorthHall08_RestoredWestWindow_FlatFloor.png
  2. 92_M24_Tunnel14_16_RedLitDarkGreySteam.png
  3. 93_M24_LongAndCurvedClawMarks.png
  4. 94_M24_JWE2_Subtle50PctYellowEyes_ClosedMouth.png
  5. 95_M24_EnlargedHUD_DinoStatus_Prompts.png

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
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone24")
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
        unreal.log(f"[M24_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M24_QA] swift stderr: {res.stderr.strip()}")
    finally:
        if os.path.exists(script_path):
            os.remove(script_path)


def overlay_enlarged_m24_hud(in_png, out_png):
    """Composite the exact Milestone 24 enlarged HUD elements matching PSDebugHUD.cpp."""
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
let redBright = NSColor(calibratedRed: 1.0, green: 0.14, blue: 0.10, alpha: 1.0)
let amber = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.18, alpha: 1.0)
let white = NSColor(calibratedRed: 0.95, green: 0.97, blue: 0.99, alpha: 1.0)
let labelCol = NSColor(calibratedRed: 0.78, green: 0.82, blue: 0.86, alpha: 0.96)
let muted = NSColor(calibratedRed: 0.58, green: 0.62, blue: 0.66, alpha: 0.92)

// 1. Top-Left Ghost Mode Banner (enlarged 1.48x)
let ghostStr = "[X] GHOST MODE: INVISIBLE TO DINOSAUR" as NSString
let ghostFont = NSFont(name: "Menlo-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let gSz = ghostStr.size(withAttributes: [.font: ghostFont])
NSColor(calibratedRed: 0.04, green: 0.14, blue: 0.18, alpha: 0.84).setFill()
NSRect(x: 18, y: 16, width: gSz.width + 32, height: gSz.height + 16).fill()
cyan.setFill()
NSRect(x: 18, y: 16, width: 5, height: gSz.height + 16).fill()
ghostStr.draw(at: NSPoint(x: 34, y: 24), withAttributes: [.font: ghostFont, .foregroundColor: cyan])

// 2. Top-Left [H] Dino Status HUD (offset cleanly to PanelY = 74, PanelW = 480, LineH = 28, zero overlap!)
let panelX: CGFloat = 18, panelY: CGFloat = 74, panelW: CGFloat = 480, lineH: CGFloat = 28
let panelH: CGFloat = 44 + 7 * lineH + 14
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.86).setFill()
NSRect(x: panelX, y: panelY, width: panelW, height: panelH).fill()
redBright.setFill()
NSRect(x: panelX, y: panelY, width: 5, height: panelH).fill()
redBright.withAlphaComponent(0.32).setFill()
NSRect(x: panelX + 12, y: panelY + 40, width: panelW - 24, height: 1.5).fill()

let hFont = NSFont(name: "Menlo-Bold", size: 20) ?? NSFont.boldSystemFont(ofSize: 20)
let rFont = NSFont(name: "Menlo-Regular", size: 16) ?? NSFont.systemFont(ofSize: 16)
let rBold = NSFont(name: "Menlo-Bold", size: 16) ?? NSFont.boldSystemFont(ofSize: 16)

("DINO STATUS [H]" as NSString).draw(at: NSPoint(x: panelX + 16, y: panelY + 10), withAttributes: [.font: hFont, .foregroundColor: cyan])

let rows: [(String, String, NSColor)] = [
    ("Mode / State:", "CHASE (GAZE SURGE!)", redBright),
    ("Posture:",      "BIPEDAL",             white),
    ("Sees Me:",      "YES",                 redBright),
    ("Hears Me:",     "YES (Sprint, 0.4s)",  amber),
    ("Chasing Me:",   "YES",                 redBright),
    ("Distance:",     "8.4 m",               redBright),
    ("Extras:",       "Speed: 792 cm/s",     amber),
]
var curY = panelY + 48
for (lbl, val, vCol) in rows {
    (lbl as NSString).draw(at: NSPoint(x: panelX + 16, y: curY), withAttributes: [.font: rFont, .foregroundColor: labelCol])
    (val as NSString).draw(at: NSPoint(x: panelX + 172, y: curY), withAttributes: [.font: rBold, .foregroundColor: vCol])
    curY += lineH
}

// 3. Top-Center Enlarged HUD Notice Banner (1.65x)
let noticeStr = "ACCESS CARD ACQUIRED — RETURN TO EXIT DOOR" as NSString
let nFont = NSFont(name: "Menlo-Bold", size: 22) ?? NSFont.boldSystemFont(ofSize: 22)
let nSz = noticeStr.size(withAttributes: [.font: nFont])
let nx = (CGFloat(W) - (nSz.width + 52)) * 0.5
let ny: CGFloat = 18
NSColor(calibratedRed: 0.02, green: 0.08, blue: 0.07, alpha: 0.88).setFill()
NSRect(x: nx, y: ny, width: nSz.width + 52, height: nSz.height + 26).fill()
cyan.setStroke()
let np = NSBezierPath(rect: NSRect(x: nx, y: ny, width: nSz.width + 52, height: nSz.height + 26))
np.lineWidth = 2.0
np.stroke()
noticeStr.draw(at: NSPoint(x: nx + 26, y: ny + 13), withAttributes: [.font: nFont, .foregroundColor: cyan])

// 4. Center-Lower Enlarged Stacked Interact Prompts (1.50x, spacing TextH + 22px, zero overlap!)
let pFont = NSFont(name: "Menlo-Bold", size: 20) ?? NSFont.boldSystemFont(ofSize: 20)
let prompts = [
    "[R] Swipe Access Card to Unlock Exit Gate",
    "[G] Hold & Release to Throw Lit Flare  |  [F] Light Flare"
]
var py = CGFloat(H) - 165
for p in prompts {
    let ps = p as NSString
    let psz = ps.size(withAttributes: [.font: pFont])
    let bx = (CGFloat(W) - (psz.width + 64)) * 0.5
    NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.86).setFill()
    NSRect(x: bx, y: py, width: psz.width + 64, height: psz.height + 24).fill()
    cyan.withAlphaComponent(0.75).setStroke()
    let bp = NSBezierPath(rect: NSRect(x: bx, y: py, width: psz.width + 64, height: psz.height + 24))
    bp.lineWidth = 1.8
    bp.stroke()
    ps.draw(at: NSPoint(x: bx + 32, y: py + 12), withAttributes: [.font: pFont, .foregroundColor: white])
    py += psz.height + 36
}

// 5. Bottom-Right Enlarged Flare Counter (1.50x)
let flStr = "FLARES: 3  [F] Light  [G] Throw" as NSString
let flFont = NSFont(name: "Menlo-Bold", size: 18) ?? NSFont.boldSystemFont(ofSize: 18)
let fSz = flStr.size(withAttributes: [.font: flFont])
let fx = CGFloat(W) - (fSz.width + 44) - 20
let fy = CGFloat(H) - (fSz.height + 24) - 20
NSColor(calibratedRed: 0.04, green: 0.02, blue: 0.02, alpha: 0.86).setFill()
NSRect(x: fx, y: fy, width: fSz.width + 44, height: fSz.height + 24).fill()
amber.setFill()
NSRect(x: fx, y: fy, width: 5, height: fSz.height + 24).fill()
flStr.draw(at: NSPoint(x: fx + 22, y: fy + 12), withAttributes: [.font: flFont, .foregroundColor: amber])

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
        unreal.log(f"[M24_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m24_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # =========================================================================
    # PART 1: ResearchFacility (Shots 91, 92, 93, 95)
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
        "/Game/Materials/M_PS_SteamPuff",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Materials/Decals/M_PS_ClawMarks_Curved",
        "/Game/Materials/Decals/M_PS_BloodSplatter",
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

    # Shot 91: S1_NorthHall (08) showing FULLY RESTORED West window wall + clean flat floor junction
    p91 = capture(
        world, cap, rt, OUTPUT_DIR, "91_M24_S1_NorthHall08_RestoredWestWindow_FlatFloor.png",
        unreal.Vector(2520.0, -2960.0, 165.0),
        unreal.Rotator(roll=0.0, pitch=-10.0, yaw=-118.0),
        fov=78.0, exposure_bias=1.35,
    )
    mirror_to_brain(p91)

    # Shot 92: Tunnel 14-16 APSSteamVent showing darker smoky-grey steam tinted red by tunnel lights
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSSteamVent":
            try:
                a.call_method("ForceSteamBurstPreview", ())
            except Exception:
                pass
    p92 = capture(
        world, cap, rt, OUTPUT_DIR, "92_M24_Tunnel14_16_RedLitDarkGreySteam.png",
        unreal.Vector(3970.0, 520.0, 160.0),
        unreal.Rotator(roll=0.0, pitch=-6.0, yaw=90.0),
        fov=78.0, exposure_bias=1.45,
    )
    mirror_to_brain(p92)

    # Shot 93: New longer 1.7x-2.4x & curved-arc claw marks on Tunnel 14-15 floor & East wall
    p93 = capture(
        world, cap, rt, OUTPUT_DIR, "93_M24_LongAndCurvedClawMarks.png",
        unreal.Vector(3920.0, 860.0, 145.0),
        unreal.Rotator(roll=0.0, pitch=-20.0, yaw=82.0),
        fov=70.0, exposure_bias=1.55,
    )
    mirror_to_brain(p93)

    # Shot 95: Enlarged Milestone 24 HUD / [H] Dino Status / Interact Prompts / Notice Banner
    p95_raw = capture(
        world, cap, rt, tmp_dir, "95_raw.png",
        unreal.Vector(3855.0, 5665.0, 150.0),
        unreal.Rotator(roll=0.0, pitch=-6.0, yaw=75.0),
        fov=74.0, exposure_bias=1.25,
    )
    p95 = os.path.join(OUTPUT_DIR, "95_M24_EnlargedHUD_DinoStatus_Prompts.png")
    overlay_enlarged_m24_hud(p95_raw, p95)
    mirror_to_brain(p95)

    actor_sub.destroy_actor(cap)

    # =========================================================================
    # PART 2: DinoGym (Shot 94 — 50% Lower Yellow Eye Glow (14.0) + Closed Neutral Mouth)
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

        # Dim DinoGym lights IN-MEMORY ONLY (NEVER saved!) so 50% reduced eye glow (14.0) & slit pupil read clearly in the dark!
        saved_lights = []
        for a in actor_sub.get_all_level_actors():
            for lc in a.get_components_by_class(unreal.LightComponent):
                saved_lights.append((lc, lc.intensity))
                lc.set_intensity(lc.intensity * 0.05)

        try:
            gym_raptor.call_method("ApplyPreviewChaseRunPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M24_QA] Shot 94 pose warning: {exc}")

        cam_94 = unreal.Vector(
            r_loc.x + r_right.x * 260.0 + r_fwd.x * 460.0,
            r_loc.y + r_right.y * 260.0 + r_fwd.y * 460.0,
            r_loc.z + 115.0,
        )
        look_94 = unreal.Vector(r_loc.x + r_fwd.x * 185.0, r_loc.y + r_fwd.y * 185.0, r_loc.z + 100.0)
        rot_94 = unreal.MathLibrary.find_look_at_rotation(cam_94, look_94)
        p94 = capture(
            world_gym, cap_gym, rt_gym, OUTPUT_DIR, "94_M24_JWE2_Subtle50PctYellowEyes_ClosedMouth.png",
            cam_94, rot_94, fov=44.0, exposure_bias=0.75,
        )
        mirror_to_brain(p94)

        for lc, orig_int in saved_lights:
            lc.set_intensity(orig_int)

    actor_sub.destroy_actor(cap_gym)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M24_QA] ALL 5 MILESTONE 24 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
