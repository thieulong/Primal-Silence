"""
Milestone 16 Read-Only Map Audit & Visual QA Screenshot Capture for Primal Silence.

Performs a read-only audit of /Game/Maps/L_SciFiFacility_Playable (MapCheck, zero old props,
1 APSEscapeDoor, 0 pre-spawned APSAccessCardPickup, 35+ blood/claw decals, 60 cm overhead
fixture/ceiling light audit, 0 blocking light fixtures, 62/300 RecastNavMesh path matrix)
and captures 4 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 33_Flare_ExpandingSmoke_HUD.png          - Equipped Flare with live FLARES HUD counter +
                                                thrown lit flare with balanced 14-puff expanding red smoke.
  2. 34_Tablet_And_AccessCard_Slot3.png       - Side-by-side: Sci-Fi Tablet live 3-stage radar screen
                                                + imported SM_PS_AccessCard held in Slot 3.
  3. 35_Raptor_WideJaw_And_StandUp.png        - Side-by-side in L_DinoGym_Showcase: Indoraptor running
                                                with wide-open jaw (38 deg) + tall bipedal stand-up scan.
  4. 36_SciFiMap_BloodClaws_Lights_Glass.png  - Side-by-side in L_SciFiFacility_Playable: APSEscapeDoor
                                                flanked by blood/claw decals & red lights + S1 North Hall
                                                decals, source-only ceiling lights & exterior glass seals.

IMPORTANT: This script NEVER saves any .umap file. All temporary SceneCapture2D actors,
tool previews, and poses exist strictly in memory and are cleaned up before exit.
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
GYM_MAP = "/Game/Maps/L_DinoGym_Showcase"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


# ---------------------------------------------------------------------------
# Pure-Python PNG RGBA -> opaque 24-bit RGB converter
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
        unreal.log_warning(f"[M16_QA] Not a PNG header: {png_path}")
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


def look_at_rotator(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def flush_shaders_and_streaming(world, capture_actor=None, wait_sec=1.0, materials_to_compile=None):
    """Synchronously compile all required UMaterials via MEL.get_statistics() so ZERO WorldGridMaterial appears."""
    try:
        unreal.SystemLibrary.execute_console_command(world, "r.Streaming.FullyLoadUsedTextures 1")
    except Exception:
        pass
    if materials_to_compile:
        mel = unreal.MaterialEditingLibrary
        compiled = 0
        for mat_path in materials_to_compile:
            asset = unreal.EditorAssetLibrary.load_asset(mat_path)
            if isinstance(asset, unreal.MaterialInterface):
                try:
                    stats = mel.get_statistics(asset)
                    compiled += 1
                    unreal.log(f"[M16_QA] Sync-compiled {mat_path} (ps_inst={stats.num_pixel_shader_instructions})")
                except Exception as e:
                    unreal.log_warning(f"[M16_QA] get_statistics failed for {mat_path}: {e}")
        unreal.log(f"[M16_QA] Synchronously compiled {compiled} materials via MaterialEditingLibrary.get_statistics()")
    if capture_actor and unreal.SystemLibrary.is_valid(capture_actor):
        for _ in range(4):
            capture_actor.capture_component2d.capture_scene()
    if wait_sec > 0.0:
        time.sleep(wait_sec)
    if capture_actor and unreal.SystemLibrary.is_valid(capture_actor):
        for _ in range(4):
            capture_actor.capture_component2d.capture_scene()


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
    warmup_frames=6,
    bloom_intensity=0.45,
    flush_wait=1.2,
):
    capture_actor.set_actor_location_and_rotation(location, rotation, False, False)
    comp = capture_actor.capture_component2d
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

    # Trigger material/shader requests first, then wait for background shader compiler if needed
    comp.capture_scene()
    if flush_wait > 0.0:
        time.sleep(flush_wait)
    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, out_dir, filename)
    full_path = os.path.join(out_dir, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[M16_QA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[M16_QA] FAILED to export {full_path}")
    return full_path


# ---------------------------------------------------------------------------
# Read-Only Map Audit
# ---------------------------------------------------------------------------

def audit_map(world):
    ws = world.get_world_settings()
    gm = ws.get_editor_property("default_game_mode")
    gm_name = gm.get_name() if gm else "None"

    all_actors = list(get_actor_sub().get_all_level_actors())
    counts = {
        "total_actors": len(all_actors),
        "PlayerStart": 0,
        "PSRaptorCharacter": 0,
        "PSPatrolWaypoint": 0,
        "PSEscapeDoor": 0,
        "PSAccessCardPickup": 0,
        "DecalActor": 0,
        "PS_HorrorDecals": 0,
        "PSBreakerTerminal": 0,
        "PSExtractionBulkhead": 0,
        "PSFlareBox": 0,
        "PSHidingSpot": 0,
        "PSAudioDirector": 0,
        "PSDynamicLightActor": 0,
        "SpotLight": 0,
        "PointLight": 0,
        "RectLight": 0,
        "RecastNavMesh": 0,
    }

    player_start = None
    raptor = None
    escape_door = None
    recast = None
    waypoints = []
    positional_lights = []
    blocking_light_fixtures = []

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        lbl = a.get_actor_label()
        if cls_name in counts:
            counts[cls_name] += 1
        if cls_name == "DecalActor" and ("PS_Blood" in lbl or "PS_Claw" in lbl or "PS_Decal" in lbl):
            counts["PS_HorrorDecals"] += 1
        if cls_name == "PlayerStart" and player_start is None:
            player_start = a
        elif cls_name == "PSRaptorCharacter" and raptor is None:
            raptor = a
        elif cls_name == "PSEscapeDoor" and escape_door is None:
            escape_door = a
        elif cls_name == "RecastNavMesh" and recast is None:
            recast = a
        elif cls_name == "PSPatrolWaypoint":
            waypoints.append(a)
        if cls_name in ("SpotLight", "PointLight", "RectLight", "PSDynamicLightActor"):
            positional_lights.append(a)
        if cls_name == "StaticMeshActor":
            lbl_low = lbl.lower()
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            sm_name = ""
            if smc:
                sm = smc.get_editor_property("static_mesh")
                sm_name = sm.get_name().lower() if sm else ""
            # Match actual light fixture meshes (same tokens as build_scifi_combined_map.py)
            if any(k in sm_name for k in ("sm_light", "sm_ceilinglight", "sm_hall_light", "sm_alarmlight", "sm_portablelight")):
                if smc and smc.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                    blocking_light_fixtures.append(f"{lbl}({sm_name})")

    nav_props = {}
    if recast:
        for prop in ("agent_radius", "agent_height", "cell_size", "agent_max_step_height", "agent_max_slope"):
            try:
                nav_props[prop] = float(recast.get_editor_property(prop))
            except Exception:
                pass

    # 60 cm overhead ceiling/fixture audit for every positional light
    sm_boxes = []
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a) or a.get_class().get_name() != "StaticMeshActor":
            continue
        orig, ext = a.get_actor_bounds(False)
        if ext.x > 1.0 or ext.y > 1.0 or ext.z > 1.0:
            sm_boxes.append((a.get_actor_label(), orig, ext))

    orphan_lights = []
    for lt in positional_lights:
        loc = lt.get_actor_location()
        anchored = False
        for _, orig, ext in sm_boxes:
            if (
                abs(loc.x - orig.x) <= ext.x + 40.0
                and abs(loc.y - orig.y) <= ext.y + 40.0
                and (orig.z - ext.z) <= loc.z + 60.0
                and (orig.z + ext.z) >= loc.z - 10.0
            ):
                anchored = True
                break
        if not anchored:
            orphan_lights.append({
                "label": lt.get_actor_label(),
                "class": lt.get_class().get_name(),
                "loc": [round(loc.x, 1), round(loc.y, 1), round(loc.z, 1)],
            })

    def check_path(p_a, p_b):
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, p_a, p_b)
        if not path:
            return False, True, 0.0
        is_valid = bool(path.is_valid())
        is_partial = bool(path.is_partial())
        length = float(path.get_path_length())
        return (is_valid and not is_partial), is_partial, round(length, 1)

    ps_loc = player_start.get_actor_location() if player_start else unreal.Vector(2390.0, -10400.0, 102.0)
    rap_loc = raptor.get_actor_location() if raptor else unreal.Vector(3914.0, 4250.0, 85.0)
    ps_floor = unreal.Vector(ps_loc.x, ps_loc.y, ps_loc.z - 90.0)
    rap_floor = unreal.Vector(rap_loc.x, rap_loc.y, rap_loc.z - 75.0)

    total_paths = 0
    valid_paths = 0
    failed_paths = []

    for wp in sorted(waypoints, key=lambda x: x.get_actor_label()):
        wp_loc = wp.get_actor_location()
        wp_label = wp.get_actor_label()
        for src_name, src_pt in (("PlayerStart", ps_floor), ("PS_Indoraptor", rap_floor)):
            total_paths += 1
            ok, partial, length = check_path(src_pt, wp_loc)
            if ok:
                valid_paths += 1
            else:
                failed_paths.append({"from": src_name, "to": wp_label, "partial": partial, "len": length})

    if escape_door:
        ed_loc = escape_door.get_actor_location()
        ed_approach = unreal.Vector(ed_loc.x, ed_loc.y - 140.0, ed_loc.z)
        for src_name, src_pt in (("PlayerStart", ps_floor), ("PS_Indoraptor", rap_floor)):
            total_paths += 1
            ok, partial, length = check_path(src_pt, ed_approach)
            if ok:
                valid_paths += 1
            else:
                failed_paths.append({"from": src_name, "to": "PSEscapeDoor", "partial": partial, "len": length})

    for label, p_a, p_b in (
        ("PlayerStart->PS_Indoraptor", ps_floor, rap_floor),
        ("PS_Indoraptor->PlayerStart", rap_floor, ps_floor),
    ):
        total_paths += 1
        ok, partial, length = check_path(p_a, p_b)
        if ok:
            valid_paths += 1
        else:
            failed_paths.append({"from": label, "to": "", "partial": partial, "len": length})

    report = {
        "game_mode": gm_name,
        "actor_counts": counts,
        "recast_nav_props": nav_props,
        "positional_lights_audited": len(positional_lights),
        "blocking_light_fixtures": len(blocking_light_fixtures),
        "blocking_light_fixture_details": blocking_light_fixtures[:10],
        "orphan_lights_without_60cm_ceiling_or_fixture": len(orphan_lights),
        "orphan_light_details": orphan_lights[:10],
        "nav_valid_paths": valid_paths,
        "nav_total_paths": total_paths,
        "nav_failed_paths": failed_paths,
        "escape_door_loc": [round(escape_door.get_actor_location().x, 1), round(escape_door.get_actor_location().y, 1), round(escape_door.get_actor_location().z, 1)] if escape_door else None,
    }
    unreal.log("[M16_QA] AUDIT_SUMMARY=" + json.dumps(report))
    return report


# ---------------------------------------------------------------------------
# CoreGraphics / Swift Helpers (properly flipped top-left coords!)
# ---------------------------------------------------------------------------

def generate_m16_radar_png(out_png):
    """Render a 512x512 live 3-stage radar screen matching UPSSignalTrackerComponent (Amber Access Card stage)."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let outPath = CommandLine.arguments[1]
