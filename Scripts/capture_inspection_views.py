"""
Automated Visual Inspection Screenshot Capture for Primal Silence (Milestone 4).

Captures 6 inspection views of /Game/Maps/L_SectorB_Greybox into docs/screenshots/:
  1. 01_Map_TopDown.png            - High overview of full 80m x 65m Sector B (ceiling hidden in-memory only)
  2. 02_Zone1_Airlock.png          - First-person view from PlayerStart toward intake shutter & glass viewport
  3. 03_Zone2_SpecimenHub.png      - Cryo-Specimen Observation Hub (cylinders, breached vat, Flare Box #1)
  4. 04_Zone3_Genetics_Breakers.png - Zone 3 Genetics/Server wing (Breaker Terminal, Crawlspace entrance)
  5. 05_Zone4_Extraction.png       - Extraction Bulkhead bay (reinforced ribs, cover crates, red beacons)
  6. 06_Raptor_Closeup.png         - Well-lit close-up of Velociraptor proxy in Zone 3 corridor

IMPORTANT: This script NEVER saves L_SectorB_Greybox.umap. All temporary visibility
toggles (CeilingMesh, fog) and temporary fill lights exist strictly in memory.

Usage:
  UnrealEditor-Cmd PrimalSilence.uproject -ExecutePythonScript=Scripts/capture_inspection_views.py
"""

import math
import os
import struct
import zlib
import unreal


MAP_PATH = "/Game/Maps/L_SectorB_Greybox"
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
        unreal.log_warning(f"[Screenshots] Not a PNG header: {png_path}")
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
        # Already 24-bit RGB
        return

    if color_type != 6 or bit_depth != 8:
        unreal.log_warning(
            f"[Screenshots] Unexpected PNG format (bit_depth={bit_depth}, color_type={color_type}) for {png_path}"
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

        if filt == 1:  # Sub
            for i in range(bpp, stride):
                row[i] = (row[i] + row[i - bpp]) & 0xFF
        elif filt == 2:  # Up
            for i in range(stride):
                row[i] = (row[i] + prev_row[i]) & 0xFF
        elif filt == 3:  # Average
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                up = prev_row[i]
                row[i] = (row[i] + ((left + up) >> 1)) & 0xFF
        elif filt == 4:  # Paeth
            for i in range(stride):
                left = row[i - bpp] if i >= bpp else 0
                up = prev_row[i]
                up_left = prev_row[i - bpp] if i >= bpp else 0
                row[i] = (row[i] + _paeth_predictor(left, up, up_left)) & 0xFF

        prev_row = row

        # Emit filter byte 0 + RGB bytes (drop alpha byte every 4th byte)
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
# Unreal Scene / Camera Helpers
# ---------------------------------------------------------------------------

def get_editor_world():
    subsystem = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    return subsystem.get_editor_world()


def look_at_rotator(origin, target):
    return unreal.MathLibrary.find_look_at_rotation(origin, target)


def set_ceiling_visible(world, visible):
    """Toggle visibility of CeilingMesh components in memory only (never saved)."""
    count = 0
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        for comp in actor.get_components_by_class(unreal.SceneComponent):
            name = comp.get_name()
            tags = [str(t) for t in comp.component_tags]
            if (
                "CeilingMesh" in name
                or "CeilingMesh" in tags
                or "ceiling" in name.lower()
            ):
                comp.set_visibility(visible, False)
                comp.set_hidden_in_game(not visible, False)
                count += 1
    unreal.log(f"[Screenshots] Set ceiling visibility={visible} on {count} component(s).")


def set_fog_visible(world, visible):
    """Temporarily toggle ExponentialHeightFog for clear high-altitude top-down capture."""
    count = 0
    for fog in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.ExponentialHeightFog):
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        if comp:
            comp.set_visibility(visible, False)
            count += 1
    unreal.log(f"[Screenshots] Set fog visibility={visible} on {count} actor(s).")


def spawn_temp_directional_light(world, location, rotation, intensity=3.5, color=(1.0, 0.98, 0.95)):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    light_actor = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, location, rotation)
    comp = light_actor.get_component_by_class(unreal.DirectionalLightComponent)
    if comp:
        comp.set_intensity(intensity)
        comp.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
        comp.set_editor_property("cast_shadows", False)
    return light_actor


def spawn_temp_point_light(world, location, intensity=4500.0, radius=900.0, color=(1.0, 0.96, 0.90), cast_shadows=False):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    light_actor = actor_sub.spawn_actor_from_class(unreal.PointLight, location, unreal.Rotator(0.0, 0.0, 0.0))
    comp = light_actor.get_component_by_class(unreal.PointLightComponent)
    if comp:
        comp.set_intensity(intensity)
        comp.set_attenuation_radius(radius)
        comp.set_light_color(unreal.LinearColor(color[0], color[1], color[2], 1.0))
        comp.set_editor_property("cast_shadows", cast_shadows)
        comp.set_editor_property("use_inverse_squared_falloff", False)
        comp.set_editor_property("light_falloff_exponent", 2.0)
    return light_actor


