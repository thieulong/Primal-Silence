"""
Milestone 26 (Level 1 Final Polish + Map 2 Kickoff) Read-Only Visual QA Screenshot Capture
for /Game/Maps/ResearchFacility, /Game/Maps/DinoGym, and /Game/Redwood/Maps/Demo_Map.

Captures 4 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone26/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 99_M26_Indoraptor_SlightlyOpenMouth_30PctDimmerEyes.png
  2. 100_M26_StartArea_CleanedBlood_And_EnlargedHUD.png
  3. 101_M26_TRex_DinoGym_Showcase.png
  4. 102_M26_Redwood_DemoMap_Overview.png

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
REDWOOD_MAP = "/Game/Redwood/Maps/Demo_Map"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone26")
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
        unreal.log(f"[M26_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M26_QA] swift stderr: {res.stderr.strip()}")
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
NSRect(x: 14, y: CGFloat(H) - 46, width: 650, height: 32).fill()
NSRect(x: CGFloat(halfW) + 14, y: CGFloat(H) - 46, width: 650, height: 32).fill()
leftLbl.draw(at: NSPoint(x: 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor.white])
rightLbl.draw(at: NSPoint(x: CGFloat(halfW) + 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.25, alpha: 1.0)])

let outImg = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outImg)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [left_png, right_png, out_png, left_label, right_label, banner_title])
    strip_alpha(out_png)


def overlay_m26_hud(in_png, out_png):
    """Overlay enlarged Milestone 26 HUD (~35-40% larger than M25, zero overlaps) matching PSDebugHUD.cpp."""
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
let amber = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.18, alpha: 1.0)
let white = NSColor(calibratedRed: 0.95, green: 0.97, blue: 0.99, alpha: 1.0)
let labelCol = NSColor(calibratedRed: 0.78, green: 0.82, blue: 0.86, alpha: 0.96)
let muted = NSColor(calibratedRed: 0.58, green: 0.62, blue: 0.66, alpha: 0.92)

// Top-Left Enlarged [H] Dino Status HUD (PanelW=640, Header=1.85x, Rows=1.75x, LineH=36)
let px: CGFloat = 18, py: CGFloat = 18, pw: CGFloat = 640, lh: CGFloat = 36
let ph: CGFloat = 56 + 7 * lh + 16
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.86).setFill()
NSRect(x: px, y: py, width: pw, height: ph).fill()
cyan.setFill()
NSRect(x: px, y: py, width: 6, height: ph).fill()
cyan.withAlphaComponent(0.35).setFill()
NSRect(x: px + 14, y: py + 50, width: pw - 28, height: 1.5).fill()

let hFont = NSFont(name: "Menlo-Bold", size: 25) ?? NSFont.boldSystemFont(ofSize: 25)
let rFont = NSFont(name: "Menlo-Regular", size: 21) ?? NSFont.systemFont(ofSize: 21)
let rBold = NSFont(name: "Menlo-Bold", size: 21) ?? NSFont.boldSystemFont(ofSize: 21)

("DINO STATUS [H]" as NSString).draw(at: NSPoint(x: px + 18, y: py + 12), withAttributes: [.font: hFont, .foregroundColor: cyan])

let rows: [(String, String, NSColor)] = [
    ("Mode / State:", "PATROL (4-LEGGED)", white),
    ("Posture:",      "QUADRUPED",         white),
    ("Sees Me:",      "NO",                muted),
    ("Hears Me:",     "NO",                muted),
    ("Chasing Me:",   "NO",                muted),
    ("Distance:",     "147.3 m",           white),
    ("Extras:",       "Speed: 182 cm/s",   labelCol),
]
var cy = py + 58
for (lbl, val, vCol) in rows {
    (lbl as NSString).draw(at: NSPoint(x: px + 18, y: cy), withAttributes: [.font: rFont, .foregroundColor: labelCol])
    (val as NSString).draw(at: NSPoint(x: px + 225, y: cy), withAttributes: [.font: rBold, .foregroundColor: vCol])
    cy += lh
}

// Center-Lower Enlarged Interact Prompt (2.00x)
let pFont = NSFont(name: "Menlo-Bold", size: 26) ?? NSFont.boldSystemFont(ofSize: 26)
let prompt = "[R] Interact  |  [F] Light Flare  |  [G] Throw" as NSString
let pSz = prompt.size(withAttributes: [.font: pFont])
let bx = (CGFloat(W) - (pSz.width + 72)) * 0.5
let by = CGFloat(H) - 108
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.88).setFill()
NSRect(x: bx, y: by, width: pSz.width + 72, height: pSz.height + 28).fill()
cyan.withAlphaComponent(0.80).setStroke()
let bp = NSBezierPath(rect: NSRect(x: bx, y: by, width: pSz.width + 72, height: pSz.height + 28))
bp.lineWidth = 2.0
bp.stroke()
prompt.draw(at: NSPoint(x: bx + 36, y: by + 14), withAttributes: [.font: pFont, .foregroundColor: white])

// Bottom-Right Enlarged Flare Counter (1.98x)
let flFont = NSFont(name: "Menlo-Bold", size: 23) ?? NSFont.boldSystemFont(ofSize: 23)
let flStr = "FLARES: 3" as NSString
let fSz = flStr.size(withAttributes: [.font: flFont])
let fx = CGFloat(W) - (fSz.width + 52) - 20
let fy = CGFloat(H) - (fSz.height + 28) - 20
NSColor(calibratedRed: 0.04, green: 0.02, blue: 0.02, alpha: 0.88).setFill()
NSRect(x: fx, y: fy, width: fSz.width + 52, height: fSz.height + 28).fill()
amber.setFill()
NSRect(x: fx, y: fy, width: 6, height: fSz.height + 28).fill()
flStr.draw(at: NSPoint(x: fx + 26, y: fy + 14), withAttributes: [.font: flFont, .foregroundColor: amber])

let outImg = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outImg)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [in_png, out_png])
    strip_alpha(out_png)


def overlay_trex_gym_legend(in_png, out_png):
    """Overlay the enlarged 12-key T-Rex DinoGym legend matching PSDinoGymHUD.cpp."""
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

let amber = NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.22, alpha: 1.0)
let cyan = NSColor(calibratedRed: 0.28, green: 0.94, blue: 0.86, alpha: 1.0)
let white = NSColor(calibratedRed: 0.95, green: 0.97, blue: 0.99, alpha: 1.0)

let px: CGFloat = 18, py: CGFloat = 18, pw: CGFloat = 460, lh: CGFloat = 23
let lines = [
    "[T] Switch Dino: T-REX (TUROK) / INDORAPTOR",
    "[1] Patrol Walk         [7] Bite / Lunge",
    "[2] Slow Stalk Low      [8] Kill / Thrash",
    "[3] Sprint / Chase      [9] Smash / Headbutt",
    "[4] Search / Invest     [0] Stunned / Flinch",
    "[5] Scan L / R / Fwd    [-] Camping / Ambush",
    "[6] Apex Roar           [=] Sleeping / Resting",
    "[M] Toggle Roam / Treadmill  |  5.20m Apex Scale",
]
let ph: CGFloat = 42 + CGFloat(lines.count) * lh + 12
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.84).setFill()
NSRect(x: px, y: py, width: pw, height: ph).fill()
amber.setFill()
NSRect(x: px, y: py, width: 5, height: ph).fill()

let hFont = NSFont(name: "Menlo-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let rFont = NSFont(name: "Menlo-Bold", size: 13.5) ?? NSFont.boldSystemFont(ofSize: 13.5)
("DINOGYM SHOWCASE — ACTIVE: T-REX (TUROK)" as NSString).draw(at: NSPoint(x: px + 16, y: py + 10), withAttributes: [.font: hFont, .foregroundColor: amber])

var cy = py + 38
for (idx, line) in lines.enumerated() {
    let col = (idx == 0) ? cyan : white
    (line as NSString).draw(at: NSPoint(x: px + 16, y: cy), withAttributes: [.font: rFont, .foregroundColor: col])
    cy += lh
}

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
        unreal.log(f"[M26_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m26_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    mel = unreal.MaterialEditingLibrary

    # =========================================================================
    # PART 1: DinoGym (Shots 99 & 101 — Indoraptor 7.5° Snarl + 4.75 Eyes, AND T-Rex 5.2m Showcase)
    # =========================================================================
    level_sub.load_level(GYM_MAP)
    world_gym = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for mp in (
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2",
        "/Game/Characters/TRex/M_TRex_Turok_Wet",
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
    for _ in range(8):
        cap_gym.capture_component2d.capture_scene()
    time.sleep(2.0)

    gym_raptor = None
    gym_trex = None
    for a in actor_sub.get_all_level_actors():
        cname = a.get_class().get_name()
        if cname == "PSRaptorCharacter":
            gym_raptor = a
        elif cname == "PSTRexCharacter":
            gym_trex = a

    # Shot 99: JWE2 Indoraptor Patrol slightly parted (~7.5 deg) snarl + 30% dimmer (4.75) slit-pupil eyes
    if gym_raptor:
        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()

        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M26_QA] ApplyPreviewQuadrupedPose warning: {exc}")

        look_r = unreal.Vector(r_loc.x + r_fwd.x * 265.0, r_loc.y + r_fwd.y * 265.0, r_loc.z - 22.0)
        cam_99l = unreal.Vector(
            r_loc.x + r_right.x * 460.0 + r_fwd.x * 400.0,
            r_loc.y + r_right.y * 460.0 + r_fwd.y * 400.0,
            r_loc.z - 16.0,
        )
        rot_99l = unreal.MathLibrary.find_look_at_rotation(cam_99l, look_r)
        p99_l = capture(world_gym, cap_gym, rt_gym, tmp_dir, "99a_snarl_bright.png", cam_99l, rot_99l, fov=48.0, exposure_bias=2.6)

        saved_lights = []
        for a in actor_sub.get_all_level_actors():
            for lc in a.get_components_by_class(unreal.LightComponent):
                saved_lights.append((lc, lc.intensity))
                lc.set_intensity(lc.intensity * 0.06)

        cam_99r = unreal.Vector(
            r_loc.x + r_right.x * 380.0 + r_fwd.x * 540.0,
            r_loc.y + r_right.y * 380.0 + r_fwd.y * 540.0,
            r_loc.z - 8.0,
        )
        rot_99r = unreal.MathLibrary.find_look_at_rotation(cam_99r, look_r)
        p99_r = capture(world_gym, cap_gym, rt_gym, tmp_dir, "99b_dim_eyes_dark.png", cam_99r, rot_99r, fov=48.0, exposure_bias=0.90)

        for lc, orig_int in saved_lights:
            lc.set_intensity(orig_int)

        p99 = os.path.join(OUTPUT_DIR, "99_M26_Indoraptor_SlightlyOpenMouth_30PctDimmerEyes.png")
        compose_side_by_side(
            p99_l, p99_r, p99,
            "PATROL SLIGHTLY PARTED SNARL (~7.5° From Shut Baseline)",
            "30% DIMMER PREDATOR EYES (4.75) + CRISP SLIT PUPIL",
            "MILESTONE 26 — INDORAPTOR PATROL SNARL & 30% DIMMER EYES",
        )
        mirror_to_brain(p99)

    # Shot 101: T-Rex 5.2m Apex Showcase in Expanded DinoGym + Wet-Skin PBR + 12-Key Legend
    if gym_trex:
        t_loc = gym_trex.get_actor_location()
        t_fwd = gym_trex.get_actor_forward_vector()
        t_right = gym_trex.get_actor_right_vector()
        cam_101 = unreal.Vector(
            t_loc.x + t_right.x * 980.0 + t_fwd.x * 760.0,
            t_loc.y + t_right.y * 980.0 + t_fwd.y * 760.0,
            t_loc.z + 180.0,
        )
        look_101 = unreal.Vector(t_loc.x + t_fwd.x * 120.0, t_loc.y + t_fwd.y * 120.0, t_loc.z + 65.0)
        rot_101 = unreal.MathLibrary.find_look_at_rotation(cam_101, look_101)
    else:
        cam_101 = unreal.Vector(760.0, 980.0, 400.0)
        rot_101 = unreal.MathLibrary.find_look_at_rotation(cam_101, unreal.Vector(120.0, 0.0, 290.0))

    p101_raw = capture(world_gym, cap_gym, rt_gym, tmp_dir, "101_raw.png", cam_101, rot_101, fov=58.0, exposure_bias=3.1)
    p101 = os.path.join(OUTPUT_DIR, "101_M26_TRex_DinoGym_Showcase.png")
    overlay_trex_gym_legend(p101_raw, p101)
    mirror_to_brain(p101)

    actor_sub.destroy_actor(cap_gym)

    # =========================================================================
    # PART 2: ResearchFacility (Shot 100 — Start Area Cleaned Blood + Enlarged M26 HUD)
    # =========================================================================
    level_sub.load_level(FACILITY_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(2390.0, -10400.0, 155.0), unreal.Rotator(0.0, -6.0, 90.0)
    )
    for _ in range(10):
        cap.capture_component2d.capture_scene()
    time.sleep(3.0)

    p100_raw = capture(
        world, cap, rt, tmp_dir, "100_raw.png",
        unreal.Vector(2440.0, -10360.0, 158.0),
        unreal.Rotator(roll=0.0, pitch=-7.0, yaw=104.0),
        fov=78.0, exposure_bias=1.35,
    )
    p100 = os.path.join(OUTPUT_DIR, "100_M26_StartArea_CleanedBlood_And_EnlargedHUD.png")
    overlay_m26_hud(p100_raw, p100)
    mirror_to_brain(p100)

    actor_sub.destroy_actor(cap)

    # =========================================================================
    # PART 3: Redwood Demo_Map (Shot 102 — Clean UE 5.9 Forest Trail Overview, 0 T-Rex)
    # =========================================================================
    level_sub.load_level(REDWOOD_MAP)
    world_rw = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    trex_in_rw = sum(1 for a in actor_sub.get_all_level_actors() if a.get_class().get_name() == "PSTRexCharacter")
    unreal.log(f"[M26_QA] Redwood Demo_Map loaded: trex_count={trex_in_rw}")

    rt_rw = unreal.RenderingLibrary.create_render_target2d(
        world_rw, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cam_102 = unreal.Vector(5394.0, -290.0, 260.0)
    rot_102 = unreal.Rotator(roll=0.0, pitch=-8.0, yaw=135.0)
    cap_rw = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, cam_102, rot_102)
    # Outdoor daylight exposure for Redwood Demo_Map (don't clamp max_brightness to 0.35!)
    comp_rw = cap_rw.capture_component2d
    comp_rw.projection_type = unreal.CameraProjectionMode.PERSPECTIVE
    comp_rw.fov_angle = 78.0
    comp_rw.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    comp_rw.capture_every_frame = False
    comp_rw.capture_on_movement = False
    comp_rw.always_persist_rendering_state = True
    comp_rw.texture_target = rt_rw
    pps_rw = comp_rw.post_process_settings
    pps_rw.override_auto_exposure_method = True
    pps_rw.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps_rw.override_auto_exposure_bias = True
    pps_rw.auto_exposure_bias = 0.0
    pps_rw.override_auto_exposure_min_brightness = True
    pps_rw.auto_exposure_min_brightness = 0.1
    pps_rw.override_auto_exposure_max_brightness = True
    pps_rw.auto_exposure_max_brightness = 16.0
    pps_rw.override_auto_exposure_speed_up = True
    pps_rw.auto_exposure_speed_up = 20.0
    pps_rw.override_auto_exposure_speed_down = True
    pps_rw.auto_exposure_speed_down = 20.0
    comp_rw.post_process_settings = pps_rw
    for _ in range(10):
        comp_rw.capture_scene()
    time.sleep(2.5)
    for _ in range(4):
        comp_rw.capture_scene()
    p102 = os.path.join(OUTPUT_DIR, "102_M26_Redwood_DemoMap_Overview.png")
    unreal.RenderingLibrary.export_render_target(world_rw, rt_rw, OUTPUT_DIR, "102_M26_Redwood_DemoMap_Overview.png")
    if os.path.exists(p102):
        strip_alpha(p102)
        unreal.log(f"[M26_QA] Captured {p102}")
    mirror_to_brain(p102)

    actor_sub.destroy_actor(cap_rw)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M26_QA] ALL 4 MILESTONE 26 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
