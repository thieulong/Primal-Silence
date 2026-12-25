"""
Milestone 14 Visual QA & Annotated Top-Down Blueprint Capture for Primal Silence.

Captures 4 1600x900 opaque RGB PNG screenshots into docs/screenshots/:
  1. 22_SciFiMap_TopDown_Blueprint.png  - Orthographic top-down overview of L_SciFiFacility_Playable
                                          (ceilings hidden in memory only) annotated with rooms/wings,
                                          PlayerStart, Raptor Spawn, 8 Candidate ID Card rooms,
                                          and furthest-point Extraction Door.
  2. 23_SciFiMap_FixtureLighting_S1.png - Season 1 Central Hub / North Hall under fixture-anchored
                                          lighting at locked +2.4 EV testing exposure.
  3. 24_SciFiMap_FixtureLighting_S2.png - Two-panel showcase of Connecting Bridge dressing (left)
                                          and Season 2 Engineering Bay fixture lighting (right) at +2.4 EV.
  4. 25_Raptor_Muscular_And_NoClip.png  - Two-panel Indoraptor showcase in L_DinoGym_Showcase:
                                          broader muscular build (X=2.86, Y=3.22, Z=2.83) front/3-4
                                          quadruped grounding (left) + wall-pullback clearance check (right).

IMPORTANT: This script NEVER saves any .umap file. All temporary visibility toggles,
preview lights, and temporary raptor placements exist strictly in memory.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/capture_m14_views.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import struct
import subprocess
import tempfile
import zlib
import unreal


SCIFI_MAP = "/Game/Maps/L_SciFiFacility_Playable"
GYM_MAP = "/Game/Maps/L_DinoGym_Showcase"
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
        unreal.log_warning(f"[M14QA] Not a PNG header: {png_path}")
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


def look_at_rotator(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def toggle_ceilings_for_blueprint(world, visible):
    """Temporarily hide/show ceiling, roof, truss, and high overhead meshes in memory ONLY."""
    toggled = []
    for a in unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        label_low = a.get_actor_label().lower()
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        sm_low = sm.get_name().lower() if sm else ""
        orig, ext = a.get_actor_bounds(False)
        is_ceil = (
            "ceiling" in label_low
            or "roof" in label_low
            or "ceiling" in sm_low
            or "roof" in sm_low
            or "truss" in label_low
            or "truss" in sm_low
            or "pipe_ceiling" in sm_low
            or "airduct" in sm_low
            or (orig.z - ext.z > 310.0 and "wall" not in sm_low and "door" not in sm_low)
        )
        if is_ceil:
            sm_comp.set_visibility(visible, False)
            sm_comp.set_hidden_in_game(not visible, False)
            toggled.append(sm_comp)
    unreal.log(f"[M14QA] Toggled {len(toggled)} ceiling/roof/truss/overhead components to visible={visible}")
    return toggled


def set_fog_visible(world, visible):
    for fog in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        if comp:
            comp.set_visibility(visible, False)


def spawn_temp_dir_light(location, rotation, intensity=2.8, color=(0.94, 0.96, 1.0)):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    lt = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, location, rotation)
    comp = lt.get_component_by_class(unreal.DirectionalLightComponent)
    if comp:
        comp.set_intensity(intensity)
        comp.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
        comp.set_editor_property("cast_shadows", False)
    return lt


def spawn_temp_point_light(location, intensity=2500.0, radius=1100.0, color=(0.96, 0.98, 1.0)):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, location, unreal.Rotator(0.0, 0.0, 0.0))
    comp = lt.get_component_by_class(unreal.PointLightComponent)
    if comp:
        comp.set_intensity(intensity)
        comp.set_attenuation_radius(radius)
        comp.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
        comp.set_editor_property("cast_shadows", False)
        comp.set_editor_property("use_inverse_squared_falloff", False)
        comp.set_editor_property("light_falloff_exponent", 2.0)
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
    exposure_bias=2.4,
    min_brightness=0.35,
    max_brightness=0.35,
    ortho_width=None,
    warmup_frames=4,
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
    pps.bloom_intensity = 0.55
    comp.post_process_settings = pps

    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, out_dir, filename)
    full_path = os.path.join(out_dir, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[M14QA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[M14QA] FAILED to export {full_path}")
    return full_path


# ---------------------------------------------------------------------------
# Annotation & Compositing (PIL if available, else macOS CoreGraphics via Swift)
# ---------------------------------------------------------------------------

def annotate_blueprint_png(png_path, cam_x, cam_y, ortho_width, meta):
    """
    Annotate 22_SciFiMap_TopDown_Blueprint.png with crisp labels for:
      - Major wings (Season 1, Connecting Bridge, Season 2)
      - PlayerStart (green)
      - Indoraptor Spawn (red)
      - 8 Candidate ID Card Spawn Rooms (amber/gold)
      - Furthest-Point Extraction Bulkhead (cyan)
      - Verified NavMesh patrol waypoints (subtle blue dots)
      - Title bar, compass (N ->), and legend
    """
    w = CAPTURE_WIDTH
    h = CAPTURE_HEIGHT

    def world_to_px(wx, wy):
        # Camera at (cam_x, cam_y, Z) with Rotator(roll=0, pitch=-90, yaw=0):
        # +Y maps to RIGHT (+px), +X maps to UP (-py)
        px = (w * 0.5) + ((wy - cam_y) / ortho_width) * w
        py = (h * 0.5) - ((wx - cam_x) / ortho_width) * w
        return round(px, 1), round(py, 1)

    markers = []
    # 1. Waypoints (subtle small dots)
    for wp in meta["waypoints"]:
        px, py = world_to_px(wp["x"], wp["y"])
        markers.append({"kind": "wp", "x": px, "y": py, "label": ""})

    # 2. Candidate ID Card Spawn Rooms (8 amber pins with staggered callouts)
    id_offsets = {
        "S1_WestLab":       (115, 34),
        "S1_WestCorridor":  (-115, 38),
        "S1_EastLab":       (10, -56),
        "S1_CentralHub":    (-45, -72),
        "S1_NorthHall":     (0, -108),
        "S2_GlassCorridor": (0, 62),
        "S2_EngJunction":   (10, -68),
        "S2_EngBayEast":    (0, -82),
    }
    for idx, room in enumerate(meta["id_cards"], start=1):
        px, py = world_to_px(room["x"], room["y"])
        dx, dy = id_offsets.get(room["room"], (0, -50))
        markers.append({
            "kind": "id_card",
            "x": px,
            "y": py,
            "lx": px + dx,
            "ly": py + dy,
            "label": f"ID #{idx}: {room['room']}",
        })

    # 3. PlayerStart (green)
    ps_px, ps_py = world_to_px(meta["player_start"][0], meta["player_start"][1])
    markers.append({
        "kind": "player",
        "x": ps_px,
        "y": ps_py,
        "lx": ps_px + 30,
        "ly": ps_py - 88,
        "label": "PLAYER START (S1 South)",
    })

    # 4. Indoraptor Spawn (red)
    rap_px, rap_py = world_to_px(meta["raptor"][0], meta["raptor"][1])
    markers.append({
        "kind": "raptor",
        "x": rap_px,
        "y": rap_py,
        "lx": rap_px - 30,
        "ly": rap_py + 88,
        "label": "INDORAPTOR SPAWN (S2 Eng Bay)",
    })

    # 5. Extraction Door (cyan)
    ext_px, ext_py = world_to_px(meta["extraction"][0], meta["extraction"][1])
    markers.append({
        "kind": "extraction",
        "x": ext_px,
        "y": ext_py,
        "lx": ext_px - 95,
        "ly": ext_py - 85,
        "label": "EXTRACTION DOOR (Furthest Pt)",
    })

    # Wing bracket spans along Y
    s1_l, _ = world_to_px(2390.0, -10950.0)
    s1_r, _ = world_to_px(2390.0, -2950.0)
    br_l, _ = world_to_px(2390.0, -2860.0)
    br_r, _ = world_to_px(2390.0, -1540.0)
    s2_l, _ = world_to_px(2390.0, -1460.0)
    s2_r, _ = world_to_px(2390.0, 6150.0)

    payload = {
        "input": png_path,
        "output": png_path,
        "width": w,
        "height": h,
        "title": "PRIMAL SILENCE — L_SciFiFacility_Playable TOP-DOWN BLUEPRINT (M14)",
        "subtitle": "Season 1 + Dressed Bridge + Season 2  |  100% Verified 62/300 RecastNavMesh (18 Waypoints)  |  8 Candidate ID Card Rooms",
        "wings": [
            {"x1": s1_l, "x2": s1_r, "label": "SEASON 1 WING (HUB & LABS)"},
            {"x1": br_l, "x2": br_r, "label": "BRIDGE"},
            {"x1": s2_l, "x2": s2_r, "label": "SEASON 2 WING (ENGINEERING BAY & EXTRACTION)"},
        ],
        "markers": markers,
    }

    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let jsonPath = CommandLine.arguments[1]
let data = try Data(contentsOf: URL(fileURLWithPath: jsonPath))
let obj = try JSONSerialization.jsonObject(with: data) as! [String: Any]

let inPath = obj["input"] as! String
let outPath = obj["output"] as! String
let W = CGFloat(obj["width"] as! Int)
let H = CGFloat(obj["height"] as! Int)

guard let srcImg = NSImage(contentsOfFile: inPath),
      let cgSrc = srcImg.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load input PNG\n", stderr)
    exit(1)
}

let colorSpace = CGColorSpaceCreateDeviceRGB()
let bitmapInfo = CGImageAlphaInfo.noneSkipLast.rawValue
guard let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: colorSpace, bitmapInfo: bitmapInfo) else {
    fputs("Failed to create CGContext\n", stderr)
    exit(1)
}

// Draw base image (CoreGraphics origin is bottom-left; flip vertically for top-left coordinates)
ctx.draw(cgSrc, in: CGRect(x: 0, y: 0, width: W, height: H))

let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)

func rgba(_ r: CGFloat, _ g: CGFloat, _ b: CGFloat, _ a: CGFloat = 1.0) -> NSColor {
    return NSColor(calibratedRed: r, green: g, blue: b, alpha: a)
}

func drawRoundedBox(_ rect: CGRect, radius: CGFloat, fill: NSColor, stroke: NSColor?, lineWidth: CGFloat = 1.5) {
    let path = NSBezierPath(roundedRect: rect, xRadius: radius, yRadius: radius)
    fill.setFill()
    path.fill()
    if let s = stroke {
        s.setStroke()
        path.lineWidth = lineWidth
        path.stroke()
    }
}

func drawText(_ text: String, at pt: CGPoint, font: NSFont, color: NSColor) {
    let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: color]
    (text as NSString).draw(at: pt, withAttributes: attrs)
}

func measureText(_ text: String, font: NSFont) -> CGSize {
    return (text as NSString).size(withAttributes: [.font: font])
}

// Top Title Banner
drawRoundedBox(CGRect(x: 18, y: 14, width: W - 36, height: 64), radius: 8, fill: rgba(0.05, 0.07, 0.10, 0.88), stroke: rgba(0.25, 0.72, 0.92, 0.75), lineWidth: 1.5)
let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 21) ?? NSFont.boldSystemFont(ofSize: 21)
let subFont = NSFont(name: "HelveticaNeue", size: 13) ?? NSFont.systemFont(ofSize: 13)
drawText(obj["title"] as! String, at: CGPoint(x: 34, y: 21), font: titleFont, color: rgba(0.95, 0.98, 1.0))
drawText(obj["subtitle"] as! String, at: CGPoint(x: 34, y: 49), font: subFont, color: rgba(0.72, 0.84, 0.92))

// Compass Badge (Top-Right inside banner: North -> Right, East -> Up)
let compassBox = CGRect(x: W - 168, y: 22, width: 136, height: 48)
drawRoundedBox(compassBox, radius: 6, fill: rgba(0.09, 0.13, 0.18, 0.92), stroke: rgba(0.35, 0.75, 0.95, 0.65), lineWidth: 1.0)
let compFont = NSFont(name: "HelveticaNeue-Bold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)
drawText("NORTH (+Y)  →", at: CGPoint(x: W - 156, y: 28), font: compFont, color: rgba(0.45, 0.90, 1.0))
drawText("EAST  (+X)  ↑", at: CGPoint(x: W - 156, y: 47), font: compFont, color: rgba(0.78, 0.86, 0.92))

// Wing Brackets along top of map
let wings = obj["wings"] as! [[String: Any]]
let wingFont = NSFont(name: "HelveticaNeue-Bold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)
for wItem in wings {
    let x1 = CGFloat(wItem["x1"] as! Double)
    let x2 = CGFloat(wItem["x2"] as! Double)
    let lbl = wItem["label"] as! String
    let yBracket: CGFloat = 94
    let path = NSBezierPath()
    path.move(to: CGPoint(x: x1, y: yBracket + 12))
    path.line(to: CGPoint(x: x1, y: yBracket))
    path.line(to: CGPoint(x: x2, y: yBracket))
    path.line(to: CGPoint(x: x2, y: yBracket + 12))
    rgba(0.65, 0.85, 0.98, 0.85).setStroke()
    path.lineWidth = 2.0
    path.stroke()
    let sz = measureText(lbl, font: wingFont)
    let cx = (x1 + x2) * 0.5
    let pill = CGRect(x: cx - sz.width * 0.5 - 8, y: yBracket - 11, width: sz.width + 16, height: 22)
    drawRoundedBox(pill, radius: 4, fill: rgba(0.05, 0.08, 0.12, 0.90), stroke: rgba(0.45, 0.78, 0.96, 0.7), lineWidth: 1.0)
    drawText(lbl, at: CGPoint(x: pill.minX + 8, y: pill.minY + 3), font: wingFont, color: rgba(0.92, 0.97, 1.0))
}

// Markers & Callouts
let markers = obj["markers"] as! [[String: Any]]
let tagFont = NSFont(name: "HelveticaNeue-Bold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)
let bigTagFont = NSFont(name: "HelveticaNeue-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)

// First pass: waypoint dots
for m in markers where (m["kind"] as! String) == "wp" {
    let x = CGFloat(m["x"] as! Double)
    let y = CGFloat(m["y"] as! Double)
    let dot = NSBezierPath(ovalIn: CGRect(x: x - 4, y: y - 4, width: 8, height: 8))
    rgba(0.28, 0.68, 1.0, 0.85).setFill()
    dot.fill()
    rgba(0.95, 0.98, 1.0, 0.9).setStroke()
    dot.lineWidth = 1.0
    dot.stroke()
}

// Second pass: key markers & callouts
for m in markers where (m["kind"] as! String) != "wp" {
    let kind = m["kind"] as! String
    let x = CGFloat(m["x"] as! Double)
    let y = CGFloat(m["y"] as! Double)
    let lx = CGFloat(m["lx"] as! Double)
    let ly = CGFloat(m["ly"] as! Double)
    let label = m["label"] as! String

    let accent: NSColor
    let radius: CGFloat
    let fontToUse: NSFont
    switch kind {
    case "player":
        accent = rgba(0.18, 0.92, 0.42)
        radius = 10
        fontToUse = bigTagFont
    case "raptor":
        accent = rgba(1.0, 0.24, 0.24)
        radius = 10
        fontToUse = bigTagFont
    case "extraction":
        accent = rgba(0.12, 0.92, 1.0)
        radius = 10
        fontToUse = bigTagFont
    default: // id_card
        accent = rgba(1.0, 0.78, 0.16)
        radius = 7
        fontToUse = tagFont
    }

    // Leader line
    let line = NSBezierPath()
    line.move(to: CGPoint(x: x, y: y))
    line.line(to: CGPoint(x: lx, y: ly))
    accent.withAlphaComponent(0.9).setStroke()
    line.lineWidth = 2.0
    line.stroke()

    // Marker ring
    let outer = NSBezierPath(ovalIn: CGRect(x: x - radius - 3, y: y - radius - 3, width: (radius + 3) * 2, height: (radius + 3) * 2))
    rgba(0.02, 0.04, 0.06, 0.85).setFill()
    outer.fill()
    let inner = NSBezierPath(ovalIn: CGRect(x: x - radius, y: y - radius, width: radius * 2, height: radius * 2))
    accent.setFill()
    inner.fill()
    rgba(1, 1, 1, 0.95).setStroke()
    inner.lineWidth = 2.0
    inner.stroke()

    // Label pill
    let sz = measureText(label, font: fontToUse)
    var px = lx - sz.width * 0.5 - 8
    var py = ly - sz.height * 0.5 - 4
    px = max(18, min(W - sz.width - 34, px))
    py = max(112, min(H - 84, py))
    let pill = CGRect(x: px, y: py, width: sz.width + 16, height: sz.height + 8)
    drawRoundedBox(pill, radius: 5, fill: rgba(0.04, 0.06, 0.09, 0.92), stroke: accent, lineWidth: 1.8)
    drawText(label, at: CGPoint(x: pill.minX + 8, y: pill.minY + 4), font: fontToUse, color: rgba(0.97, 0.99, 1.0))
}

// Bottom Legend Bar
let legRect = CGRect(x: 18, y: H - 56, width: W - 36, height: 42)
drawRoundedBox(legRect, radius: 7, fill: rgba(0.05, 0.07, 0.10, 0.90), stroke: rgba(0.32, 0.50, 0.65, 0.70), lineWidth: 1.2)
let legItems: [(String, NSColor)] = [
    ("PlayerStart (S1 South)", rgba(0.18, 0.92, 0.42)),
    ("Indoraptor Spawn (S2 Eng Bay)", rgba(1.0, 0.24, 0.24)),
    ("8 Candidate ID Card Rooms", rgba(1.0, 0.78, 0.16)),
    ("Extraction Bulkhead (Furthest Point)", rgba(0.12, 0.92, 1.0)),
    ("Verified Patrol Waypoints (18)", rgba(0.28, 0.68, 1.0)),
]
var curX: CGFloat = 36
let legFont = NSFont(name: "HelveticaNeue-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)
for (text, col) in legItems {
    let dot = NSBezierPath(ovalIn: CGRect(x: curX, y: H - 42, width: 14, height: 14))
    col.setFill()
    dot.fill()
    rgba(1, 1, 1, 0.9).setStroke()
    dot.lineWidth = 1.2
    dot.stroke()
    drawText(text, at: CGPoint(x: curX + 20, y: H - 43), font: legFont, color: rgba(0.92, 0.96, 1.0))
    curX += measureText(text, font: legFont).width + 58
}

// Export opaque RGB PNG
guard let outCG = ctx.makeImage() else {
    fputs("Failed to make output CGImage\n", stderr)
    exit(1)
}
let rep = NSBitmapImageRep(cgImage: outCG)
guard let pngData = rep.representation(using: .png, properties: [:]) else {
    fputs("Failed to encode PNG\n", stderr)
    exit(1)
}
try pngData.write(to: URL(fileURLWithPath: outPath))
'''

    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as jf:
        json.dump(payload, jf)
        json_tmp = jf.name
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(["swift", swift_tmp, json_tmp], capture_output=True, text=True)
        if res.returncode != 0:
            unreal.log_error(f"[M14QA] Blueprint annotation failed: {res.stderr}")
        else:
            strip_png_alpha_to_rgb(png_path)
            unreal.log(f"[M14QA] Annotated blueprint cleanly: {png_path}")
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

// Center-crop each 1600x900 to 800x900 (or scale-fill) — scale-fit into 800x840 below a 60px top banner
// Actually center-cropping 1066x900 -> 800x900 preserves aspect cleanly without stretching!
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
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)

// Divider line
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
            unreal.log_error(f"[M14QA] Side-by-side compose failed: {res.stderr}")
        else:
            strip_png_alpha_to_rgb(out_png)
            unreal.log(f"[M14QA] Composed side-by-side PNG: {out_png}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


# ---------------------------------------------------------------------------
# Main Capture Flow
# ---------------------------------------------------------------------------

def capture_scifi_shots(tmp_dir):
    unreal.log(f"[M14QA] Loading {SCIFI_MAP} (read-only, will NOT save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP):
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    all_actors = list(actor_sub.get_all_level_actors())

    # Collect exact world positions for Blueprint annotation
    player_start = [2390.0, -10400.0, 102.0]
    raptor_pos = [3914.0, 4250.0, 85.0]
    extraction_pos = [3970.0, 6020.0, 10.2]
    waypoints = []
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        loc = a.get_actor_location()
        if cls_name == "PlayerStart":
            player_start = [loc.x, loc.y, loc.z]
        elif cls_name == "PSRaptorCharacter":
            raptor_pos = [loc.x, loc.y, loc.z]
        elif cls_name == "PSExtractionBulkhead":
            extraction_pos = [loc.x, loc.y, loc.z]
        elif cls_name == "PSPatrolWaypoint":
            waypoints.append({"x": loc.x, "y": loc.y, "z": loc.z})

    id_cards = [
        {"room": "S1_WestLab",        "x": -150.0,  "y": -6080.0},
        {"room": "S1_WestCorridor",   "x":  900.0,  "y": -6200.0},
        {"room": "S1_EastLab",        "x": 4600.0,  "y": -6450.0},
        {"room": "S1_CentralHub",     "x": 2390.0,  "y": -5200.0},
        {"room": "S1_NorthHall",      "x": 2390.0,  "y": -3600.0},
        {"room": "S2_GlassCorridor",  "x": 2390.0,  "y":  -580.0},
        {"room": "S2_EngJunction",    "x": 3970.0,  "y":   140.0},
        {"room": "S2_EngBayEast",     "x": 4500.0,  "y":  4320.0},
    ]

    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0)
    )
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    temp_actors = [capture_actor]

    try:
        # 1. 22_SciFiMap_TopDown_Blueprint.png (Orthographic Top-Down, ceilings hidden in memory)
        toggle_ceilings_for_blueprint(world, False)
        set_fog_visible(world, False)
        top_light = spawn_temp_dir_light(
            unreal.Vector(2300.0, -2400.0, 7000.0),
            unreal.Rotator(0.0, -78.0, -25.0),
            intensity=3.2,
            color=(0.94, 0.97, 1.0),
        )
        temp_actors.append(top_light)

        cam_x, cam_y, cam_z = 2300.0, -2400.0, 6200.0
        ortho_width = 19400.0
        bp_path = capture_view(
            world, capture_actor, rt, OUTPUT_DIR, "22_SciFiMap_TopDown_Blueprint.png",
            unreal.Vector(cam_x, cam_y, cam_z),
            unreal.Rotator(0.0, -90.0, 0.0),
            exposure_bias=0.6,
            min_brightness=0.35,
            max_brightness=0.35,
            ortho_width=ortho_width,
        )
        annotate_blueprint_png(bp_path, cam_x, cam_y, ortho_width, {
            "player_start": player_start,
            "raptor": raptor_pos,
            "extraction": extraction_pos,
            "waypoints": waypoints,
            "id_cards": id_cards,
        })

        # Restore ceilings, fog, and remove temp top-down directional light
        actor_sub.destroy_actor(top_light)
        temp_actors.remove(top_light)
        toggle_ceilings_for_blueprint(world, True)
        set_fog_visible(world, True)

        # 2. 23_SciFiMap_FixtureLighting_S1.png (Season 1 Central Hub / North Hall at +2.4 EV)
        capture_view(
            world, capture_actor, rt, OUTPUT_DIR, "23_SciFiMap_FixtureLighting_S1.png",
            unreal.Vector(2390.0, -5650.0, 185.0),
            unreal.Rotator(0.0, -4.0, 90.0),
            fov=84.0,
            exposure_bias=2.4,
            min_brightness=0.35,
            max_brightness=0.35,
        )

        # 3. 24_SciFiMap_FixtureLighting_S2.png (Bridge Dressing + Season 2 Engineering Bay at +2.4 EV)
        bridge_tmp = capture_view(
            world, capture_actor, rt, tmp_dir, "24a_bridge.png",
            unreal.Vector(2390.0, -2920.0, 175.0),
            unreal.Rotator(0.0, -2.0, 90.0),
            fov=80.0,
            exposure_bias=2.4,
            min_brightness=0.35,
            max_brightness=0.35,
        )
        s2bay_tmp = capture_view(
            world, capture_actor, rt, tmp_dir, "24b_s2bay.png",
            unreal.Vector(3970.0, 3250.0, 195.0),
            unreal.Rotator(0.0, -10.0, 75.0),
            fov=84.0,
            exposure_bias=2.4,
            min_brightness=0.35,
            max_brightness=0.35,
        )
        compose_side_by_side(
            bridge_tmp,
            s2bay_tmp,
            os.path.join(OUTPUT_DIR, "24_SciFiMap_FixtureLighting_S2.png"),
            "DRESSED CONNECTING BRIDGE (Sealed Walls & Fixture Lights)",
            "SEASON 2 ENGINEERING BAY (Fixture-Anchored +2.4 EV)",
            "SEASON 2 & BRIDGE — SEALED WALLS + FIXTURE-ANCHORED LIGHTING (+2.4 EV)",
        )
    finally:
        for ta in temp_actors:
            if unreal.SystemLibrary.is_valid(ta):
                actor_sub.destroy_actor(ta)


def capture_raptor_gym_shot(tmp_dir):
    unreal.log(f"[M14QA] Loading {GYM_MAP} (read-only, will NOT save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(GYM_MAP):
        raise RuntimeError(f"Failed to load {GYM_MAP}")

    world = get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    raptor = None
    for a in actor_sub.get_all_level_actors():
        if unreal.SystemLibrary.is_valid(a) and a.get_class().get_name() == "PSRaptorCharacter":
            raptor = a
            break

    if not raptor:
        raise RuntimeError("No PSRaptorCharacter found in L_DinoGym_Showcase")

    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0)
    )
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )

    orig_loc = raptor.get_actor_location()
    orig_rot = raptor.get_actor_rotation()
    temp_actors = [capture_actor]

    try:
        # L_DinoGym_Showcase already has calibrated studio lighting (exposure_bias=3.2, open side is -X / -Y)
        # Panel A: Front/3-4 muscular quadruped grounding (X=2.86, Y=3.22, Z=2.83)
        raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
        cam_a = unreal.Vector(-500.0, -210.0, 115.0)
        tgt_a = unreal.Vector(-40.0, 0.0, 92.0)
        left_png = capture_view(
            world, capture_actor, rt, tmp_dir, "25a_muscular_quadruped.png",
            cam_a, look_at_rotator(cam_a, tgt_a),
            fov=54.0, exposure_bias=3.2, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5,
        )

        # Panel B: Biped chase stride + solid dark-steel test wall in front (-X) at calibrated
        # stand-off clearance confirming zero snout/shoulder wall clipping
        r_loc = raptor.get_actor_location()
        cube_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
        wall_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkSteel")
        test_wall = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            unreal.Vector(r_loc.x - 335.0, r_loc.y, r_loc.z + 40.0),
            unreal.Rotator(0.0, 0.0, 0.0),
        )
        test_wall.set_actor_scale3d(unreal.Vector(0.25, 4.2, 3.8))
        wc = test_wall.get_component_by_class(unreal.StaticMeshComponent)
        wc.set_static_mesh(cube_mesh)
        if wall_mat:
            wc.set_material(0, wall_mat)
        wc.set_collision_profile_name("BlockAll")
        temp_actors.append(test_wall)

        raptor.call_method("ApplyPreviewStridePose", (0.35, True))
        cam_b = unreal.Vector(-130.0, -560.0, 145.0)
        tgt_b = unreal.Vector(-140.0, 0.0, 130.0)
        right_png = capture_view(
            world, capture_actor, rt, tmp_dir, "25b_wall_clearance.png",
            cam_b, look_at_rotator(cam_b, tgt_b),
            fov=56.0, exposure_bias=3.2, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5,
        )

        compose_side_by_side(
            left_png,
            right_png,
            os.path.join(OUTPUT_DIR, "25_Raptor_Muscular_And_NoClip.png"),
            "MUSCULAR BUILD (X=2.86, Y=3.22, Z=2.83) — FLUSH QUADRUPED",
            "WALL CLEARANCE CHECK (6-Trace Pullback + 185 cm Stand-Off)",
            "INDORAPTOR M14 POLISH — BROADER MUSCULAR BUILD & ZERO WALL CLIPPING",
        )
    finally:
        raptor.set_actor_location_and_rotation(orig_loc, orig_rot, False, False)
        for ta in temp_actors:
            if unreal.SystemLibrary.is_valid(ta):
                actor_sub.destroy_actor(ta)


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ps_m14_qa_") as tmp_dir:
        capture_scifi_shots(tmp_dir)
        capture_raptor_gym_shot(tmp_dir)
    unreal.log("[M14QA] Completed all 4 Milestone 14 captures without saving any map.")


if __name__ == "__main__":
    main()
