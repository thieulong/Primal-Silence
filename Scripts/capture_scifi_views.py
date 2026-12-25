"""
Milestone 13 Verification & Visual Inspection Screenshot Capture for Primal Silence.

Verifies /Game/Maps/L_SciFiFacility_Playable (GameMode, gameplay actors, RecastNavMesh
62/300 agent settings, cross-wing Season 1 <-> Bridge <-> Season 2 NavMesh pathfinding)
and captures 3 1600x900 opaque RGB PNG screenshots into docs/screenshots/:
  1. 19_SciFiMap_Overview.png       - Elevated overview of combined Season 1 + Bridge + Season 2 facility
  2. 20_SciFiMap_Season2Bay.png     - Season 2 Engineering Bay under true dark survival-horror lighting
  3. 21_SciFiMap_RaptorInHall.png   - Indoraptor positioned in the Sci-Fi connecting corridor to verify scale & clearance

IMPORTANT: This script NEVER saves L_SciFiFacility_Playable.umap (or any other map).
All temporary visibility toggles, preview lights, and temporary raptor placement exist
strictly in memory.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/capture_scifi_views.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import struct
import zlib
import unreal


MAP_PATH = "/Game/Maps/L_SciFiFacility_Playable"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUTPUT_DIR = os.path.join(PROJECT_DIR, "docs", "screenshots")
CAPTURE_WIDTH = 1600
CAPTURE_HEIGHT = 900


# ---------------------------------------------------------------------------
# Pure-Python PNG RGBA -> opaque RGB converter (fixes UE5 SCS_FINAL_COLOR_LDR
# inverted alpha channel where opaque scene pixels export with alpha=0).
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
        unreal.log_warning(f"[SciFiQA] Not a PNG header: {png_path}")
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
            f"[SciFiQA] Unexpected PNG format (bit_depth={bit_depth}, color_type={color_type}) for {png_path}"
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
# Verification & Capture Helpers
# ---------------------------------------------------------------------------

def get_editor_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def look_at_rotator(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def verify_map_and_navmesh(world):
    """Audit WorldSettings, gameplay actors, RecastNavMesh config, and cross-wing NavMesh paths."""
    ws = world.get_world_settings()
    gm = ws.get_editor_property("default_game_mode")
    gm_name = gm.get_name() if gm else "None"

    all_actors = list(unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors())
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
        "PostProcessVolume": 0,
        "ExponentialHeightFog": 0,
        "NavMeshBoundsVolume": 0,
        "RecastNavMesh": 0,
    }

    player_start = None
    raptor = None
    recast = None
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

    nav_props = {}
    if recast:
        for prop in ("agent_radius", "agent_height", "cell_size", "agent_max_step_height", "agent_max_slope"):
            try:
                nav_props[prop] = float(recast.get_editor_property(prop))
            except Exception:
                pass

    # Project endpoints to NavMesh and verify cross-wing paths
    def check_path(p_a, p_b, label):
        path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, p_a, p_b)
        if not path:
            unreal.log_error(f"[SciFiQA][Nav] {label}: NO PATH")
            return {"valid": False, "partial": True, "length": 0.0, "points": 0}
        is_valid = bool(path.is_valid())
        is_partial = bool(path.is_partial())
        length = float(path.get_path_length())
        pts = len(path.path_points)
        ok = is_valid and not is_partial
        status = "VALID" if ok else ("PARTIAL" if is_partial else "INVALID")
        unreal.log(f"[SciFiQA][Nav] {label}: {status} (len={length:.1f} cm, pts={pts})")
        return {"valid": ok, "partial": is_partial, "length": round(length, 1), "points": pts}

    s1_start = player_start.get_actor_location() if player_start else unreal.Vector(2390.0, -8600.0, 10.0)
    s1_floor = unreal.Vector(s1_start.x, s1_start.y, 10.0)
    bridge_mid = unreal.Vector(2390.0, -2260.0, 10.0)
    s2_entry = unreal.Vector(2390.0, -1440.0, 10.0)
    rap_loc = raptor.get_actor_location() if raptor else unreal.Vector(3970.0, 4320.0, -80.0)
    rap_floor = unreal.Vector(rap_loc.x, rap_loc.y, rap_loc.z - 150.0)

    nav_results = {
        "S1_to_Bridge": check_path(s1_floor, bridge_mid, "S1_PlayerStart -> Bridge"),
        "Bridge_to_S2Entry": check_path(bridge_mid, s2_entry, "Bridge -> S2_Entry"),
        "S1_to_S2Entry": check_path(s1_floor, s2_entry, "S1_PlayerStart -> S2_Entry"),
        "S2Entry_to_Raptor": check_path(s2_entry, rap_floor, "S2_Entry -> S2_EngBay_Raptor"),
        "S1_to_S2Raptor": check_path(s1_floor, rap_floor, "FULL_CROSS_WING (S1 -> S2)"),
        "S2Raptor_to_S1": check_path(rap_floor, s1_floor, "FULL_CROSS_WING_REV (S2 -> S1)"),
    }

    report = {
        "game_mode": gm_name,
        "actor_counts": counts,
        "recast_nav_props": nav_props,
        "player_start": [round(s1_start.x, 1), round(s1_start.y, 1), round(s1_start.z, 1)],
        "raptor_start": [round(rap_loc.x, 1), round(rap_loc.y, 1), round(rap_loc.z, 1)],
        "nav_results": nav_results,
    }
    unreal.log("[SciFiQA] VERIFY_SUMMARY=" + json.dumps(report))
    return player_start, raptor, report


def toggle_ceilings_for_overview(world, visible):
    """Temporarily hide/show ceiling & roof meshes in memory for top-down architectural overview."""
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
        is_ceil = (
            "ceiling" in label_low
            or "roof" in label_low
            or "ceiling" in sm_low
            or "roof" in sm_low
            or "truss" in label_low
            or "truss" in sm_low
        )
        if is_ceil:
            sm_comp.set_visibility(visible, False)
            sm_comp.set_hidden_in_game(not visible, False)
            toggled.append(sm_comp)
    unreal.log(f"[SciFiQA] Toggled {len(toggled)} ceiling/roof/truss components to visible={visible}")
    return toggled


def set_fog_visible(world, visible):
    for fog in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        if comp:
            comp.set_visibility(visible, False)


def spawn_temp_dir_light(location, rotation, intensity=2.4, color=(0.92, 0.95, 1.0)):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    lt = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, location, rotation)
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
    filename,
    location,
    rotation,
    fov=85.0,
    exposure_bias=2.6,
    min_brightness=0.35,
    max_brightness=0.35,
    warmup_frames=4,
):
    capture_actor.set_actor_location_and_rotation(location, rotation, False, False)
    comp = capture_actor.capture_component2d
    comp.fov_angle = fov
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
    pps.bloom_intensity = 0.65
    comp.post_process_settings = pps

    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, OUTPUT_DIR, filename)
    full_path = os.path.join(OUTPUT_DIR, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[SciFiQA] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[SciFiQA] FAILED to export {full_path}")


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    unreal.log(f"[SciFiQA] Loading map: {MAP_PATH}")
    ok = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level(MAP_PATH)
    if not ok:
        raise RuntimeError(f"Failed to load {MAP_PATH}")

    world = get_editor_world()
    if not world:
        raise RuntimeError("Failed to acquire editor world")

    # 1. Run MapCheck and verify GameMode, actors, RecastNavMesh, and cross-wing pathfinding
    unreal.SystemLibrary.execute_console_command(world, "MAP CHECK")
    _, raptor, _ = verify_map_and_navmesh(world)

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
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

    temp_actors = [capture_actor]
    orig_raptor_loc = raptor.get_actor_location() if raptor else None
    orig_raptor_rot = raptor.get_actor_rotation() if raptor else None

    try:
        # -----------------------------------------------------------------
        # Shot 1: 19_SciFiMap_Overview.png
        # Elevated architectural overview showing Season 1 + Connecting Bridge + Season 2
        # -----------------------------------------------------------------
        toggle_ceilings_for_overview(world, False)
        set_fog_visible(world, False)
        overview_light = spawn_temp_dir_light(
            unreal.Vector(2500.0, -2400.0, 6000.0),
            unreal.Rotator(0.0, -65.0, -35.0),
            intensity=2.6,
            color=(0.90, 0.94, 1.0),
        )
        temp_actors.append(overview_light)

        cam_overview = unreal.Vector(-4200.0, -2400.0, 9200.0)
        tgt_overview = unreal.Vector(2800.0, -2200.0, 0.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "19_SciFiMap_Overview.png",
            cam_overview,
            look_at_rotator(cam_overview, tgt_overview),
            fov=78.0,
            exposure_bias=0.4,
            min_brightness=0.35,
            max_brightness=0.35,
        )

        # Restore ceilings, fog, and remove overview fill light for true horror shots
        actor_sub.destroy_actor(overview_light)
        temp_actors.remove(overview_light)
        toggle_ceilings_for_overview(world, True)
        set_fog_visible(world, True)

        # -----------------------------------------------------------------
        # Shot 2: 20_SciFiMap_Season2Bay.png
        # Season 2 Engineering Bay under true dark survival-horror lighting (PPV Bias=0.0)
        # -----------------------------------------------------------------
        cam_s2 = unreal.Vector(3970.0, 3220.0, 175.0)
        tgt_s2 = unreal.Vector(4180.0, 4420.0, 95.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "20_SciFiMap_Season2Bay.png",
            cam_s2,
            look_at_rotator(cam_s2, tgt_s2),
            fov=84.0,
            exposure_bias=0.0,
            min_brightness=0.35,
            max_brightness=0.35,
        )

        # -----------------------------------------------------------------
        # Shot 3: 21_SciFiMap_RaptorInHall.png
        # Temporarily place the Indoraptor inside the Connecting Bridge hallway
        # (in memory only!) to verify 3.61m scale, dark emergency lighting, and clearance.
        # -----------------------------------------------------------------
        if raptor:
            # Bridge floor is Z=10.2, width=360cm (X in [2210, 2570]), ceiling bottom Z=443cm
            # Place raptor at center of bridge facing south (-Y) toward camera
            raptor.set_actor_location_and_rotation(
                unreal.Vector(2390.0, -2200.0, 10.2 + 148.0),
                unreal.Rotator(0.0, 0.0, -90.0),
                False,
                False,
            )

        cam_hall = unreal.Vector(2390.0, -2920.0, 175.0)
        tgt_hall = unreal.Vector(2390.0, -2200.0, 175.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "21_SciFiMap_RaptorInHall.png",
            cam_hall,
            look_at_rotator(cam_hall, tgt_hall),
            fov=78.0,
            exposure_bias=0.0,
            min_brightness=0.35,
            max_brightness=0.35,
        )
    finally:
        if raptor and orig_raptor_loc is not None:
            raptor.set_actor_location_and_rotation(orig_raptor_loc, orig_raptor_rot, False, False)
        for ta in temp_actors:
            if unreal.SystemLibrary.is_valid(ta):
                actor_sub.destroy_actor(ta)

    unreal.log("[SciFiQA] Completed verification and 3 screenshot captures without saving any map.")


if __name__ == "__main__":
    main()
