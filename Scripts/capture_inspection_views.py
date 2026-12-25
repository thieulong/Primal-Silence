"""
Automated Visual Inspection Screenshot Capture for Primal Silence (Milestone 12).

Captures inspection views of /Game/Maps/L_SectorB_Greybox and /Game/Maps/L_DinoGym_Showcase into docs/screenshots/:
  1. 01_Map_TopDown.png             - High overview of full 95m x 75m Sector B (ceiling hidden in-memory only)
  2. 02_Zone1_Airlock.png           - First-person view from PlayerStart toward intake shutter & neutral glass viewport
  3. 03_Zone2_SpecimenHub.png       - Dark moody Cryo-Specimen Observation Hub (cracked tubes, locked 0.35 EV, Flare Box #1)
  4. 04_Zone3_Genetics_Breakers.png - Zone 3 wrecked server aisles, active Breaker Terminal, crawlspace entrance
  5. 05_Zone4_Extraction.png        - Extraction Bulkhead bay (reinforced ribs, cover crates, red beacons)
  6. 06_Raptor_Closeup.png          - Well-lit close-up of the +30% Indoraptor
  7. 07_Fixture_Glass_Detail.png    - Close-up of suspended CeilingFluorescent fixture + neutral reflective glass window
  8. 08_Indoraptor_MidStride.png    - L_DinoGym_Showcase heavy 2-legged sprint front/3-4 via ApplyPreviewStridePose(0.35, True) (inward arms/palms, reduced lean)
  9. 09_Lab_Doors_Glass_Decals.png  - Zone 2 North Lab unobstructed sliding glass door, broken glass shards, and upgraded crisp arterial blood/claw decals
 10. 10_DinoGym_Overview.png        - L_DinoGym_Showcase showing +30% Indoraptor beside 1m/2m/3m/4m scale wall & glass-door test corner
 11. 11_DinoGym_Quadruped_Stalk.png - L_DinoGym_Showcase ApplyPreviewQuadrupedPose(0.25) 4-legged patrol (tucked elbows under ribcage, flat palms on floor)
 12. 12_SectorB_ElevatedVent.png    - Sector B relocated Crawlspace #3 elevated vent at Z=155cm with walkable industrial steel stairs (zero doors blocked)
 13. 13_LabAssets_Showcase.png      - Close-up showcase of imported lab props (SM_LabTube, SM_FT93Terminal, Beaker/Grad, SM_LabShelf) grounded flush on wet concrete
 14. 14_DinoGym_Curious_JawAlign.png - L_DinoGym_Showcase ApplyPreviewCuriousPose() head tilt (aligned upper/lower jaw, upright alert tail)
 15. 15_SectorB_3DDoors_Pods.png    - Sector B full-size floor hatching pods (zero mini tabletop tubes), LabStools, and clean Observation Desk
 16. 16_SectorB_3DLabDoor.png       - Sector B upgraded 3D APSLabDoor (SM_LabDoor, 385cm doorway) in Zone 2->3 North Lab corridor

IMPORTANT: This script NEVER saves L_SectorB_Greybox.umap or L_DinoGym_Showcase.umap. All temporary visibility
toggles (CeilingMesh, fog), temporary fill lights, and preview poses exist strictly in memory.

Usage:
  UnrealEditor-Cmd PrimalSilence.uproject -ExecutePythonScript=Scripts/capture_inspection_views.py
"""

import math
import os
import struct
import zlib
import unreal