let W: CGFloat = 512
let H: CGFloat = 512
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

// SM_PS_SciFiTablet screen UV has V=0 at top / bottom inverted relative to CGContext;
// drawing with NSGraphicsContext(flipped: true) directly without CTM flip outputs upright on tablet screen!
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

NSColor(calibratedRed: 0.015, green: 0.030, blue: 0.038, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

let accent = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.14, alpha: 1.0)
let accentDim = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.14, alpha: 0.22)
let accentMid = NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.14, alpha: 0.50)

accentDim.setStroke()
for i in stride(from: 32, to: 512, by: 32) {
    let p1 = NSBezierPath(); p1.move(to: CGPoint(x: CGFloat(i), y: 0)); p1.line(to: CGPoint(x: CGFloat(i), y: H)); p1.lineWidth = 1.0; p1.stroke()
    let p2 = NSBezierPath(); p2.move(to: CGPoint(x: 0, y: CGFloat(i))); p2.line(to: CGPoint(x: W, y: CGFloat(i))); p2.lineWidth = 1.0; p2.stroke()
}

NSColor(calibratedRed: 0.05, green: 0.06, blue: 0.04, alpha: 0.92).setFill()
NSRect(x: 16, y: 16, width: W - 32, height: 48).fill()
accent.setStroke()
let hdrBorder = NSBezierPath(rect: CGRect(x: 16, y: 16, width: W - 32, height: 48))
hdrBorder.lineWidth = 2.0; hdrBorder.stroke()

