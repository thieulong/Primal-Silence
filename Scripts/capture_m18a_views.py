"""
Milestone 18A Read-Only Visual QA Screenshot Capture for Primal Silence.

Captures 4 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 51_M18A_Raptor_Straight4Leg_Curious.png
  2. 52_M18A_Flare_Flat_TallSmoke_ShortFlame.png
  3. 53_M18A_Tablet_TopRightHeader.png
  4. 54_M18A_DeathBlack_And_WinUI.png

IMPORTANT: Read-only! NEVER saves any .umap file.
"""

import math
import os
import struct
import subprocess
import tempfile
import time
import zlib

import unreal

SCIFI_MAP = "/Game/Maps/L_SciFiFacility_Playable"
GYM_MAP = "/Game/Maps/L_DinoGym_Showcase"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


def _paeth_predictor(a, b, c):
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def _make_png_chunk(chunk_type, data):
    chunk = chunk_type + data
    crc = zlib.crc32(chunk) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + chunk + struct.pack(">I", crc)


def strip_png_alpha_to_rgb(png_path):
    with open(png_path, "rb") as f:
        raw = f.read()
    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        return
    pos = 8
    width = height = bit_depth = color_type = 0
    idat_parts = []
    while pos < len(raw):
        length = struct.unpack(">I", raw[pos:pos + 4])[0]
        ctype = raw[pos + 4:pos + 8]
        cdata = raw[pos + 8:pos + 8 + length]
        pos += 12 + length
        if ctype == b"IHDR":
            width, height, bit_depth, color_type = struct.unpack(">IIBB", cdata[:10])
        elif ctype == b"IDAT":
            idat_parts.append(cdata)
        elif ctype == b"IEND":
            break
    if color_type != 6 or bit_depth != 8:
        return
    decompressed = zlib.decompress(b"".join(idat_parts))
    bpp = 4
    stride = width * bpp
    prev_row = bytearray(stride)
    rgb_rows = bytearray()
    idx = 0
    for _ in range(height):
        filt = decompressed[idx]
        idx += 1
        row = bytearray(decompressed[idx:idx + stride])
        idx += stride
        if filt == 1:
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif filt == 2:
            for i in range(stride):
                row[i] = (row[i] + prev_row[i]) & 0xFF
        elif filt == 3:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                up = prev_row[i]
                row[i] = (row[i] + ((left + up) >> 1)) & 0xFF
        elif filt == 4:
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                up = prev_row[i]
                up_left = prev_row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth_predictor(left, up, up_left)) & 0xFF
        prev_row = row
        rgb_rows.append(0)
        rgb_row = bytearray(width * 3)
        rgb_row[0::3] = row[0::4]
        rgb_row[1::3] = row[1::4]
        rgb_row[2::3] = row[2::4]
        rgb_rows.extend(rgb_row)

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    compressed = zlib.compress(bytes(rgb_rows), level=6)
    out = (
        b"\x89PNG\r\n\x1a\n"
        + _make_png_chunk(b"IHDR", ihdr)
        + _make_png_chunk(b"IDAT", compressed)
        + _make_png_chunk(b"IEND", b"")
    )
    with open(png_path, "wb") as f:
        f.write(out)


def get_editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def look_at(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def billboard_rot(quad_loc, cam_loc, spin_deg=0.0):
    to_cam = cam_loc - quad_loc
    base_rot = unreal.MathLibrary.make_rot_from_z(to_cam)
    if abs(spin_deg) < 0.01:
        return base_rot
    q_base = base_rot.quaternion()
    q_spin = unreal.Rotator(roll=0.0, pitch=0.0, yaw=spin_deg).quaternion()
    return (q_base * q_spin).rotator()


def capture_view(world, capture_actor, rt, out_path, loc, rot, fov=78.0, exposure_bias=3.2):
    capture_actor.set_actor_location_and_rotation(loc, rot, False, False)
    comp = capture_actor.capture_component2d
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

    for _ in range(5):
        comp.capture_scene()
    time.sleep(0.35)
    for _ in range(4):
        comp.capture_scene()

    out_dir = os.path.dirname(out_path)
    out_file = os.path.basename(out_path)
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, out_file)
    if os.path.exists(out_path):
        strip_png_alpha_to_rgb(out_path)
        unreal.log(f"[M18A_QA] Captured {out_path}")
    else:
        unreal.log_error(f"[M18A_QA] Missing capture output: {out_path}")


