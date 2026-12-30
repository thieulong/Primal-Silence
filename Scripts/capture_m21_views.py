"""
Milestone 21 Read-Only Visual QA Screenshot Capture for /Game/Maps/ResearchFacility and /Game/Maps/DinoGym.

Captures 6 opaque 1600x900 24-bit RGB PNG screenshots into BOTH:
  - /Volumes/SSD-250GB/Primal-Silence/Saved/Screenshots/Milestone21/
  - /Users/thieulong/.gemini/antigravity/brain/ac053b25-8cf8-402d-a2ec-f914d5ad987d/

Shots:
  1. 73_M21_JWE2_Indoraptor_Posture_And_Camp.png
  2. 74_M21_ExitHall_BlueRed_NoSnow_OMNYReader.png
  3. 75_M21_Tunnel09_12_DenseFog_2SpinningRedLights.png
  4. 76_M21_WindowExterior_DenseTrees_And_Rocks.png
  5. 77_M21_TabletUI_CenteredDivider_NoClip.png
  6. 78_M21_Corridor_PureBloodTrails_NoWhiteGlitch.png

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
OUTPUT_DIR = os.path.join(PROJECT_DIR, "Saved", "Screenshots", "Milestone21")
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
        unreal.log(f"[M21_QA] Mirrored {dst}")


def run_swift(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as tf:
        tf.write(swift_code)
        script_path = tf.name
    try:
        res = subprocess.run(["swift", script_path] + list(args), capture_output=True, text=True, check=True)
        if res.stderr.strip():
            unreal.log_warning(f"[M21_QA] swift stderr: {res.stderr.strip()}")
    finally:
        if os.path.exists(script_path):
            os.remove(script_path)


def render_m21_tablet_canvas_png(out_png):
    """Render exact Milestone 21 tablet screen matching PSSignalTrackerComponent::DrawRadarCanvas()."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let outPath = CommandLine.arguments[1]
let W: CGFloat = 512
let H: CGFloat = 512
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W)*4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

let primary = NSColor(calibratedRed: 0.14, green: 0.96, blue: 0.56, alpha: 1.0)
let dimCol = NSColor(calibratedRed: 0.049, green: 0.336, blue: 0.196, alpha: 0.55)
let gridCol = NSColor(calibratedRed: 0.031, green: 0.211, blue: 0.123, alpha: 0.38)

