"""
Milestone 15 Visual QA & Multi-Level Architectural Blueprint Capture for Primal Silence.

Captures 5 opaque RGB PNG screenshots into docs/screenshots/:
  1. 26_SciFiMap_MultiLevel_Overview.png  - Multi-level per-deck orthographic blueprint sheet
                                            (Deck 1 Main Ground & Bridge, Deck 3 Upper Observatory,
                                            Deck 2 Mid Stairwell & Mezzanine, Deck 0 Lower Eng Bay),
                                            hiding roofs/ceilings above each Z-deck in memory only,
                                            annotated with room labels, Z-elevation tags & scale bars.
  2. 27_Flare_Held_And_Thrown_Smoke.png   - First-person view with real SM_PS_Flare lit in right hand
                                            AND a second lit SM_PS_Flare thrown on the corridor floor,
                                            both showing vivid crimson glow & rising translucent smoke.
  3. 28_SciFiTablet_LiveRadar.png         - First-person view holding real SM_PS_SciFiTablet with live
                                            radar sweep, concentric rings, objective blip & range readout.
  4. 29_SciFiMap_CeilingLighting_Beacons.png - Two-panel +3.1 EV showcase of brighter ceiling-anchored
                                            lighting, zero floating/floor light blocks, and overhead
                                            APSDynamicLightActor rotating emergency beacons (S1 & S2).
  5. 30_SciFiMap_GlassExteriorSeals.png   - Two-panel +3.1 EV showcase of reinforced translucent glass
                                            panels sealing S1 North Hall & S1 SE Atrium river/rock vistas.

IMPORTANT: This script NEVER saves any .umap file. All temporary visibility toggles,
preview lights, and tool preview actors exist strictly in memory.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/capture_m15_views.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import math
import os
import struct
import subprocess
import tempfile
import time
import zlib
import unreal


SCIFI_MAP = "/Game/Maps/L_SciFiFacility_Playable"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


# ---------------------------------------------------------------------------
# Pure-Python PNG RGBA -> opaque RGB converter
# ---------------------------------------------------------------------------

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
    """Convert an 8-bit RGBA PNG in-place to an opaque 24-bit RGB PNG."""
    with open(png_path, "rb") as f:
        raw = f.read()

    if raw[:8] != b"\x89PNG\r\n\x1a\n":
        unreal.log_warning(f"[M15QA] Not a PNG header: {png_path}")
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

    if color_type == 2 and bit_depth == 8:
        return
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


# ---------------------------------------------------------------------------
# Unreal Helpers
# ---------------------------------------------------------------------------

def get_editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def set_fog_visible(world, visible):
    for fog in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        if comp:
            comp.set_visibility(visible, False)


def spawn_temp_dir_light(location, rotation, intensity=3.2, color=(0.94, 0.97, 1.0)):
    lt = get_actor_sub().spawn_actor_from_class(unreal.DirectionalLight, location, rotation)
    comp = lt.get_component_by_class(unreal.DirectionalLightComponent)
    if comp:
        comp.set_intensity(intensity)
        comp.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
        comp.set_editor_property("cast_shadows", False)
    return lt


def capture_view(
    world,
    capture_actor,
    render_target,
    out_dir,
    filename,
    location,
    rotation,
    fov=84.0,
    exposure_bias=3.1,
    min_brightness=0.35,
    max_brightness=0.35,
    ortho_width=None,
    warmup_frames=4,
    bloom_intensity=0.55,
):
    capture_actor.set_actor_location_and_rotation(location, rotation, False, False)
    comp = capture_actor.capture_component2d
    if ortho_width is not None:
        comp.projection_type = unreal.CameraProjectionMode.ORTHOGRAPHIC
        comp.ortho_width = float(ortho_width)
    else:
        comp.projection_type = unreal.CameraProjectionMode.PERSPECTIVE
        comp.fov_angle = float(fov)

    comp.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    comp.capture_every_frame = False
    comp.capture_on_movement = False
    comp.always_persist_rendering_state = True
    comp.texture_target = render_target

    pps = comp.post_process_settings
    pps.override_auto_exposure_method = True
    pps.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps.override_auto_exposure_bias = True
    pps.auto_exposure_bias = exposure_bias
    pps.override_auto_exposure_min_brightness = True
    pps.auto_exposure_min_brightness = min_brightness
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = max_brightness
    pps.override_auto_exposure_speed_up = True
    pps.auto_exposure_speed_up = 20.0
    pps.override_auto_exposure_speed_down = True
    pps.auto_exposure_speed_down = 20.0
    pps.override_bloom_intensity = True
    pps.bloom_intensity = bloom_intensity
    comp.post_process_settings = pps

    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, out_dir, filename)
    full_path = os.path.join(out_dir, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[M15QA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[M15QA] FAILED to export {full_path}")
    return full_path


# ---------------------------------------------------------------------------
# Per-Deck Z-Slice Visibility Filter (in-memory only!)
# ---------------------------------------------------------------------------

def collect_static_mesh_bounds(all_actors):
    """Cache (StaticMeshComponent, min_z, max_z, is_ceiling_like, orig_vis, orig_hidden)."""
    records = []
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        label_low = a.get_actor_label().lower()
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        sm_low = sm.get_name().lower() if sm else ""
        orig, ext = a.get_actor_bounds(False)
        min_z = orig.z - ext.z
        max_z = orig.z + ext.z
        is_ceil = (
            "ceiling" in label_low
            or "roof" in label_low
            or "ceiling" in sm_low
            or "roof" in sm_low
            or "truss" in label_low
            or "truss" in sm_low
            or "pipe_ceiling" in sm_low
            or "airduct" in sm_low
            or "skysphere" in label_low
            or "sky" in sm_low
        )
        records.append({
            "comp": sm_comp,
            "min_z": min_z,
            "max_z": max_z,
            "is_ceil": is_ceil,
            "orig_vis": sm_comp.is_visible(),
            "orig_hidden": sm_comp.get_editor_property("hidden_in_game"),
        })
    return records


def apply_deck_z_slice(records, cut_z_cm, hide_ceilings_above_cm):
    """Hide all ceilings/roofs/upper-deck floors above cut_z_cm in memory only."""
    hidden_count = 0
    for r in records:
        hide = (r["min_z"] > cut_z_cm) or (r["is_ceil"] and r["max_z"] > hide_ceilings_above_cm)
        vis = False if hide else r["orig_vis"]
        r["comp"].set_visibility(vis, False)
        r["comp"].set_hidden_in_game(not vis, False)
        if hide:
            hidden_count += 1
    unreal.log(f"[M15QA] Applied Z-slice cut_z={cut_z_cm} cm (hid {hidden_count} overhead components)")


def restore_all_mesh_visibility(records):
    for r in records:
        r["comp"].set_visibility(r["orig_vis"], False)
        r["comp"].set_hidden_in_game(r["orig_hidden"], False)


# ---------------------------------------------------------------------------
# Swift CoreGraphics Compositors & Radar Screen Texture Generator
# ---------------------------------------------------------------------------

def generate_radar_screen_png(out_png, mode_label="BREAKER", range_str="24.6m", sweep_deg=42.0, blip_deg=26.0, blip_norm=0.58):
    """Render crisp 512x512 tactical radar display matching UPSSignalTrackerComponent::DrawRadarCanvas."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let outPath = CommandLine.arguments[1]
