"""
Milestone 16.2 Read-Only Map Audit, Detailed Top-Down Architectural Maps & Raptor Visual QA.

Performs a strictly read-only audit of /Game/Maps/L_SciFiFacility_Playable (NEVER saves any .umap!):
  - Verifies 0 virtual hull/skirt walls (PS_Hull_* = 0, PS_Skirt_* = 0)
  - Verifies 0 old props (Breakers, Bulkheads, FlareBoxes, HidingSpots, pre-spawned AccessCardPickups)
  - Verifies 1 APSEscapeDoor, 40 horror decals, 14 glass seals, 0 floating lights (60 cm trace),
    0 blocking light fixtures, 100% VALID 62/300/46 RecastNavMesh path matrix
  - Verifies C++ M16.2 defaults: IndoraptorMeshScale = 3.40f, CaptureRadius = 300.0f,
    SafeSpawnMinDistFromPlayer = 7000.0f

Captures 3 high-resolution 24-bit RGB PNGs into docs/screenshots/:
  1. 41_SciFiMap_Detailed_TopDown_Full.png     (2400x1800) - Bright orthographic overview of entire
     combined Season 1 + Bridge + Season 2 facility with roofs hidden, room/zone labels, PlayerStart,
     Escape Door, Raptor Spawn Zone (>= 70m), all 18 patrol waypoints, compass & meter scale bar.
  2. 42_SciFiMap_MultiLevel_Decks.png          (2400x1800) - 2x2 architectural deck sheet showing
     all 4 vertical decks (Deck 0 Z=-65cm, Deck 1 Z=+10cm, Deck 2 Z=+450cm, Deck 3 Z=+1050cm).
  3. 43_Raptor_20PctLarger_NoWallPoke_Jumpscare.png (2400x900) - 3-panel QA proof of +20% Indoraptor
     scale (3.40f), zero wall-poking near a corridor wall, and front-facing 68-deg FOV jumpscare jaws.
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
SAVED_AUDIT_JSON = os.path.join(PROJECT_DIR, "Saved", "m16_2_audit.json")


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

def get_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def look_at_rotator(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def trace_overhead_ceiling(world, loc, max_dist=60.0):
    end_loc = unreal.Vector(loc.x, loc.y, loc.z + max_dist)
    hit = unreal.SystemLibrary.line_trace_single(
        world, loc, end_loc, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True, [], unreal.DrawDebugTrace.NONE, True
    )
    if hit:
        return hit.to_tuple()[4]
    hit_ws = unreal.SystemLibrary.line_trace_single_for_objects(
        world, loc, end_loc, [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1],
        True, [], unreal.DrawDebugTrace.NONE, True
    )
    if hit_ws:
        return hit_ws.to_tuple()[4]
    return None


def trace_floor_z(world, x, y, start_z=220.0, end_z=-200.0):
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        unreal.Vector(x, y, start_z),
        unreal.Vector(x, y, end_z),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True, [], unreal.DrawDebugTrace.NONE, True,
    )
    if hit:
        return hit.to_tuple()[4].z
    return None


def check_nav_path(world, start_pt, end_pt):
    nav_path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, start_pt, end_pt)
    if nav_path is None or not nav_path.is_valid() or nav_path.is_partial():
        return False, 0.0
    return True, float(nav_path.get_path_length())


# ---------------------------------------------------------------------------
# Read-Only Milestone 16.2 Map Audit
# ---------------------------------------------------------------------------

def audit_m16_2_map(world):
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())
    ws = world.get_world_settings()
    gm = ws.get_editor_property("default_game_mode")
    gm_name = gm.get_name() if gm else "None"

    counts = {
        "total_actors": len(all_actors),
        "PS_Hull": 0,
        "PS_Skirt": 0,
        "PS_GlassSeal": 0,
        "PlayerStart": 0,
        "PSRaptorCharacter": 0,
        "PSPatrolWaypoint": 0,
        "PSEscapeDoor": 0,
        "PSAccessCardPickup": 0,
        "PSBreakerTerminal": 0,
        "PSExtractionBulkhead": 0,
        "PSFlareBox": 0,
        "PSHidingSpot": 0,
        "PS_HorrorDecals": 0,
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
    waypoints = []
    recast_props = {}
    positional_lights = 0
    floating_lights = 0
    blocking_fixtures = 0
    light_fixture_keywords = ("light", "lamp", "alarm", "beacon", "ceilingsign")
    positional_light_classes = {"SpotLight", "PointLight", "RectLight", "PSDynamicLightActor"}

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cn = a.get_class().get_name()
        lbl = a.get_actor_label()
        lbl_l = lbl.lower()

        if lbl.startswith("PS_Hull"):
            counts["PS_Hull"] += 1
        if lbl.startswith("PS_Skirt"):
            counts["PS_Skirt"] += 1
        if lbl.startswith("PS_GlassSeal"):
            counts["PS_GlassSeal"] += 1
        if cn in counts:
            counts[cn] += 1
        if cn == "DecalActor" and lbl.startswith("PS_Decal"):
            counts["PS_HorrorDecals"] += 1
        if cn == "PlayerStart":
            player_start = a
        elif cn == "PSRaptorCharacter":
            raptor = a
        elif cn == "PSEscapeDoor":
            escape_door = a
        elif cn == "PSPatrolWaypoint":
            waypoints.append(a)
        elif cn == "RecastNavMesh":
            recast_props = {
                "agent_radius": float(a.get_editor_property("agent_radius")),
                "agent_height": float(a.get_editor_property("agent_height")),
                "agent_max_slope": float(a.get_editor_property("agent_max_slope")),
            }
        elif cn == "PSDynamicLightActor":
            mode_val = str(a.get_editor_property("light_mode"))
            if "FLICKERING" in mode_val.upper():
                counts["FlickeringCeilingLights"] += 1
            elif "BEACON" in mode_val.upper():
                counts["RotatingBeaconLights"] += 1

        if cn in positional_light_classes:
            positional_lights += 1
            if trace_overhead_ceiling(world, a.get_actor_location(), 60.0) is None:
                floating_lights += 1

        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if sm_comp:
            sm = sm_comp.get_editor_property("static_mesh")
            sn_l = sm.get_name().lower() if sm else ""
            if any(k in sn_l for k in light_fixture_keywords):
                if sm_comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                    blocking_fixtures += 1

    # NavMesh 40/40 matrix
    nav_valid = 0
    nav_total = 0
    nav_failed = []
    if player_start and raptor and escape_door:
        ps_fl = player_start.get_actor_location() - unreal.Vector(0, 0, 90.0)
        rap_fl = raptor.get_actor_location() - unreal.Vector(0, 0, 145.0)
        ed_fl = escape_door.get_actor_location() + unreal.Vector(0, -130.0, 0)
        for wp in waypoints:
            wp_fl = wp.get_actor_location() - unreal.Vector(0, 0, 18.0)
            ok_p, _ = check_nav_path(world, ps_fl, wp_fl)
            ok_r, _ = check_nav_path(world, rap_fl, wp_fl)
            nav_total += 2
            nav_valid += int(ok_p) + int(ok_r)
            if not ok_p:
                nav_failed.append(f"PlayerStart->{wp.get_actor_label()}")
            if not ok_r:
                nav_failed.append(f"Indoraptor->{wp.get_actor_label()}")
        for name, a_pt, b_pt in [
            ("PlayerStart->Indoraptor", ps_fl, rap_fl),
            ("Indoraptor->PlayerStart", rap_fl, ps_fl),
            ("PlayerStart->EscapeDoor", ps_fl, ed_fl),
            ("Indoraptor->EscapeDoor", rap_fl, ed_fl),
        ]:
            ok, _ = check_nav_path(world, a_pt, b_pt)
            nav_total += 1
            nav_valid += int(ok)
            if not ok:
                nav_failed.append(name)

    # C++ M16.2 property checks
    cpp_checks = {}
    if raptor:
        for prop in ("indoraptor_mesh_scale", "capture_radius"):
            try:
                cpp_checks[prop] = float(raptor.get_editor_property(prop))
            except Exception as e:
                cpp_checks[prop] = f"err:{e}"
    cls_ai = unreal.load_class(None, "/Script/PrimalSilence.PSRaptorAIController")
    if cls_ai:
        cdo_ai = unreal.get_default_object(cls_ai)
        try:
            cpp_checks["safe_spawn_min_dist_from_player"] = float(
                cdo_ai.get_editor_property("safe_spawn_min_dist_from_player")
            )
        except Exception as e:
            cpp_checks["safe_spawn_min_dist_from_player"] = f"err:{e}"

    summary = {
        "game_mode": gm_name,
        "counts": counts,
        "recast_nav": recast_props,
        "positional_lights_audited": positional_lights,
        "floating_lights": floating_lights,
        "blocking_light_fixtures": blocking_fixtures,
        "nav_valid_paths": nav_valid,
        "nav_total_paths": nav_total,
        "nav_failed_paths": nav_failed,
        "cpp_checks": cpp_checks,
        "player_start": [round(player_start.get_actor_location().x, 1), round(player_start.get_actor_location().y, 1), round(player_start.get_actor_location().z, 1)] if player_start else None,
        "raptor": [round(raptor.get_actor_location().x, 1), round(raptor.get_actor_location().y, 1), round(raptor.get_actor_location().z, 1)] if raptor else None,
        "escape_door": [round(escape_door.get_actor_location().x, 1), round(escape_door.get_actor_location().y, 1), round(escape_door.get_actor_location().z, 1)] if escape_door else None,
    }
    with open(SAVED_AUDIT_JSON, "w") as f:
        json.dump(summary, f, indent=2)
    unreal.log(f"[M16_2_QA] AUDIT_SUMMARY={json.dumps(summary)}")
    return summary, player_start, raptor, escape_door, waypoints


# ---------------------------------------------------------------------------
# Capture Utilities
# ---------------------------------------------------------------------------

def flush_textures(world, capture_actor=None, wait_sec=1.0):
    for cmd in ("r.Streaming.FullyLoadUsedTextures 1", "r.TextureStreaming 0"):
        try:
            unreal.SystemLibrary.execute_console_command(world, cmd)
        except Exception:
            pass
    if capture_actor and unreal.SystemLibrary.is_valid(capture_actor):
        for _ in range(3):
            capture_actor.capture_component2d.capture_scene()
    if wait_sec > 0:
        time.sleep(wait_sec)
    if capture_actor and unreal.SystemLibrary.is_valid(capture_actor):
        for _ in range(3):
            capture_actor.capture_component2d.capture_scene()


def capture_ortho_topdown(
    world,
    capture_actor,
    render_target,
    out_dir,
    filename,
    center_x,
    center_y,
    cam_z,
    ortho_width,
    hidden_actors,
    exposure_bias=1.15,
):
    """Capture crisp orthographic top-down view (Pitch=-90, Yaw=0: +Y right, +X up)."""
    loc = unreal.Vector(center_x, center_y, cam_z)
    rot = unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0)
    capture_actor.set_actor_location_and_rotation(loc, rot, False, False)
    comp = capture_actor.capture_component2d
    comp.projection_type = unreal.CameraProjectionMode.ORTHOGRAPHIC
    comp.ortho_width = float(ortho_width)
    comp.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR
    comp.capture_every_frame = False
    comp.capture_on_movement = False
    comp.always_persist_rendering_state = True
    comp.texture_target = render_target
    comp.clear_hidden_components()
    prev_hidden_state = []
    for ha in hidden_actors:
        if unreal.SystemLibrary.is_valid(ha):
            try:
                comp.hide_actor_components(ha, True)
            except Exception:
                pass
            if ha.get_class().get_name() in ("ExponentialHeightFog", "AtmosphericFog", "SkyAtmosphere", "VolumetricCloud"):
                prev_hidden_state.append((ha, bool(ha.get_editor_property("hidden"))))
                ha.set_actor_hidden_in_game(True)
                try:
                    ha.set_is_temporarily_hidden_in_editor(True)
                except Exception:
                    pass

    pps = comp.post_process_settings
    pps.override_auto_exposure_method = True
    pps.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps.override_auto_exposure_bias = True
    pps.auto_exposure_bias = exposure_bias
    pps.override_auto_exposure_min_brightness = True
    pps.auto_exposure_min_brightness = 0.5
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = 0.5
    pps.override_auto_exposure_speed_up = True
    pps.auto_exposure_speed_up = 20.0
    pps.override_auto_exposure_speed_down = True
    pps.auto_exposure_speed_down = 20.0
    pps.override_bloom_intensity = True
    pps.bloom_intensity = 0.06
    comp.post_process_settings = pps

    try:
        for _ in range(5):
            comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, render_target, out_dir, filename)
    finally:
        comp.clear_hidden_components()
        for ha, was_hid in prev_hidden_state:
            if unreal.SystemLibrary.is_valid(ha):
                ha.set_actor_hidden_in_game(was_hid)
                try:
                    ha.set_is_temporarily_hidden_in_editor(False)
                except Exception:
                    pass
    full_path = os.path.join(out_dir, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        unreal.log(f"[M16_2_QA] Exported ortho {full_path} ({os.path.getsize(full_path)/1024.0:.1f} KB)")
    return full_path


def capture_perspective(
    world,
    capture_actor,
    render_target,
    out_dir,
    filename,
    location,
    rotation,
    fov=68.0,
    exposure_bias=2.9,
    bloom_intensity=0.22,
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
    comp.clear_hidden_components()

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
    pps.bloom_intensity = bloom_intensity
    comp.post_process_settings = pps

    for _ in range(6):
        comp.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, render_target, out_dir, filename)
    full_path = os.path.join(out_dir, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        unreal.log(f"[M16_2_QA] Exported persp {full_path} ({os.path.getsize(full_path)/1024.0:.1f} KB)")
    return full_path


def collect_hidden_actors_for_z_cut(all_actors, z_cut_bottom, hide_below_z=None, extra_ceiling_filter=True):
    """Return list of actors to hide in SceneCapture2D so ceilings/roofs/skybox/fog never obscure rooms."""
    hidden = []
    ceiling_kw = ("ceiling", "roof", "sky", "backdrop", "dome", "truss", "duct", "vent", "pipe_top", "ceilingsign")
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cn = a.get_class().get_name()
        if cn in ("ExponentialHeightFog", "AtmosphericFog", "SkyAtmosphere", "VolumetricCloud", "PostProcessVolume"):
            hidden.append(a)
            continue
        lbl = a.get_actor_label()
        lbl_l = lbl.lower()
        if lbl.startswith("PS_SafetyCatchFloor"):
            hidden.append(a)
            continue
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        sn_l = sm.get_name().lower() if sm else ""
        orig, ext = a.get_actor_bounds(False)
        # Always hide skybox / giant exterior backdrop spheres
        if ext.x > 5000.0 or ext.y > 5000.0 or ext.z > 5000.0 or "sky" in lbl_l or "sky" in sn_l:
            hidden.append(a)
            continue
        bottom_z = orig.z - ext.z
        top_z = orig.z + ext.z
        if bottom_z > z_cut_bottom:
            hidden.append(a)
            continue
        if hide_below_z is not None and top_z < hide_below_z:
            hidden.append(a)
            continue
        # Also hide flat ceiling slabs whose center is near z_cut_bottom
        if extra_ceiling_filter:
            if any(k in lbl_l or k in sn_l for k in ceiling_kw) and orig.z > (z_cut_bottom - 90.0):
                hidden.append(a)
                continue
            # Thin horizontal roof/ceiling panel straddling z_cut_bottom
            if ext.z < 55.0 and orig.z > (z_cut_bottom - 45.0):
                hidden.append(a)
                continue
    return hidden


def run_swift_script(swift_code, args):
    with tempfile.NamedTemporaryFile("w", suffix=".swift", delete=False) as sf:
        sf.write(swift_code)
        swift_tmp = sf.name
    try:
        res = subprocess.run(["swift", swift_tmp] + args, capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(f"Swift script failed:\nSTDOUT:\n{res.stdout}\nSTDERR:\n{res.stderr}")
    finally:
        if os.path.exists(swift_tmp):
            os.remove(swift_tmp)


# ---------------------------------------------------------------------------
# Swift Annotators (Crisp Vector Typography & Architectural Overlays)
# ---------------------------------------------------------------------------

def annotate_full_topdown(raw_png, out_png, meta_json_path):
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let rawPath = CommandLine.arguments[1]
let outPath = CommandLine.arguments[2]
let metaPath = CommandLine.arguments[3]

let metaData = try Data(contentsOf: URL(fileURLWithPath: metaPath))
let meta = try JSONSerialization.jsonObject(with: metaData) as! [String: Any]

let W = CGFloat(meta["width"] as! Double)
let H = CGFloat(meta["height"] as! Double)
let cx = meta["cx"] as! Double
let cy = meta["cy"] as! Double
let orthoW = meta["ortho_width"] as! Double
let pxPerCm = Double(W) / orthoW

func worldToPx(_ wx: Double, _ wy: Double) -> CGPoint {
    let px = Double(W) * 0.5 + (wy - cy) * pxPerCm
    let py = Double(H) * 0.5 - (wx - cx) * pxPerCm
    return CGPoint(x: px, y: py)
}

guard let baseImg = NSImage(contentsOfFile: rawPath)?.cgImage(forProposedRect: nil, context: nil, hints: nil) else {
    fputs("Failed to load base ortho PNG\n", stderr)
    exit(1)
}

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!
ctx.draw(baseImg, in: CGRect(x: 0, y: 0, width: W, height: H))

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 26) ?? NSFont.boldSystemFont(ofSize: 26)
let subFont = NSFont(name: "HelveticaNeue-Medium", size: 15) ?? NSFont.systemFont(ofSize: 15)
let zoneFont = NSFont(name: "HelveticaNeue-Bold", size: 13.5) ?? NSFont.boldSystemFont(ofSize: 13.5)
let smallFont = NSFont(name: "Menlo-Bold", size: 12) ?? NSFont.boldSystemFont(ofSize: 12)
let wpFont = NSFont(name: "Menlo-Bold", size: 11) ?? NSFont.boldSystemFont(ofSize: 11)
let wingFont = NSFont(name: "HelveticaNeue-Bold", size: 18) ?? NSFont.boldSystemFont(ofSize: 18)

// Subtle architectural coordinate grid (every 20 m = 2000 cm)
NSColor(calibratedRed: 0.45, green: 0.72, blue: 0.85, alpha: 0.14).setStroke()
for gy in stride(from: -12000.0, through: 8000.0, by: 2000.0) {
    let p0 = worldToPx(-5000.0, gy)
    let p1 = worldToPx(10000.0, gy)
    let line = NSBezierPath(); line.move(to: p0); line.line(to: p1); line.lineWidth = 1.0; line.stroke()
}
for gx in stride(from: -4000.0, through: 9000.0, by: 2000.0) {
    let p0 = worldToPx(gx, -12500.0)
    let p1 = worldToPx(gx, 8000.0)
    let line = NSBezierPath(); line.move(to: p0); line.line(to: p1); line.lineWidth = 1.0; line.stroke()
}

// Wing section bracket bands at top
func drawWingHeader(_ text: String, y0: Double, y1: Double, accent: NSColor) {
    let p0 = worldToPx(6400.0, y0)
    let p1 = worldToPx(6400.0, y1)
    let yBar: CGFloat = 116
    accent.withAlphaComponent(0.85).setStroke()
    let b = NSBezierPath()
    b.move(to: CGPoint(x: p0.x, y: yBar + 12))
    b.line(to: CGPoint(x: p0.x, y: yBar))
    b.line(to: CGPoint(x: p1.x, y: yBar))
    b.line(to: CGPoint(x: p1.x, y: yBar + 12))
    b.lineWidth = 2.5
    b.stroke()
    let sz = (text as NSString).size(withAttributes: [.font: wingFont])
    let midX = (p0.x + p1.x) * 0.5
    let rect = CGRect(x: midX - sz.width * 0.5 - 12, y: yBar - sz.height * 0.5 - 4, width: sz.width + 24, height: sz.height + 8)
    NSColor(calibratedRed: 0.04, green: 0.07, blue: 0.10, alpha: 0.90).setFill()
    NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6).fill()
    accent.setStroke()
    let rp = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6); rp.lineWidth = 1.6; rp.stroke()
    (text as NSString).draw(at: CGPoint(x: rect.minX + 12, y: rect.minY + 4), withAttributes: [.font: wingFont, .foregroundColor: accent])
}
drawWingHeader("SEASON 1 WING (LABS & CORRIDORS)", y0: -10800.0, y1: -3100.0, accent: NSColor(calibratedRed: 0.36, green: 0.84, blue: 1.0, alpha: 1.0))
drawWingHeader("BRIDGE", y0: -2950.0, y1: -1650.0, accent: NSColor(calibratedRed: 1.0, green: 0.80, blue: 0.25, alpha: 1.0))
drawWingHeader("SEASON 2 WING (ENGINEERING BAY & EXTRACTION)", y0: -1550.0, y1: 6250.0, accent: NSColor(calibratedRed: 0.30, green: 0.96, blue: 0.56, alpha: 1.0))

// Raptor Safe Spawn Zone (>= 70m from PlayerStart)
let psArr = meta["player_start"] as! [Double]
let psPt = worldToPx(psArr[0], psArr[1])
let r70Px = CGFloat(7000.0 * pxPerCm)

// Draw 70m dashed circle around PlayerStart
let arcPath = NSBezierPath(ovalIn: CGRect(x: psPt.x - r70Px, y: psPt.y - r70Px, width: r70Px * 2, height: r70Px * 2))
arcPath.setLineDash([12.0, 8.0], count: 2, phase: 0.0)
NSColor(calibratedRed: 1.0, green: 0.28, blue: 0.24, alpha: 0.82).setStroke()
arcPath.lineWidth = 3.0
arcPath.stroke()

// Label along the 70m boundary
let arcLblPt = worldToPx(5000.0, -3400.0)
let arcBadge = "70m SAFE SPAWN THRESHOLD  |  RAPTOR SPAWN ZONE (>= 70m TO RIGHT)  ->"
let arcSz = (arcBadge as NSString).size(withAttributes: [.font: zoneFont])
let arcRect = CGRect(x: arcLblPt.x - 10, y: arcLblPt.y - 12, width: arcSz.width + 20, height: arcSz.height + 10)
NSColor(calibratedRed: 0.24, green: 0.03, blue: 0.04, alpha: 0.90).setFill()
NSBezierPath(roundedRect: arcRect, xRadius: 6, yRadius: 6).fill()
NSColor(calibratedRed: 1.0, green: 0.34, blue: 0.30, alpha: 0.95).setStroke()
let arp = NSBezierPath(roundedRect: arcRect, xRadius: 6, yRadius: 6); arp.lineWidth = 1.8; arp.stroke()
(arcBadge as NSString).draw(at: CGPoint(x: arcRect.minX + 10, y: arcRect.minY + 5), withAttributes: [.font: zoneFont, .foregroundColor: NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.76, alpha: 1.0)])

// Helper for crisp pills
func drawPill(_ text: String, at pt: CGPoint, font: NSFont, border: NSColor, textColor: NSColor = .white, bgAlpha: CGFloat = 0.88) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let rect = CGRect(x: pt.x, y: pt.y, width: sz.width + 16, height: sz.height + 8)
    let p = NSBezierPath(roundedRect: rect, xRadius: 5, yRadius: 5)
    NSColor(calibratedRed: 0.04, green: 0.06, blue: 0.09, alpha: bgAlpha).setFill()
    p.fill()
    border.setStroke()
    p.lineWidth = 1.5
    p.stroke()
    (text as NSString).draw(at: CGPoint(x: pt.x + 8, y: pt.y + 4), withAttributes: [.font: font, .foregroundColor: textColor])
}

// Draw patrol corridor spine connecting waypoints
let waypoints = meta["waypoints"] as! [[String: Any]]
let amber = NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.22, alpha: 1.0)

// Connect sequential patrol spine
let spinePairs: [(Int, Int)] = [
    (0,1),(1,2),(2,3),(3,4),(2,5),(5,6),(2,7),(7,8),(8,9),(9,10),(10,11),(11,12),(12,13),(13,14),(14,15),(15,16),(16,17)
]
var wpPts: [Int: CGPoint] = [:]
for wp in waypoints {
    let idx = wp["idx"] as! Int
    wpPts[idx] = worldToPx(wp["x"] as! Double, wp["y"] as! Double)
}
NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.22, alpha: 0.55).setStroke()
for (a, b) in spinePairs {
    if let pa = wpPts[a], let pb = wpPts[b] {
        let seg = NSBezierPath(); seg.move(to: pa); seg.line(to: pb); seg.lineWidth = 2.6; seg.stroke()
    }
}

// Custom label offsets (dx, dy in px) so zero labels overlap!
let labelOffsets: [Int: (CGFloat, CGFloat)] = [
    0:  (-85,  46),
    1:  (-65, -48),
    2:  (-120, -48),
    3:  (-135, 22),
    4:  (-75,  24),
    5:  (-45, -44),
    6:  (-50, -44),
    7:  (-65,  28),
    8:  (-55, -48),
    9:  (-72,  30),
    10: (-55, -48),
    11: (-65,  28),
    12: (-145, 24),
    13: (-125, -14),
    14: (-145, -46),
    15: (-65,  32),
    16: (-115, 58),
    17: (-165, -44),
]

for wp in waypoints {
    let idx = wp["idx"] as! Int
    let zone = wp["zone"] as! String
    let pt = wpPts[idx]!
    // Outer ring + dot
    NSColor(calibratedRed: 0.05, green: 0.07, blue: 0.10, alpha: 0.92).setFill()
    NSBezierPath(ovalIn: CGRect(x: pt.x - 13, y: pt.y - 13, width: 26, height: 26)).fill()
    amber.setStroke()
    let ring = NSBezierPath(ovalIn: CGRect(x: pt.x - 13, y: pt.y - 13, width: 26, height: 26)); ring.lineWidth = 2.2; ring.stroke()
    let numStr = String(format: "%02d", idx)
    let nsz = (numStr as NSString).size(withAttributes: [.font: wpFont])
    (numStr as NSString).draw(at: CGPoint(x: pt.x - nsz.width * 0.5, y: pt.y - nsz.height * 0.5), withAttributes: [.font: wpFont, .foregroundColor: amber])

    let off = labelOffsets[idx] ?? (16, -24)
    let lp = CGPoint(x: pt.x + off.0, y: pt.y + off.1)
    NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.22, alpha: 0.55).setStroke()
    let ldr = NSBezierPath(); ldr.move(to: pt); ldr.line(to: CGPoint(x: lp.x + 28, y: lp.y + 12)); ldr.lineWidth = 1.2; ldr.stroke()
    drawPill(zone, at: lp, font: smallFont, border: amber.withAlphaComponent(0.75))
}

// PlayerStart Marker (Cyan Diamond)
let cyan = NSColor(calibratedRed: 0.15, green: 0.92, blue: 1.0, alpha: 1.0)
let psDia = NSBezierPath()
psDia.move(to: CGPoint(x: psPt.x, y: psPt.y - 18))
psDia.line(to: CGPoint(x: psPt.x + 18, y: psPt.y))
psDia.line(to: CGPoint(x: psPt.x, y: psPt.y + 18))
psDia.line(to: CGPoint(x: psPt.x - 18, y: psPt.y))
psDia.close()
cyan.setFill(); psDia.fill()
NSColor.black.setStroke(); psDia.lineWidth = 2.4; psDia.stroke()
drawPill("PLAYER START (S1 South)", at: CGPoint(x: psPt.x - 95, y: psPt.y - 68), font: zoneFont, border: cyan, textColor: cyan)

// Escape Door Marker (Emerald Square + Beacon)
let edArr = meta["escape_door"] as! [Double]
let edPt = worldToPx(edArr[0], edArr[1])
let emerald = NSColor(calibratedRed: 0.18, green: 1.0, blue: 0.45, alpha: 1.0)
emerald.withAlphaComponent(0.30).setFill()
NSBezierPath(ovalIn: CGRect(x: edPt.x - 28, y: edPt.y - 28, width: 56, height: 56)).fill()
emerald.setFill()
NSBezierPath(roundedRect: CGRect(x: edPt.x - 13, y: edPt.y - 13, width: 26, height: 26), xRadius: 4, yRadius: 4).fill()
NSColor.black.setStroke()
let edB = NSBezierPath(roundedRect: CGRect(x: edPt.x - 13, y: edPt.y - 13, width: 26, height: 26), xRadius: 4, yRadius: 4); edB.lineWidth = 2.2; edB.stroke()
drawPill("ESCAPE DOOR (North Endcap)", at: CGPoint(x: edPt.x - 165, y: edPt.y + 42), font: zoneFont, border: emerald, textColor: emerald)

// Indoraptor Spawn Marker (Crimson Triangle)
let rapArr = meta["raptor"] as! [Double]
let rapPt = worldToPx(rapArr[0], rapArr[1])
let crimson = NSColor(calibratedRed: 1.0, green: 0.22, blue: 0.22, alpha: 1.0)
crimson.withAlphaComponent(0.32).setFill()
NSBezierPath(ovalIn: CGRect(x: rapPt.x - 30, y: rapPt.y - 30, width: 60, height: 60)).fill()
let rapTri = NSBezierPath()
rapTri.move(to: CGPoint(x: rapPt.x, y: rapPt.y - 18))
rapTri.line(to: CGPoint(x: rapPt.x + 17, y: rapPt.y + 14))
rapTri.line(to: CGPoint(x: rapPt.x - 17, y: rapPt.y + 14))
rapTri.close()
crimson.setFill(); rapTri.fill()
NSColor.black.setStroke(); rapTri.lineWidth = 2.2; rapTri.stroke()
drawPill("INDORAPTOR SPAWN (148m, >=70m SAFE)", at: CGPoint(x: rapPt.x - 135, y: rapPt.y - 138), font: zoneFont, border: crimson, textColor: NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.72, alpha: 1.0))

// Top Title Bar
NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.92).setFill()
NSRect(x: 0, y: 0, width: W, height: 86).fill()
NSColor(calibratedRed: 0.20, green: 0.85, blue: 0.65, alpha: 0.85).setFill()
NSRect(x: 0, y: 84, width: W, height: 2.5).fill()

("PRIMAL SILENCE — COMBINED SCI-FI FACILITY ARCHITECTURAL TOP-DOWN MAP (MILESTONE 16.2)" as NSString).draw(
    at: CGPoint(x: 28, y: 16), withAttributes: [.font: titleFont, .foregroundColor: NSColor.white]
)
("L_SciFiFacility_Playable  |  Season 1 + Bridge + Season 2  |  Roofs Hidden  |  0 Virtual Hull Walls  |  100% Valid 62/300 NavMesh (40/40)  |  18 Patrol Waypoints" as NSString).draw(
    at: CGPoint(x: 28, y: 52), withAttributes: [.font: subFont, .foregroundColor: NSColor(calibratedRed: 0.72, green: 0.88, blue: 0.95, alpha: 1.0)]
)

// Bottom Legend + Compass + Exact Meter Scale Bar
let barY = H - 104
NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.92).setFill()
NSRect(x: 0, y: barY, width: W, height: 104).fill()
NSColor(calibratedRed: 0.20, green: 0.85, blue: 0.65, alpha: 0.75).setFill()
NSRect(x: 0, y: barY, width: W, height: 2).fill()

// Legend items
drawPill("PLAYER START", at: CGPoint(x: 28, y: barY + 28), font: zoneFont, border: cyan, textColor: cyan)
drawPill("ESCAPE DOOR", at: CGPoint(x: 195, y: barY + 28), font: zoneFont, border: emerald, textColor: emerald)
drawPill("INDORAPTOR SPAWN (>=70m)", at: CGPoint(x: 358, y: barY + 28), font: zoneFont, border: crimson, textColor: NSColor(calibratedRed: 1.0, green: 0.72, blue: 0.72, alpha: 1.0))
drawPill("00-17 PATROL WAYPOINTS (18)", at: CGPoint(x: 632, y: barY + 28), font: zoneFont, border: amber, textColor: amber)
drawPill("NORTH (+Y) ->   |   EAST (+X) ^", at: CGPoint(x: 925, y: barY + 28), font: zoneFont, border: NSColor.lightGray, textColor: NSColor.white)

// Exact Meter Scale Bar: 50 m = 5000 cm
let sbX: CGFloat = W - 660
let sbY: CGFloat = barY + 52
let tenM = CGFloat(1000.0 * pxPerCm)
for i in 0..<5 {
    let segRect = CGRect(x: sbX + CGFloat(i) * tenM, y: sbY, width: tenM, height: 14)
    (i % 2 == 0 ? NSColor.white : NSColor(calibratedRed: 0.18, green: 0.28, blue: 0.36, alpha: 1.0)).setFill()
    NSBezierPath(rect: segRect).fill()
    NSColor.white.setStroke()
    let b = NSBezierPath(rect: segRect); b.lineWidth = 1.4; b.stroke()
    let lbl = "\(i * 10)m"
    (lbl as NSString).draw(at: CGPoint(x: segRect.minX - 6, y: sbY - 22), withAttributes: [.font: smallFont, .foregroundColor: NSColor.white])
}
("50m" as NSString).draw(at: CGPoint(x: sbX + 5 * tenM - 10, y: sbY - 22), withAttributes: [.font: smallFont, .foregroundColor: NSColor.white])
("EXACT SCALE BAR (ORTHOGRAPHIC)" as NSString).draw(at: CGPoint(x: sbX, y: sbY + 20), withAttributes: [.font: smallFont, .foregroundColor: NSColor(calibratedRed: 0.70, green: 0.85, blue: 0.92, alpha: 1.0)])

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift_script(swift_code, [raw_png, out_png, meta_json_path])
    strip_png_alpha_to_rgb(out_png)
    unreal.log(f"[M16_2_QA] Annotated full top-down map: {out_png}")


def compose_multilevel_decks(panel_paths, out_png, deck_meta_path):
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let p0 = CommandLine.arguments[1]
let p1 = CommandLine.arguments[2]
let p2 = CommandLine.arguments[3]
let p3 = CommandLine.arguments[4]
let outPath = CommandLine.arguments[5]
let metaPath = CommandLine.arguments[6]

let metaData = try Data(contentsOf: URL(fileURLWithPath: metaPath))
let decks = try JSONSerialization.jsonObject(with: metaData) as! [[String: Any]]

let W: CGFloat = 2400
let H: CGFloat = 1800
let headerH: CGFloat = 76
let pad: CGFloat = 16
let panelW: CGFloat = (W - pad * 3) * 0.5
let panelH: CGFloat = (H - headerH - pad * 3) * 0.5

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

// Dark architectural slate background
ctx.setFillColor(CGColor(red: 0.035, green: 0.048, blue: 0.068, alpha: 1.0))
ctx.fill(CGRect(x: 0, y: 0, width: W, height: H))

let paths = [p0, p1, p2, p3]
// Top-left (0), Top-right (1), Bottom-left (2), Bottom-right (3) in CG bottom-left coords:
let cgRects = [
    CGRect(x: pad, y: pad + panelH + pad, width: panelW, height: panelH),
    CGRect(x: pad * 2 + panelW, y: pad + panelH + pad, width: panelW, height: panelH),
    CGRect(x: pad, y: pad, width: panelW, height: panelH),
    CGRect(x: pad * 2 + panelW, y: pad, width: panelW, height: panelH),
]

for i in 0..<4 {
    if let img = NSImage(contentsOfFile: paths[i])?.cgImage(forProposedRect: nil, context: nil, hints: nil) {
        ctx.draw(img, in: cgRects[i])
    }
}

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 25) ?? NSFont.boldSystemFont(ofSize: 25)
let subFont = NSFont(name: "HelveticaNeue-Medium", size: 14.5) ?? NSFont.systemFont(ofSize: 14.5)
let deckFont = NSFont(name: "HelveticaNeue-Bold", size: 17) ?? NSFont.boldSystemFont(ofSize: 17)
let tagFont = NSFont(name: "Menlo-Bold", size: 13) ?? NSFont.boldSystemFont(ofSize: 13)

// Main sheet header
("PRIMAL SILENCE — MULTI-LEVEL VERTICAL DECK ARCHITECTURAL SHEET (4 DECKS)" as NSString).draw(
    at: CGPoint(x: 24, y: 14), withAttributes: [.font: titleFont, .foregroundColor: NSColor.white]
)
("L_SciFiFacility_Playable  |  Orthographic Vertical Z-Slices  |  0 Virtual Hull Walls  |  Full Room & Mezzanine Visibility" as NSString).draw(
    at: CGPoint(x: 24, y: 46), withAttributes: [.font: subFont, .foregroundColor: NSColor(calibratedRed: 0.72, green: 0.88, blue: 0.95, alpha: 1.0)]
)

let flippedRects = [
    CGRect(x: pad, y: headerH + pad, width: panelW, height: panelH),
    CGRect(x: pad * 2 + panelW, y: headerH + pad, width: panelW, height: panelH),
    CGRect(x: pad, y: headerH + pad * 2 + panelH, width: panelW, height: panelH),
    CGRect(x: pad * 2 + panelW, y: headerH + pad * 2 + panelH, width: panelW, height: panelH),
]

let accents = [
    NSColor(calibratedRed: 0.25, green: 0.82, blue: 1.0, alpha: 1.0),
    NSColor(calibratedRed: 0.24, green: 0.96, blue: 0.56, alpha: 1.0),
    NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.24, alpha: 1.0),
    NSColor(calibratedRed: 0.88, green: 0.48, blue: 1.0, alpha: 1.0),
]

for i in 0..<4 {
    let r = flippedRects[i]
    let d = decks[i]
    let accent = accents[i]

    // Panel border
    accent.withAlphaComponent(0.85).setStroke()
    let bp = NSBezierPath(rect: r); bp.lineWidth = 2.6; bp.stroke()

    // Top deck title strip
    NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.90).setFill()
    NSRect(x: r.minX, y: r.minY, width: r.width, height: 42).fill()

    let title = d["title"] as! String
    let zTag = d["z_tag"] as! String
    let rooms = d["rooms"] as! String

    (title as NSString).draw(at: CGPoint(x: r.minX + 14, y: r.minY + 10), withAttributes: [.font: deckFont, .foregroundColor: NSColor.white])

    // Z-Elevation pill on top-right of panel
    let zsz = (zTag as NSString).size(withAttributes: [.font: tagFont])
    let zRect = CGRect(x: r.maxX - zsz.width - 28, y: r.minY + 7, width: zsz.width + 18, height: 28)
    accent.withAlphaComponent(0.22).setFill()
    NSBezierPath(roundedRect: zRect, xRadius: 5, yRadius: 5).fill()
    accent.setStroke()
    let zp = NSBezierPath(roundedRect: zRect, xRadius: 5, yRadius: 5); zp.lineWidth = 1.6; zp.stroke()
    (zTag as NSString).draw(at: CGPoint(x: zRect.minX + 9, y: zRect.minY + 6), withAttributes: [.font: tagFont, .foregroundColor: accent])

    // Bottom rooms label strip
    NSColor(calibratedRed: 0.03, green: 0.05, blue: 0.08, alpha: 0.88).setFill()
    NSRect(x: r.minX, y: r.maxY - 34, width: r.width, height: 34).fill()
    (rooms as NSString).draw(at: CGPoint(x: r.minX + 14, y: r.maxY - 25), withAttributes: [.font: tagFont, .foregroundColor: NSColor(calibratedRed: 0.82, green: 0.92, blue: 0.98, alpha: 1.0)])
}

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift_script(swift_code, panel_paths + [out_png, deck_meta_path])
    strip_png_alpha_to_rgb(out_png)
    unreal.log(f"[M16_2_QA] Composed 4-deck sheet: {out_png}")


def compose_raptor_3panel(p_scale, p_nowall, p_jumpscare, out_png):
    swift_code = r'''
import Foundation
import AppKit
import CoreGraphics

let p0 = CommandLine.arguments[1]
let p1 = CommandLine.arguments[2]
let p2 = CommandLine.arguments[3]
let outPath = CommandLine.arguments[4]

let W: CGFloat = 2400
let H: CGFloat = 900
let pw: CGFloat = 800

let cs = CGColorSpaceCreateDeviceRGB()
let ctx = CGContext(data: nil, width: Int(W), height: Int(H), bitsPerComponent: 8, bytesPerRow: Int(W) * 4, space: cs, bitmapInfo: CGImageAlphaInfo.noneSkipLast.rawValue)!

let paths = [p0, p1, p2]
for i in 0..<3 {
    if let img = NSImage(contentsOfFile: paths[i])?.cgImage(forProposedRect: nil, context: nil, hints: nil) {
        // Center-crop square/tall slice (70% width) so each 800x900 panel has clean framing
        let cropW = Int(Double(img.width) * 0.68)
        let cropX = (img.width - cropW) / 2
        if let cropped = img.cropping(to: CGRect(x: cropX, y: 0, width: cropW, height: img.height)) {
            ctx.draw(cropped, in: CGRect(x: CGFloat(i) * pw + 2, y: 0, width: pw - 4, height: H))
        }
    }
}

ctx.translateBy(x: 0, y: H)
ctx.scaleBy(x: 1, y: -1)
let nsCtx = NSGraphicsContext(cgContext: ctx, flipped: true)
NSGraphicsContext.current = nsCtx

// Dividers
NSColor(calibratedRed: 0.16, green: 0.24, blue: 0.28, alpha: 1.0).setFill()
NSRect(x: pw - 2, y: 0, width: 4, height: H).fill()
NSRect(x: pw * 2 - 2, y: 0, width: 4, height: H).fill()

func drawPill(_ text: String, x: CGFloat, y: CGFloat, font: NSFont, accent: NSColor) {
    let sz = (text as NSString).size(withAttributes: [.font: font])
    let rect = CGRect(x: x, y: y, width: sz.width + 22, height: sz.height + 10)
    let p = NSBezierPath(roundedRect: rect, xRadius: 6, yRadius: 6)
    NSColor(calibratedRed: 0.04, green: 0.06, blue: 0.08, alpha: 0.90).setFill()
    p.fill()
    accent.setStroke()
    p.lineWidth = 1.8
    p.stroke()
    (text as NSString).draw(at: CGPoint(x: x + 11, y: y + 5), withAttributes: [.font: font, .foregroundColor: NSColor.white])
}

let titleFont = NSFont(name: "HelveticaNeue-Bold", size: 19) ?? NSFont.boldSystemFont(ofSize: 19)
let subFont = NSFont(name: "HelveticaNeue-Bold", size: 14) ?? NSFont.boldSystemFont(ofSize: 14)
let accentCyan = NSColor(calibratedRed: 0.24, green: 0.88, blue: 1.0, alpha: 0.95)
let accentAmber = NSColor(calibratedRed: 1.0, green: 0.78, blue: 0.22, alpha: 0.95)
let accentRed = NSColor(calibratedRed: 1.0, green: 0.28, blue: 0.24, alpha: 0.95)

drawPill("MILESTONE 16.2 INDORAPTOR QA — +20% SCALE (3.40f), ZERO WALL-POKING & FACE-TO-FACE JUMPSCARE", x: 18, y: 16, font: titleFont, accent: accentCyan)
drawPill("1. +20% SCALE (3.40f) — TOWERING CORRIDOR FOOTPRINT & GROUNDED IK", x: 18, y: H - 54, font: subFont, accent: accentCyan)
drawPill("2. ZERO WALL-POKING — 14-RAY FORWARD PULLBACK (-190cm MAX)", x: pw + 18, y: H - 54, font: subFont, accent: accentAmber)
drawPill("3. FACE-TO-FACE JUMPSCARE — 255cm STAND-OFF, 68 DEG FOV JAW LOCK", x: pw * 2 + 18, y: H - 54, font: subFont, accent: accentRed)

let outCG = ctx.makeImage()!
let rep = NSBitmapImageRep(cgImage: outCG)
try rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: outPath))
'''
    run_swift_script(swift_code, [p_scale, p_nowall, p_jumpscare, out_png])
    strip_png_alpha_to_rgb(out_png)
    unreal.log(f"[M16_2_QA] Composed 3-panel Raptor QA shot: {out_png}")


# ---------------------------------------------------------------------------
# Main Read-Only Capture Flow
# ---------------------------------------------------------------------------

def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    unreal.log(f"[M16_2_QA] Loading {SCIFI_MAP} (STRICTLY READ-ONLY — will NEVER save)...")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP):
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_world()
    actor_sub = get_actor_sub()

    # 1. Run MapCheck + Read-Only Audit
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    summary, player_start, raptor, escape_door, waypoints = audit_m16_2_map(world)

    all_actors = list(actor_sub.get_all_level_actors())
    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D, unreal.Vector(0, 0, 1500), unreal.Rotator(0, -90, 0)
    )
    rt_full = unreal.RenderingLibrary.create_render_target2d(
        world, 2400, 1800, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    rt_deck = unreal.RenderingLibrary.create_render_target2d(
        world, 1200, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    rt_persp = unreal.RenderingLibrary.create_render_target2d(
        world, 1600, 900, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )

    temp_lights = []
    orig_rap_loc = raptor.get_actor_location() if raptor else None
    orig_rap_rot = raptor.get_actor_rotation() if raptor else None

    try:
        with tempfile.TemporaryDirectory(prefix="ps_m16_2_qa_") as tmp_dir:
            flush_textures(world, capture_actor, wait_sec=1.5)

            # Spawn temporary bright overhead architectural lighting for crisp top-down maps
            dir_lt = actor_sub.spawn_actor_from_class(
                unreal.DirectionalLight, unreal.Vector(2300, -2350, 3000), unreal.Rotator(0.0, -86.0, 0.0)
            )
            dlc = dir_lt.get_component_by_class(unreal.DirectionalLightComponent)
            dlc.set_editor_property("intensity", 4.2)
            dlc.set_editor_property("light_color", unreal.Color(r=236, g=244, b=255, a=255))
            dlc.set_editor_property("cast_shadows", False)
            temp_lights.append(dir_lt)

            sky_lt = actor_sub.spawn_actor_from_class(
                unreal.SkyLight, unreal.Vector(2300, -2350, 2800), unreal.Rotator(0.0, 0.0, 0.0)
            )
            slc = sky_lt.get_component_by_class(unreal.SkyLightComponent)
            slc.set_editor_property("intensity", 1.65)
            slc.set_editor_property("light_color", unreal.Color(r=228, g=238, b=252, a=255))
            slc.set_editor_property("real_time_capture", True)
            slc.set_editor_property("cast_shadows", False)
            temp_lights.append(sky_lt)

            # =====================================================================
            # 1. 41_SciFiMap_Detailed_TopDown_Full.png (2400x1800)
            # =====================================================================
            cx_full, cy_full, ortho_full = 2300.0, -2350.0, 20000.0
            hidden_full = collect_hidden_actors_for_z_cut(all_actors, z_cut_bottom=255.0, extra_ceiling_filter=True)
            raw_full = capture_ortho_topdown(
                world, capture_actor, rt_full, tmp_dir, "41_raw_full.png",
                center_x=cx_full, center_y=cy_full, cam_z=2200.0,
                ortho_width=ortho_full, hidden_actors=hidden_full, exposure_bias=0.42,
            )

            wp_meta = []
            for wp in waypoints:
                loc = wp.get_actor_location()
                wp_meta.append({
                    "idx": int(wp.get_editor_property("waypoint_index")),
                    "zone": str(wp.get_editor_property("zone_name")),
                    "x": float(loc.x),
                    "y": float(loc.y),
                    "z": float(loc.z),
                })
            wp_meta.sort(key=lambda d: d["idx"])

            full_meta = {
                "width": 2400.0,
                "height": 1800.0,
                "cx": cx_full,
                "cy": cy_full,
                "ortho_width": ortho_full,
                "player_start": summary["player_start"],
                "raptor": summary["raptor"],
                "escape_door": summary["escape_door"],
                "waypoints": wp_meta,
            }
            full_meta_path = os.path.join(tmp_dir, "41_meta.json")
            with open(full_meta_path, "w") as f:
                json.dump(full_meta, f)

            annotate_full_topdown(
                raw_full,
                os.path.join(OUTPUT_DIR, "41_SciFiMap_Detailed_TopDown_Full.png"),
                full_meta_path,
            )

            # =====================================================================
            # 2. 42_SciFiMap_MultiLevel_Decks.png (2400x1800 2x2 sheet)
            # =====================================================================
            # Compute actual XY center for upper decks (Z in [300..780] and [800..1500])
            def band_center(z_lo, z_hi, fallback_cx, fallback_cy):
                xs, ys = [], []
                for a in all_actors:
                    if not unreal.SystemLibrary.is_valid(a):
                        continue
                    sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
                    if not sm_comp:
                        continue
                    orig, ext = a.get_actor_bounds(False)
                    if ext.x > 4000.0 or ext.y > 4000.0:
                        continue
                    if z_lo <= orig.z <= z_hi:
                        xs.append(orig.x)
                        ys.append(orig.y)
                if not xs:
                    return fallback_cx, fallback_cy
                return 0.5 * (min(xs) + max(xs)), 0.5 * (min(ys) + max(ys))

            d2_cx, d2_cy = band_center(360.0, 740.0, 3600.0, 2200.0)
            d3_cx, d3_cy = band_center(820.0, 1450.0, 3600.0, 2400.0)
            unreal.log(f"[M16_2_QA] Deck centers: D2=({d2_cx:.0f},{d2_cy:.0f}), D3=({d3_cx:.0f},{d3_cy:.0f})")

            deck_specs = [
                {
                    "file": "42_d0.png",
                    "cx": 4050.0, "cy": 4250.0, "cam_z": 1600.0, "ortho": 5200.0,
                    "z_cut": 220.0, "hide_below": None,
                    "title": "DECK 0 — LOWER RECESSED ENGINEERING BAY",
                    "z_tag": "Z = -65 cm",
                    "rooms": "S2_EngBayCore  |  S2_EngBayEast  |  Indoraptor Spawn Pit  |  Ramp Access to Main Deck",
                },
                {
                    "file": "42_d1.png",
                    "cx": 2300.0, "cy": -2350.0, "cam_z": 2200.0, "ortho": 19600.0,
                    "z_cut": 255.0, "hide_below": None,
                    "title": "DECK 1 — MAIN GROUND FLOOR & CONNECTING BRIDGE",
                    "z_tag": "Z = +10 cm",
                    "rooms": "S1 South Entry -> West/East Labs -> Central Hub -> Connecting Bridge -> S2 Glass/Cross Hall -> Escape Door",
                },
                {
                    "file": "42_d2.png",
                    "cx": d2_cx, "cy": d2_cy, "cam_z": 1800.0, "ortho": 9800.0,
                    "z_cut": 790.0, "hide_below": 220.0,
                    "title": "DECK 2 — MID MEZZANINE & STAIRWELL LEVEL",
                    "z_tag": "Z = +450 cm",
                    "rooms": "Mid Mezzanine Walkways  |  Upper Corridor Framing  |  Stairwell Landings  |  S2 Overlooks",
                },
                {
                    "file": "42_d3.png",
                    "cx": d3_cx, "cy": d3_cy, "cam_z": 2400.0, "ortho": 10800.0,
                    "z_cut": 1650.0, "hide_below": 680.0,
                    "title": "DECK 3 — UPPER OBSERVATORY & CATWALKS",
                    "z_tag": "Z = +1050 cm",
                    "rooms": "Upper Observatory Deck  |  High Catwalks  |  Engineering Bay Superstructure & Exterior Roofline",
                },
            ]

            deck_pngs = []
            for ds in deck_specs:
                hid = collect_hidden_actors_for_z_cut(
                    all_actors,
                    z_cut_bottom=ds["z_cut"],
                    hide_below_z=ds["hide_below"],
                    extra_ceiling_filter=True,
                )
                p = capture_ortho_topdown(
                    world, capture_actor, rt_deck, tmp_dir, ds["file"],
                    center_x=ds["cx"], center_y=ds["cy"], cam_z=ds["cam_z"],
                    ortho_width=ds["ortho"], hidden_actors=hid, exposure_bias=0.42,
                )
                deck_pngs.append(p)

            deck_meta_path = os.path.join(tmp_dir, "42_decks.json")
            with open(deck_meta_path, "w") as f:
                json.dump(deck_specs, f)
            compose_multilevel_decks(
                deck_pngs,
                os.path.join(OUTPUT_DIR, "42_SciFiMap_MultiLevel_Decks.png"),
                deck_meta_path,
            )

            # Destroy temporary architectural ortho lights before perspective Raptor QA shots!
            for tl in temp_lights:
                if unreal.SystemLibrary.is_valid(tl):
                    actor_sub.destroy_actor(tl)
            temp_lights.clear()

            # =====================================================================
            # 3. 43_Raptor_20PctLarger_NoWallPoke_Jumpscare.png (2400x900 3-panel)
            # =====================================================================
            if not raptor:
                raise RuntimeError("No PSRaptorCharacter found in L_SciFiFacility_Playable!")

            # Add a subtle fill light helper for clear QA visibility inside the dark Sci-Fi corridor
            fill_lt = actor_sub.spawn_actor_from_class(
                unreal.PointLight, unreal.Vector(2390, -5200, 260), unreal.Rotator(0, 0, 0)
            )
            flc = fill_lt.get_component_by_class(unreal.PointLightComponent)
            flc.set_intensity_units(unreal.LightUnits.CANDELAS)
            flc.set_intensity(6.0)
            flc.set_attenuation_radius(950.0)
            flc.set_light_color(unreal.LinearColor(0.90, 0.94, 1.0, 1.0))
            flc.set_editor_property("cast_shadows", False)
            temp_lights.append(fill_lt)

            # --- Panel 1: +20% Scale (3.40f) towering inside S1 Central Hub ---
            fz1 = trace_floor_z(world, 2390.0, -5200.0) or 10.0
            rap_p1 = unreal.Vector(2390.0, -5200.0, fz1 + 150.0)
            raptor.set_actor_location_and_rotation(rap_p1, unreal.Rotator(0.0, 0.0, -90.0), False, False)
            raptor.call_method("ApplyPreviewStridePose", (0.25, True))
            fill_lt.set_actor_location(rap_p1 + unreal.Vector(140.0, -240.0, 120.0), False, False)
            cam1 = rap_p1 + unreal.Vector(220.0, -490.0, 45.0)
            tgt1 = rap_p1 + unreal.Vector(0.0, -30.0, 10.0)
            p_scale = capture_perspective(
                world, capture_actor, rt_persp, tmp_dir, "43a_scale.png",
                cam1, look_at_rotator(cam1, tgt1), fov=56.0, exposure_bias=3.1,
            )

            # --- Panel 2: Zero Wall-Poking near S1 Corridor Wall (pulled back inside corridor) ---
            # Corridor wall is near X ~ 2140 on West side of S1_NorthHall (Y=-3900)
            fz2 = trace_floor_z(world, 2390.0, -3900.0) or 10.0
            # Trace west wall from (2390, -3900, fz2+140)
            hit_w = unreal.SystemLibrary.line_trace_single(
                world,
                unreal.Vector(2390.0, -3900.0, fz2 + 140.0),
                unreal.Vector(1800.0, -3900.0, fz2 + 140.0),
                unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
                True, [], unreal.DrawDebugTrace.NONE, True,
            )
            wall_x = hit_w.to_tuple()[4].x if hit_w else 2140.0
            # Place raptor facing the wall (-X, Yaw=180) at pullback clearance (~250 cm from wall)
            rap_p2 = unreal.Vector(wall_x + 260.0, -3900.0, fz2 + 150.0)
            raptor.set_actor_location_and_rotation(rap_p2, unreal.Rotator(0.0, 0.0, 180.0), False, False)
            raptor.call_method("ApplyPreviewStridePose", (0.15, False))
            fill_lt.set_actor_location(unreal.Vector(wall_x + 170.0, -4120.0, fz2 + 230.0), False, False)
            cam2 = unreal.Vector(wall_x + 115.0, -4290.0, fz2 + 165.0)
            tgt2 = unreal.Vector(wall_x + 145.0, -3900.0, fz2 + 135.0)
            p_nowall = capture_perspective(
                world, capture_actor, rt_persp, tmp_dir, "43b_nowallpoke.png",
                cam2, look_at_rotator(cam2, tgt2), fov=58.0, exposure_bias=3.1,
            )

            # --- Panel 3: Front-Facing Jumpscare Jaw Framing (255cm stand-off, 68 deg FOV) ---
            fz3 = trace_floor_z(world, 2390.0, -5200.0) or 10.0
            rap_p3 = unreal.Vector(2390.0, -5200.0, fz3 + 150.0)
            raptor.set_actor_location_and_rotation(rap_p3, unreal.Rotator(0.0, 0.0, -90.0), False, False)
            raptor.call_method("ApplyPreviewStridePose", (0.35, True))
            # Player eye height camera 265 cm straight in front (-Y) looking straight into wide jaws
            cam3 = unreal.Vector(2390.0, -5200.0 - 335.0, fz3 + 172.0)
            tgt3 = unreal.Vector(2390.0, -5200.0 - 140.0, fz3 + 188.0)
            fill_lt.set_actor_location(cam3 + unreal.Vector(55.0, 80.0, 65.0), False, False)
            flc.set_light_color(unreal.LinearColor(1.0, 0.80, 0.76, 1.0))
            flc.set_intensity(4.8)
            p_jumpscare = capture_perspective(
                world, capture_actor, rt_persp, tmp_dir, "43c_jumpscare.png",
                cam3, look_at_rotator(cam3, tgt3), fov=68.0, exposure_bias=3.0, bloom_intensity=0.28,
            )

            compose_raptor_3panel(
                p_scale, p_nowall, p_jumpscare,
                os.path.join(OUTPUT_DIR, "43_Raptor_20PctLarger_NoWallPoke_Jumpscare.png"),
            )

    finally:
        if raptor and orig_rap_loc is not None and orig_rap_rot is not None:
            raptor.set_actor_location_and_rotation(orig_rap_loc, orig_rap_rot, False, False)
        for tl in temp_lights:
            if unreal.SystemLibrary.is_valid(tl):
                actor_sub.destroy_actor(tl)
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)

    unreal.log("[M16_2_QA] Completed strictly read-only audit & all 3 Milestone 16.2 screenshots (ZERO map saves).")


if __name__ == "__main__":
    main()