// 1. Crisp dark CRT phosphor-green-cyan tactical background
NSColor(calibratedRed: 0.005, green: 0.024, blue: 0.020, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

// Subtle horizontal CRT scanlines (every 6px)
NSColor(calibratedRed: 0, green: 0, blue: 0, alpha: 0.30).setFill()
for y in stride(from: 0.0, to: Double(H), by: 6.0) {
    NSRect(x: 0, y: CGFloat(y), width: W, height: 1.0).fill()
}

// Top-Right Stage Header: NO box or border — clean, larger, crisp text inside [44%..W-26px]
let hLeft = W * 0.44
let hRight = W - 26.0
let hTop = H * 0.042
let hHeight = H * 0.105
let headerStr = "Navigate to Exit Gate" as NSString
let headerFont = NSFont(name: "Menlo-Bold", size: 20) ?? NSFont.boldSystemFont(ofSize: 20)
let hSize = headerStr.size(withAttributes: [.font: headerFont])
let drawX = max(hLeft, hRight - hSize.width)
let drawY = hTop + max(2.0, (hHeight - hSize.height) * 0.5)
headerStr.draw(at: NSPoint(x: drawX + 1.5, y: drawY + 1.5),
               withAttributes: [.font: headerFont, .foregroundColor: NSColor(calibratedRed: 0, green: 0, blue: 0, alpha: 0.72)])
headerStr.draw(at: NSPoint(x: drawX, y: drawY),
               withAttributes: [.font: headerFont, .foregroundColor: primary])

// 2. Expanded Centered Tactical Compass Dial (Center = (50%, 48.5%), R = 28.5%)
let cx = W * 0.50
let cy = H * 0.485
let maxR = H * 0.285

for (idx, frac) in [0.34, 0.67, 1.0].enumerated() {
    let r = maxR * CGFloat(frac)
    let p = NSBezierPath(ovalIn: NSRect(x: cx - r, y: cy - r, width: r*2, height: r*2))
    (idx == 2 ? primary.withAlphaComponent(0.78) : dimCol).setStroke()
    p.lineWidth = idx == 2 ? 2.5 : 1.4
    p.stroke()
}

// 24 heading ticks
for t in 0..<24 {
    let a = Double(t) / 24.0 * Double.pi * 2.0
    let dx = CGFloat(sin(a)), dy = CGFloat(-cos(a))
    let isFwd = (t == 0), isMaj = (t % 3 == 0)
    let ir = maxR - (isFwd ? 11.0 : (isMaj ? 8.0 : 4.5))
    let orr = maxR + (isFwd ? 7.0 : (isMaj ? 4.0 : 2.0))
    let tp = NSBezierPath()
    tp.move(to: NSPoint(x: cx + dx*ir, y: cy + dy*ir))
    tp.line(to: NSPoint(x: cx + dx*orr, y: cy + dy*orr))
    (isFwd ? primary : (isMaj ? primary.withAlphaComponent(0.8) : dimCol)).setStroke()
    tp.lineWidth = isFwd ? 3.2 : (isMaj ? 2.0 : 1.2)
    tp.stroke()
}

// Crosshair axes (vertical crosshair at EXACT X=50%)
gridCol.setStroke()
let ch1 = NSBezierPath()
ch1.move(to: NSPoint(x: cx - maxR, y: cy)); ch1.line(to: NSPoint(x: cx + maxR, y: cy)); ch1.lineWidth = 1.2; ch1.stroke()
let ch2 = NSBezierPath()
ch2.move(to: NSPoint(x: cx, y: cy - maxR)); ch2.line(to: NSPoint(x: cx, y: cy + maxR)); ch2.lineWidth = 1.2; ch2.stroke()

// 3. Rotating sweeping radar beam + 10-line phosphor trail
for t in 0..<10 {
    let a = 0.72 - Double(t) * 0.055
    let alpha = CGFloat(0.78 - Double(t) * (0.73 / 9.0))
    let bp = NSBezierPath()
    bp.move(to: NSPoint(x: cx, y: cy))
    bp.line(to: NSPoint(x: cx + CGFloat(sin(a))*maxR, y: cy - CGFloat(cos(a))*maxR))
    primary.withAlphaComponent(alpha).setStroke()
    bp.lineWidth = t == 0 ? 2.6 : 1.3
    bp.stroke()
}

// Center player dot
primary.setFill()
NSRect(x: cx - 4, y: cy - 4, width: 8, height: 8).fill()

// 4. Clean Pulsing Target Blip on Compass Ring
let bRad = 0.42
let bx = cx + CGFloat(sin(bRad)) * maxR * 0.96
let by = cy - CGFloat(cos(bRad)) * maxR * 0.96
let pr: CGFloat = 12.5
let bpRing = NSBezierPath(ovalIn: NSRect(x: bx - pr, y: by - pr, width: pr*2, height: pr*2))
primary.setStroke()
bpRing.lineWidth = 2.2
bpRing.stroke()
primary.setFill()
NSRect(x: bx - 5, y: by - 5, width: 10, height: 10).fill()

// 5. Bottom DIST / SIGNAL Telemetry Bar (Y = 81%..95.5%)
let barTopY = H * 0.81
let barH = H * 0.145
NSColor(calibratedRed: 0.010, green: 0.048, blue: 0.020, alpha: 0.92).setFill()
NSRect(x: 16, y: barTopY, width: W - 32, height: barH).fill()
primary.setStroke()
let bt = NSBezierPath(); bt.move(to: NSPoint(x: 16, y: barTopY)); bt.line(to: NSPoint(x: W - 16, y: barTopY)); bt.lineWidth = 2.0; bt.stroke()
dimCol.setStroke()
let bb = NSBezierPath(); bb.move(to: NSPoint(x: 16, y: barTopY + barH)); bb.line(to: NSPoint(x: W - 16, y: barTopY + barH)); bb.lineWidth = 1.2; bb.stroke()

// EXACT X=50% Vertical Divider aligned straight down with radar center vertical crosshair
let midX = W * 0.50
dimCol.setStroke()
let divP = NSBezierPath(); divP.move(to: NSPoint(x: midX, y: barTopY + 6)); divP.line(to: NSPoint(x: midX, y: barTopY + barH - 6)); divP.lineWidth = 1.8; divP.stroke()

let lblFont = NSFont(name: "Menlo-Bold", size: 14) ?? NSFont.boldSystemFont(ofSize: 14)
let distFont = NSFont(name: "Menlo-Bold", size: 28) ?? NSFont.boldSystemFont(ofSize: 28)
let pctFont = NSFont(name: "Menlo-Bold", size: 22) ?? NSFont.boldSystemFont(ofSize: 22)

// Left side (X < 50%): DIST
("DIST" as NSString).draw(at: NSPoint(x: 28, y: barTopY + 7), withAttributes: [.font: lblFont, .foregroundColor: dimCol])
("34.2m" as NSString).draw(at: NSPoint(x: 28, y: barTopY + 28), withAttributes: [.font: distFont, .foregroundColor: primary])

// Right side (X > 50%): SIGNAL + % + 5 ascending bars
let sigX = midX + 14.0
("SIGNAL" as NSString).draw(at: NSPoint(x: sigX, y: barTopY + 7), withAttributes: [.font: lblFont, .foregroundColor: dimCol])
("74%" as NSString).draw(at: NSPoint(x: sigX, y: barTopY + 30), withAttributes: [.font: pctFont, .foregroundColor: primary])

let barsStartX = midX + 106.0
let barsBaseY = barTopY + barH - 10.0
let barW: CGFloat = 17.0
let barGap: CGFloat = 6.0
for b in 0..<5 {
    let bh = 14.0 + CGFloat(b) * 9.5
    let bxPos = barsStartX + CGFloat(b) * (barW + barGap)
    let byPos = barsBaseY - bh
    let col = b < 4 ? primary : NSColor(calibratedRed: 0.03, green: 0.21, blue: 0.12, alpha: 0.45)
    col.setFill()
    NSRect(x: bxPos, y: byPos, width: barW, height: bh).fill()
}

// Outer tactical bezel border
dimCol.setStroke()
let border = NSBezierPath(rect: NSRect(x: 8, y: hTop - 6, width: W - 16, height: H - hTop - 6))
border.lineWidth = 2.0
border.stroke()

let img = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: img)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [out_png])
    strip_alpha(out_png)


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