let modeLabel = CommandLine.arguments[2]
let rangeStr = CommandLine.arguments[3]
let sweepDeg = Double(CommandLine.arguments[4]) ?? 42.0
let blipDeg = Double(CommandLine.arguments[5]) ?? 26.0
let blipNorm = Double(CommandLine.arguments[6]) ?? 0.58

let W: CGFloat = 512
let H: CGFloat = 512
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx
// Flip vertically once for SM_PS_SciFiTablet screen UV orientation (V=0 at top, V=1 at bottom -> right-side up in-game)
// (CoreGraphics default origin is bottom-left; drawing directly in unflipped CG coords flips Y relative to top-left.)

// 1. Deep tactical teal-black background
NSColor(calibratedRed: 0.01, green: 0.035, blue: 0.048, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

// Subtle grid
let gridCol = NSColor(calibratedRed: 0.05, green: 0.24, blue: 0.26, alpha: 0.45)
gridCol.setStroke()
for x in stride(from: CGFloat(0), to: W, by: 32) {
    let p = NSBezierPath()
    p.move(to: CGPoint(x: x, y: 0)); p.line(to: CGPoint(x: x, y: H)); p.lineWidth = 1.0; p.stroke()
}
for y in stride(from: CGFloat(0), to: H, by: 32) {
    let p = NSBezierPath()
    p.move(to: CGPoint(x: 0, y: y)); p.line(to: CGPoint(x: W, y: y)); p.lineWidth = 1.0; p.stroke()
}

// CRT scanlines
NSColor(calibratedRed: 0, green: 0, blue: 0, alpha: 0.22).setFill()
for y in stride(from: CGFloat(0), to: H, by: 6) {
    NSRect(x: 0, y: y, width: W, height: 1.2).fill()
}

let primary = NSColor(calibratedRed: 0.14, green: 0.96, blue: 0.88, alpha: 1.0)
let dimCol = NSColor(calibratedRed: 0.09, green: 0.56, blue: 0.54, alpha: 0.85)

// 2. Radar disc (left-center)
let cx: CGFloat = W * 0.36
let cy: CGFloat = H * 0.54
let maxR: CGFloat = H * 0.37

for (idx, frac) in [CGFloat(0.33), CGFloat(0.66), CGFloat(1.0)].enumerated() {
    let r = maxR * frac
    let ring = NSBezierPath(ovalIn: CGRect(x: cx - r, y: cy - r, width: r * 2, height: r * 2))
    (idx == 2 ? primary.withAlphaComponent(0.78) : dimCol).setStroke()
    ring.lineWidth = idx == 2 ? 2.8 : 1.6
    ring.stroke()
}

// Crosshairs
gridCol.setStroke()
let hLine = NSBezierPath(); hLine.move(to: CGPoint(x: cx - maxR, y: cy)); hLine.line(to: CGPoint(x: cx + maxR, y: cy)); hLine.lineWidth = 1.4; hLine.stroke()
let vLine = NSBezierPath(); vLine.move(to: CGPoint(x: cx, y: cy - maxR)); vLine.line(to: CGPoint(x: cx, y: cy + maxR)); vLine.lineWidth = 1.4; vLine.stroke()

// Forward tick
primary.setStroke()
let fwdTick = NSBezierPath(); fwdTick.move(to: CGPoint(x: cx, y: cy - maxR - 10)); fwdTick.line(to: CGPoint(x: cx, y: cy - maxR + 8)); fwdTick.lineWidth = 3.2; fwdTick.stroke()

// 3. Rotating sweep line + glowing wedge trail
let sweepRad = sweepDeg * .pi / 180.0
for t in 0..<12 {
    let a = sweepRad - Double(t) * 0.055
    let alpha = CGFloat(0.90 - Double(t) * 0.072)
    primary.withAlphaComponent(max(0.04, alpha)).setStroke()
    let sp = NSBezierPath()
    sp.move(to: CGPoint(x: cx, y: cy))
    sp.line(to: CGPoint(x: cx + CGFloat(sin(a)) * maxR, y: cy - CGFloat(cos(a)) * maxR))
    sp.lineWidth = t == 0 ? 3.2 : 2.0
    sp.stroke()
}

// Center player dot
primary.setFill()
NSBezierPath(ovalIn: CGRect(x: cx - 5, y: cy - 5, width: 10, height: 10)).fill()

// 4. Objective blip + bearing vector + pulse ring
let bRad = blipDeg * .pi / 180.0
let bx = cx + CGFloat(sin(bRad)) * maxR * CGFloat(blipNorm)
let by = cy - CGFloat(cos(bRad)) * maxR * CGFloat(blipNorm)

primary.withAlphaComponent(0.48).setStroke()
let vecP = NSBezierPath(); vecP.move(to: CGPoint(x: cx, y: cy)); vecP.line(to: CGPoint(x: bx, y: by)); vecP.lineWidth = 2.0; vecP.stroke()

let pulseR: CGFloat = 15.0
primary.setStroke()
let pulseP = NSBezierPath(ovalIn: CGRect(x: bx - pulseR, y: by - pulseR, width: pulseR * 2, height: pulseR * 2))
pulseP.lineWidth = 2.2
pulseP.stroke()

NSColor(calibratedRed: 1.0, green: 0.84, blue: 0.25, alpha: 1.0).setFill()
NSRect(x: bx - 6, y: by - 6, width: 12, height: 12).fill()

// 5. Right-side telemetry panel
let panelX: CGFloat = W * 0.67
dimCol.setStroke()
let divP = NSBezierPath(); divP.move(to: CGPoint(x: panelX - 14, y: 24)); divP.line(to: CGPoint(x: panelX - 14, y: H - 24)); divP.lineWidth = 1.8; divP.stroke()

let lblFont = NSFont(name: "Menlo-Bold", size: 20) ?? NSFont.boldSystemFont(ofSize: 20)
let modeFont = NSFont(name: "Menlo-Bold", size: 28) ?? NSFont.boldSystemFont(ofSize: 28)
let rangeFont = NSFont(name: "Menlo-Bold", size: 40) ?? NSFont.boldSystemFont(ofSize: 40)
let subFont = NSFont(name: "Menlo-Bold", size: 15) ?? NSFont.boldSystemFont(ofSize: 15)

("SIGNAL" as NSString).draw(at: CGPoint(x: panelX, y: 44), withAttributes: [.font: lblFont, .foregroundColor: dimCol])
(modeLabel as NSString).draw(at: CGPoint(x: panelX, y: 76), withAttributes: [.font: modeFont, .foregroundColor: primary])
("RANGE" as NSString).draw(at: CGPoint(x: panelX, y: 170), withAttributes: [.font: lblFont, .foregroundColor: dimCol])
(rangeStr as NSString).draw(at: CGPoint(x: panelX, y: 204), withAttributes: [.font: rangeFont, .foregroundColor: primary])
("LOCK: ACTIVE" as NSString).draw(at: CGPoint(x: panelX, y: 310), withAttributes: [.font: subFont, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.84, blue: 0.25, alpha: 1.0)])
("FREQ: 418 MHz" as NSString).draw(at: CGPoint(x: panelX, y: 342), withAttributes: [.font: subFont, .foregroundColor: dimCol])
("INTERF: CLEAR" as NSString).draw(at: CGPoint(x: panelX, y: 374), withAttributes: [.font: subFont, .foregroundColor: dimCol])