def find_raptor_actor(world):
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Character):
        cls_name = actor.get_class().get_name()
        if "Raptor" in cls_name or "Raptor" in actor.get_name():
            return actor
    return None


def capture_view(
    world,
    capture_actor,
    render_target,
    filename,
    location,
    rotation,
    fov=85.0,
    exposure_bias=0.6,
    min_brightness=0.15,
    max_brightness=1.6,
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

    # Configure clean, consistent exposure via PostProcessSettings
    pps = comp.post_process_settings
    pps.override_auto_exposure_method = True
    pps.auto_exposure_method = unreal.AutoExposureMethod.AEM_HISTOGRAM
    pps.override_auto_exposure_bias = True
    pps.auto_exposure_bias = exposure_bias
    pps.override_auto_exposure_min_brightness = True
    pps.auto_exposure_min_brightness = min_brightness
    pps.override_auto_exposure_max_brightness = True
    pps.auto_exposure_max_brightness = max_brightness
    pps.override_bloom_intensity = True
    pps.bloom_intensity = 0.65
    comp.post_process_settings = pps

    # Capture multiple frames so Lumen GI & exposure settle
    for _ in range(warmup_frames):
        comp.capture_scene()

    unreal.RenderingLibrary.export_render_target(world, render_target, OUTPUT_DIR, filename)
    full_path = os.path.join(OUTPUT_DIR, filename)
    if os.path.exists(full_path):
        strip_png_alpha_to_rgb(full_path)
        size_kb = os.path.getsize(full_path) / 1024.0
        unreal.log(f"[Screenshots] Saved {full_path} ({size_kb:.1f} KB)")
    else:
        unreal.log_error(f"[Screenshots] FAILED to export {full_path}")


def main():
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    unreal.log(f"[Screenshots] Loading map: {MAP_PATH}")
    unreal.EditorLoadingAndSavingUtils.load_map(MAP_PATH)

    world = get_editor_world()
    if not world:
        unreal.log_error("[Screenshots] Failed to acquire editor world.")
        return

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
    try:
        # -----------------------------------------------------------------
        # 1. 01_Map_TopDown.png
        #    Full 80m x 65m Sector B overview (X: 0..8000, Y: 0..6500).
        #    Temporarily hide CeilingMesh & fog, add overhead directional fill.
        # -----------------------------------------------------------------
        set_ceiling_visible(world, False)
        set_fog_visible(world, False)
        top_light = spawn_temp_directional_light(
            world,
            unreal.Vector(4000.0, 3250.0, 5000.0),
            unreal.Rotator(-62.0, -35.0, 0.0),
            intensity=2.4,
            color=(0.95, 0.97, 1.0),
        )
        # Enable directional shadows for crisp 3D architectural relief in top-down overview
        top_dir_comp = top_light.get_component_by_class(unreal.DirectionalLightComponent)
        if top_dir_comp:
            top_dir_comp.set_editor_property("cast_shadows", True)
        # Gentle ambient fill so shadowed corridors remain clearly legible
        top_fill = spawn_temp_point_light(
            world,
            unreal.Vector(4000.0, 3250.0, 3800.0),
            intensity=3.2,
            radius=10500.0,
            color=(0.78, 0.88, 1.0),
            cast_shadows=False,
        )
        try:
            # Yaw=-90 aligns +X (West->East, 80m) horizontally and -Y (North) at top
            capture_view(
                world,
                capture_actor,
                render_target,
                "01_Map_TopDown.png",
                unreal.Vector(4000.0, 3250.0, 15200.0),
                unreal.Rotator(-90.0, -90.0, 0.0),
                fov=44.0,
                exposure_bias=-0.2,
                min_brightness=0.5,
                max_brightness=2.0,
                warmup_frames=4,
            )
        finally:
            top_light.destroy_actor()
            top_fill.destroy_actor()
            set_ceiling_visible(world, True)
            set_fog_visible(world, True)

        # -----------------------------------------------------------------
        # 2. 02_Zone1_Airlock.png
        #    First-person view from PlayerStart eye height (420, 3100, 168)
        #    looking at the rusty intake shutter & glass viewport into Zone 2.
        # -----------------------------------------------------------------
        z1_loc = unreal.Vector(380.0, 3140.0, 168.0)
        z1_target = unreal.Vector(1650.0, 2960.0, 148.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "02_Zone1_Airlock.png",
            z1_loc,
            look_at_rotator(z1_loc, z1_target),
            fov=88.0,
            exposure_bias=0.75,
            min_brightness=0.12,
            max_brightness=1.4,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 3. 03_Zone2_SpecimenHub.png
        #    Unobstructed interior view from inside the Observation Room arch
        #    showing intact + SW breached containment cylinders & Flare Box #1.
        # -----------------------------------------------------------------
        z2_loc = unreal.Vector(2360.0, 3380.0, 195.0)
        z2_target = unreal.Vector(3120.0, 2960.0, 145.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "03_Zone2_SpecimenHub.png",
            z2_loc,
            look_at_rotator(z2_loc, z2_target),
            fov=92.0,
            exposure_bias=0.70,
            min_brightness=0.12,
            max_brightness=1.4,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 4. 04_Zone3_Genetics_Breakers.png
        #    Zone 3 West corridor looking North-East to frame:
        #    - Yellow/red low-ceiling Crawlspace entrance (right foreground)
        #    - Genetics Core open arch & Breaker #3 (center)
        #    - Server Rack aisles glowing in the Server Wing (left/back)
        # -----------------------------------------------------------------
        z3_loc = unreal.Vector(4800.0, 3860.0, 185.0)
        z3_target = unreal.Vector(5420.0, 2780.0, 125.0)
        # Temporarily illuminate active Breaker #3 beacon & subtle crawlspace key for editor capture
        z3_breaker_glow = spawn_temp_point_light(
            world,
            unreal.Vector(5950.0, 2650.0, 155.0),
            intensity=8.0,
            radius=650.0,
            color=(1.0, 0.25, 0.04),
            cast_shadows=False,
        )
        z3_crawl_fill = spawn_temp_point_light(
            world,
            unreal.Vector(5180.0, 3430.0, 175.0),
            intensity=1.6,
            radius=700.0,
            color=(1.0, 0.72, 0.28),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "04_Zone3_Genetics_Breakers.png",
                z3_loc,
                look_at_rotator(z3_loc, z3_target),
                fov=94.0,
                exposure_bias=0.55,
                min_brightness=0.12,
                max_brightness=1.5,
                warmup_frames=5,
            )
        finally:
            z3_breaker_glow.destroy_actor()
            z3_crawl_fill.destroy_actor()

        # -----------------------------------------------------------------
        # 5. 05_Zone4_Extraction.png
        #    Extraction Bulkhead bay showing reinforced ribs, cover crates,
        #    illuminated console, and pulsing red extraction beacon.
        # -----------------------------------------------------------------
        z4_loc = unreal.Vector(5760.0, 4860.0, 195.0)
        z4_target = unreal.Vector(7760.0, 5260.0, 165.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "05_Zone4_Extraction.png",
            z4_loc,
            look_at_rotator(z4_loc, z4_target),
            fov=80.0,
            exposure_bias=0.25,
            min_brightness=0.15,
            max_brightness=1.8,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 6. 06_Raptor_Closeup.png
        #    Well-lit full-body three-quarter close-up of the Velociraptor
        #    character proxy in the Zone 3 Server Wing corridor.
        # -----------------------------------------------------------------
        raptor = find_raptor_actor(world)
        if raptor:
            r_loc = raptor.get_actor_location()
            r_fwd = raptor.get_actor_forward_vector()
            r_right = raptor.get_actor_right_vector()
            unreal.log(f"[Screenshots] Found Raptor '{raptor.get_name()}' at {r_loc}, fwd={r_fwd}")
        else:
            unreal.log_warning("[Screenshots] Raptor actor not found; using fallback spawn (6200, 1800, 100).")
            r_loc = unreal.Vector(6200.0, 1800.0, 100.0)
            r_fwd = unreal.Vector(-1.0, 0.0, 0.0)
            r_right = unreal.Vector(0.0, -1.0, 0.0)

        # Full-body three-quarter front close-up: 310cm in front, 175cm to the right
        cam_loc = r_loc + (r_fwd * 310.0) + (r_right * 175.0) + unreal.Vector(0.0, 0.0, 55.0)
        look_target = r_loc + (r_fwd * 15.0) + unreal.Vector(0.0, 0.0, 22.0)

        raptor_fill = spawn_temp_point_light(
            world,
            r_loc + (r_fwd * 180.0) + (r_right * 150.0) + unreal.Vector(0.0, 0.0, 140.0),
            intensity=3.8,
            radius=650.0,
            color=(1.0, 0.90, 0.82),
            cast_shadows=False,
        )
        raptor_rim = spawn_temp_point_light(
            world,
            r_loc - (r_fwd * 140.0) - (r_right * 110.0) + unreal.Vector(0.0, 0.0, 150.0),
            intensity=4.5,
            radius=550.0,
            color=(0.95, 0.25, 0.20),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "06_Raptor_Closeup.png",
                cam_loc,
                look_at_rotator(cam_loc, look_target),
                fov=56.0,
                exposure_bias=0.25,
                min_brightness=0.15,
                max_brightness=1.6,
                warmup_frames=5,
            )
        finally:
            raptor_fill.destroy_actor()
            raptor_rim.destroy_actor()

    finally:
        for actor in temp_actors:
            if actor and unreal.SystemLibrary.is_valid(actor):
                actor.destroy_actor()

    unreal.log("[Screenshots] Capture complete. Map was NOT saved.")


if __name__ == "__main__":
    main()