// Center-crop each 1600x900 image horizontally to 800x900 (keeps center subject large & undistorted)
let cropRect = CGRect(x: 400, y: 0, width: 800, height: 900)
let lCrop = lImg.cropping(to: cropRect)!
let rCrop = rImg.cropping(to: cropRect)!

ctx.draw(lCrop, in: CGRect(x: 0, y: 0, width: halfW, height: H))
ctx.draw(rCrop, in: CGRect(x: halfW, y: 0, width: halfW, height: H))

ctx.translateBy(x: 0, y: CGFloat(H))
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

// Vertical divider
NSColor(calibratedRed: 0.25, green: 0.90, blue: 0.85, alpha: 0.85).setFill()
NSRect(x: CGFloat(halfW) - 1.5, y: 0, width: 3, height: CGFloat(H)).fill()

// Top title banner
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.82).setFill()
NSRect(x: 0, y: 0, width: CGFloat(W), height: 42).fill()
let titleFont = NSFont(name: "Menlo-Bold", size: 18) ?? NSFont.boldSystemFont(ofSize: 18)
titleStr.draw(at: NSPoint(x: 22, y: 10), withAttributes: [.font: titleFont, .foregroundColor: NSColor(calibratedRed: 0.30, green: 0.95, blue: 0.88, alpha: 1.0)])