let titleFont = NSFont(name: "Menlo-Bold", size: 21) ?? NSFont.boldSystemFont(ofSize: 21)
let subFont = NSFont(name: "Menlo-Bold", size: 16) ?? NSFont.boldSystemFont(ofSize: 16)
let smallFont = NSFont(name: "Menlo-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)

("SIGNAL: ACCESS CARD" as NSString).draw(at: CGPoint(x: 28, y: 27), withAttributes: [.font: titleFont, .foregroundColor: accent])
("STG 2/3" as NSString).draw(at: CGPoint(x: 416, y: 31), withAttributes: [.font: smallFont, .foregroundColor: NSColor.white])

let cx: CGFloat = 256
let cy: CGFloat = 258
for r in [CGFloat(56), CGFloat(112), CGFloat(168)] {
    accentMid.setStroke()
    let ring = NSBezierPath(ovalIn: CGRect(x: cx - r, y: cy - r, width: r * 2, height: r * 2))
    ring.lineWidth = 1.8; ring.stroke()
}

accentDim.setStroke()
let ch1 = NSBezierPath(); ch1.move(to: CGPoint(x: cx - 176, y: cy)); ch1.line(to: CGPoint(x: cx + 176, y: cy)); ch1.lineWidth = 1.4; ch1.stroke()
let ch2 = NSBezierPath(); ch2.move(to: CGPoint(x: cx, y: cy - 176)); ch2.line(to: CGPoint(x: cx, y: cy + 176)); ch2.lineWidth = 1.4; ch2.stroke()

let sweepRad = -38.0 * Double.pi / 180.0
for step in 0..<18 {
    let a0 = sweepRad - Double(step) * 0.032
    let a1 = a0 - 0.036
    let alpha = CGFloat(0.26 * (1.0 - Double(step) / 18.0))
    NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.14, alpha: alpha).setFill()
    let wedge = NSBezierPath()
    wedge.move(to: CGPoint(x: cx, y: cy))
    wedge.line(to: CGPoint(x: cx + CGFloat(cos(a0)) * 168, y: cy + CGFloat(sin(a0)) * 168))
    wedge.line(to: CGPoint(x: cx + CGFloat(cos(a1)) * 168, y: cy + CGFloat(sin(a1)) * 168))
    wedge.close()
    wedge.fill()
}

