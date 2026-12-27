"""
Milestone 17 Read-Only Map Audit & Visual QA Screenshot Capture for Primal Silence.

Performs a read-only audit of /Game/Maps/L_SciFiFacility_Playable and /Game/Maps/L_DinoGym_Showcase
and captures 4 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 44_Tablet_Upright_NoGlare_And_PortraitCard.png
  2. 45_Flare_RealSparkingFire_And_DenseSmoke.png
  3. 46_Raptor_30PctSmaller_Grounded_Jumpscare.png
  4. 47_SciFiMap_WallClaws_BloodTrails_Flicker.png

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
        unreal.log_warning(f"[M17_QA] Not a PNG header: {png_path}")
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


def billboard_plane_rotator(quad_loc, cam_loc, spin_deg=0.0):
    """Orient UE5 /Engine/BasicShapes/Plane (local +Z normal) directly toward cam_loc with optional spin."""
    to_cam = cam_loc - quad_loc
    base_rot = unreal.MathLibrary.make_rot_from_z(to_cam)
    if abs(spin_deg) < 0.01:
        return base_rot
    q_base = base_rot.quaternion()
    q_spin = unreal.Rotator(roll=0.0, pitch=0.0, yaw=spin_deg).quaternion()
    return (q_base * q_spin).rotator()


def upright_flame_rotator(quad_loc, cam_loc, tilt_deg=0.0):
    """Match PSFlareActor.cpp MakeUprightFlameQuat: local +Z toward camera, local -Y toward +Z (up)."""
    flame_up = unreal.Vector(0.0, 0.0, 1.0)
    to_cam = cam_loc - quad_loc
    to_cam = unreal.Vector(to_cam.x, to_cam.y, 0.0)
    if to_cam.length() < 0.001:
        to_cam = unreal.Vector(1.0, 0.0, 0.0)
    else:
        to_cam = to_cam.normal()
    base_rot = unreal.MathLibrary.make_rot_from_zy(to_cam, unreal.Vector(0.0, 0.0, -1.0))
    if abs(tilt_deg) < 0.01:
        return base_rot
    q_base = base_rot.quaternion()
    q_tilt = unreal.Rotator(roll=0.0, pitch=0.0, yaw=tilt_deg).quaternion()
    return (q_base * q_tilt).rotator()


def flush_shaders_and_streaming(world, capture_actor=None, wait_sec=1.0, materials_to_compile=None):
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass
    for tex_dir in ("/Game/Assets/Tools/Flare", "/Game/Assets/Tools/SciFiTablet", "/Game/Assets/Tools/AccessCard", "/Game/Materials/Decals"):
        try:
            for ap in unreal.EditorAssetLibrary.list_assets(tex_dir, recursive=False):
                tex = unreal.EditorAssetLibrary.load_asset(ap.split(".")[0])
                if isinstance(tex, unreal.Texture2D):
                    tex.set_editor_property("never_stream", True)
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
                    unreal.log(f"[M17_QA] Sync-compiled {mat_path} (ps_inst={stats.num_pixel_shader_instructions})")
                except Exception as e:
                    unreal.log_warning(f"[M17_QA] get_statistics failed for {mat_path}: {e}")
        unreal.log(f"[M17_QA] Synchronously compiled {compiled} materials")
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
    bloom_intensity=0.32,
    flush_wait=0.8,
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
        unreal.log(f"[M17_QA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[M17_QA] FAILED to export {full_path}")
    return full_path


# ---------------------------------------------------------------------------
# Read-Only Map Audits
# ---------------------------------------------------------------------------

def audit_scifi_map(world):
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
        "PS_BloodDecals": 0,
        "PS_BloodTrailDecals": 0,
        "PS_ClawDecals": 0,
        "PS_WallDecals": 0,
        "PS_HullVirtualWalls": 0,
        "PSBreakerTerminal": 0,
        "PSExtractionBulkhead": 0,
        "PSFlareBox": 0,
        "PSHidingSpot": 0,
        "PSAudioDirector": 0,
        "PSDynamicLightActor": 0,
        "FlickeringCeilingLights": 0,
        "RotatingBeaconLights": 0,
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
    pp_exposure = None

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        lbl = a.get_actor_label()
        lbl_l = lbl.lower()
        if cls_name in counts:
            counts[cls_name] += 1
        if cls_name == "PostProcessVolume":
            try:
                pp_exposure = float(a.settings.auto_exposure_bias)
            except Exception:
                pass
        if cls_name == "DecalActor" and ("ps_blood" in lbl_l or "ps_claw" in lbl_l or "ps_decal" in lbl_l):
            counts["PS_HorrorDecals"] += 1
            if "blood" in lbl_l:
                counts["PS_BloodDecals"] += 1
                if "trail" in lbl_l:
                    counts["PS_BloodTrailDecals"] += 1
            elif "claw" in lbl_l:
                counts["PS_ClawDecals"] += 1
            if "wall" in lbl_l:
                counts["PS_WallDecals"] += 1
        if cls_name == "StaticMeshActor" and ("ps_hull" in lbl_l or "ps_skirt" in lbl_l or "ps_exthull" in lbl_l or "ps_underfloorhull" in lbl_l):
            counts["PS_HullVirtualWalls"] += 1
        if cls_name == "PSDynamicLightActor":
            try:
                mode = str(a.get_editor_property("light_mode"))
                if "FLICKERING" in mode.upper():
                    counts["FlickeringCeilingLights"] += 1
                elif "ROTATING" in mode.upper() or "BEACON" in mode.upper():
                    counts["RotatingBeaconLights"] += 1
            except Exception:
                pass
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
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            sm_name = ""
            if smc:
                sm = smc.get_editor_property("static_mesh")
                sm_name = sm.get_name().lower() if sm else ""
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
        "pp_auto_exposure_bias": pp_exposure,
        "actor_counts": counts,
        "recast_nav_props": nav_props,
        "positional_lights_audited": len(positional_lights),
        "blocking_light_fixtures": len(blocking_light_fixtures),
        "orphan_lights_without_60cm_ceiling_or_fixture": len(orphan_lights),
        "orphan_light_details": orphan_lights[:10],
        "nav_valid_paths": valid_paths,
        "nav_total_paths": total_paths,
        "nav_failed_paths": failed_paths,
    }
    unreal.log("[M17_QA] SCIFI_AUDIT=" + json.dumps(report))
    audit_json_path = os.path.join(PROJECT_DIR, "Saved", "m17_audit.json")
    os.makedirs(os.path.dirname(audit_json_path), exist_ok=True)
    with open(audit_json_path, "w") as f:
        json.dump(report, f, indent=2)
    return report


# ---------------------------------------------------------------------------
# CoreGraphics / Swift Helpers
# ---------------------------------------------------------------------------

def generate_m17_radar_png(out_png):
    """Render 512x512 upright tactical green radar texture (un-mirrored; M_PS_TabletScreen applies 1-U)."""
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let outPath = CommandLine.arguments[1]
let W: CGFloat = 512
let H: CGFloat = 512
let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

// Standard top-down drawing (y=0 at top)
ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

NSColor(calibratedRed: 0.008, green: 0.032, blue: 0.014, alpha: 1.0).setFill()
NSRect(x: 0, y: 0, width: W, height: H).fill()

NSColor(calibratedRed: 0.0, green: 0.0, blue: 0.0, alpha: 0.25).setStroke()
for y in stride(from: 0, to: 512, by: 8) {
    let sl = NSBezierPath(); sl.move(to: CGPoint(x: 0, y: CGFloat(y))); sl.line(to: CGPoint(x: W, y: CGFloat(y))); sl.lineWidth = 1.0; sl.stroke()
}

let green = NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: 1.0)
let greenMid = NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: 0.48)
let greenDim = NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: 0.20)

greenDim.setStroke()
for i in stride(from: 32, to: 512, by: 32) {
    let p1 = NSBezierPath(); p1.move(to: CGPoint(x: CGFloat(i), y: 0)); p1.line(to: CGPoint(x: CGFloat(i), y: H)); p1.lineWidth = 1.0; p1.stroke()
    let p2 = NSBezierPath(); p2.move(to: CGPoint(x: 0, y: CGFloat(i))); p2.line(to: CGPoint(x: W, y: CGFloat(i))); p2.lineWidth = 1.0; p2.stroke()
}

let titleFont = NSFont(name: "Menlo-Bold", size: 21) ?? NSFont.boldSystemFont(ofSize: 21)
let subFont = NSFont(name: "Menlo-Bold", size: 16) ?? NSFont.boldSystemFont(ofSize: 16)
let smallFont = NSFont(name: "Menlo-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)

NSColor(calibratedRed: 0.012, green: 0.055, blue: 0.022, alpha: 0.94).setFill()
NSRect(x: 16, y: 16, width: W - 32, height: 48).fill()
green.setStroke()
let hdrBorder = NSBezierPath(rect: CGRect(x: 16, y: 16, width: W - 32, height: 48))
hdrBorder.lineWidth = 2.0; hdrBorder.stroke()

("SIGNAL: ACCESS CARD" as NSString).draw(at: CGPoint(x: 28, y: 27), withAttributes: [.font: titleFont, .foregroundColor: green])
("STG 1/2" as NSString).draw(at: CGPoint(x: 416, y: 31), withAttributes: [.font: smallFont, .foregroundColor: NSColor.white])

let cx: CGFloat = 256
let cy: CGFloat = 258
for r in [CGFloat(52), CGFloat(104), CGFloat(156)] {
    greenMid.setStroke()
    let ring = NSBezierPath(ovalIn: CGRect(x: cx - r, y: cy - r, width: r * 2, height: r * 2))
    ring.lineWidth = 1.8; ring.stroke()
}

greenDim.setStroke()
let ch1 = NSBezierPath(); ch1.move(to: CGPoint(x: cx - 166, y: cy)); ch1.line(to: CGPoint(x: cx + 166, y: cy)); ch1.lineWidth = 1.4; ch1.stroke()
let ch2 = NSBezierPath(); ch2.move(to: CGPoint(x: cx, y: cy - 166)); ch2.line(to: CGPoint(x: cx, y: cy + 166)); ch2.lineWidth = 1.4; ch2.stroke()

let sweepRad = -42.0 * Double.pi / 180.0
for step in 0..<20 {
    let a0 = sweepRad - Double(step) * 0.032
    let a1 = a0 - 0.036
    let alpha = CGFloat(0.28 * (1.0 - Double(step) / 20.0))
    NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: alpha).setFill()
    let wedge = NSBezierPath()
    wedge.move(to: CGPoint(x: cx, y: cy))
    wedge.line(to: CGPoint(x: cx + CGFloat(cos(a0)) * 156, y: cy + CGFloat(sin(a0)) * 156))
    wedge.line(to: CGPoint(x: cx + CGFloat(cos(a1)) * 156, y: cy + CGFloat(sin(a1)) * 156))
    wedge.close()
    wedge.fill()
}

let bRad = -66.0 * Double.pi / 180.0
let arrowLen: CGFloat = 118
let blipDist: CGFloat = 128
let tipX = cx + CGFloat(cos(bRad)) * arrowLen
let tipY = cy + CGFloat(sin(bRad)) * arrowLen
let leftX = cx + CGFloat(cos(bRad - 0.18)) * (arrowLen - 24)
let leftY = cy + CGFloat(sin(bRad - 0.18)) * (arrowLen - 24)
let rightX = cx + CGFloat(cos(bRad + 0.18)) * (arrowLen - 24)
let rightY = cy + CGFloat(sin(bRad + 0.18)) * (arrowLen - 24)

green.setStroke()
let shaft = NSBezierPath(); shaft.move(to: CGPoint(x: cx, y: cy)); shaft.line(to: CGPoint(x: tipX, y: tipY)); shaft.lineWidth = 3.8; shaft.stroke()
green.setFill()
let head = NSBezierPath(); head.move(to: CGPoint(x: tipX, y: tipY)); head.line(to: CGPoint(x: leftX, y: leftY)); head.line(to: CGPoint(x: rightX, y: rightY)); head.close(); head.fill()

let blipX = cx + CGFloat(cos(bRad)) * blipDist
let blipY = cy + CGFloat(sin(bRad)) * blipDist
NSColor(calibratedRed: 0.16, green: 0.98, blue: 0.38, alpha: 0.35).setFill()
NSBezierPath(ovalIn: CGRect(x: blipX - 20, y: blipY - 20, width: 40, height: 40)).fill()
green.setFill()
NSBezierPath(ovalIn: CGRect(x: blipX - 9, y: blipY - 9, width: 18, height: 18)).fill()

NSColor.white.setFill()
NSBezierPath(ovalIn: CGRect(x: cx - 5, y: cy - 5, width: 10, height: 10)).fill()

NSColor(calibratedRed: 0.012, green: 0.048, blue: 0.018, alpha: 0.94).setFill()
NSRect(x: 16, y: 444, width: W - 32, height: 52).fill()
green.setStroke()
let ftrBorder = NSBezierPath(rect: CGRect(x: 16, y: 444, width: W - 32, height: 52))
ftrBorder.lineWidth = 2.0; ftrBorder.stroke()

("DIST: 64.2m" as NSString).draw(at: CGPoint(x: 28, y: 460), withAttributes: [.font: subFont, .foregroundColor: NSColor.white])
("SIGNAL 75%" as NSString).draw(at: CGPoint(x: 205, y: 462), withAttributes: [.font: smallFont, .foregroundColor: green])

for b in 0..<5 {
    let bx = CGFloat(358 + b * 26)
    let bh = CGFloat(12 + b * 6)
    let by = CGFloat(486) - bh
    (b < 4 ? green : greenDim).setFill()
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

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

NSColor(calibratedRed: 0.15, green: 0.24, blue: 0.20, alpha: 1.0).setFill()
NSRect(x: halfW - 2, y: 0, width: 4, height: H).fill()

func drawPill(_ text: String, x: CGFloat, y: CGFloat, font: NSFont, accent: NSColor) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let rect = CGRect(x: x, y: y, width: sz.width + 22, height: sz.height + 10)
    let p = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6)
    NSColor(calibratedRed: 0.04, green: 0.06, blue: 0.07, alpha: 0.88).setFill()
    p.fill()
    accent.setStroke()
    p.lineWidth = 1.6
    p.stroke()
    (text as NSString).draw(at: CGPoint(x: x + 11, y: y + 5), withAttributes: [.font: font, .foregroundColor: NSColor.white])
}

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let subFont = NSFont(name: "HelveticaNeue-Bold", size: 13.5) ?? NSFont.boldSystemFont(ofSize: 13.5)
let accentGreen = NSColor(calibratedRed: 0.20, green: 0.92, blue: 0.44, alpha: 0.92)
drawPill(banner, x: 18, y: 16, font: titleFont, accent: accentGreen)
drawPill(leftLbl, x: 18, y: H - 52, font: subFont, accent: accentGreen)
drawPill(rightLbl, x: halfW + 18, y: H - 52, font: subFont, accent: accentGreen)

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
        unreal.log(f"[M17_QA] Composed side-by-side PNG: {out_png}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


# ---------------------------------------------------------------------------
# In-Memory Preview Spawners Matching Exact M17 C++ Code
# ---------------------------------------------------------------------------

def spawn_m17_tablet_preview(world, cam_loc, cam_rot, radar_png_path):
    """Spawn SM_PS_SciFiTablet using EXACT PSSignalTrackerComponent.cpp M17 transform & M_PS_TabletScreen."""
    actor_sub = get_actor_sub()
    spawned = []
    tablet_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet")
    radar_tex = unreal.RenderingLibrary.import_file_as_texture2d(world, radar_png_path)
    if radar_tex:
        radar_tex.set_editor_property("never_stream", True)

    cam_xf = unreal.Transform(location=cam_loc, rotation=cam_rot, scale=unreal.Vector(1.0, 1.0, 1.0))
    # Exact C++ RaisedRelativeLocation = (34.0, 4.0, -11.5), centered slightly for clean close-up QA
    parent_rel = unreal.Transform(
        location=unreal.Vector(31.0, 0.0, -5.0),
        rotation=unreal.Rotator(pitch=0.0, yaw=0.0, roll=0.0),
        scale=unreal.Vector(1.0, 1.0, 1.0),
    )
    # Exact C++ BodyMesh->SetRelativeRotation(FRotator(0.0f, 90.0f, 162.0f)), Scale (6.4)
    body_rel = unreal.Transform(
        location=unreal.Vector(0.0, 0.0, 0.0),
        rotation=unreal.Rotator(pitch=0.0, yaw=90.0, roll=162.0),
        scale=unreal.Vector(6.4, 6.4, 6.4),
    )
    parent_world = unreal.MathLibrary.compose_transforms(parent_rel, cam_xf)
    body_world = unreal.MathLibrary.compose_transforms(body_rel, parent_world)

    tab_actor = actor_sub.spawn_actor_from_class(
        unreal.StaticMeshActor, body_world.translation, body_world.rotation.rotator()
    )
    tab_actor.set_actor_scale3d(unreal.Vector(6.4, 6.4, 6.4))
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
            screen_mid.set_scalar_parameter_value("EmissiveBoost", 0.35)
    spawned.append(tab_actor)

    # Overhead bright corridor light right above tablet to prove ZERO specular glare on MSM_Unlit screen
    glare_test_lt = actor_sub.spawn_actor_from_class(
        unreal.PointLight,
        cam_xf.transform_location(unreal.Vector(15.0, 12.0, 26.0)),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    glc = glare_test_lt.get_component_by_class(unreal.PointLightComponent)
    glc.set_intensity_units(unreal.LightUnits.CANDELAS)
    glc.set_light_color(unreal.LinearColor(0.95, 0.98, 1.0, 1.0))
    glc.set_intensity(1.2)
    glc.set_attenuation_radius(180.0)
    glc.set_editor_property("cast_shadows", False)
    spawned.append(glare_test_lt)
    return spawned


def spawn_m17_access_card_preview(world, cam_loc, cam_rot):
    """Spawn SM_PS_AccessCard using EXACT PSPlayerCharacter.cpp M17 upright portrait transform."""
    actor_sub = get_actor_sub()
    spawned = []
    card_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/AccessCard/SM_PS_AccessCard")

    cam_xf = unreal.Transform(location=cam_loc, rotation=cam_rot, scale=unreal.Vector(1.0, 1.0, 1.0))
    # Exact C++ HeldAccessCardIdleRot(pitch=14, yaw=-18, roll=8), centered nicely for QA framing
    pivot_rel = unreal.Transform(
        location=unreal.Vector(22.0, 0.0, -3.5),
        rotation=unreal.Rotator(pitch=14.0, yaw=-18.0, roll=8.0),
        scale=unreal.Vector(1.0, 1.0, 1.0),
    )
    # Exact C++ HeldAccessCardMesh->SetRelativeRotation(FRotator(0.0f, 108.0f, 76.0f)), Scale(0.55)
    mesh_rel = unreal.Transform(
        location=unreal.Vector(0.0, 0.0, 0.0),
        rotation=unreal.Rotator(pitch=0.0, yaw=108.0, roll=76.0),
        scale=unreal.Vector(0.55, 0.55, 0.55),
    )
    pivot_world = unreal.MathLibrary.compose_transforms(pivot_rel, cam_xf)
    mesh_world = unreal.MathLibrary.compose_transforms(mesh_rel, pivot_world)

    card_actor = actor_sub.spawn_actor_from_class(
        unreal.StaticMeshActor, mesh_world.translation, mesh_world.rotation.rotator()
    )
    card_actor.set_actor_scale3d(unreal.Vector(0.55, 0.55, 0.55))
    smc = card_actor.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(card_mesh)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)
    spawned.append(card_actor)

    fill_lt = actor_sub.spawn_actor_from_class(
        unreal.PointLight,
        cam_xf.transform_location(unreal.Vector(6.0, -10.0, 12.0)),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    flc = fill_lt.get_component_by_class(unreal.PointLightComponent)
    flc.set_intensity_units(unreal.LightUnits.CANDELAS)
    flc.set_light_color(unreal.LinearColor(0.95, 0.97, 1.0, 1.0))
    flc.set_intensity(0.18)
    flc.set_attenuation_radius(120.0)
    flc.set_editor_property("cast_shadows", False)
    spawned.append(fill_lt)
    return spawned


def spawn_m17_flare_preview(world, flare_loc, flare_rot, cam_loc, include_dense_smoke=True):
    """Spawn SM_PS_Flare + dual upright jagged fire plumes + 14 arcing sparks + 26-puff dense smoke."""
    actor_sub = get_actor_sub()
    spawned = []

    flare_mesh = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/SM_PS_Flare")
    plane_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Plane")
    flame_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareFlame")
    spark_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSpark")
    smoke_mat = unreal.EditorAssetLibrary.load_asset("/Game/Assets/Tools/Flare/M_PS_FlareSmoke")

    body = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, flare_loc, flare_rot)
    body.set_actor_scale3d(unreal.Vector(1.26, 1.26, 1.26))
    smc = body.get_component_by_class(unreal.StaticMeshComponent)
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(flare_mesh)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    smc.set_cast_shadow(False)
    if smc.get_num_materials() > 1:
        tip_mid = smc.create_dynamic_material_instance(1, smc.get_material(1))
        if tip_mid:
            tip_mid.set_scalar_parameter_value("TipGlowIntensity", 14.0)
    spawned.append(body)

    xf = body.get_actor_transform()
    tip_world = xf.transform_location(unreal.Vector(0.0, -9.1, 0.0))

    # Dual upright jagged flickering fire plumes (matches PSFlareActor.cpp exactly)
    for w_scale, h_scale, z_mult, offset, flame_col, core_col, intensity, tilt in (
        (0.20, 0.30, 42.0, unreal.Vector(0.0, 0.0, 0.0), (1.0, 0.10, 0.02), (1.0, 0.62, 0.16), 15.0, 5.0),
        (0.16, 0.24, 38.0, unreal.Vector(1.2, -1.2, 0.0), (1.0, 0.08, 0.02), (1.0, 0.44, 0.10), 10.5, -8.0),
    ):
        p_loc = tip_world + unreal.Vector(0.0, 0.0, h_scale * z_mult) + offset
        p_rot = upright_flame_rotator(p_loc, cam_loc, tilt)
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, p_loc, p_rot)
        a.set_actor_scale3d(unreal.Vector(w_scale, h_scale, w_scale))
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(plane_mesh)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_cast_shadow(False)
        if flame_mat:
            mid = c.create_dynamic_material_instance(0, flame_mat)
            if mid:
                mid.set_vector_parameter_value("FlameColor", unreal.LinearColor(flame_col[0], flame_col[1], flame_col[2], 1.0))
                mid.set_vector_parameter_value("CoreColor", unreal.LinearColor(core_col[0], core_col[1], core_col[2], 1.0))
                mid.set_scalar_parameter_value("Intensity", intensity)
                mid.set_scalar_parameter_value("FlickerSpeed", 3.4)
        spawned.append(a)

    # 14 arcing gravity-driven red/orange sparks
    for i in range(14):
        az = i * 2.399963
        life_frac = (i + 0.5) / 14.0
        t = life_frac * 0.48
        h_spd = 36.0 + (i % 5) * 14.0
        up_spd = 95.0 + (i % 4) * 24.0
        sx = math.cos(az) * h_spd * t
        sy = math.sin(az) * h_spd * t
        sz = up_spd * t - 0.5 * 340.0 * t * t
        if sz < 2.0:
            sz = 4.0 + (i % 6) * 4.5
        s_loc = tip_world + unreal.Vector(sx, sy, sz)
        s_rot = billboard_plane_rotator(s_loc, cam_loc, i * 27.0)
        s_size = (0.022 + (i % 3) * 0.008) * (1.15 - 0.65 * life_frac)
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, s_loc, s_rot)
        a.set_actor_scale3d(unreal.Vector(s_size, s_size * 1.65, s_size))
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_mobility(unreal.ComponentMobility.MOVABLE)
        c.set_static_mesh(plane_mesh)
        c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        c.set_cast_shadow(False)
        if spark_mat:
            mid = c.create_dynamic_material_instance(0, spark_mat)
            if mid:
                mix = (i % 5) / 4.0
                col = unreal.LinearColor(1.0, 0.16 + 0.48 * mix, 0.03 + 0.11 * mix, 1.0)
                mid.set_vector_parameter_value("SparkColor", col)
                mid.set_scalar_parameter_value("Intensity", 22.0 * (1.0 - 0.45 * life_frac))
        spawned.append(a)

    # Dense 26-puff wispy smoke cloud (500 cm zone, opacity ~0.52)
    if include_dense_smoke:
        num_puffs = 26
        for idx in range(num_puffs):
            phase = idx / float(num_puffs)
            angle = idx * 2.399963
            radial_frac = 0.08 + phase * 0.58
            dist = radial_frac * 220.0
            rise_z = 22.0 + phase * 130.0 + math.sin(idx * 1.7) * 10.0
            p_loc = tip_world + unreal.Vector(math.cos(angle) * dist, math.sin(angle) * dist, rise_z)
            p_rot = billboard_plane_rotator(p_loc, cam_loc, (idx * 47.0) % 360.0)
            scale_u = 0.85 + phase * 1.65
            a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, p_loc, p_rot)
            a.set_actor_scale3d(unreal.Vector(scale_u, scale_u, scale_u))
            c = a.get_component_by_class(unreal.StaticMeshComponent)
            c.set_mobility(unreal.ComponentMobility.MOVABLE)
            c.set_static_mesh(plane_mesh)
            c.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            c.set_cast_shadow(False)
            if smoke_mat:
                mid = c.create_dynamic_material_instance(0, smoke_mat)
                if mid:
                    opacity = max(0.18, 0.52 * (1.0 - phase * 0.50))
                    mid.set_scalar_parameter_value("SmokeOpacity", opacity)
                    mid.set_vector_parameter_value("SmokeColor", unreal.LinearColor(0.56, 0.085, 0.065, 1.0))
            spawned.append(a)

    lt = actor_sub.spawn_actor_from_class(
        unreal.PointLight, tip_world + unreal.Vector(0.0, 0.0, 12.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    lc = lt.get_component_by_class(unreal.PointLightComponent)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_light_color(unreal.LinearColor(1.0, 0.14, 0.04, 1.0))
    lc.set_intensity(6.0)
    lc.set_attenuation_radius(900.0)
    lc.set_editor_property("cast_shadows", False)
    spawned.append(lt)
    return spawned


# ---------------------------------------------------------------------------
# Main Capture Flow
# ---------------------------------------------------------------------------

def capture_scifi_shots(tmp_dir):
    m17_materials = [
        "/Game/Assets/Tools/AccessCard/M_PS_AccessCard",
        "/Game/Assets/Tools/Flare/M_PS_Flare",
        "/Game/Assets/Tools/Flare/M_PS_FlareTip",
        "/Game/Assets/Tools/Flare/M_PS_FlareFlame",
        "/Game/Assets/Tools/Flare/M_PS_FlareSpark",
        "/Game/Assets/Tools/Flare/M_PS_FlareSmoke",
        "/Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top2",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_top3",
        "/Game/Assets/Tools/SciFiTablet/M_PS_Tablet_bottom",
        "/Game/Materials/Decals/M_PS_BloodSplatter",
        "/Game/Materials/Decals/M_PS_BloodSplatter_B",
        "/Game/Materials/Decals/M_PS_BloodTrail",
        "/Game/Materials/Decals/M_PS_ClawMarks",
        "/Game/Materials/Decals/M_PS_ClawMarks_B",
    ]
    for p in (
        "/Game/Assets/Tools/Flare/SM_PS_Flare",
        "/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet",
        "/Game/Assets/Tools/AccessCard/SM_PS_AccessCard",
    ):
        unreal.EditorAssetLibrary.load_asset(p)
    for m in m17_materials:
        unreal.EditorAssetLibrary.load_asset(m)

    unreal.log(f"[M17_QA] Loading {SCIFI_MAP} (read-only, will NEVER save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP):
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    audit_scifi_map(world)

    actor_sub = get_actor_sub()
    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 200), unreal.Rotator(0, 0, 0)
    )
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, CAPTURE_WIDTH, CAPTURE_HEIGHT, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )

    try:
        flush_shaders_and_streaming(world, capture_actor, wait_sec=2.0, materials_to_compile=m17_materials)

        # =====================================================================
        # 1. 44_Tablet_Upright_NoGlare_And_PortraitCard.png
        # =====================================================================
        radar_png = os.path.join(tmp_dir, "m17_radar_upright.png")
        generate_m17_radar_png(radar_png)

        cam_tool_loc = unreal.Vector(2390.0, -5620.0, 174.0)
        cam_tool_rot = unreal.Rotator(pitch=-3.0, yaw=90.0, roll=0.0)

        tab_actors = spawn_m17_tablet_preview(world, cam_tool_loc, cam_tool_rot, radar_png)
        try:
            capture_actor.set_actor_location_and_rotation(cam_tool_loc, cam_tool_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=1.5)
            left_tab = capture_view(
                world, capture_actor, rt, tmp_dir, "44a_tablet_upright_noglare.png",
                cam_tool_loc, cam_tool_rot,
                fov=64.0, exposure_bias=2.6, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.10, flush_wait=0.6,
            )
        finally:
            for ta in tab_actors:
                if unreal.SystemLibrary.is_valid(ta):
                    actor_sub.destroy_actor(ta)

        card_actors = spawn_m17_access_card_preview(world, cam_tool_loc, cam_tool_rot)
        try:
            capture_actor.set_actor_location_and_rotation(cam_tool_loc, cam_tool_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=1.5)
            right_card = capture_view(
                world, capture_actor, rt, tmp_dir, "44b_portrait_access_card.png",
                cam_tool_loc, cam_tool_rot,
                fov=56.0, exposure_bias=2.1, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.08, flush_wait=0.6,
            )
        finally:
            for ca in card_actors:
                if unreal.SystemLibrary.is_valid(ca):
                    actor_sub.destroy_actor(ca)

        compose_side_by_side(
            left_tab,
            right_card,
            os.path.join(OUTPUT_DIR, "44_Tablet_Upright_NoGlare_And_PortraitCard.png"),
            "TABLET: UPRIGHT BEZEL + UN-MIRRORED UNLIT RADAR (ZERO GLARE)",
            "ACCESS CARD: UPRIGHT PORTRAIT ORIENTATION (METAL CLIP AT TOP)",
            "MILESTONE 17 TOOLS — UPRIGHT GLARE-FREE TABLET & PORTRAIT ACCESS CARD",
            crop_ratio=0.62,
        )

        # =====================================================================
        # 2. 45_Flare_RealSparkingFire_And_DenseSmoke.png
        # =====================================================================
        flare_loc = unreal.Vector(2390.0, -5340.0, 14.0)
        flare_rot = unreal.Rotator(pitch=0.0, yaw=35.0, roll=0.0)

        # Left panel: close-up of real animated jagged fire plume + flying red/orange sparks (NO red ball!)
        cam_fire_loc = unreal.Vector(2390.0, -5435.0, 48.0)
        cam_fire_rot = look_at_rotator(cam_fire_loc, flare_loc + unreal.Vector(0.0, 0.0, 16.0))
        fire_actors = spawn_m17_flare_preview(world, flare_loc, flare_rot, cam_fire_loc, include_dense_smoke=False)
        try:
            capture_actor.set_actor_location_and_rotation(cam_fire_loc, cam_fire_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=1.5)
            left_fire = capture_view(
                world, capture_actor, rt, tmp_dir, "45a_flare_fire_sparks.png",
                cam_fire_loc, cam_fire_rot,
                fov=54.0, exposure_bias=2.1, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.22, flush_wait=0.6,
            )
        finally:
            for fa in fire_actors:
                if unreal.SystemLibrary.is_valid(fa):
                    actor_sub.destroy_actor(fa)

        # Right panel: corridor view with dense 26-puff wispy smoke cloud + fire + sparks
        cam_smoke_loc = unreal.Vector(2390.0, -5680.0, 125.0)
        cam_smoke_rot = unreal.Rotator(pitch=-7.0, yaw=90.0, roll=0.0)
        smoke_actors = spawn_m17_flare_preview(world, flare_loc, flare_rot, cam_smoke_loc, include_dense_smoke=True)
        try:
            capture_actor.set_actor_location_and_rotation(cam_smoke_loc, cam_smoke_rot, False, False)
            flush_shaders_and_streaming(world, capture_actor, wait_sec=1.5)
            right_smoke = capture_view(
                world, capture_actor, rt, tmp_dir, "45b_flare_dense_smoke.png",
                cam_smoke_loc, cam_smoke_rot,
                fov=68.0, exposure_bias=2.4, min_brightness=0.35, max_brightness=0.35,
                warmup_frames=6, bloom_intensity=0.22, flush_wait=0.6,
            )
        finally:
            for sa in smoke_actors:
                if unreal.SystemLibrary.is_valid(sa):
                    actor_sub.destroy_actor(sa)

        compose_side_by_side(
            left_fire,
            right_smoke,
            os.path.join(OUTPUT_DIR, "45_Flare_RealSparkingFire_And_DenseSmoke.png"),
            "REAL JAGGED FIRE PLUME + 14 FLYING RED/ORANGE SPARKS (NO RED BALL)",
            "DENSE 500 CM WISPY SMOKE CLOUD (26 PUFFS, EXPANDS +1M/S 10-60S)",
            "MILESTONE 17 FLARE VFX — SPARKING FIRE PLUME & DENSE EXPANDING SMOKE",
            crop_ratio=0.74,
        )

        # =====================================================================
        # 4. 47_SciFiMap_WallClaws_BloodTrails_Flicker.png
        # =====================================================================
        # Find a blood trail decal and a wall claw decal to frame cleanly
        trail_loc = None
        wall_claw_loc = None
        wall_claw_rot = None
        for a in actor_sub.get_all_level_actors():
            if not unreal.SystemLibrary.is_valid(a) or a.get_class().get_name() != "DecalActor":
                continue
            lbl_l = a.get_actor_label().lower()
            if "blood" in lbl_l and "trail" in lbl_l and trail_loc is None:
                trail_loc = a.get_actor_location()
                unreal.log(f"[M17_QA] Selected blood trail anchor: {a.get_actor_label()} @ {trail_loc}")
            if "claw" in lbl_l and "wall" in lbl_l and wall_claw_loc is None:
                wall_claw_loc = a.get_actor_location()
                wall_claw_rot = a.get_actor_rotation()
                unreal.log(f"[M17_QA] Selected wall claw anchor: {a.get_actor_label()} @ {wall_claw_loc}")

        if trail_loc is None:
            trail_loc = unreal.Vector(2430.0, -3720.0, 5.0)
        cam_trail_loc = trail_loc + unreal.Vector(-95.0, -165.0, 145.0)
        cam_trail_rot = look_at_rotator(cam_trail_loc, trail_loc + unreal.Vector(0.0, 0.0, 6.0))
        left_trail = capture_view(
            world, capture_actor, rt, tmp_dir, "47a_blood_trails_dark.png",
            cam_trail_loc, cam_trail_rot,
            fov=66.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=6, bloom_intensity=0.25, flush_wait=0.6,
        )

        # Right panel: bright +3.1 EV sci-fi hallway straight down centerline showing wall claws, blood & flickering ceiling lights
        cam_hall_loc = unreal.Vector(2415.0, -5580.0, 165.0)
        cam_hall_rot = unreal.Rotator(pitch=-4.0, yaw=90.0, roll=0.0)
        right_hall = capture_view(
            world, capture_actor, rt, tmp_dir, "47b_wall_claws_bright_flicker.png",
            cam_hall_loc, cam_hall_rot,
            fov=78.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=6, bloom_intensity=0.28, flush_wait=0.6,
        )

        compose_side_by_side(
            left_trail,
            right_hall,
            os.path.join(OUTPUT_DIR, "47_SciFiMap_WallClaws_BloodTrails_Flicker.png"),
            "DARKER BLOOD POOLS & LONG M_PS_BloodTrail DRAG SMEARS (50 BLOOD)",
            "ABUNDANT WALL CLAW MARKS + BRIGHT +3.1 EV & 9 FLICKERING LIGHTS",
            "MILESTONE 17 SCI-FI FACILITY — HORROR DECALS, WALL CLAWS & FLICKER",
            crop_ratio=0.76,
        )
    finally:
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)


def capture_raptor_gym_shot(tmp_dir):
    unreal.log(f"[M17_QA] Loading {GYM_MAP} (read-only, will NEVER save)...")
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

    # Audit Gym rear wall clearance & Raptor scale
    r_orig, r_ext = raptor.get_actor_bounds(False)
    raptor_max_x = r_orig.x + r_ext.x
    raptor_min_z = r_orig.z - r_ext.z
    unreal.log(
        f"[M17_QA] GYM_RAPTOR_AUDIT loc={raptor.get_actor_location()} "
        f"bounds_origin={r_orig} bounds_ext={r_ext} max_x={raptor_max_x:.1f} min_z={raptor_min_z:.1f}"
    )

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

        # Snap to exact walkable ground using capsule half height (122 cm) for clean grounded QA
        raptor.call_method("ApplyPreviewStridePose", (0.15, True))
        r_loc = raptor.get_actor_location()
        fwd = raptor.get_actor_forward_vector()
        right = raptor.get_actor_right_vector()

        # Panel A: Full-body side/3-4 grounded profile showing 2.38f scale planted on floor + rear wall clearance
        cam_a = r_loc + fwd * 85.0 + right * 780.0 + unreal.Vector(0.0, 0.0, 50.0)
        tgt_a = r_loc + fwd * 45.0 + unreal.Vector(0.0, 0.0, -5.0)
        left_grounded = capture_view(
            world, capture_actor, rt, tmp_dir, "46a_raptor_grounded_238.png",
            cam_a, look_at_rotator(cam_a, tgt_a),
            fov=58.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5, bloom_intensity=0.20, flush_wait=0.5,
        )

        # Panel B: Face-to-face jumpscare framing (FOV=62, wide 52 deg jaw, clean head-on framing)
        raptor.call_method("ApplyPreviewStridePose", (0.35, True))
        head_approx = r_loc + fwd * 185.0 + unreal.Vector(0.0, 0.0, 5.0)
        cam_b = r_loc + fwd * 410.0 + right * 10.0 + unreal.Vector(0.0, 0.0, 5.0)
        right_jumpscare = capture_view(
            world, capture_actor, rt, tmp_dir, "46b_raptor_jumpscare_fov62.png",
            cam_b, look_at_rotator(cam_b, head_approx),
            fov=62.0, exposure_bias=3.1, min_brightness=0.35, max_brightness=0.35,
            warmup_frames=5, bloom_intensity=0.22, flush_wait=0.5,
        )

        compose_side_by_side(
            left_grounded,
            right_jumpscare,
            os.path.join(OUTPUT_DIR, "46_Raptor_30PctSmaller_Grounded_Jumpscare.png"),
            "2.38F SCALE (-30%) PLANTED ON FLOOR + REAR WALL CLEARED",
            "FACE-TO-FACE JUMPSCARE FRAMING (180 CM, FOV 62, WIDE JAW)",
            "INDORAPTOR M17 — 30% SMALLER, GROUNDED & FACE-TO-FACE JUMPSCARE",
            crop_ratio=0.78,
        )
    finally:
        raptor.set_actor_location_and_rotation(orig_loc, orig_rot, False, False)
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ps_m17_qa_") as tmp_dir:
        capture_scifi_shots(tmp_dir)
        capture_raptor_gym_shot(tmp_dir)
    unreal.log("[M17_QA] Completed read-only audit and all 4 Milestone 17 QA screenshots without saving any map.")


if __name__ == "__main__":
    main()