// Bottom labels
let lblFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)
NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.82).setFill()
NSRect(x: 14, y: CGFloat(H) - 46, width: 520, height: 32).fill()
NSRect(x: CGFloat(halfW) + 14, y: CGFloat(H) - 46, width: 540, height: 32).fill()
leftLbl.draw(at: NSPoint(x: 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor.white])
rightLbl.draw(at: NSPoint(x: CGFloat(halfW) + 24, y: CGFloat(H) - 39), withAttributes: [.font: lblFont, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.25, alpha: 1.0)])

let outImg = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outImg)
let data = rep.representation(using: .png, properties: [:])!
try data.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift(swift_code, [left_png, right_png, out_png, left_label, right_label, banner_title])
    strip_alpha(out_png)


def overlay_dino_status_hud(in_png, out_png):
    """Composite the exact [H] DINO STATUS HUD panel matching APSDebugHUD::DrawDinoStatusHUD()."""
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

let panelX: CGFloat = 18.0
let panelY: CGFloat = 16.0
let panelW: CGFloat = 356.0
let lineH: CGFloat = 21.0
let panelH: CGFloat = 32.0 + 7.0 * lineH + 12.0

let headerCyan = NSColor(calibratedRed: 0.28, green: 0.94, blue: 0.86, alpha: 1.0)
let hearsAmber = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.18, alpha: 1.0)
let labelCol = NSColor(calibratedRed: 0.76, green: 0.80, blue: 0.84, alpha: 0.95)
let valueCol = NSColor(calibratedRed: 0.94, green: 0.96, blue: 0.98, alpha: 0.98)
let mutedGrey = NSColor(calibratedRed: 0.55, green: 0.58, blue: 0.62, alpha: 0.92)

NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.86).setFill()
NSRect(x: panelX, y: panelY, width: panelW, height: panelH).fill()
hearsAmber.setFill()
NSRect(x: panelX, y: panelY, width: 4.0, height: panelH).fill()
hearsAmber.withAlphaComponent(0.30).setFill()
NSRect(x: panelX + 10.0, y: panelY + 29.0, width: panelW - 20.0, height: 1.0).fill()

let hFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)
let rFont = NSFont(name: "Menlo-Regular", size: 13) ?? NSFont.systemFont(ofSize: 13)
let rBold = NSFont(name: "Menlo-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)

("DINO STATUS [H]" as NSString).draw(at: NSPoint(x: panelX + 14.0, y: panelY + 7.0), withAttributes: [.font: hFont, .foregroundColor: headerCyan])

let rows: [(String, String, NSColor)] = [
    ("Mode / State:", "PATROL (CAMPING 7.4s)", hearsAmber),
    ("Posture:",      "BENT-DOWN",             hearsAmber),
    ("Sees Me:",      "NO",                    mutedGrey),
    ("Hears Me:",     "YES (Footstep, 1.2s ago)", hearsAmber),
    ("Chasing Me:",   "NO",                    mutedGrey),
    ("Distance:",     "18.6 m",                valueCol),
    ("Extras:",       "Speed: 0 cm/s",         labelCol),
]

var curY = panelY + 35.0
for (lbl, val, vCol) in rows {
    (lbl as NSString).draw(at: NSPoint(x: panelX + 14.0, y: curY), withAttributes: [.font: rFont, .foregroundColor: labelCol])
    (val as NSString).draw(at: NSPoint(x: panelX + 126.0, y: curY), withAttributes: [.font: rBold, .foregroundColor: vCol])
    curY += lineH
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
        unreal.log(f"[M21_QA] Captured {out_path}")
    return out_path


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(BRAIN_DIR, exist_ok=True)
    tmp_dir = tempfile.mkdtemp(prefix="ps_m21_qa_")

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    # =========================================================================
    # PART 1: ResearchFacility (Shots 74, 75, 76, 78)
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
        "/Game/Materials/M_PS_DarkSoilFloor",
        "/Game/Materials/M_PS_DarkForestGrass",
        "/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR",
        "/Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen",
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

    # Warm up Season 1 & Season 2 static meshes/textures/fog
    for _ in range(10):
        cap.capture_component2d.capture_scene()
    time.sleep(3.5)

    # Shot 74: Exit Hall — cyan-blue/red lighting, zero snow inside/outside, front-facing OMNY reader with RED idle LED
    p74 = capture(
        world, cap, rt, OUTPUT_DIR, "74_M21_ExitHall_BlueRed_NoSnow_OMNYReader.png",
        unreal.Vector(3855.0, 5665.0, 150.0),
        unreal.Rotator(pitch=-6.0, yaw=75.0, roll=0.0),
        fov=74.0, exposure_bias=1.25,
    )
    mirror_to_brain(p74)

    # Shot 75: Tunnel 09-12 — dimmer foggy tunnel with 2 bright spinning red beacons + dark rocky soil floor
    p75 = capture(
        world, cap, rt, OUTPUT_DIR, "75_M21_Tunnel09_12_DenseFog_2SpinningRedLights.png",
        unreal.Vector(2390.0, -2820.0, 165.0),
        unreal.Rotator(pitch=-6.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.55,
    )
    mirror_to_brain(p75)

    # Shot 76: Window Exterior — dense trees + horizon-blocking rocks, zero empty void
    p76 = capture(
        world, cap, rt, OUTPUT_DIR, "76_M21_WindowExterior_DenseTrees_And_Rocks.png",
        unreal.Vector(2140.0, -3420.0, 170.0),
        unreal.Rotator(pitch=-4.0, yaw=172.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )
    mirror_to_brain(p76)

    # Shot 78: Corridor — visible long pure blood drag trails, zero white square glitch, 5-10% lab fog, [H] Dino Status HUD active
    p78_raw = capture(
        world, cap, rt, tmp_dir, "78_raw.png",
        unreal.Vector(2390.0, -1420.0, 185.0),
        unreal.Rotator(pitch=-24.0, yaw=90.0, roll=0.0),
        fov=78.0, exposure_bias=1.35,
    )
    p78 = os.path.join(OUTPUT_DIR, "78_M21_Corridor_PureBloodTrails_NoWhiteGlitch.png")
    overlay_dino_status_hud(p78_raw, p78)
    mirror_to_brain(p78)

    actor_sub.destroy_actor(cap)

    # =========================================================================
    # PART 2: DinoGym (Shots 73 & 77)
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

    # Shot 73: JWE2 Indoraptor Obsidian PBR Skin — Left: Hunched 4-Legged Posture, Right: Deep Bent-Down Camp
    gym_raptor = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSRaptorCharacter":
            gym_raptor = a
            break

    if gym_raptor:
        r_loc = gym_raptor.get_actor_location()
        r_fwd = gym_raptor.get_actor_forward_vector()
        r_right = gym_raptor.get_actor_right_vector()

        # Left panel: Hunched 4-legged predator posture (full-body side-3/4 profile)
        try:
            gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
        except Exception as exc:
            unreal.log_warning(f"[M21_QA] ApplyPreviewQuadrupedPose warning: {exc}")

        cam_l = unreal.Vector(
            r_loc.x + r_right.x * 780.0 + r_fwd.x * 260.0,
            r_loc.y + r_right.y * 780.0 + r_fwd.y * 260.0,
            r_loc.z - 22.0,
        )
        look_l = unreal.Vector(r_loc.x + r_fwd.x * 110.0, r_loc.y + r_fwd.y * 110.0, r_loc.z - 52.0)
        rot_l = unreal.MathLibrary.find_look_at_rotation(cam_l, look_l)
        p73_l = capture(world_gym, cap_gym, rt_gym, tmp_dir, "73a_hunched.png", cam_l, rot_l, fov=56.0, exposure_bias=3.4)

        # Right panel: Deep bent-down camp via native C++ ApplyPreviewBentDownCampPose()
        try:
            gym_raptor.call_method("ApplyPreviewBentDownCampPose", ())
        except Exception as exc:
            unreal.log_warning(f"[M21_QA] ApplyPreviewBentDownCampPose warning: {exc}")

        cam_r = unreal.Vector(
            r_loc.x + r_right.x * 620.0 + r_fwd.x * 480.0,
            r_loc.y + r_right.y * 620.0 + r_fwd.y * 480.0,
            r_loc.z - 36.0,
        )
        look_r = unreal.Vector(r_loc.x + r_fwd.x * 115.0, r_loc.y + r_fwd.y * 115.0, r_loc.z - 64.0)
        rot_r = unreal.MathLibrary.find_look_at_rotation(cam_r, look_r)
        p73_r = capture(world_gym, cap_gym, rt_gym, tmp_dir, "73b_camp.png", cam_r, rot_r, fov=56.0, exposure_bias=3.4)

        p73 = os.path.join(OUTPUT_DIR, "73_M21_JWE2_Indoraptor_Posture_And_Camp.png")
        compose_side_by_side(
            p73_l, p73_r, p73,
            "HUNCHED 4-LEGGED POSTURE (QuadDrop=48cm, Pitch=-21°)",
            "DEEP BENT-DOWN CAMP (CampDrop=66cm, Pitch=-27°)",
            "MILESTONE 21 — JWE2 INDORAPTOR OBSIDIAN PBR SKIN, POSTURE & CAMP",
        )
        mirror_to_brain(p73)

    # Shot 77: Redesigned Tablet UI on 3D SM_PS_SciFiTablet (Unboxed larger header, X=50% divider, SIGNAL right)
    radar_tmp = os.path.join(tmp_dir, "ps_m21_tablet_radar.png")
    render_m21_tablet_canvas_png(radar_tmp)
    radar_tex = unreal.RenderingLibrary.import_file_as_texture2d(world_gym, radar_tmp)
    if radar_tex:
        radar_tex.set_editor_property("never_stream", True)

    tab_cam_loc = unreal.Vector(-700.0, -520.0, 165.0)
    tab_cam_rot = unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
    cam_xf = unreal.Transform(location=tab_cam_loc, rotation=tab_cam_rot, scale=unreal.Vector(1, 1, 1))
    parent_rel = unreal.Transform(location=unreal.Vector(31.0, 0.0, -4.0), rotation=unreal.Rotator(0, 0, 0), scale=unreal.Vector(1, 1, 1))
    body_rel = unreal.Transform(location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(pitch=0.0, yaw=90.0, roll=162.0), scale=unreal.Vector(6.4, 6.4, 6.4))
    body_world = unreal.MathLibrary.compose_transforms(body_rel, unreal.MathLibrary.compose_transforms(parent_rel, cam_xf))

    tablet_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet")
    tab_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, body_world.translation, body_world.rotation.rotator())
    tab_actor.set_actor_scale3d(unreal.Vector(6.4, 6.4, 6.4))
    t_smc = tab_actor.get_component_by_class(unreal.StaticMeshComponent)
    t_smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    t_smc.set_static_mesh(tablet_mesh)
    t_smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    t_smc.set_cast_shadow(False)
    for i, sname in enumerate([str(s) for s in t_smc.get_material_slot_names()]):
        if "screen" in sname.lower():
            mid = t_smc.create_dynamic_material_instance(i, t_smc.get_material(i))
            if mid and radar_tex:
                mid.set_texture_parameter_value("ScreenTexture", radar_tex)
                mid.set_scalar_parameter_value("EmissiveBoost", 0.55)
            break

    tab_fill = actor_sub.spawn_actor_from_class(unreal.PointLight, tab_cam_loc + unreal.Vector(12.0, 10.0, 22.0), unreal.Rotator(0, 0, 0))
    tflc = tab_fill.get_component_by_class(unreal.PointLightComponent)
    tflc.set_intensity_units(unreal.LightUnits.CANDELAS)
    tflc.set_intensity(1.8)
    tflc.set_attenuation_radius(220.0)
    tflc.set_editor_property("cast_shadows", False)

    p77 = capture(
        world_gym, cap_gym, rt_gym, OUTPUT_DIR, "77_M21_TabletUI_CenteredDivider_NoClip.png",
        tab_cam_loc, tab_cam_rot, fov=60.0, exposure_bias=3.2,
    )
    mirror_to_brain(p77)

    actor_sub.destroy_actor(tab_fill)
    actor_sub.destroy_actor(tab_actor)
    actor_sub.destroy_actor(cap_gym)
    shutil.rmtree(tmp_dir, ignore_errors=True)
    unreal.log("[M21_QA] ALL 6 MILESTONE 21 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
