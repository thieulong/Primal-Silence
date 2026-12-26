"""
Milestone 15.1 Read-Only Map Audit & Visual QA Screenshot Capture for Primal Silence.

Performs a read-only audit of /Game/Maps/L_SciFiFacility_Playable (MapCheck, zero-prop
verification, 60 cm overhead fixture/ceiling light audit, 62/300 RecastNavMesh path
verification across all waypoints from both PlayerStart and PS_Indoraptor) and captures
2 opaque 1600x900 24-bit RGB PNG screenshots into docs/screenshots/:
  1. 31_SciFiMap_CleanNoProps.png        - S1 West Lab & Corridor showing clean architecture
                                           with zero floating breaker/flare/bulkhead/hiding props.
  2. 32_SciFiMap_TrueCeilingLights.png   - S1 North Hall looking North through Connecting Bridge
                                           showing real-fixture-only ceiling lights & RotatingBeacon.

IMPORTANT: This script NEVER saves L_SciFiFacility_Playable.umap (or any other map).
The temporary SceneCapture2D actor exists strictly in memory and is destroyed before exit.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/capture_m15_1_views.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import struct
import zlib
import unreal


SCIFI_MAP = "/Game/Maps/L_SciFiFacility_Playable"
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
        unreal.log_warning(f"[M15_1_QA] Not a PNG header: {png_path}")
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
        unreal.log_warning(
            f"[M15_1_QA] Unexpected PNG format (bit_depth={bit_depth}, color_type={color_type}) for {png_path}"
        )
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
# Audit & Capture Helpers
# ---------------------------------------------------------------------------

def get_editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def audit_map(world):
    """Read-only audit of actors, zero mission props, 60cm overhead light fixtures, and NavMesh."""
    ws = world.get_world_settings()
    gm = ws.get_editor_property("default_game_mode")
    gm_name = gm.get_name() if gm else "None"

    all_actors = list(get_actor_sub().get_all_level_actors())
    counts = {
        "total_actors": len(all_actors),
        "PlayerStart": 0,
        "PSRaptorCharacter": 0,
        "PSPatrolWaypoint": 0,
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
    recast = None
    waypoints = []
    positional_lights = []

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        if cls_name in counts:
            counts[cls_name] += 1
        if cls_name == "PlayerStart" and player_start is None:
            player_start = a
        elif cls_name == "PSRaptorCharacter" and raptor is None:
            raptor = a
        elif cls_name == "RecastNavMesh" and recast is None:
            recast = a
        elif cls_name == "PSPatrolWaypoint":
            waypoints.append(a)
        if cls_name in ("SpotLight", "PointLight", "RectLight", "PSDynamicLightActor"):
            positional_lights.append(a)

    # 1. RecastNavMesh properties
    nav_props = {}
    if recast:
        for prop in ("agent_radius", "agent_height", "cell_size", "agent_max_step_height", "agent_max_slope"):
            try:
                nav_props[prop] = float(recast.get_editor_property(prop))
            except Exception:
                pass

    # 2. Overhead 60cm fixture/ceiling audit for every positional light
    # Build static mesh bounding boxes for fast geometric overhead check (includes NoCollision light fixtures)
    sm_boxes = []
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        if a.get_class().get_name() != "StaticMeshActor":
            continue
        orig, ext = a.get_actor_bounds(False)
        if ext.x > 1.0 or ext.y > 1.0 or ext.z > 1.0:
            sm_boxes.append((a.get_actor_label(), orig, ext))

    orphan_lights = []
    for lt in positional_lights:
        loc = lt.get_actor_location()
        # Check if any StaticMeshActor bounding box overlaps XY (within 40cm margin) and sits within [loc.z - 10, loc.z + 60]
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

    # 3. NavMesh pathfinding verification across all waypoints from both PlayerStart and PS_Indoraptor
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

    # Cross-wing PlayerStart <-> PS_Indoraptor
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
        "orphan_lights_without_60cm_ceiling_or_fixture": len(orphan_lights),
        "orphan_light_details": orphan_lights[:10],
        "nav_valid_paths": valid_paths,
        "nav_total_paths": total_paths,
        "nav_failed_paths": failed_paths,
    }
    unreal.log("[M15_1_QA] AUDIT_SUMMARY=" + json.dumps(report))
    return report


def capture_view(
    world,
    capture_actor,
    render_target,
    filename,
    location,
    rotation,
    fov=84.0,
    exposure_bias=3.1,
    min_brightness=0.35,
    max_brightness=0.35,
    warmup_frames=4,
    bloom_intensity=0.55,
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

    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, OUTPUT_DIR, filename)
    full_path = os.path.join(OUTPUT_DIR, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[M15_1_QA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[M15_1_QA] FAILED to export {full_path}")


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    unreal.log(f"[M15_1_QA] Loading map (read-only): {SCIFI_MAP}")
    ok = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(SCIFI_MAP)
    if not ok:
        raise RuntimeError(f"Failed to load {SCIFI_MAP}")

    world = get_editor_world()
    if not world:
        raise RuntimeError("Failed to acquire editor world")

    # 1. Run MapCheck and read-only audit
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    audit_map(world)

    # 2. Spawn temporary SceneCapture2D (strictly in memory; never save map)
    actor_sub = get_actor_sub()
    capture_actor = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D,
        unreal.Vector(0.0, 0.0, 200.0),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    render_target = unreal.RenderingLibrary.create_render_target2d(
        world,
        CAPTURE_WIDTH,
        CAPTURE_HEIGHT,
        unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB,
    )

    try:
        # Shot 1: 31_SciFiMap_CleanNoProps.png
        # Season 2 Engineering Approach & Bay showing clean Sci-Fi architecture with zero floating mission props
        capture_view(
            world,
            capture_actor,
            render_target,
            "31_SciFiMap_CleanNoProps.png",
            unreal.Vector(3970.0, 2850.0, 185.0),
            unreal.Rotator(0.0, -5.0, 90.0),
            fov=84.0,
            exposure_bias=3.1,
        )

        # Shot 2: 32_SciFiMap_TrueCeilingLights.png
        # Connecting Bridge & S2 Glass Corridor looking North (+8 deg pitch) showing real-fixture-only ceiling lights & RotatingBeacon
        capture_view(
            world,
            capture_actor,
            render_target,
            "32_SciFiMap_TrueCeilingLights.png",
            unreal.Vector(2390.0, -2850.0, 180.0),
            unreal.Rotator(0.0, 8.0, 90.0),
            fov=84.0,
            exposure_bias=3.1,
        )
    finally:
        if unreal.SystemLibrary.is_valid(capture_actor):
            actor_sub.destroy_actor(capture_actor)

    unreal.log("[M15_1_QA] Completed read-only audit and 2 screenshot captures without saving any map.")


if __name__ == "__main__":
    main()