MAP_PATH = "/Game/Maps/L_SectorB_Greybox"
GYM_MAP_PATH = "/Game/Maps/L_DinoGym_Showcase"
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
    exposure_bias=0.0,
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

    # Configure locked 0.35 EV exposure matching the level's PostProcessVolume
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

    # Verify required Milestone 5 actors & CeilingMesh visibility BEFORE any temporary edits
    ppv_count = len(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PostProcessVolume))
    raptor_actor = find_raptor_actor(world)
    audio_dir_count = 0
    ceiling_visible_count = 0
    for actor in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
        cls_name = actor.get_class().get_name()
        if "PSAudioDirector" in cls_name:
            audio_dir_count += 1
        for comp in actor.get_components_by_class(unreal.SceneComponent):
            tags = [str(t) for t in comp.component_tags]
            if "CeilingMesh" in comp.get_name() or "CeilingMesh" in tags:
                if comp.is_visible():
                    ceiling_visible_count += 1
    unreal.log(
        f"[Verify] PostProcessVolume={ppv_count}, PSAudioDirector={audio_dir_count}, "
        f"PSRaptorCharacter={1 if raptor_actor else 0}, CeilingMeshVisible={ceiling_visible_count}"
    )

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
        #    Full 95m x 75m Sector B overview (X: 0..9500, Y: 0..7500).
        #    Temporarily hide CeilingMesh & fog, add overhead directional fill.
        # -----------------------------------------------------------------
        set_ceiling_visible(world, False)
        set_fog_visible(world, False)
        top_light = spawn_temp_directional_light(
            world,
            unreal.Vector(4750.0, 3750.0, 5500.0),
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
            unreal.Vector(4750.0, 3750.0, 4200.0),
            intensity=3.4,
            radius=13000.0,
            color=(0.78, 0.88, 1.0),
            cast_shadows=False,
        )
        try:
            # Yaw=-90 aligns +X (West->East, 95m) horizontally and -Y (North) at top
            capture_view(
                world,
                capture_actor,
                render_target,
                "01_Map_TopDown.png",
                unreal.Vector(4750.0, 3750.0, 17800.0),
                unreal.Rotator(-90.0, -90.0, 0.0),
                fov=44.0,
                exposure_bias=-0.1,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=4,
            )
        finally:
            top_light.destroy_actor()
            top_fill.destroy_actor()
            set_ceiling_visible(world, True)
            set_fog_visible(world, True)

        # -----------------------------------------------------------------
        # 2. 02_Zone1_Airlock.png
        #    First-person view from PlayerStart eye height (420, 3700, 168)
        #    looking at the rusty intake shutter & neutral glass viewports into Zone 2.
        # -----------------------------------------------------------------
        z1_loc = unreal.Vector(420.0, 3700.0, 168.0)
        z1_target = unreal.Vector(1600.0, 3660.0, 148.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "02_Zone1_Airlock.png",
            z1_loc,
            look_at_rotator(z1_loc, z1_target),
            fov=88.0,
            exposure_bias=2.6,
            min_brightness=0.35,
            max_brightness=0.35,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 3. 03_Zone2_SpecimenHub.png
        #    Moody Specimen Hub showing intact + cracked/tilted
        #    containment tubes, wet concrete reflections, and Flare Box #1.
        # -----------------------------------------------------------------
        z2_loc = unreal.Vector(2600.0, 3700.0, 175.0)
        z2_target = unreal.Vector(3600.0, 3950.0, 130.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "03_Zone2_SpecimenHub.png",
            z2_loc,
            look_at_rotator(z2_loc, z2_target),
            fov=92.0,
            exposure_bias=2.6,
            min_brightness=0.35,
            max_brightness=0.35,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 4. 04_Zone3_Genetics_Breakers.png
        #    Zone 3 wrecked server aisles (collapsed racks at 6460,890 &
        #    7040,1580), active Breaker #2 (9120,1200), and Crawlspace #2
        #    entrance (8768,1750,70).
        # -----------------------------------------------------------------
        z3_loc = unreal.Vector(6050.0, 1350.0, 185.0)
        z3_target = unreal.Vector(8450.0, 1480.0, 118.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "04_Zone3_Genetics_Breakers.png",
            z3_loc,
            look_at_rotator(z3_loc, z3_target),
            fov=90.0,
            exposure_bias=2.6,
            min_brightness=0.35,
            max_brightness=0.35,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 5. 05_Zone4_Extraction.png
        #    Extraction Bulkhead bay (9160, 6100) showing reinforced ribs,
        #    cover crates, illuminated console, and pulsing red beacons.
        # -----------------------------------------------------------------
        z4_loc = unreal.Vector(6350.0, 6100.0, 185.0)
        z4_target = unreal.Vector(9160.0, 6100.0, 140.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "05_Zone4_Extraction.png",
            z4_loc,
            look_at_rotator(z4_loc, z4_target),
            fov=82.0,
            exposure_bias=2.6,
            min_brightness=0.35,
            max_brightness=0.35,
            warmup_frames=5,
        )

        # -----------------------------------------------------------------
        # 6. 06_Raptor_Closeup.png
        #    Well-lit three-quarter close-up of the imported Indoraptor in
        #    the Zone 3 South Server Aisle (temp rim/fill lights ONLY here).
        # -----------------------------------------------------------------
        raptor = find_raptor_actor(world)
        if raptor:
            r_loc = raptor.get_actor_location()
            r_fwd = raptor.get_actor_forward_vector()
            r_right = raptor.get_actor_right_vector()
            unreal.log(f"[Screenshots] Found Indoraptor '{raptor.get_name()}' at {r_loc}, fwd={r_fwd}")
        else:
            unreal.log_warning("[Screenshots] Indoraptor actor not found; using fallback spawn (7050, 1950, 100).")
            r_loc = unreal.Vector(7050.0, 1950.0, 100.0)
            r_fwd = unreal.Vector(-1.0, 0.0, 0.0)
            r_right = unreal.Vector(0.0, -1.0, 0.0)

        # Full-body three-quarter front close-up along the open Zone 3 South Server Aisle (framed for ~2.78m tall Indoraptor)
        cam_loc = r_loc + (r_fwd * 495.0) + (r_right * 185.0) + unreal.Vector(0.0, 0.0, 62.0)
        look_target = r_loc + (r_fwd * 45.0) + unreal.Vector(0.0, 0.0, 62.0)

        raptor_fill = spawn_temp_point_light(
            world,
            r_loc + (r_fwd * 320.0) + (r_right * 170.0) + unreal.Vector(0.0, 0.0, 195.0),
            intensity=1.6,
            radius=850.0,
            color=(0.88, 0.90, 0.94),
            cast_shadows=False,
        )
        raptor_rim = spawn_temp_point_light(
            world,
            r_loc - (r_fwd * 160.0) - (r_right * 120.0) + unreal.Vector(0.0, 0.0, 210.0),
            intensity=2.8,
            radius=700.0,
            color=(0.95, 0.22, 0.16),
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
                fov=54.0,
                exposure_bias=0.0,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            raptor_fill.destroy_actor()
            raptor_rim.destroy_actor()

        # -----------------------------------------------------------------
        # 7. 07_Fixture_Glass_Detail.png
        #    Close-up of suspended CeilingFluorescent fixture
        #    (PS_Light_Z2_WestPromenadeFill at 2050, 3700, 345) flanked by
        #    neutral reflective observation glass windows at X=2500.
        # -----------------------------------------------------------------
        fg_loc = unreal.Vector(1880.0, 3150.0, 235.0)
        fg_target = unreal.Vector(2200.0, 3700.0, 290.0)
        capture_view(
            world,
            capture_actor,
            render_target,
            "07_Fixture_Glass_Detail.png",
            fg_loc,
            look_at_rotator(fg_loc, fg_target),
            fov=78.0,
            exposure_bias=2.6,
            min_brightness=0.35,
            max_brightness=0.35,
            warmup_frames=5,
        )

        # (Note: 08_Indoraptor_MidStride.png is captured in Part 2 L_DinoGym_Showcase
        #  for clean studio-lit front/3-4 verification of inward arms & reduced lean.)

        # -----------------------------------------------------------------
        # 9. 09_Lab_Doors_Glass_Decals.png
        #    Zone 2 North Lab framing PS_BrokenGlassTrap_4_NorthLabGlassSpill,
        #    upgraded arterial blood splatter/drag decals, PS_SlidingGlassDoor_1_NorthLabW
        #    (unobstructed smoked glass + aluminum frame + cyan switch), wall blood
        #    streaks, and deep tapered 3/4-claw parallel gouges.
        # -----------------------------------------------------------------
        lab_cam_loc = unreal.Vector(2260.0, 1860.0, 145.0)
        lab_cam_target = unreal.Vector(2250.0, 1315.0, 115.0)
        # Temporary flashlight-equivalent fill light (in-memory only, never saved) so
        # glass shards, oxidized blood streaks, and 3-claw gouges read clearly in review.
        lab_fill = spawn_temp_point_light(
            world,
            unreal.Vector(2260.0, 1780.0, 165.0),
            intensity=1.6,
            radius=950.0,
            color=(0.94, 0.96, 1.0),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "09_Lab_Doors_Glass_Decals.png",
                lab_cam_loc,
                look_at_rotator(lab_cam_loc, lab_cam_target),
                fov=78.0,
                exposure_bias=2.6,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            lab_fill.destroy_actor()

        # -----------------------------------------------------------------
        # 12. 12_SectorB_ElevatedVent.png
        #     Relocated Sector B Crawlspace #3 elevated vent at
        #     X=[5020..5380], Y=[4280..4520], Z=[155..285] (>=430 cm clear
        #     of every door!) with walkable industrial steel stairs (7 steps,
        #     22.14 cm riser, 35 cm tread, steel stringers & handrails).
        # -----------------------------------------------------------------
        vent_cam_loc = unreal.Vector(4480.0, 4880.0, 175.0)
        vent_cam_target = unreal.Vector(5040.0, 4440.0, 165.0)
        vent_fill = spawn_temp_point_light(
            world,
            unreal.Vector(4720.0, 4720.0, 230.0),
            intensity=1.8,
            radius=1050.0,
            color=(0.94, 0.96, 1.0),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "12_SectorB_ElevatedVent.png",
                vent_cam_loc,
                look_at_rotator(vent_cam_loc, vent_cam_target),
                fov=80.0,
                exposure_bias=2.6,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            vent_fill.destroy_actor()

        # -----------------------------------------------------------------
        # 13. 13_LabAssets_Showcase.png
        #     Zone 2 Observation Hub close-up framing intact SM_LabTube NW pod,
        #     Observation Desk with SM_FT93Terminal + Beaker/Grad glassware,
        #     and North Side Lab SM_LabShelf through glass on wet concrete.
        # -----------------------------------------------------------------
        lab_showcase_loc = unreal.Vector(3580.0, 3420.0, 168.0)
        lab_showcase_target = unreal.Vector(3140.0, 2820.0, 118.0)
        lab_showcase_fill = spawn_temp_point_light(
            world,
            unreal.Vector(3460.0, 3220.0, 225.0),
            intensity=1.5,
            radius=1100.0,
            color=(0.92, 0.95, 1.0),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "13_LabAssets_Showcase.png",
                lab_showcase_loc,
                look_at_rotator(lab_showcase_loc, lab_showcase_target),
                fov=78.0,
                exposure_bias=2.6,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            lab_showcase_fill.destroy_actor()

        # -----------------------------------------------------------------
        # 15. 15_SectorB_3DDoors_Pods.png
        #     Zone 2 Specimen Hub -> North Slam Door framing upgraded 3D
        #     SM_DoubleDoorsRusted (PS_SlamDoor_1_HubNorth at 3400, 1900),
        #     SM_LabStool (3628, 2639), and full-size floor hatching pod
        #     SM_LabTube (2900, 2950, Scale=46) with ZERO mini tabletop tubes.
        # -----------------------------------------------------------------
        doors_pods_loc = unreal.Vector(3150.0, 3480.0, 175.0)
        doors_pods_target = unreal.Vector(3360.0, 2320.0, 145.0)
        doors_pods_fill = spawn_temp_point_light(
            world,
            unreal.Vector(3300.0, 2650.0, 240.0),
            intensity=2.0,
            radius=1300.0,
            color=(0.94, 0.96, 1.0),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "15_SectorB_3DDoors_Pods.png",
                doors_pods_loc,
                look_at_rotator(doors_pods_loc, doors_pods_target),
                fov=82.0,
                exposure_bias=2.6,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            doors_pods_fill.destroy_actor()

        # -----------------------------------------------------------------
        # 16. 16_SectorB_3DLabDoor.png
        #     Upgraded 3D APSLabDoor (SM_LabDoor) at PS_LabDoor_1_Z2Z3_NorthLab
        #     (5200, 800, 0) confirming clean 385cm doorway fit & PBR material.
        # -----------------------------------------------------------------
        labdoor_loc = unreal.Vector(4760.0, 800.0, 168.0)
        labdoor_target = unreal.Vector(5200.0, 800.0, 185.0)
        labdoor_fill = spawn_temp_point_light(
            world,
            unreal.Vector(4940.0, 800.0, 220.0),
            intensity=1.8,
            radius=900.0,
            color=(0.94, 0.96, 1.0),
            cast_shadows=False,
        )
        try:
            capture_view(
                world,
                capture_actor,
                render_target,
                "16_SectorB_3DLabDoor.png",
                labdoor_loc,
                look_at_rotator(labdoor_loc, labdoor_target),
                fov=76.0,
                exposure_bias=2.6,
                min_brightness=0.35,
                max_brightness=0.35,
                warmup_frames=5,
            )
        finally:
            labdoor_fill.destroy_actor()

    finally:
        for actor in temp_actors:
            if actor and unreal.SystemLibrary.is_valid(actor):
                actor.destroy_actor()

    # =====================================================================
    # PART 2: L_DinoGym_Showcase (10_DinoGym_Overview & 11_DinoGym_Quadruped_Stalk)
    # =====================================================================
    if unreal.EditorAssetLibrary.does_asset_exist(GYM_MAP_PATH):
        unreal.log(f"[Screenshots] Loading map: {GYM_MAP_PATH}")
        unreal.EditorLoadingAndSavingUtils.load_map(GYM_MAP_PATH)
        gym_world = get_editor_world()
        if gym_world:
            gym_capture = actor_sub.spawn_actor_from_class(
                unreal.SceneCapture2D,
                unreal.Vector(0.0, 0.0, 200.0),
                unreal.Rotator(0.0, 0.0, 0.0),
            )
            gym_rt = unreal.RenderingLibrary.create_render_target2d(
                gym_world,
                CAPTURE_WIDTH,
                CAPTURE_HEIGHT,
                unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB,
            )
            gym_raptor = find_raptor_actor(gym_world)
            try:
                # 10. 10_DinoGym_Overview.png
                gym_ov_loc = unreal.Vector(-680.0, -340.0, 210.0)
                gym_ov_target = unreal.Vector(80.0, 140.0, 165.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "10_DinoGym_Overview.png",
                    gym_ov_loc,
                    look_at_rotator(gym_ov_loc, gym_ov_target),
                    fov=76.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )

                # 11. 11_DinoGym_Quadruped_Stalk.png
                #     4-legged patrol side-profile: angled forearms + slight elbow bend + flat palms on floor
                if gym_raptor:
                    gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.25,))
                    unreal.log("[Screenshots] Applied in-memory ApplyPreviewQuadrupedPose(0.25) on Gym Indoraptor.")
                quad_loc = unreal.Vector(-95.0, -520.0, 110.0)
                quad_target = unreal.Vector(-55.0, 0.0, 92.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "11_DinoGym_Quadruped_Stalk.png",
                    quad_loc,
                    look_at_rotator(quad_loc, quad_target),
                    fov=58.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )

                # 17. 17_DinoGym_Quadruped_Front.png
                #     4-legged patrol front-on: parallel shoulder-width elbows/hands, zero crossing or frog splay
                quad_front_loc = unreal.Vector(-520.0, 0.0, 105.0)
                quad_front_target = unreal.Vector(-40.0, 0.0, 88.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "17_DinoGym_Quadruped_Front.png",
                    quad_front_loc,
                    look_at_rotator(quad_front_loc, quad_front_target),
                    fov=58.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )

                # 18. 18_DinoGym_Quadruped_MidWalk.png
                #     4-legged mid-walk side-profile: stance palm flush on floor plane while swing hand lifts cleanly
                if gym_raptor:
                    gym_raptor.call_method("ApplyPreviewQuadrupedPose", (0.75,))
                    unreal.log("[Screenshots] Applied in-memory ApplyPreviewQuadrupedPose(0.75) mid-walk on Gym Indoraptor.")
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "18_DinoGym_Quadruped_MidWalk.png",
                    quad_loc,
                    look_at_rotator(quad_loc, quad_target),
                    fov=58.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )

                # 8. 08_Indoraptor_MidStride.png & 14_DinoGym_Biped_Chase.png
                #    Bipedal run front/3-4 in L_DinoGym_Showcase: natural shoulder-width uncrossed arms + reduced lean
                if gym_raptor:
                    gym_raptor.call_method("ApplyPreviewStridePose", (0.35, True))
                    unreal.log("[Screenshots] Applied in-memory ApplyPreviewStridePose(0.35, True) on Gym Indoraptor.")
                stride_gym_loc = unreal.Vector(-520.0, -250.0, 145.0)
                stride_gym_target = unreal.Vector(-25.0, 0.0, 125.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "08_Indoraptor_MidStride.png",
                    stride_gym_loc,
                    look_at_rotator(stride_gym_loc, stride_gym_target),
                    fov=62.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )
                biped_front_loc = unreal.Vector(-540.0, -70.0, 155.0)
                biped_front_target = unreal.Vector(-20.0, 0.0, 130.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "14_DinoGym_Biped_Chase.png",
                    biped_front_loc,
                    look_at_rotator(biped_front_loc, biped_front_target),
                    fov=60.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )

                # 14. 14_DinoGym_Curious_JawAlign.png
                #     Curious head tilt (ApplyPreviewCuriousPose): aligned upper/lower jaw + upright alert tail
                if gym_raptor:
                    gym_raptor.call_method("ApplyPreviewCuriousPose")
                    unreal.log("[Screenshots] Applied in-memory ApplyPreviewCuriousPose() on Gym Indoraptor.")
                curious_loc = unreal.Vector(-560.0, -320.0, 168.0)
                curious_target = unreal.Vector(-35.0, 0.0, 140.0)
                capture_view(
                    gym_world,
                    gym_capture,
                    gym_rt,
                    "14_DinoGym_Curious_JawAlign.png",
                    curious_loc,
                    look_at_rotator(curious_loc, curious_target),
                    fov=62.0,
                    exposure_bias=3.6,
                    min_brightness=0.35,
                    max_brightness=0.35,
                    warmup_frames=5,
                )
            finally:
                if gym_capture and unreal.SystemLibrary.is_valid(gym_capture):
                    gym_capture.destroy_actor()
    else:
        unreal.log_warning(f"[Screenshots] Gym map not found at {GYM_MAP_PATH}; skipping 10 & 11.")

    unreal.log("[Screenshots] Capture complete. Neither map was saved.")


if __name__ == "__main__":
    main()