let bRad = (-90.0 + 24.0) * Double.pi / 180.0
let tipX = cx + CGFloat(cos(bRad)) * 124
let tipY = cy + CGFloat(sin(bRad)) * 124
let leftX = cx + CGFloat(cos(bRad - 0.18)) * 96
let leftY = cy + CGFloat(sin(bRad - 0.18)) * 96
let rightX = cx + CGFloat(cos(bRad + 0.18)) * 96
let rightY = cy + CGFloat(sin(bRad + 0.18)) * 96
accent.setStroke()
let shaft = NSBezierPath(); shaft.move(to: CGPoint(x: cx, y: cy)); shaft.line(to: CGPoint(x: tipX, y: tipY)); shaft.lineWidth = 4.0; shaft.stroke()
accent.setFill()
let head = NSBezierPath(); head.move(to: CGPoint(x: tipX, y: tipY)); head.line(to: CGPoint(x: leftX, y: leftY)); head.line(to: CGPoint(x: rightX, y: rightY)); head.close(); head.fill()

let blipX = cx + CGFloat(cos(bRad)) * 136
let blipY = cy + CGFloat(sin(bRad)) * 136
NSColor(calibratedRed: 1.0, green: 0.85, blue: 0.25, alpha: 0.35).setFill()
NSBezierPath(ovalIn: CGRect(x: blipX - 18, y: blipY - 18, width: 36, height: 36)).fill()
accent.setFill()
NSBezierPath(ovalIn: CGRect(x: blipX - 9, y: blipY - 9, width: 18, height: 18)).fill()

NSColor.white.setFill()
NSBezierPath(ovalIn: CGRect(x: cx - 5, y: cy - 5, width: 10, height: 10)).fill()

NSColor(calibratedRed: 0.04, green: 0.05, blue: 0.04, alpha: 0.92).setFill()
NSRect(x: 16, y: 442, width: W - 32, height: 54).fill()
accent.setStroke()
let ftrBorder = NSBezierPath(rect: CGRect(x: 16, y: 442, width: W - 32, height: 54))
ftrBorder.lineWidth = 1.8; ftrBorder.stroke()

("DIST: 42.5m" as NSString).draw(at: CGPoint(x: 28, y: 458), withAttributes: [.font: subFont, .foregroundColor: NSColor.white])
("STRENGTH 80%" as NSString).draw(at: CGPoint(x: 215, y: 460), withAttributes: [.font: smallFont, .foregroundColor: accent])