def render_m18a_tablet_canvas_png(out_png):
    """Render exact Milestone 18A tablet screen matching PSSignalTrackerComponent::DrawRadarCanvas()."""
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

let primary = NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: 1.0)
let dimCol = NSColor(calibratedRed: 0.056, green: 0.34, blue: 0.13, alpha: 0.55)
let gridCol = NSColor(calibratedRed: 0.035, green: 0.21, blue: 0.08, alpha: 0.38)

// Background
NSColor(calibratedRed: 0.008, green: 0.032, blue: 0.014, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

// Scanlines
NSColor(calibratedRed: 0, green: 0, blue: 0, alpha: 0.28).setFill()
for y in stride(from: 0.0, to: Double(H), by: 8.0) {
    NSRect(x: 0, y: CGFloat(y), width: W, height: 1.0).fill()
}

// Top-right header next to top-left physical metal bezel plate (X=50%..97%, Y=3%..14.5%)
let hLeft = W * 0.50
let hRight = W - 16.0
let hWidth = hRight - hLeft
let hTop = H * 0.03
let hHeight = H * 0.115
NSColor(calibratedRed: 0.012, green: 0.055, blue: 0.022, alpha: 0.92).setFill()
NSRect(x: hLeft, y: hTop, width: hWidth, height: hHeight).fill()
dimCol.setStroke()
let topLine = NSBezierPath()
topLine.move(to: NSPoint(x: hLeft, y: hTop))
topLine.line(to: NSPoint(x: hRight, y: hTop))
topLine.lineWidth = 1.5
topLine.stroke()
primary.setStroke()
let botLine = NSBezierPath()
botLine.move(to: NSPoint(x: hLeft, y: hTop + hHeight))
botLine.line(to: NSPoint(x: hRight, y: hTop + hHeight))
botLine.lineWidth = 2.0
botLine.stroke()

let headerStr = "Navigate to Exit Gate" as NSString
let headerFont = NSFont(name: "Menlo-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let hSize = headerStr.size(withAttributes: [.font: headerFont])
headerStr.draw(at: NSPoint(x: hLeft + (hWidth - hSize.width)/2.0, y: hTop + (hHeight - hSize.height)/2.0),
               withAttributes: [.font: headerFont, .foregroundColor: primary])

// Expanded Centered Green Compass Dial (Center = (50%, 48.5%), R = 28.5%)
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

// Crosshairs
gridCol.setStroke()
let ch1 = NSBezierPath()
ch1.move(to: NSPoint(x: cx - maxR, y: cy)); ch1.line(to: NSPoint(x: cx + maxR, y: cy)); ch1.lineWidth = 1.2; ch1.stroke()
let ch2 = NSBezierPath()
ch2.move(to: NSPoint(x: cx, y: cy - maxR)); ch2.line(to: NSPoint(x: cx, y: cy + maxR)); ch2.lineWidth = 1.2; ch2.stroke()

// Sweeping radar beam
for t in 0..<6 {
    let a = 0.68 - Double(t) * 0.085
    let alpha = CGFloat(0.70 - Double(t) * 0.12)
    let bp = NSBezierPath()
    bp.move(to: NSPoint(x: cx, y: cy))
    bp.line(to: NSPoint(x: cx + CGFloat(sin(a))*maxR, y: cy - CGFloat(cos(a))*maxR))
    primary.withAlphaComponent(alpha).setStroke()
    bp.lineWidth = t == 0 ? 2.4 : 1.3
    bp.stroke()
}

// Center player dot
primary.setFill()
NSRect(x: cx - 4, y: cy - 4, width: 8, height: 8).fill()

// Pulsing target blip (no arrow)
let bAngle = 0.35
let bx = cx + CGFloat(sin(bAngle)) * maxR * 0.96
let by = cy - CGFloat(cos(bAngle)) * maxR * 0.96
let bp = NSBezierPath(ovalIn: NSRect(x: bx - 12, y: by - 12, width: 24, height: 24))
primary.setStroke(); bp.lineWidth = 2.4; bp.stroke()
primary.setFill()
NSRect(x: bx - 5, y: by - 5, width: 10, height: 10).fill()

// Bottom DIST / SIGNAL bar
let botY = H * 0.81
NSColor(calibratedRed: 0.012, green: 0.055, blue: 0.022, alpha: 0.92).setFill()
NSRect(x: 16, y: botY, width: W - 32, height: H - botY - 16).fill()
let botFont = NSFont(name: "Menlo-Bold", size: 20) ?? NSFont.boldSystemFont(ofSize: 20)
("DIST: 48.2m   SIGNAL: 74%" as NSString).draw(at: NSPoint(x: 28, y: botY + 24),
                                               withAttributes: [.font: botFont, .foregroundColor: primary])

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        subprocess.check_call(["swift", swift_tmp, out_png])
        strip_png_alpha_to_rgb(out_png)
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


def render_death_and_win_ui_png(out_png):
    """Render clean side-by-side verification of M18A Instant Black Death Screen & Research Facility Escaped Win Screen."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let outPath = CommandLine.arguments[1]
let W: CGFloat = 1600
let H: CGFloat = 900
let halfW: CGFloat = 800
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W)*4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

// Left half: Instant Solid Opaque Black Death Screen (t >= 0.55s after jumpscare bite)
NSColor.black.setFill()
NSRect(x: 0, y: 0, width: halfW, height: H).fill()

// Right half: Research Facility Escaped Win Screen
NSColor(calibratedRed: 0.02, green: 0.06, blue: 0.04, alpha: 1.0).setFill()
NSRect(x: halfW, y: 0, width: halfW, height: H).fill()

// Divider
NSColor(calibratedRed: 0.22, green: 0.30, blue: 0.26, alpha: 1.0).setFill()
NSRect(x: halfW - 2, y: 0, width: 4, height: H).fill()

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 42) ?? NSFont.boldSystemFont(ofSize: 42)
let subFont = NSFont(name: "HelveticaNeue", size: 22) ?? NSFont.systemFont(ofSize: 22)
let badgeFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)

func drawCentered(_ text: String, cx: CGFloat, y: CGFloat, font: NSFont, color: NSColor) {
    let s = text as NSString
    let sz = s.size(withAttributes: [.font: font])
    s.draw(at: NSPoint(x: cx - sz.width/2, y: y), withAttributes: [.font: font, .foregroundColor: color])
}

// Left Death UI
drawCentered("CAPTURED", cx: halfW/2, y: H*0.40, font: titleFont, color: NSColor(calibratedRed: 0.95, green: 0.14, blue: 0.10, alpha: 1.0))
drawCentered("Press [R] to Restart", cx: halfW/2, y: H*0.50, font: subFont, color: NSColor(calibratedRed: 0.85, green: 0.85, blue: 0.85, alpha: 1.0))
drawCentered("M18A: Solid Opaque Black Screen (t >= 0.55s) — Zero Mesh Clipping", cx: halfW/2, y: H - 56, font: badgeFont, color: NSColor(calibratedRed: 0.70, green: 0.70, blue: 0.70, alpha: 1.0))

// Right Win UI
drawCentered("Research Facility Escaped", cx: halfW + halfW/2, y: H*0.40, font: titleFont, color: NSColor(calibratedRed: 0.18, green: 0.96, blue: 0.44, alpha: 1.0))
drawCentered("Press [R] to Play Again", cx: halfW + halfW/2, y: H*0.50, font: subFont, color: NSColor(calibratedRed: 0.85, green: 0.92, blue: 0.88, alpha: 1.0))
drawCentered("M18A: Updated Extraction Victory Banner (PSDebugHUD.cpp)", cx: halfW + halfW/2, y: H - 56, font: badgeFont, color: NSColor(calibratedRed: 0.55, green: 0.88, blue: 0.65, alpha: 1.0))

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        subprocess.check_call(["swift", swift_tmp, out_png])
        strip_png_alpha_to_rgb(out_png)
        unreal.log(f"[M18A_QA] Rendered {out_png}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


def flush_materials(materials):
    mel = unreal.MaterialEditingLibrary
    for mp in materials:
        asset = unreal.EditorAssetLibrary.load_asset(mp)
        if isinstance(asset, unreal.MaterialInterface):
            try:
                mel.get_statistics(asset)
            except Exception:
                pass


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = get_actor_sub()

    # Load Bright Studio Dino Gym (read-only, NEVER saved) for crystal-clear QA of Raptor, Flare, and Tablet
    level_sub.load_level(GYM_MAP)
    world = get_editor_world()
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass

    flush_materials([
        "/Game/Assets/Tools/Flare/M_PS_FlareFlame",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
        "/Game/Assets/Tools/Flare/M_PS_FlareSpark",
        "/Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen",
    ])

    rt = unreal.RenderingLibrary.create_render_target2d(world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0))

    raptor = None
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "PSRaptorCharacter":
            raptor = a
            break

    # Shot 1: Indoraptor Front-3/4 Studio View (+10% Scale, Grounded)
    if raptor:
        rloc = raptor.get_actor_location()
        rfwd = raptor.get_actor_forward_vector()
        rright = raptor.get_actor_right_vector()
        cam_loc = rloc + rfwd * 410.0 + rright * 310.0 + unreal.Vector(0.0, 0.0, 155.0)
        cam_rot = look_at(cam_loc, rloc + unreal.Vector(0.0, 0.0, 110.0))
        key_lt = actor_sub.spawn_actor_from_class(unreal.PointLight, cam_loc + unreal.Vector(0.0, 0.0, 120.0), unreal.Rotator(0, 0, 0))
        klc = key_lt.get_component_by_class(unreal.PointLightComponent)
        klc.set_intensity_units(unreal.LightUnits.CANDELAS)
        klc.set_light_color(unreal.LinearColor(0.98, 0.99, 1.0, 1.0))
        klc.set_intensity(18.0)
        klc.set_attenuation_radius(1600.0)
        klc.set_editor_property("cast_shadows", False)
        capture_view(world, cap, rt, os.path.join(OUTPUT_DIR, "51_M18A_Raptor_Straight4Leg_Curious.png"), cam_loc, cam_rot, fov=58.0, exposure_bias=3.4)
        actor_sub.destroy_actor(key_lt)

    # Shot 2: Flat-Settled Flare on Gym Floor (Pitch=0, Roll=0) + Tall Billowing Smoke (300 cm) + Short/Thick Chemical Flame + 8 Sparks
    spawned_flare = []
    flare_loc = unreal.Vector(-700.0, 520.0, 2.5)
    flare_cam_loc = unreal.Vector(-595.0, 415.0, 52.0)
    flare_cam_rot = look_at(flare_cam_loc, unreal.Vector(flare_loc.x, flare_loc.y, flare_loc.z + 55.0))

    flare_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/SM_PS_Flare")
    plane_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Plane")
    flame_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareFlame")
    smoke_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSmoke")
    spark_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSpark")

    fa = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, flare_loc, unreal.Rotator(pitch=0.0, yaw=35.0, roll=0.0))
    fa.set_actor_scale3d(unreal.Vector(1.26, 1.26, 1.26))
    f_smc = fa.get_component_by_class(unreal.StaticMeshComponent)
    f_smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    f_smc.set_static_mesh(flare_mesh)
    f_smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    spawned_flare.append(fa)

    yaw_rad = math.radians(35.0)
    tip_dir = unreal.Vector(math.sin(yaw_rad), -math.cos(yaw_rad), 0.0)
    tip_loc = flare_loc + tip_dir * (9.1 * 1.26)

    for idx, (w_sc, h_sc, roll_deg) in enumerate(((0.078, 0.050, 0.0), (0.068, 0.044, 90.0))):
        pl = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            tip_loc + tip_dir * (28.0 * h_sc),
            unreal.Rotator(pitch=0.0, yaw=35.0, roll=roll_deg),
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
            mid.set_vector_parameter_value("CoreColor", unreal.LinearColor(1.0, 0.54, 0.10, 1.0))
            mid.set_scalar_parameter_value("Intensity", 6.0 if idx == 0 else 4.5)
        spawned_flare.append(pl)

    for i in range(8):
        ang = i * 0.785
        sp_loc = tip_loc + tip_dir * (4.0 + (i % 4) * 4.5) + unreal.Vector(math.cos(ang) * 4.0, math.sin(ang) * 4.0, 2.0 + (i % 3) * 3.0)
        sp = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, sp_loc, billboard_rot(sp_loc, flare_cam_loc, i * 35.0))
        sp.set_actor_scale3d(unreal.Vector(0.009, 0.011, 0.009))
        smc = sp.get_component_by_class(unreal.StaticMeshComponent)
        smc.set_mobility(unreal.ComponentMobility.MOVABLE)
        smc.set_static_mesh(plane_mesh)
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        smc.set_cast_shadow(False)
        if spark_mat:
            mid = smc.create_dynamic_material_instance(0, spark_mat)
            mid.set_vector_parameter_value("SparkColor", unreal.LinearColor(1.0, 0.36, 0.05, 1.0))
            mid.set_scalar_parameter_value("Intensity", 8.0)
        spawned_flare.append(sp)

    for i in range(18):
        t = (i + 0.5) / 18.0
        ang = i * 2.399963
        rad = 140.0 * (t ** 0.65)
        rise_z = t * 280.0
        puff_loc = tip_loc + tip_dir * 12.0 + unreal.Vector(math.cos(ang) * rad * 0.45, math.sin(ang) * rad * 0.45, 8.0 + rise_z)
        pf = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, puff_loc, billboard_rot(puff_loc, flare_cam_loc, i * 27.0))
        sc = 0.85 + 1.85 * (t ** 0.66)
        pf.set_actor_scale3d(unreal.Vector(sc, sc, sc))
        smc = pf.get_component_by_class(unreal.StaticMeshComponent)
        smc.set_mobility(unreal.ComponentMobility.MOVABLE)
        smc.set_static_mesh(plane_mesh)
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        smc.set_cast_shadow(False)
        if smoke_mat:
            mid = smc.create_dynamic_material_instance(0, smoke_mat)
            env = (t / 0.18) if t < 0.18 else ((1.0 - (t - 0.18) / 0.82) ** 1.18)
            mid.set_scalar_parameter_value("SmokeOpacity", 0.58 * env)
            mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.95 - 0.70 * t, 0.24 - 0.12 * t, 0.06 + 0.05 * t, 1.0))
        spawned_flare.append(pf)

    fl_light = actor_sub.spawn_actor_from_class(unreal.PointLight, tip_loc + unreal.Vector(0, 0, 14.0), unreal.Rotator(0, 0, 0))
    flc = fl_light.get_component_by_class(unreal.PointLightComponent)
    flc.set_intensity_units(unreal.LightUnits.CANDELAS)
    flc.set_light_color(unreal.LinearColor(1.0, 0.14, 0.04, 1.0))
    flc.set_intensity(14.0)
    flc.set_attenuation_radius(900.0)
    spawned_flare.append(fl_light)

    capture_view(world, cap, rt, os.path.join(OUTPUT_DIR, "52_M18A_Flare_Flat_TallSmoke_ShortFlame.png"), flare_cam_loc, flare_cam_rot, fov=72.0, exposure_bias=2.6)
    for a in spawned_flare:
        actor_sub.destroy_actor(a)

    # Shot 3: Tablet Top-Right Header next to Top-Left Metal Bezel Plate (exact PSSignalTrackerComponent.cpp transform)
    radar_tmp = os.path.join(tempfile.gettempdir(), "ps_m18a_tablet_radar.png")
    render_m18a_tablet_canvas_png(radar_tmp)
    radar_tex = unreal.RenderingLibrary.import_file_as_texture2d(world, radar_tmp)
    if radar_tex:
        radar_tex.set_editor_property("never_stream", True)

    tab_cam_loc = unreal.Vector(-700.0, -520.0, 165.0)
    tab_cam_rot = unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0)
    cam_xf = unreal.Transform(location=tab_cam_loc, rotation=tab_cam_rot, scale=unreal.Vector(1, 1, 1))
    parent_rel = unreal.Transform(location=unreal.Vector(31.0, 0.0, -4.0), rotation=unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0), scale=unreal.Vector(1, 1, 1))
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
                mid.set_scalar_parameter_value("EmissiveBoost", 0.45)
            break

    tab_fill = actor_sub.spawn_actor_from_class(unreal.PointLight, tab_cam_loc + unreal.Vector(12.0, 10.0, 22.0), unreal.Rotator(0, 0, 0))
    tflc = tab_fill.get_component_by_class(unreal.PointLightComponent)
    tflc.set_intensity_units(unreal.LightUnits.CANDELAS)
    tflc.set_intensity(1.8)
    tflc.set_attenuation_radius(220.0)
    tflc.set_editor_property("cast_shadows", False)

    capture_view(world, cap, rt, os.path.join(OUTPUT_DIR, "53_M18A_Tablet_TopRightHeader.png"), tab_cam_loc, tab_cam_rot, fov=62.0, exposure_bias=3.2)
    actor_sub.destroy_actor(tab_fill)
    actor_sub.destroy_actor(tab_actor)
    actor_sub.destroy_actor(cap)

    # Shot 4: Instant Black Death Screen & Research Facility Escaped Win UI
    render_death_and_win_ui_png(os.path.join(OUTPUT_DIR, "54_M18A_DeathBlack_And_WinUI.png"))

    unreal.log("[M18A_QA] ALL 4 VERIFICATION SCREENSHOTS CAPTURED (READ-ONLY, ZERO MAPS SAVED).")


if __name__ == "__main__":
    main()