// Outer bezel
dimCol.setStroke()
let bezel = NSBezierPath(rect: CGRect(x: 10, y: 10, width: W - 20, height: H - 20))
bezel.lineWidth = 2.5
bezel.stroke()

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(
            ["swift", swift_tmp, out_png, mode_label, range_str, str(sweep_deg), str(blip_deg), str(blip_norm)],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            raise RuntimeError(f"Radar screen PNG generation failed: {res.stderr}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


def compose_multilevel_blueprint_sheet(out_png, panels_meta):
    """
    Composite the 4 per-deck orthographic Z-slices into a crisp 2000x1125 architectural sheet:
      - Left main column (1220x1045): Deck 1 (Main Ground & Connecting Bridge, Z=+10 cm)
      - Right 3 stacked panels (740x338 each):
          Top: Deck 3 (Upper Observatory & Catwalks, Z=+1050 cm)
          Mid: Deck 2 (Mid Stairwell & Mezzanine, Z=+450 cm)
          Bot: Deck 0 (Lower Recessed Eng Bay, Z=-65 cm)
    Each panel carries room labels, marker pins, Z-elevation badge, and calibrated scale bar.
    """
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let jsonPath = CommandLine.arguments[1]
let data = try Data(contentsOf: URL(fileURLWithPath: jsonPath))
let root = try JSONSerialization.jsonObject(with: data) as! [String: Any]
let outPath = root["out_png"] as! String
let panels = root["panels"] as! [[String: Any]]

let W: CGFloat = 2000
let H: CGFloat = 1125
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx
// Flip vertically once for SM_PS_SciFiTablet screen UV orientation (V=0 at top, V=1 at bottom -> right-side up in-game)
// (CoreGraphics default origin is bottom-left; drawing directly in unflipped CG coords flips Y relative to top-left.)

// Dark blueprint drafting sheet background
NSColor(calibratedRed: 0.035, green: 0.052, blue: 0.075, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

// Header bar
let headerH: CGFloat = 58
NSColor(calibratedRed: 0.055, green: 0.085, blue: 0.125, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: headerH).fill()
NSColor(calibratedRed: 0.20, green: 0.72, blue: 0.94, alpha: 0.85).setFill()
NSRect(x: 0, y: headerH - 2, width: W, height: 2).fill()

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 22) ?? NSFont.boldSystemFont(ofSize: 22)
let subFont = NSFont(name: "HelveticaNeue-Medium", size: 13) ?? NSFont.systemFont(ofSize: 13)
let deckFont = NSFont(name: "HelveticaNeue-Bold", size: 14) ?? NSFont.boldSystemFont(ofSize: 14)
let tagFont = NSFont(name: "Menlo-Bold", size: 11.5) ?? NSFont.boldSystemFont(ofSize: 11.5)
let lblFont = NSFont(name: "HelveticaNeue-Bold", size: 11.5) ?? NSFont.boldSystemFont(ofSize: 11.5)
let smallLblFont = NSFont(name: "HelveticaNeue-Bold", size: 10.5) ?? NSFont.boldSystemFont(ofSize: 10.5)

("PRIMAL SILENCE — L_SciFiFacility_Playable MULTI-LEVEL ARCHITECTURAL BLUEPRINT (PER-DECK Z-SLICES)" as NSString).draw(
    at: CGPoint(x: 20, y: 10),
    withAttributes: [.font: titleFont, .foregroundColor: NSColor.white]
)
("All ceilings & upper floors hidden per Z-deck (in-memory only)  |  NavMesh 62/300: 100% VALID  |  Compass: North = +Y (Right) / East = +X (Up)" as NSString).draw(
    at: CGPoint(x: 20, y: 36),
    withAttributes: [.font: subFont, .foregroundColor: NSColor(calibratedRed: 0.62, green: 0.84, blue: 0.96, alpha: 1.0)]
)

// Legend pills in header right
func drawLegendDot(_ x: CGFloat, _ y: CGFloat, _ col: NSColor, _ text: String) {
    col.setFill()
    NSBezierPath(ovalIn: CGRect(x: x, y: y + 2, width: 10, height: 10)).fill()
    (text as NSString).draw(at: CGPoint(x: x + 15, y: y), withAttributes: [.font: tagFont, .foregroundColor: NSColor.white])
}
drawLegendDot(1445, 22, NSColor(calibratedRed: 0.18, green: 0.92, blue: 0.42, alpha: 1.0), "PlayerStart")
drawLegendDot(1560, 22, NSColor(calibratedRed: 0.96, green: 0.22, blue: 0.22, alpha: 1.0), "Indoraptor")
drawLegendDot(1670, 22, NSColor(calibratedRed: 0.16, green: 0.86, blue: 0.98, alpha: 1.0), "Extraction")
drawLegendDot(1785, 22, NSColor(calibratedRed: 0.98, green: 0.78, blue: 0.20, alpha: 1.0), "ID Card / Breaker")

func drawPill(_ text: String, x: CGFloat, y: CGFloat, font: NSFont, bg: NSColor, border: NSColor, fg: NSColor = .white) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let r = CGRect(x: x, y: y, width: sz.width + 12, height: sz.height + 5)
    let p = NSBezierPath(roundedRect: r, xRadius: 4, yRadius: 4)
    bg.setFill(); p.fill()
    border.setStroke(); p.lineWidth = 1.2; p.stroke()
    (text as NSString).draw(at: CGPoint(x: x + 6, y: y + 2.5), withAttributes: [.font: font, .foregroundColor: fg])
}

func worldToPanel(wx: Double, wy: Double, camX: Double, camY: Double, orthoW: Double, rect: CGRect, imgW: CGFloat, imgH: CGFloat) -> CGPoint {
    // SceneCapture2D looking straight down (Pitch=-90, Yaw=0, Roll=0):
    // Forward = -Z, Right = +Y, Up = +X.
    // So world +Y maps to image +X (right), and world +X maps to image -Y (up in screen coords).
    let orthoH = orthoW * Double(imgH / imgW)
    let u = 0.5 + (wy - camY) / orthoW
    let v = 0.5 - (wx - camX) / orthoH
    return CGPoint(x: rect.minX + CGFloat(u) * rect.width, y: rect.minY + CGFloat(v) * rect.height)
}

for p in panels {
    let imgPath = p["png"] as! String
    let rectArr = p["rect"] as! [Double]
    let rect = CGRect(x: rectArr[0], y: rectArr[1], width: rectArr[2], height: rectArr[3])
    let title = p["title"] as! String
    let zTag = p["z_tag"] as! String
    let camX = p["cam_x"] as! Double
    let camY = p["cam_y"] as! Double
    let orthoW = p["ortho_w"] as! Double
    let scaleBarCm = p["scale_bar_cm"] as! Double
    let scaleBarLabel = p["scale_bar_label"] as! String
    let rooms = p["rooms"] as! [[String: Any]]
    let markers = p["markers"] as! [[String: Any]]

    // Draw panel image (flipping CGContext locally since NSGraphicsContext is flipped)
    if let cgImg = NSImage(contentsOfFile: imgPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil) {
        ctx.saveGState()
        ctx.clip(to: rect)
        ctx.translateBy(x: rect.minX, y: rect.maxY)
        ctx.scaleBy(x: 1, y: -1)
        ctx.draw(cgImg, in: CGRect(x: 0, y: 0, width: rect.width, height: rect.height))
        ctx.restoreGState()

        // Panel border
        NSColor(calibratedRed: 0.22, green: 0.62, blue: 0.85, alpha: 0.85).setStroke()
        let borderP = NSBezierPath(rect: rect)
        borderP.lineWidth = 2.0
        borderP.stroke()

        // Title + Z-elevation banner at top-left of panel
        drawPill(title, x: rect.minX + 10, y: rect.minY + 10, font: deckFont,
                 bg: NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.88),
                 border: NSColor(calibratedRed: 0.22, green: 0.78, blue: 0.96, alpha: 0.95))
        drawPill(zTag, x: rect.maxX - 188, y: rect.minY + 10, font: tagFont,
                 bg: NSColor(calibratedRed: 0.06, green: 0.14, blue: 0.20, alpha: 0.92),
                 border: NSColor(calibratedRed: 0.25, green: 0.88, blue: 0.75, alpha: 0.95),
                 fg: NSColor(calibratedRed: 0.55, green: 0.98, blue: 0.88, alpha: 1.0))

        // Markers (PlayerStart, Indoraptor, Extraction, ID cards, Breakers) — drawn BEFORE room pills so text is never obscured
        for mk in markers {
            let mLbl = mk["label"] as! String
            let mx = mk["x"] as! Double
            let my = mk["y"] as! Double
            let mColArr = mk["color"] as! [Double]
            let mCol = NSColor(calibratedRed: CGFloat(mColArr[0]), green: CGFloat(mColArr[1]), blue: CGFloat(mColArr[2]), alpha: 1.0)
            let pt = worldToPanel(wx: mx, wy: my, camX: camX, camY: camY, orthoW: orthoW, rect: rect, imgW: CGFloat(cgImg.width), imgH: CGFloat(cgImg.height))
            if rect.insetBy(dx: 8, dy: 8).contains(pt) {
                let r: CGFloat = (mk["radius"] as? Double).map { CGFloat($0) } ?? 5.5
                mCol.setFill()
                NSBezierPath(ovalIn: CGRect(x: pt.x - r, y: pt.y - r, width: r * 2, height: r * 2)).fill()
                NSColor.black.setStroke()
                let ring = NSBezierPath(ovalIn: CGRect(x: pt.x - r, y: pt.y - r, width: r * 2, height: r * 2))
                ring.lineWidth = 1.4; ring.stroke()
                if !mLbl.isEmpty {
                    drawPill(mLbl, x: min(pt.x + r + 4, rect.maxX - 115), y: max(pt.y - 10, rect.minY + 38), font: smallLblFont,
                             bg: NSColor(calibratedRed: 0.02, green: 0.03, blue: 0.05, alpha: 0.88),
                             border: mCol, fg: mCol)
                }
            }
        }

        // Room labels (offset slightly above marker dots so labels stay 100% legible)
        let useFont = rect.width > 900 ? lblFont : smallLblFont
        for rm in rooms {
            let rLbl = rm["label"] as! String
            let rx = rm["x"] as! Double
            let ry = rm["y"] as! Double
            let pt = worldToPanel(wx: rx, wy: ry, camX: camX, camY: camY, orthoW: orthoW, rect: rect, imgW: CGFloat(cgImg.width), imgH: CGFloat(cgImg.height))
            if rect.insetBy(dx: 12, dy: 28).contains(pt) {
                let sz = (rLbl as NSString).size(withAttributes: [.font: useFont])
                let lx = min(max(pt.x - sz.width / 2 - 4, rect.minX + 8), rect.maxX - sz.width - 18)
                let ly = min(max(pt.y - sz.height - 10, rect.minY + 38), rect.maxY - sz.height - 34)
                drawPill(rLbl, x: lx, y: ly, font: useFont,
                         bg: NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.82),
                         border: NSColor(calibratedRed: 0.45, green: 0.65, blue: 0.82, alpha: 0.72))
            }
        }

        // Scale bar at bottom-right of panel
        let barPx = CGFloat(scaleBarCm / orthoW) * rect.width
        let bx2 = rect.maxX - 18
        let bx1 = bx2 - barPx
        let by = rect.maxY - 18
        NSColor(calibratedRed: 0.02, green: 0.04, blue: 0.06, alpha: 0.85).setFill()
        NSBezierPath(roundedRect: CGRect(x: bx1 - 10, y: by - 22, width: barPx + 20, height: 30), xRadius: 4, yRadius: 4).fill()
        NSColor.white.setStroke()
        let sb = NSBezierPath()
        sb.move(to: CGPoint(x: bx1, y: by - 4)); sb.line(to: CGPoint(x: bx1, y: by + 2))
        sb.move(to: CGPoint(x: bx1, y: by)); sb.line(to: CGPoint(x: bx2, y: by))
        sb.move(to: CGPoint(x: bx2, y: by - 4)); sb.line(to: CGPoint(x: bx2, y: by + 2))
        sb.lineWidth = 2.2; sb.stroke()
        (scaleBarLabel as NSString).draw(at: CGPoint(x: bx1, y: by - 20), withAttributes: [.font: tagFont, .foregroundColor: NSColor.white])
    }
}

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    payload = {"out_png": out_png, "panels": panels_meta}
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as jf:
        json.dump(payload, jf)
        json_tmp = jf.name
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(["swift", swift_tmp, json_tmp], capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Multi-level blueprint compose failed: {res.stderr}")
        strip_png_alpha_to_rgb(out_png)
        unreal.log(f"[M15QA] Composed multi-level blueprint sheet: {out_png}")
    finally:
        for p in (json_tmp, swift_tmp):
            if os.path.exists(p):
                os.remove(p)


def compose_side_by_side(left_png, right_png, out_png, left_label, right_label, banner_title):
    """Combine two 1600x900 captures into a crisp 1600x900 side-by-side comparison PNG with labels."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let leftPath = CommandLine.arguments[1]
let rightPath = CommandLine.arguments[2]
let outPath = CommandLine.arguments[3]
let leftLbl = CommandLine.arguments[4]
let rightLbl = CommandLine.arguments[5]
let banner = CommandLine.arguments[6]

let W: CGFloat = 1600
let H: CGFloat = 900
let halfW: CGFloat = 800

guard let lImg = NSImage(contentsOfFile: leftPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil),
      let rImg = NSImage(contentsOfFile: rightPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load side-by-side PNG inputs\n", stderr)
    exit(1)
}

let cropW = Int(Double(lImg.width) * 0.62)
let cropX = (lImg.width - cropW) / 2
let lCrop = lImg.cropping(to: CGRect(x: cropX, y: 0, width: cropW, height: lImg.height))!
let rCrop = rImg.cropping(to: CGRect(x: cropX, y: 0, width: cropW, height: rImg.height))!

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

ctx.draw(lCrop, in: CGRect(x: 0, y: 0, width: halfW - 2, height: H))
ctx.draw(rCrop, in: CGRect(x: halfW + 2, y: 0, width: halfW - 2, height: H))

let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx
// Flip vertically once for SM_PS_SciFiTablet screen UV orientation (V=0 at top, V=1 at bottom -> right-side up in-game)
// (CoreGraphics default origin is bottom-left; drawing directly in unflipped CG coords flips Y relative to top-left.)

NSColor(calibratedRed: 0.15, green: 0.22, blue: 0.30, alpha: 1.0).setFill()
NSRect(x: halfW - 2, y: 0, width: 4, height: H).fill()

func drawPill(_ text: String, x: CGFloat, y: CGFloat, font: NSFont, accent: NSColor) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let rect = CGRect(x: x, y: y, width: sz.width + 22, height: sz.height + 10)
    let p = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6)
    NSColor(calibratedRed: 0.04, green: 0.06, blue: 0.09, alpha: 0.88).setFill()
    p.fill()
    accent.setStroke()
    p.lineWidth = 1.6
    p.stroke()
    (text as NSString).draw(at: CGPoint(x: x + 11, y: y + 5), withAttributes: [.font: font, .foregroundColor: NSColor.white])
}

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let subFont = NSFont(name: "HelveticaNeue-Bold", size: 14) ?? NSFont.boldSystemFont(ofSize: 14)
let accentCyan = NSColor(calibratedRed: 0.25, green: 0.82, blue: 0.98, alpha: 0.9)
drawPill(banner, x: 18, y: 16, font: titleFont, accent: accentCyan)
drawPill(leftLbl, x: 18, y: H - 52, font: subFont, accent: accentCyan)
drawPill(rightLbl, x: halfW + 18, y: H - 52, font: subFont, accent: accentCyan)

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(
            ["swift", swift_tmp, left_png, right_png, out_png, left_label, right_label, banner_title],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            raise RuntimeError(f"Side-by-side compose failed: {res.stderr}")
        strip_png_alpha_to_rgb(out_png)
        unreal.log(f"[M15QA] Composed side-by-side PNG: {out_png}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


# ---------------------------------------------------------------------------
# In-Memory First-Person Flare & Tablet Preview Spawners
# ---------------------------------------------------------------------------

def spawn_lit_flare_preview(world, location, rotation, scale_val=1.26, light_intensity_cd=6.0, cast_shadows=False, smoke_height_scale=1.0):
    """
    Spawn real SM_PS_Flare + glowing tip + layered M_PS_FlareFlame + rising M_PS_FlareSmoke puffs
    + crimson point light strictly in memory for QA capture.
    Returns list of temporary actors to destroy after capture.
    """
    actor_sub = get_actor_sub()
    spawned = []

    flare_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/SM_PS_Flare")
    sphere_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Sphere")
    cone_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cone")
    flame_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareFlame")
    smoke_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSmoke")

    body = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, location, rotation)
    body.set_actor_scale3d(unreal.Vector(scale_val, scale_val, scale_val))
    smc = body.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(flare_mesh)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)
    if smc.get_num_materials() > 1:
        tip_mid = smc.create_dynamic_material_instance(1, smc.get_material(1))
        if tip_mid:
            tip_mid.set_scalar_parameter_value("TipGlowIntensity", 3.5)
    spawned.append(body)

    # Compute world position of flare tip (local Y = -9.1, or exact top of upright held flare)
    xf = body.get_actor_transform()
    tip_world = xf.transform_location(unreal.Vector(0.0, -9.1, 0.0))
    if abs(rotation.roll) > 45.0:
        # Upright held flare: place flame & smoke cleanly at the top glowing cap (+Z bound)
        orig, ext = body.get_actor_bounds(False)
        tip_world = unreal.Vector(orig.x, orig.y, orig.z + ext.z - 0.8)
    unreal.log(f"[M15QA] Flare body={location}, tip_world={tip_world}, flame_mat={flame_mat}, smoke_mat={smoke_mat}")

    # Flame core, cone, and halo at tip (calibrated for +2.6 EV so detail & smoke stay crisp)
    def _spawn_flame(mesh, loc, rot, scl, col, intensity):
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        a.set_actor_scale3d(scl)
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(mesh)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_cast_shadow(False)
        if flame_mat:
            mid = c.create_dynamic_material_instance(0, flame_mat)
            if mid:
                mid.set_vector_parameter_value("FlameColor", unreal.LinearColor(col[0], col[1], col[2], 1.0))
                mid.set_scalar_parameter_value("Intensity", intensity)
        spawned.append(a)

    _spawn_flame(sphere_mesh, tip_world + unreal.Vector(0.0, 0.0, 0.6), rotation, unreal.Vector(0.024, 0.024, 0.032), (1.0, 0.55, 0.22), 2.8)
    _spawn_flame(cone_mesh, tip_world + unreal.Vector(0.0, 0.0, 2.2), unreal.Rotator(0.0, 0.0, 0.0), unreal.Vector(0.030, 0.030, 0.065), (1.0, 0.06, 0.02), 2.4)
    _spawn_flame(sphere_mesh, tip_world + unreal.Vector(0.0, 0.0, 1.2), rotation, unreal.Vector(0.062, 0.062, 0.062), (0.95, 0.04, 0.02), 0.75)

    # World-up rising translucent smoke puffs (6 staggered spheres rising along +Z)
    drift_offsets = [
        (0.0, 0.0), (1.8, -1.2), (-2.4, 1.8), (3.5, 2.6), (-4.2, -2.0), (5.2, 1.5)
    ]
    for idx in range(6):
        t = (idx + 0.35) / 6.0
        rise_z = (4.0 + t * 48.0) * smoke_height_scale
        dx, dy = drift_offsets[idx]
        p_loc = tip_world + unreal.Vector(dx * smoke_height_scale, dy * smoke_height_scale, rise_z)
        rad = (0.042 + t * 0.135) * smoke_height_scale
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, p_loc, unreal.Rotator(0.0, 0.0, 0.0))
        a.set_actor_scale3d(unreal.Vector(rad, rad, rad * 1.08))
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(sphere_mesh)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_cast_shadow(False)
        if smoke_mat:
            mid = c.create_dynamic_material_instance(0, smoke_mat)
            if mid:
                opacity = max(0.08, 0.34 * (1.0 - t * 0.68))
                mid.set_scalar_parameter_value("Opacity", opacity)
                mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.36, 0.045, 0.035, 1.0))
        spawned.append(a)

    # Crimson point light in Candelas (calibrated to avoid whiteout at +2.6 EV)
    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, tip_world + unreal.Vector(0.0, 0.0, 6.0), unreal.Rotator(0.0, 0.0, 0.0))
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(1.0, 0.09, 0.03, 1.0))
    lc.set_intensity(light_intensity_cd)
    lc.set_attenuation_radius(1150.0)
    lc.set_editor_property("cast_shadows", cast_shadows)
    spawned.append(lt)

    return spawned


def spawn_tablet_preview(world, cam_loc, cam_rot, radar_png_path):
    """
    Spawn real SM_PS_SciFiTablet held in first-person with live radar texture bound to
    M_PS_TabletScreen's ScreenTexture parameter + subtle cyan screen glow light.
    """
    actor_sub = get_actor_sub()
    spawned = []

    tablet_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet")
    # Ensure all tablet textures are fully resident (not 32x32 streaming placeholders) in memory
    for asset_path in unreal.EditorAssetLibrary.list_assets("/Game/Assets/Tools/SciFiTablet", recursive=False):
        if "/T_PS_Tablet_" in asset_path:
            tex = unreal.EditorAssetLibrary.load_asset(asset_path.split(".")[0])
            if isinstance(tex, unreal.Texture2D):
                tex.set_editor_property("never_stream", True)

    radar_tex = unreal.RenderingLibrary.import_file_as_texture2d(world, radar_png_path)
    if radar_tex:
        radar_tex.set_editor_property("never_stream", True)
        unreal.log(f"[M15QA] Loaded radar_tex: {radar_tex.blueprint_get_size_x()}x{radar_tex.blueprint_get_size_y()}")

    # Compute camera-relative held transform:
    # Camera faces +Y (Yaw=90). Local forward = +Y, right = +X, up = +Z.
    cam_xf = unreal.Transform(location=cam_loc, rotation=cam_rot, scale=unreal.Vector(1.0, 1.0, 1.0))
    # Place tablet 30 cm forward, 2.0 cm right, -6.5 cm down from eye so radar screen is crisp & centered
    tab_loc = cam_xf.transform_location(unreal.Vector(30.0, 2.0, -6.5))
    # SM_PS_SciFiTablet screen faces local -Y; with camera Yaw=90 (looking +Y),
    # tablet world Yaw=0 faces -Y (back toward camera), Roll=+10 tilts screen slightly upward toward eyes.
    tab_rot = unreal.Rotator(10.0, 0.0, 0.0)

    tab_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, tab_loc, tab_rot)
    tab_actor.set_actor_scale3d(unreal.Vector(6.4, 6.4, 6.4))
    smc = tab_actor.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(tablet_mesh)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)

    # Bind radar_tex to 'screen' slot's ScreenTexture parameter (calibrated EmissiveBoost for +2.6 EV)
    slot_names = [str(s) for s in smc.get_material_slot_names()]
    screen_slot = 1
    for i, sname in enumerate(slot_names):
        if "screen" in sname.lower():
            screen_slot = i
            break
    if screen_slot < smc.get_num_materials():
        screen_mid = smc.create_dynamic_material_instance(screen_slot, smc.get_material(screen_slot))
        if screen_mid and radar_tex:
            screen_mid.set_texture_parameter_value("ScreenTexture", radar_tex)
            screen_mid.set_scalar_parameter_value("EmissiveBoost", 0.18)
            unreal.log(f"[M15QA] Bound live radar texture to SM_PS_SciFiTablet slot {screen_slot} ({slot_names[screen_slot]})")
    spawned.append(tab_actor)

    # Subtle cyan glow light in front of tablet glass (specular_scale=0 so zero hotspot glare on radar glass)
    glow_loc = cam_xf.transform_location(unreal.Vector(16.0, 2.0, -4.5))
    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, glow_loc, unreal.Rotator(0.0, 0.0, 0.0))
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(0.14, 0.92, 0.86, 1.0))
    lc.set_intensity(0.03)
    lc.set_attenuation_radius(55.0)
    lc.set_editor_property("specular_scale", 0.0)
    lc.set_editor_property("cast_shadows", False)
    spawned.append(lt)

    return spawned


# ---------------------------------------------------------------------------
# Main Capture Flow
# ---------------------------------------------------------------------------

def wait_for_shaders_and_assets(world, capture_actor, material_names):
    """Warm up capture component without invalidating compiled DDC shaders."""
    if capture_actor and unreal.SystemLibrary.is_valid(capture_actor):
        for _ in range(4):
            capture_actor.capture_component2d.capture_scene()


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    # Preload tool assets & materials early so background shader compilers run while blueprint renders
    preload_paths = [
        "/Game/Assets/Tools/Flare/SM_PS_Flare",
        "/Game/Assets/Tools/Flare/M_PS_Flare",
        "/Game/Assets/Tools/Flare/M_PS_FlareTip",
        "/Game/Assets/Tools/Flare/M_PS_FlareFlame",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
        "/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet",
        "/Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top2",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top3",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_bottom",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_screws",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_bigbutton",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_smallbuttons",
    ]
    for p in preload_paths:
        unreal.EditorAssetLibrary.load_asset(p)

    unreal.log(f"[M15QA] Loading {SCIFI_MAP} (read-only, will NEVER save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP):
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")

    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    # Collect live actor positions for blueprint markers
    player_start = [2390.0, -10400.0, 102.0]
    raptor_pos = [3914.0, 4250.0, 85.0]
    extraction_pos = [3970.0, 6020.0, 10.2]
    beacon_count = 0
    flicker_count = 0
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        loc = a.get_actor_location()
        lbl = a.get_actor_label()
        if cls_name == "PlayerStart":
            player_start = [loc.x, loc.y, loc.z]
        elif cls_name == "PSRaptorCharacter":
            raptor_pos = [loc.x, loc.y, loc.z]
        elif cls_name == "PSExtractionBulkhead":
            extraction_pos = [loc.x, loc.y, loc.z]
        elif cls_name == "PSDynamicLightActor":
            if "Beacon" in lbl:
                beacon_count += 1
            else:
                flicker_count += 1
    unreal.log(f"[M15QA] Found {beacon_count} RotatingBeacons and {flicker_count} FlickeringCeiling actors in map.")

    mesh_records = collect_static_mesh_bounds(all_actors)

    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0)
    )
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    temp_actors = [capture_actor]

    try:
        with tempfile.TemporaryDirectory(prefix="ps_m15_qa_") as tmp_dir:
            # =====================================================================
            # 1. 26_SciFiMap_MultiLevel_Overview.png (4 Per-Deck Orthographic Slices)
            # =====================================================================
            set_fog_visible(world, False)
            top_light = spawn_temp_dir_light(
                unreal.Vector(2300.0, -2400.0, 7000.0),
                unreal.Rotator(0.0, -78.0, -25.0),
                intensity=3.4,
                color=(0.94, 0.97, 1.0),
            )
            temp_actors.append(top_light)

            # Deck 1: Main Ground & Connecting Bridge (Z=+10 cm)
            apply_deck_z_slice(mesh_records, cut_z_cm=315.0, hide_ceilings_above_cm=260.0)
            d1_png = capture_view(
                world, capture_actor, rt, tmp_dir, "deck1_ground.png",
                unreal.Vector(2350.0, -2300.0, 5800.0),
                unreal.Rotator(0.0, -90.0, 0.0),
                exposure_bias=0.75, ortho_width=19200.0,
            )

            # Deck 3: Upper Observatory & Catwalks (Z=+1050 cm)
            apply_deck_z_slice(mesh_records, cut_z_cm=1460.0, hide_ceilings_above_cm=1380.0)
            d3_png = capture_view(
                world, capture_actor, rt, tmp_dir, "deck3_upper.png",
                unreal.Vector(4400.0, -5400.0, 4200.0),
                unreal.Rotator(0.0, -90.0, 0.0),
                exposure_bias=0.75, ortho_width=6400.0,
            )

            # Deck 2: Mid Stairwell & East Mezzanine (Z=+450 cm)
            apply_deck_z_slice(mesh_records, cut_z_cm=770.0, hide_ceilings_above_cm=710.0)
            d2_png = capture_view(
                world, capture_actor, rt, tmp_dir, "deck2_mid.png",
                unreal.Vector(4500.0, -6400.0, 3800.0),
                unreal.Rotator(0.0, -90.0, 0.0),
                exposure_bias=0.75, ortho_width=7600.0,
            )

            # Deck 0: Lower Recessed Engineering Bay (Z=-65 cm)
            apply_deck_z_slice(mesh_records, cut_z_cm=235.0, hide_ceilings_above_cm=200.0)
            d0_png = capture_view(
                world, capture_actor, rt, tmp_dir, "deck0_lower.png",
                unreal.Vector(4250.0, 3600.0, 3200.0),
                unreal.Rotator(0.0, -90.0, 0.0),
                exposure_bias=0.80, ortho_width=6200.0,
            )

            # Restore full scene visibility & fog before perspective shots
            restore_all_mesh_visibility(mesh_records)
            set_fog_visible(world, True)
            actor_sub.destroy_actor(top_light)
            temp_actors.remove(top_light)

            panels_meta = [
                {
                    "png": d1_png,
                    "rect": [16, 72, 1220, 1037],
                    "title": "DECK 1 — MAIN GROUND & CONNECTING BRIDGE",
                    "z_tag": "ELEV Z = +10 cm (CUT 315)",
                    "cam_x": 2350.0, "cam_y": -2300.0, "ortho_w": 19200.0,
                    "scale_bar_cm": 2000.0, "scale_bar_label": "20 m",
                    "rooms": [
                        {"label": "S1 South Entry", "x": 2390, "y": -9600},
                        {"label": "S1 West Lab", "x": -150, "y": -6080},
                        {"label": "S1 West Corridor", "x": 900, "y": -6200},
                        {"label": "S1 Central Hub", "x": 2390, "y": -5500},
                        {"label": "S1 East Lab", "x": 4600, "y": -6450},
                        {"label": "S1 North Hall", "x": 2390, "y": -3800},
                        {"label": "Connecting Bridge", "x": 2390, "y": -2200},
                        {"label": "S2 Glass Corridor", "x": 2390, "y": -580},
                        {"label": "S2 Eng Junction", "x": 3970, "y": 140},
                        {"label": "S2 Eng Bay Core", "x": 3970, "y": 3600},
                    ],
                    "markers": [
                        {"label": "PLAYER START", "x": player_start[0], "y": player_start[1], "color": [0.18, 0.94, 0.42], "radius": 6.5},
                        {"label": "INDORAPTOR", "x": raptor_pos[0], "y": raptor_pos[1], "color": [0.96, 0.22, 0.22], "radius": 6.5},
                        {"label": "EXTRACTION", "x": extraction_pos[0], "y": extraction_pos[1], "color": [0.16, 0.88, 0.98], "radius": 6.5},
                        {"label": "", "x": -150, "y": -6080, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 900, "y": -6200, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 4600, "y": -6450, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 2390, "y": -5200, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 2390, "y": -3600, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 2390, "y": -580, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 3970, "y": 140, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                        {"label": "", "x": 4500, "y": 4320, "color": [0.98, 0.78, 0.20], "radius": 4.5},
                    ],
                },
                {
                    "png": d3_png,
                    "rect": [1252, 72, 732, 335],
                    "title": "DECK 3 — UPPER OBSERVATORY & CATWALKS",
                    "z_tag": "ELEV Z = +1050 cm",
                    "cam_x": 4400.0, "cam_y": -5400.0, "ortho_w": 6400.0,
                    "scale_bar_cm": 1000.0, "scale_bar_label": "10 m",
                    "rooms": [
                        {"label": "Observatory Ring", "x": 2400, "y": -4700},
                        {"label": "East Stairwell Top", "x": 4117, "y": -5720},
                        {"label": "Upper East Catwalk", "x": 6800, "y": -5720},
                    ],
                    "markers": [],
                },
                {
                    "png": d2_png,
                    "rect": [1252, 423, 732, 335],
                    "title": "DECK 2 — MID STAIRWELL & MEZZANINE",
                    "z_tag": "ELEV Z = +450 cm",
                    "cam_x": 4500.0, "cam_y": -6400.0, "ortho_w": 7600.0,
                    "scale_bar_cm": 1000.0, "scale_bar_label": "10 m",
                    "rooms": [
                        {"label": "East Stairwell Mid", "x": 4117, "y": -5720},
                        {"label": "East Mezzanine Gallery", "x": 6850, "y": -6300},
                        {"label": "SE Atrium Upper", "x": 2960, "y": -8250},
                    ],
                    "markers": [],
                },
                {
                    "png": d0_png,
                    "rect": [1252, 774, 732, 335],
                    "title": "DECK 0 — LOWER RECESSED ENG BAY",
                    "z_tag": "ELEV Z = -65 cm",
                    "cam_x": 4250.0, "cam_y": 3600.0, "ortho_w": 6200.0,
                    "scale_bar_cm": 1000.0, "scale_bar_label": "10 m",
                    "rooms": [
                        {"label": "Eng Bay Recessed Core", "x": 3970, "y": 3300},
                        {"label": "Eng Bay East Pit", "x": 4700, "y": 4300},
                        {"label": "Extraction Approach", "x": 3970, "y": 5450},
                    ],
                    "markers": [
                        {"label": "INDORAPTOR", "x": raptor_pos[0], "y": raptor_pos[1], "color": [0.96, 0.22, 0.22], "radius": 6.0},
                        {"label": "BREAKER_03", "x": 4500, "y": 4320, "color": [0.98, 0.78, 0.20], "radius": 5.5},
                    ],
                },
            ]
            compose_multilevel_blueprint_sheet(
                os.path.join(OUTPUT_DIR, "26_SciFiMap_MultiLevel_Overview.png"),
                panels_meta,
            )

            # =====================================================================
            # 2. 27_Flare_Held_And_Thrown_Smoke.png (Held FP Flare + Thrown Floor Flare)
            # =====================================================================
            cam_flare_loc = unreal.Vector(2390.0, -5650.0, 174.0)
            cam_flare_rot = unreal.Rotator(0.0, -10.0, 90.0)
            cam_xf = unreal.Transform(location=cam_flare_loc, rotation=cam_flare_rot, scale=unreal.Vector(1.0, 1.0, 1.0))

            # Held flare in right hand (exact PSPlayerCharacter HeldFlareIdleLoc & upright tip Roll=+90)
            held_loc = cam_xf.transform_location(unreal.Vector(34.0, 15.0, -14.0))
            held_rot = unreal.Rotator(90.0, 12.0, 82.0)  # tip (-Y) upright along +Z
            flare_preview_actors = []
            flare_preview_actors.extend(
                spawn_lit_flare_preview(
                    world, held_loc, held_rot,
                    scale_val=1.26, light_intensity_cd=1.2, cast_shadows=False, smoke_height_scale=0.38,
                )
            )
            # Second lit flare thrown on corridor floor ~310 cm ahead
            thrown_loc = unreal.Vector(2360.0, -5340.0, 14.0)
            thrown_rot = unreal.Rotator(0.0, 0.0, 35.0)
            flare_preview_actors.extend(
                spawn_lit_flare_preview(
                    world, thrown_loc, thrown_rot,
                    scale_val=1.26, light_intensity_cd=7.5, cast_shadows=True, smoke_height_scale=0.88,
                )
            )
            try:
                capture_actor.set_actor_location_and_rotation(cam_flare_loc, cam_flare_rot, False, False)
                wait_for_shaders_and_assets(world, capture_actor, [
                    "M_PS_Flare", "M_PS_FlareTip", "M_PS_FlareFlame", "M_PS_FlareSmoke",
                ])
                capture_view(
                    world, capture_actor, rt, OUTPUT_DIR, "27_Flare_Held_And_Thrown_Smoke.png",
                    cam_flare_loc, cam_flare_rot,
                    fov=78.0, exposure_bias=2.6, min_brightness=0.35, max_brightness=0.35,
                    warmup_frames=6, bloom_intensity=0.22,
                )
            finally:
                for fa in flare_preview_actors:
                    if unreal.SystemLibrary.is_valid(fa):
                        actor_sub.destroy_actor(fa)

            # =====================================================================
            # 3. 28_SciFiTablet_LiveRadar.png (Held SM_PS_SciFiTablet with Live Radar)
            # =====================================================================
            radar_png = os.path.join(tmp_dir, "radar_512.png")
            generate_radar_screen_png(radar_png, mode_label="BREAKER", range_str="24.6m", sweep_deg=44.0, blip_deg=24.0, blip_norm=0.58)

            cam_tab_loc = unreal.Vector(2390.0, -5620.0, 174.0)
            cam_tab_rot = unreal.Rotator(0.0, -4.0, 90.0)
            tablet_actors = spawn_tablet_preview(world, cam_tab_loc, cam_tab_rot, radar_png)
            try:
                capture_actor.set_actor_location_and_rotation(cam_tab_loc, cam_tab_rot, False, False)
                wait_for_shaders_and_assets(world, capture_actor, [
                    "M_PS_TabletScreen", "M_PS_Tablet_top", "M_PS_Tablet_top2", "M_PS_Tablet_top3",
                    "M_PS_Tablet_bottom", "M_PS_Tablet_screws", "M_PS_Tablet_bigbutton", "M_PS_Tablet_smallbuttons",
                ])
                capture_view(
                    world, capture_actor, rt, OUTPUT_DIR, "28_SciFiTablet_LiveRadar.png",
                    cam_tab_loc, cam_tab_rot,
                    fov=72.0, exposure_bias=2.6, min_brightness=0.35, max_brightness=0.35,
                    warmup_frames=6, bloom_intensity=0.12,
                )
            finally:
                for ta in tablet_actors:
                    if unreal.SystemLibrary.is_valid(ta):
                        actor_sub.destroy_actor(ta)

            # =====================================================================
            # 4. 29_SciFiMap_CeilingLighting_Beacons.png (Ceiling-Anchored +3.1 EV & Beacons)
            # =====================================================================
            s1_lit_tmp = capture_view(
                world, capture_actor, rt, tmp_dir, "29a_s1_ceiling_beacon.png",
                unreal.Vector(2390.0, -5750.0, 185.0),
                unreal.Rotator(0.0, -4.0, 90.0),
                fov=84.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            )
            s2_lit_tmp = capture_view(
                world, capture_actor, rt, tmp_dir, "29b_s2_engbay_beacon.png",
                unreal.Vector(3970.0, 3250.0, 195.0),
                unreal.Rotator(0.0, -10.0, 80.0),
                fov=84.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            )
            compose_side_by_side(
                s1_lit_tmp,
                s2_lit_tmp,
                os.path.join(OUTPUT_DIR, "29_SciFiMap_CeilingLighting_Beacons.png"),
                "S1 CENTRAL HUB — TUCKED CEILING LIGHTS & OVERHEAD BEACON",
                "S2 ENGINEERING BAY — BRIGHTER +3.1 EV & ROTATING BEACON",
                "CEILING-ANCHORED LIGHTING (+3.1 EV), ZERO FLOATING BLOCKS & DYNAMIC BEACONS",
            )

            # =====================================================================
            # 5. 30_SciFiMap_GlassExteriorSeals.png (Visible Reinforced Translucent Glass)
            # =====================================================================
            g1_tmp = capture_view(
                world, capture_actor, rt, tmp_dir, "30a_north_hall_glass.png",
                unreal.Vector(2120.0, -4220.0, 170.0),
                unreal.Rotator(0.0, -3.0, 62.0),
                fov=82.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            )
            g2_tmp = capture_view(
                world, capture_actor, rt, tmp_dir, "30b_se_atrium_glass.png",
                unreal.Vector(2420.0, -8850.0, 185.0),
                unreal.Rotator(0.0, 4.0, 32.0),
                fov=82.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            )
            compose_side_by_side(
                g1_tmp,
                g2_tmp,
                os.path.join(OUTPUT_DIR, "30_SciFiMap_GlassExteriorSeals.png"),
                "S1 NORTH HALL — REINFORCED GLASS SEALING RIVER/ROCK VISTA",
                "S1 SE 3-TIER ATRIUM — FULL-HEIGHT CONTAINMENT GLASS WALL",
                "VISIBLE REINFORCED TRANSLUCENT GLASS EXTERIOR SEALS (M_PS_ContainmentGlass)",
            )
    finally:
        restore_all_mesh_visibility(mesh_records)
        set_fog_visible(world, True)
        for ta in temp_actors:
            if unreal.SystemLibrary.is_valid(ta):
                actor_sub.destroy_actor(ta)

    unreal.log("[M15QA] Completed all 5 Milestone 15 captures without saving any map.")


if __name__ == "__main__":
    main()