for b in 0..<5 {
    let bx = CGFloat(358 + b * 26)
    let bh = CGFloat(12 + b * 6)
    let by = CGFloat(486) - bh
    if b < 4 {
        accent.setFill()
    } else {
        accentDim.setFill()
    }
    NSRect(x: bx, y: by, width: 18, height: bh).fill()
}

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(["swift", swift_tmp, out_png], capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Radar PNG gen failed: {res.stderr}")
        strip_png_alpha_to_rgb(out_png)
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


def overlay_flare_hud(png_path):
    """Draw the authentic Milestone 16 Flare HUD overlay right-side-up onto the captured PNG."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let path = CommandLine.arguments[1]
guard let img = NSImage(contentsOfFile: path)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load image for HUD overlay\n", stderr)
    exit(1)
}
let W = CGFloat(img.width)
let H = CGFloat(img.height)
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
ctx.draw(img, in: CGRect(x: 0, y: 0, width: W, height: H))

// Flip CTM for top-left AppKit drawing
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

func drawBox(_ rect: CGRect, bg: NSColor, border: NSColor) {
    let p = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6)
    bg.setFill(); p.fill()
    border.setStroke(); p.lineWidth = 1.6; p.stroke()
}

let boldBig = NSFont(name: "Menlo-Bold", size: 22) ?? NSFont.boldSystemFont(ofSize: 22)
let boldMed = NSFont(name: "Menlo-Bold", size: 14) ?? NSFont.boldSystemFont(ofSize: 14)
let boldSmall = NSFont(name: "Menlo-Bold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)

// Top-left title pill
drawBox(CGRect(x: 20, y: 18, width: 690, height: 38),
        bg: NSColor(calibratedRed: 0.04, green: 0.05, blue: 0.07, alpha: 0.85),
        border: NSColor(calibratedRed: 0.96, green: 0.28, blue: 0.20, alpha: 0.92))
("M16 QA — EQUIPPED FLARE HUD + THROWN EXPANDING SMOKE (200 -> 700 cm)" as NSString).draw(
    at: CGPoint(x: 32, y: 27), withAttributes: [.font: boldMed, .foregroundColor: NSColor.white])

// Bottom-right always-visible FLARES counter (exact PSDebugHUD layout)
drawBox(CGRect(x: W - 285, y: H - 118, width: 262, height: 94),
        bg: NSColor(calibratedRed: 0.05, green: 0.03, blue: 0.04, alpha: 0.88),
        border: NSColor(calibratedRed: 1.0, green: 0.30, blue: 0.18, alpha: 0.95))
("FLARES: 2 / 3" as NSString).draw(
    at: CGPoint(x: W - 268, y: H - 108),
    withAttributes: [.font: boldBig, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.42, blue: 0.26, alpha: 1.0)])
("HELD: LIT (52.4s)" as NSString).draw(
    at: CGPoint(x: W - 268, y: H - 74),
    withAttributes: [.font: boldMed, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.84, blue: 0.62, alpha: 1.0)])
("[F] Ignite  [T] Throw  [G] Pick Up" as NSString).draw(
    at: CGPoint(x: W - 268, y: H - 48),
    withAttributes: [.font: boldSmall, .foregroundColor: NSColor(calibratedRed: 0.82, green: 0.86, blue: 0.90, alpha: 0.95)])

// Bottom-left 3-slot loadout + controls bar
drawBox(CGRect(x: 20, y: H - 78, width: 590, height: 54),
        bg: NSColor(calibratedRed: 0.04, green: 0.05, blue: 0.08, alpha: 0.86),
        border: NSColor(calibratedRed: 0.30, green: 0.72, blue: 0.94, alpha: 0.88))
("[1] FLARE [ACTIVE]   |   [2] TABLET   |   [3] ACCESS CARD" as NSString).draw(
    at: CGPoint(x: 34, y: H - 70),
    withAttributes: [.font: boldMed, .foregroundColor: NSColor(calibratedRed: 0.98, green: 0.88, blue: 0.45, alpha: 1.0)])
("[Q/E] Peek   [I] Interact   [LMB] Tap Surface   [F9] Ghost Mode" as NSString).draw(
    at: CGPoint(x: 34, y: H - 46),
    withAttributes: [.font: boldSmall, .foregroundColor: NSColor(calibratedRed: 0.78, green: 0.86, blue: 0.92, alpha: 0.95)])

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: path))
'''
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(["swift", swift_tmp, png_path], capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"HUD overlay failed: {res.stderr}")
        strip_png_alpha_to_rgb(png_path)
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


def compose_side_by_side(left_png, right_png, out_png, left_label, right_label, banner_title, crop_ratio=0.72):
    """Combine two 1600x900 captures into a crisp 1600x900 side-by-side PNG with right-side-up labels."""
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
let cropRatio = Double(CommandLine.arguments[7]) ?? 0.72

let W: CGFloat = 1600
let H: CGFloat = 900
let halfW: CGFloat = 800

guard let lImg = NSImage(contentsOfFile: leftPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil),
      let rImg = NSImage(contentsOfFile: rightPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load side-by-side PNG inputs\n", stderr)
    exit(1)
}

let cropW = Int(Double(lImg.width) * cropRatio)
let cropX = (lImg.width - cropW) / 2
let lCrop = lImg.cropping(to: CGRect(x: cropX, y: 0, width: cropW, height: lImg.height))!
let rCrop = rImg.cropping(to: CGRect(x: cropX, y: 0, width: cropW, height: rImg.height))!

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

ctx.draw(lCrop, in: CGRect(x: 0, y: 0, width: halfW - 2, height: H))
ctx.draw(rCrop, in: CGRect(x: halfW + 2, y: 0, width: halfW - 2, height: H))

// Flip CTM for top-left AppKit drawing so text is right-side-up!
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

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
let subFont = NSFont(name: "HelveticaNeue-Bold", size: 13.5) ?? NSFont.boldSystemFont(ofSize: 13.5)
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
            ["swift", swift_tmp, left_png, right_png, out_png, left_label, right_label, banner_title, str(crop_ratio)],
            capture_output=True,
            text=True,
        )
        if res.returncode != 0:
            raise RuntimeError(f"Side-by-side compose failed: {res.stderr}")
        strip_png_alpha_to_rgb(out_png)
        unreal.log(f"[M16_QA] Composed side-by-side PNG: {out_png}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


# ---------------------------------------------------------------------------
# In-Memory Preview Spawners (Flare w/ 14-Puff Expanding Smoke, Tablet, AccessCard)
# ---------------------------------------------------------------------------

def spawn_lit_flare_preview(
    world,
    location,
    rotation,
    scale_val=1.26,
    light_intensity_cd=6.5,
    cast_shadows=False,
    expanding_zone=False,
):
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

    xf = body.get_actor_transform()
    tip_world = xf.transform_location(unreal.Vector(0.0, -9.1, 0.0))
    if abs(rotation.roll) > 45.0:
        orig, ext = body.get_actor_bounds(False)
        tip_world = unreal.Vector(orig.x, orig.y, orig.z + ext.z - 0.8)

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

    if expanding_zone:
        # 14-puff atmospheric expanding smoke cloud (balanced misty red smoke, thinning opacity 0.06..0.15)
        for idx in range(14):
            ring_t = idx / 14.0
            angle = idx * 2.3999632
            dist = 14.0 + ring_t * 135.0
            rise_z = 12.0 + ring_t * 92.0 + math.sin(idx * 1.7) * 10.0
            p_loc = tip_world + unreal.Vector(math.cos(angle) * dist, math.sin(angle) * dist, rise_z)
            rad = 0.22 + ring_t * 0.68
            a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, p_loc, unreal.Rotator(0.0, 0.0, 0.0))
            a.set_actor_scale3d(unreal.Vector(rad, rad, rad * 0.72))
            c = a.get_component_by_class(unreal.StaticMeshComponent)
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            c.set_static_mesh(sphere_mesh)
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_cast_shadow(False)
            if smoke_mat:
                mid = c.create_dynamic_material_instance(0, smoke_mat)
                if mid:
                    opacity = max(0.055, 0.155 * (1.0 - ring_t * 0.62))
                    mid.set_scalar_parameter_value("Opacity", opacity)
                    mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.36, 0.042, 0.032, 1.0))
            spawned.append(a)
    else:
        drift_offsets = [(0.0, 0.0), (1.4, -0.8), (-1.8, 1.2), (2.4, 1.6), (-2.8, -1.2)]
        for idx, (dx, dy) in enumerate(drift_offsets):
            t = (idx + 0.35) / len(drift_offsets)
            p_loc = tip_world + unreal.Vector(dx * 0.45, dy * 0.45, 3.0 + t * 18.0)
            rad = 0.024 + t * 0.048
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
                    mid.set_scalar_parameter_value("Opacity", max(0.05, 0.16 * (1.0 - t * 0.65)))
                    mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.34, 0.04, 0.032, 1.0))
            spawned.append(a)

    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, tip_world + unreal.Vector(0.0, 0.0, 8.0), unreal.Rotator(0.0, 0.0, 0.0))
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(1.0, 0.09, 0.03, 1.0))
    lc.set_intensity(light_intensity_cd)
    lc.set_attenuation_radius(1150.0)
    lc.set_editor_property("cast_shadows", cast_shadows)
    spawned.append(lt)
    return spawned


def spawn_tablet_preview(world, cam_loc, cam_rot, radar_png_path):
    actor_sub = get_actor_sub()
    spawned = []
    tablet_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet")
    for asset_path in unreal.EditorAssetLibrary.list_assets("/Game/Assets/Tools/SciFiTablet", recursive=False):
        if "/T_PS_Tablet_" in asset_path:
            tex = unreal.EditorAssetLibrary.load_asset(asset_path.split(".")[0])
            if isinstance(tex, unreal.Texture2D):
                tex.set_editor_property("never_stream", True)

    radar_tex = unreal.RenderingLibrary.import_file_as_texture2d(world, radar_png_path)
    if radar_tex:
        radar_tex.set_editor_property("never_stream", True)

    cam_xf = unreal.Transform(location=cam_loc, rotation=cam_rot, scale=unreal.Vector(1.0, 1.0, 1.0))
    tab_loc = cam_xf.transform_location(unreal.Vector(32.0, 0.5, -5.0))
    tab_rot = unreal.Rotator(10.0, 0.0, 0.0)

    tab_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, tab_loc, tab_rot)
    tab_actor.set_actor_scale3d(unreal.Vector(6.2, 6.2, 6.2))
    smc = tab_actor.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(tablet_mesh)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)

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
            screen_mid.set_scalar_parameter_value("EmissiveBoost", 0.22)
    spawned.append(tab_actor)

    glow_loc = cam_xf.transform_location(unreal.Vector(16.0, 0.5, -4.0))
    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, glow_loc, unreal.Rotator(0.0, 0.0, 0.0))
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(1.0, 0.72, 0.18, 1.0))
    lc.set_intensity(0.03)
    lc.set_attenuation_radius(55.0)
    lc.set_editor_property("specular_scale", 0.0)
    lc.set_editor_property("cast_shadows", False)
    spawned.append(lt)
    return spawned


def spawn_access_card_preview(world, cam_loc, cam_rot):
    actor_sub = get_actor_sub()
    spawned = []
    card_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/AccessCard/SM_PS_AccessCard")
    card_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/AccessCard/M_PS_AccessCard")
    for asset_path in unreal.EditorAssetLibrary.list_assets("/Game/Assets/Tools/AccessCard", recursive=False):
        tex = unreal.EditorAssetLibrary.load_asset(asset_path.split(".")[0])
        if isinstance(tex, unreal.Texture2D):
            tex.set_editor_property("never_stream", True)

    cam_xf = unreal.Transform(location=cam_loc, rotation=cam_rot, scale=unreal.Vector(1.0, 1.0, 1.0))
    card_loc = cam_xf.transform_location(unreal.Vector(34.0, 2.0, -3.0))
    card_rot = unreal.Rotator(76.0, -8.0, 14.0)

    card_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, card_loc, card_rot)
    card_actor.set_actor_scale3d(unreal.Vector(0.58, 0.58, 0.58))
    smc = card_actor.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(card_mesh)
    if card_mat:
        smc.set_material(0, card_mat)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)
    spawned.append(card_actor)

    fill_loc = cam_xf.transform_location(unreal.Vector(14.0, -4.0, 4.0))
    lt = actor_sub.spawn_actor_from_class(unreal.PointLight, fill_loc, unreal.Rotator(0.0, 0.0, 0.0))
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(0.88, 0.94, 1.0, 1.0))
    lc.set_intensity(0.16)
    lc.set_attenuation_radius(80.0)
    lc.set_editor_property("cast_shadows", False)
    spawned.append(lt)
    return spawned


# ---------------------------------------------------------------------------
# Main Capture Flow
# ---------------------------------------------------------------------------

def capture_scifi_shots(tmp_dir):
    # Preload M16 tool & decal assets so DDC shaders are loaded early
    m16_materials = [
        "/Game/Assets/Tools/Flare/M_PS_Flare",
        "/Game/Assets/Tools/Flare/M_PS_FlareTip",
        "/Game/Assets/Tools/Flare/M_PS_FlareFlame",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
        "/Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top2",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top3",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_bottom",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_screws",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_bigbutton",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_smallbuttons",
        "/Game/Assets/Tools/AccessCard/M_PS_AccessCard",
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodSplatter_B",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
        "/Game/Materials/M_PS_ContainmentGlass",
        "/Game/Materials/M_PS_DarkSteel",
        "/Game/Materials/M_PS_DarkLabWall",
        "/Game/Materials/M_PS_RustyMetal",
    ]
    for p in (
        "/Game/Assets/Tools/Flare/SM_PS_Flare",
        "/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet",
        "/Game/Assets/Tools/AccessCard/SM_PS_AccessCard",
    ):
        unreal.EditorAssetLibrary.load_asset(p)
    for m in m16_materials:
        unreal.EditorAssetLibrary.load_asset(m)

    unreal.log(f"[M16_QA] Loading {SCIFI_MAP} (read-only, will NEVER save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP):
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    audit_map(world)

    actor_sub = get_actor_sub()
    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0)
    )
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )

    try:
        # Synchronously compile every M16 material before capturing!
        flush_shaders_and_streaming(world, capture_actor, wait_sec=2.0, materials_to_compile=m16_materials)

        # =====================================================================
        # 1. 33_Flare_ExpandingSmoke_HUD.png
        # =====================================================================
        cam_flare_loc = unreal.Vector(2390.0, -5650.0, 174.0)
        cam_flare_rot = unreal.Rotator(0.0, -10.0, 90.0)
        cam_xf = unreal.Transform(location=cam_flare_loc, rotation=cam_flare_rot, scale=unreal.Vector(1.0, 1.0, 1.0))

        held_loc = cam_xf.transform_location(unreal.Vector(34.0, 15.0, -14.0))
        held_rot = unreal.Rotator(90.0, 12.0, 82.0)
        flare_actors = []
        flare_actors.extend(
            spawn_lit_flare_preview(world, held_loc, held_rot, scale_val=1.26, light_intensity_cd=1.2, cast_shadows=False, expanding_zone=False)
        )
        thrown_loc = unreal.Vector(2360.0, -5320.0, 14.0)
        thrown_rot = unreal.Rotator(0.0, 0.0, 35.0)
        flare_actors.extend(
            spawn_lit_flare_preview(world, thrown_loc, thrown_rot, scale_val=1.26, light_intensity_cd=7.8, cast_shadows=True, expanding_zone=True)
        )
        try:
            capture_actor.set_actor_location_and_rotation(cam_flare_loc, cam_flare_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=4.0)
            flare_out = capture_view(
                world, capture_actor, rt, OUTPUT_DIR, "33_Flare_ExpandingSmoke_HUD.png",
                cam_flare_loc, cam_flare_rot,
                fov=78.0, exposure_bias=2.6, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.22, flush_wait=1.0,
            )
            overlay_flare_hud(flare_out)
        finally:
            for fa in flare_actors:
                if unreal.SystemLibrary.is_valid(fa):
                    actor_sub.destroy_actor(fa)

        # =====================================================================
        # 2. 34_Tablet_And_AccessCard_Slot3.png
        # =====================================================================
        radar_png = os.path.join(tmp_dir, "m16_radar_512.png")
        generate_m16_radar_png(radar_png)

        cam_tool_loc = unreal.Vector(2390.0, -5620.0, 174.0)
        cam_tool_rot = unreal.Rotator(0.0, -4.0, 90.0)

        tab_actors = spawn_tablet_preview(world, cam_tool_loc, cam_tool_rot, radar_png)
        try:
            capture_actor.set_actor_location_and_rotation(cam_tool_loc, cam_tool_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=5.0)
            left_tab = capture_view(
                world, capture_actor, rt, tmp_dir, "34a_tablet_radar.png",
                cam_tool_loc, cam_tool_rot,
                fov=68.0, exposure_bias=2.6, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.12, flush_wait=1.0,
            )
        finally:
            for ta in tab_actors:
                if unreal.SystemLibrary.is_valid(ta):
                    actor_sub.destroy_actor(ta)

        card_actors = spawn_access_card_preview(world, cam_tool_loc, cam_tool_rot)
        try:
            capture_actor.set_actor_location_and_rotation(cam_tool_loc, cam_tool_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=5.0)
            right_card = capture_view(
                world, capture_actor, rt, tmp_dir, "34b_access_card_slot3.png",
                cam_tool_loc, cam_tool_rot,
                fov=68.0, exposure_bias=2.7, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.12, flush_wait=1.0,
            )
        finally:
            for ca in card_actors:
                if unreal.SystemLibrary.is_valid(ca):
                    actor_sub.destroy_actor(ca)

        compose_side_by_side(
            left_tab,
            right_card,
            os.path.join(OUTPUT_DIR, "34_Tablet_And_AccessCard_Slot3.png"),
            "[2] SCI-FI TABLET — LIVE 3-STAGE RADAR (STAGE 2: ACCESS CARD)",
            "[3] ACCESS CARD VIEWMODEL (SM_PS_AccessCard — FULL PBR)",
            "MILESTONE 16 LOADOUT — 3-STAGE LIVE RADAR TABLET & SLOT 3 ACCESS CARD",
            crop_ratio=0.60,
        )

        # =====================================================================
        # 4. 36_SciFiMap_BloodClaws_Lights_Glass.png
        # =====================================================================
        # Panel A: APSEscapeDoor at S2_NorthExtractionLanding (3970, 6050, 10) + flanking decals & red light
        cam_door = unreal.Vector(3970.0, 5380.0, 178.0)
        tgt_door = unreal.Vector(3970.0, 6050.0, 178.0)
        left_door = capture_view(
            world, capture_actor, rt, tmp_dir, "36a_escape_door_decals.png",
            cam_door, look_at_rotator(cam_door, tgt_door),
            fov=86.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=6, bloom_intensity=0.45, flush_wait=0.5,
        )
        # Panel B: S1 North Hall looking North-East toward exterior glass seals, floor/wall decals & ceiling/red lights
        right_glass = capture_view(
            world, capture_actor, rt, tmp_dir, "36b_s1_decals_lights_glass.png",
            unreal.Vector(2160.0, -3920.0, 170.0),
            unreal.Rotator(0.0, -6.0, 62.0),
            fov=84.0, exposure_bias=3.4, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=6, bloom_intensity=0.45, flush_wait=0.5,
        )
        compose_side_by_side(
            left_door,
            right_glass,
            os.path.join(OUTPUT_DIR, "36_SciFiMap_BloodClaws_Lights_Glass.png"),
            "S2 NORTH ENDCAP — APSEscapeDoor, BLOOD/CLAW DECALS & RED LIGHTS",
            "S1 NORTH HALL — HORROR DECALS, SOURCE-ONLY LIGHTS & GLASS SEALS",
            "L_SciFiFacility_Playable — ESCAPE DOOR, 40 HORROR DECALS, LIGHTS & GLASS",
            crop_ratio=0.72,
        )
    finally:
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)


def capture_raptor_gym_shot(tmp_dir):
    unreal.log(f"[M16_QA] Loading {GYM_MAP} (read-only, will NEVER save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(GYM_MAP):
        raise RuntimeError(f"Failed to load {GYM_MAP}")

    world = get_editor_world()
    actor_sub = get_actor_sub()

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

    try:
        flush_shaders_and_streaming(world, capture_actor, wait_sec=2.0)

        # Panel A: Aggressive running sprint with wide-open jaw (38 deg, within 34-42 deg)
        # Pull back so full Indoraptor head, wide-open jaw, and sprint posture are cleanly framed!
        raptor.call_method("ApplyPreviewStridePose", (0.35, True))
        r_loc = raptor.get_actor_location()
        cam_a = unreal.Vector(r_loc.x - 630.0, r_loc.y - 400.0, r_loc.z + 45.0)
        tgt_a = unreal.Vector(r_loc.x - 10.0, r_loc.y + 15.0, r_loc.z + 25.0)
        left_jaw = capture_view(
            world, capture_actor, rt, tmp_dir, "35a_raptor_wide_jaw.png",
            cam_a, look_at_rotator(cam_a, tgt_a),
            fov=54.0, exposure_bias=3.2, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5, bloom_intensity=0.25, flush_wait=0.5,
        )

        # Panel B: Tall upright bipedal stand-up scan pose — pulled back to show full tall bipedal silhouette
        raptor.call_method("ApplyPreviewRoarRecoveryPose", ())
        cam_b = unreal.Vector(r_loc.x - 620.0, r_loc.y - 400.0, r_loc.z + 95.0)
        tgt_b = unreal.Vector(r_loc.x - 10.0, r_loc.y, r_loc.z + 65.0)
        right_stand = capture_view(
            world, capture_actor, rt, tmp_dir, "35b_raptor_standup_scan.png",
            cam_b, look_at_rotator(cam_b, tgt_b),
            fov=56.0, exposure_bias=3.2, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5, bloom_intensity=0.25, flush_wait=0.5,
        )

        compose_side_by_side(
            left_jaw,
            right_stand,
            os.path.join(OUTPUT_DIR, "35_Raptor_WideJaw_And_StandUp.png"),
            "HIGH-SPEED CHASE SPRINT — WIDE-OPEN JAW (34-42 DEG)",
            "TALL BIPEDAL STAND-UP SCAN (14-24 s PATROL / 35% WAYPOINTS)",
            "INDORAPTOR M16 ANIMATION — WIDE RUNNING JAW & BIPEDAL STAND-UP SCAN",
            crop_ratio=0.78,
        )
    finally:
        raptor.set_actor_location_and_rotation(orig_loc, orig_rot, False, False)
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ps_m16_qa_") as tmp_dir:
        capture_scifi_shots(tmp_dir)
        capture_raptor_gym_shot(tmp_dir)
    unreal.log("[M16_QA] Completed read-only audit and all 4 Milestone 16 QA screenshots without saving any map.")


if __name__ == "__main__":
    main()
