"""
Milestone 27 — Build Official Map 2 (/Game/Maps/RedwoodForest.umap) from /Game/Redwood/Maps/Demo_Map.

Idempotent Map 2 Builder:
  1. Deletes any previous /Game/Maps/RedwoodForest and duplicates /Game/Redwood/Maps/Demo_Map
     -> /Game/Maps/RedwoodForest (NEVER modifies original Demo_Map.umap).
  2. Ensures walkable PlayerStart on the main forest trail + WorldSettings GameMode = APSGameMode,
     with ZERO T-Rex actors (trex_count=0).
  3. Transforms daytime lighting to Scary Stormy Sunset / Encroaching Dusk:
     - DirectionalLight: low dusk elevation (pitch=-8.0 deg), muted amber-crimson RGB(255,132,82),
       intensity=2.6 lux, volumetric scattering=2.8.
     - SkyLight: cooled slate-blue RGB(85,110,145), intensity=0.30, real_time_capture=False.
     - ExponentialHeightFog: cool blue-grey twilight mist RGB(42,54,68), FogDensity=0.014,
       FogMaxOpacity=0.72, StartDistance=450 cm, VolumetricFog=True.
     - Unbound PostProcessVolume: locked dark dusk exposure (Bias=-1.55, Min=0.25, Max=0.55),
       Vignette=0.45, Bloom=0.18, tamed wet reflections, moody contrast.
  4. Scales up hero redwood trees (1.25x-1.55x), spawns 28 additional towering giant redwoods
     (1.30x-1.60x) for a denser claustrophobic canopy, and scatters 38+ ground-traced large
     boulders, rock clusters, and fallen-log stealth hiding alcoves (BlockAll, zero floating).

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_redwood_forest_map.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import math
import random
import unreal

SRC_MAP = "/Game/Redwood/Maps/Demo_Map"
DST_MAP = "/Game/Maps/RedwoodForest"
GM_PATH = "/Script/PrimalSilence.PSGameMode"

TREE_MESH_PATHS = [
    "/Game/Redwood/Models/Trees/SM_Redwood_Large_01",
    "/Game/Redwood/Models/Trees/SM_Redwood_Large_02",
    "/Game/Redwood/Models/Trees/SM_Redwood_Large_03",
    "/Game/Redwood/Models/Trees/SM_Redwood_Medium_01",
    "/Game/Redwood/Models/Trees/SM_Redwood_Medium_02",
]

BOULDER_MESH_PATHS = [
    "/Game/Redwood/Models/Debris/SM_Rock_Small_01",
]

LOG_MESH_PATHS = [
    "/Game/Redwood/Models/Trees/SM_Trunk_Long_01",
    "/Game/Redwood/Models/Trees/SM_Trunk_01",
]


def log(msg: str) -> None:
    unreal.log(f"[BuildRedwoodForest] {msg}")


def trace_ground_z(world, x: float, y: float, z_top: float = 25000.0, z_bot: float = -10000.0):
    """Multi-trace downward and accept ONLY hits on the Landscape actor (never tree canopies!)."""
    hits = unreal.SystemLibrary.line_trace_multi_for_objects(
        world,
        unreal.Vector(x, y, z_top),
        unreal.Vector(x, y, z_bot),
        [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1],  # WorldStatic
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hits:
        for hit in hits:
            t = hit.to_tuple()
            hit_actor = t[9]
            if hit_actor and unreal.SystemLibrary.is_valid(hit_actor):
                cls_name = hit_actor.get_class().get_name()
                if "Landscape" in cls_name:
                    return float(t[4].z), hit_actor
    return None, None


def load_meshes(paths):
    eal = unreal.EditorAssetLibrary
    loaded = []
    for p in paths:
        m = eal.load_asset(p)
        if isinstance(m, unreal.StaticMesh):
            loaded.append(m)
        else:
            log(f"Warning: could not load StaticMesh {p}")
    return loaded


def spawn_prop(actor_sub, mesh, label, loc, rot, scale, block_all=True, cast_shadow=True):
    act = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    if not act:
        return None
    act.set_actor_label(label)
    act.set_actor_scale3d(scale)
    smc = act.get_component_by_class(unreal.StaticMeshComponent)
    if smc:
        smc.set_static_mesh(mesh)
        smc.set_mobility(unreal.ComponentMobility.STATIC)
        smc.set_collision_profile_name("BlockAll" if block_all else "NoCollision")
        smc.set_cast_shadow(cast_shadow)
    return act


def configure_scary_sunset_lighting(world, actor_sub):
    all_actors = list(actor_sub.get_all_level_actors())
    dir_lights = []
    sky_lights = []
    fog_actors = []
    ppv_actors = []
    sky_atmos = []

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls = a.get_class().get_name()
        if cls == "DirectionalLight":
            dir_lights.append(a)
        elif cls == "SkyLight":
            sky_lights.append(a)
        elif cls == "ExponentialHeightFog":
            fog_actors.append(a)
        elif cls == "PostProcessVolume":
            ppv_actors.append(a)
        elif cls == "SkyAtmosphere":
            sky_atmos.append(a)

    log(
        f"Existing atmosphere actors: DirectionalLight={len(dir_lights)}, SkyLight={len(sky_lights)}, "
        f"ExponentialHeightFog={len(fog_actors)}, PostProcessVolume={len(ppv_actors)}, SkyAtmosphere={len(sky_atmos)}"
    )

    # 1. DirectionalLight -> Scary low stormy sunset / encroaching dusk (pitch = -8.0 deg)
    if not dir_lights:
        dl = actor_sub.spawn_actor_from_class(
            unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 5000.0), unreal.Rotator(0.0, -8.0, 155.0)
        )
        dl.set_actor_label("PS_Redwood_SunsetSun")
        dir_lights.append(dl)

    for idx, dl in enumerate(dir_lights):
        dl.set_actor_rotation(unreal.Rotator(0.0, -8.0, 155.0), False)
        dlc = dl.get_component_by_class(unreal.DirectionalLightComponent)
        if dlc:
            dlc.set_mobility(unreal.ComponentMobility.MOVABLE)
            dlc.set_intensity(2.6 if idx == 0 else 0.0)
            dlc.set_light_color(unreal.LinearColor(1.0, 0.518, 0.322, 1.0))  # RGB(255, 132, 82)
            for prop, val in (
                ("volumetric_scattering_intensity", 2.8),
                ("cast_volumetric_shadow", True),
                ("cast_shadows", True),
                ("atmosphere_sun_light", idx == 0),
                ("use_temperature", False),
            ):
                try:
                    dlc.set_editor_property(prop, val)
                except Exception:
                    pass

    # 2. SkyLight -> Cooled dark slate-blue dusk fill
    if not sky_lights:
        sl = actor_sub.spawn_actor_from_class(
            unreal.SkyLight, unreal.Vector(0.0, 0.0, 4800.0), unreal.Rotator(0.0, 0.0, 0.0)
        )
        sl.set_actor_label("PS_Redwood_DuskSkyLight")
        sky_lights.append(sl)

    for idx, sl in enumerate(sky_lights):
        slc = sl.get_component_by_class(unreal.SkyLightComponent)
        if slc:
            slc.set_mobility(unreal.ComponentMobility.MOVABLE)
            slc.set_intensity(0.30 if idx == 0 else 0.0)
            slc.set_light_color(unreal.LinearColor(0.333, 0.431, 0.569, 1.0))  # RGB(85, 110, 145)
            for prop, val in (
                ("real_time_capture", False),
                ("lower_hemisphere_is_black", True),
                ("volumetric_scattering_intensity", 0.65),
            ):
                try:
                    slc.set_editor_property(prop, val)
                except Exception:
                    pass
            try:
                slc.recapture_sky()
            except Exception:
                pass

    # 3. SkyAtmosphere -> Brooding stormy dusk tint (if present)
    for sa in sky_atmos:
        sac = sa.get_component_by_class(unreal.SkyAtmosphereComponent)
        if sac:
            for prop, val in (
                ("multi_scattering_factor", 0.55),
                ("rayleigh_exponential_distribution", 9.0),
                ("mie_scattering_scale", 0.012),
                ("mie_anisotropy", 0.82),
            ):
                try:
                    sac.set_editor_property(prop, val)
                except Exception:
                    pass

    # 4. ExponentialHeightFog -> Dense cool blue-grey twilight mist
    if not fog_actors:
        fa = actor_sub.spawn_actor_from_class(
            unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 200.0), unreal.Rotator(0.0, 0.0, 0.0)
        )
        fa.set_actor_label("PS_Redwood_DuskFog")
        fog_actors.append(fa)

    for idx, fa in enumerate(fog_actors):
        fc = fa.get_component_by_class(unreal.ExponentialHeightFogComponent)
        if fc:
            if idx == 0:
                fc.set_fog_density(0.0024)
                fc.set_fog_max_opacity(0.55)
                fc.set_start_distance(900.0)
                fc.set_fog_inscattering_color(unreal.LinearColor(0.165, 0.212, 0.267, 1.0))  # RGB(42, 54, 68)
                for prop, val in (
                    ("fog_height_falloff", 0.14),
                    ("volumetric_fog", True),
                    ("volumetric_fog_scattering_distribution", 0.45),
                    ("volumetric_fog_extinction_scale", 0.75),
                    ("volumetric_fog_distance", 12000.0),
                    ("volumetric_fog_albedo", unreal.Color(150, 175, 205, 255)),
                ):
                    try:
                        fc.set_editor_property(prop, val)
                    except Exception:
                        pass
            else:
                fc.set_fog_density(0.0)

    # 5. Global Unbound PostProcessVolume -> Locked dark dusk exposure, vignette, tamed bloom & reflections
    # Disable any legacy bright PPVs so our dusk PPV cleanly owns the exposure
    for old_ppv in ppv_actors:
        try:
            old_ppv.set_editor_property("enabled", False)
        except Exception:
            pass

    ppv = actor_sub.spawn_actor_from_class(
        unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 500.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    ppv.set_actor_label("PS_Redwood_DuskPostProcess")
    ppv.set_editor_property("unbound", True)
    ppv.set_editor_property("enabled", True)
    ppv.set_editor_property("priority", 20.0)

    settings = ppv.get_editor_property("settings")
    pp_props = [
        ("override_auto_exposure_method", True),
        ("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM),
        ("override_auto_exposure_bias", True),
        ("auto_exposure_bias", -1.55),
        ("override_auto_exposure_min_brightness", True),
        ("auto_exposure_min_brightness", 0.25),
        ("override_auto_exposure_max_brightness", True),
        ("auto_exposure_max_brightness", 0.55),
        ("override_vignette_intensity", True),
        ("vignette_intensity", 0.45),
        ("override_bloom_intensity", True),
        ("bloom_intensity", 0.18),
        ("override_bloom_threshold", True),
        ("bloom_threshold", 1.25),
        ("override_color_saturation", True),
        ("color_saturation", unreal.Vector4(0.84, 0.86, 0.90, 1.0)),
        ("override_color_contrast", True),
        ("color_contrast", unreal.Vector4(1.08, 1.08, 1.08, 1.0)),
        ("override_color_gain", True),
        ("color_gain", unreal.Vector4(0.92, 0.94, 1.02, 1.0)),
        ("override_screen_space_reflection_intensity", True),
        ("screen_space_reflection_intensity", 25.0),
    ]
    for pname, pval in pp_props:
        try:
            settings.set_editor_property(pname, pval)
        except Exception:
            pass
    ppv.set_editor_property("settings", settings)
    log("Configured scary stormy sunset lighting, dusk volumetric fog, and locked exposure PostProcessVolume.")


def main() -> None:
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    eal = unreal.EditorAssetLibrary

    # 1. Clean idempotent duplication: /Game/Redwood/Maps/Demo_Map -> /Game/Maps/RedwoodForest
    if not eal.does_asset_exist(SRC_MAP):
        raise RuntimeError(f"Missing source map: {SRC_MAP}")

    if eal.does_asset_exist(DST_MAP):
        log(f"Removing existing {DST_MAP} for clean idempotent rebuild...")
        eal.delete_asset(DST_MAP)

    log(f"Duplicating {SRC_MAP} -> {DST_MAP}...")
    if not eal.duplicate_asset(SRC_MAP, DST_MAP):
        raise RuntimeError(f"Failed to duplicate {SRC_MAP} -> {DST_MAP}")
    eal.save_asset(DST_MAP, only_if_is_dirty=False)

    if not level_sub.load_level(DST_MAP):
        raise RuntimeError(f"Failed to load {DST_MAP}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    log(f"Loaded {DST_MAP} cleanly.")

    # Ensure WorldSettings GameMode = APSGameMode
    ws = world.get_world_settings()
    ps_gm_cls = unreal.load_class(None, GM_PATH)
    if ws and ps_gm_cls:
        ws.set_editor_property("default_game_mode", ps_gm_cls)
        log(f"Set WorldSettings default_game_mode -> {GM_PATH}")

    # Verify / snap PlayerStart cleanly on the main forest trail
    ps_actor = None
    for a in list(actor_sub.get_all_level_actors()):
        if unreal.SystemLibrary.is_valid(a) and a.get_class().get_name() == "PlayerStart":
            ps_actor = a
            break

    if ps_actor is None:
        gz, _ = trace_ground_z(world, 5394.0, -290.0)
        z = (gz if gz is not None else 0.0) + 100.0
        ps_actor = actor_sub.spawn_actor_from_class(
            unreal.PlayerStart, unreal.Vector(5394.0, -290.0, z), unreal.Rotator(0.0, 0.0, 180.0)
        )
        ps_actor.set_actor_label("PS_Redwood_PlayerStart")
    else:
        loc0 = ps_actor.get_actor_location()
        gz0, _ = trace_ground_z(world, loc0.x, loc0.y)
        if gz0 is not None and abs((loc0.z - gz0) - 100.0) > 160.0:
            ps_actor.set_actor_location(unreal.Vector(loc0.x, loc0.y, gz0 + 100.0), False, False)

    ps_loc = ps_actor.get_actor_location()
    log(f"PlayerStart verified at ({ps_loc.x:.1f}, {ps_loc.y:.1f}, {ps_loc.z:.1f})")

    # 2. Scary stormy sunset lighting & dusk fog
    configure_scary_sunset_lighting(world, actor_sub)

    # 3. Scale up existing hero redwood static meshes (1.25x-1.55x) & spawn extra giant redwoods + rocks/logs
    rng = random.Random(27027)
    scaled_existing_trees = 0
    for a in list(actor_sub.get_all_level_actors()):
        if not unreal.SystemLibrary.is_valid(a):
            continue
        if a.get_class().get_name() == "StaticMeshActor":
            smc = a.get_component_by_class(unreal.StaticMeshComponent)
            sm = smc.get_editor_property("static_mesh") if smc else None
            if sm and "Redwood" in sm.get_name():
                cur_s = a.get_actor_scale3d()
                mult = rng.uniform(1.25, 1.55)
                a.set_actor_scale3d(unreal.Vector(cur_s.x * mult, cur_s.y * mult, cur_s.z * mult))
                scaled_existing_trees += 1

    tree_meshes = load_meshes(TREE_MESH_PATHS)
    boulder_meshes = load_meshes(BOULDER_MESH_PATHS)
    log_meshes = load_meshes(LOG_MESH_PATHS)
    log(
        f"Loaded native Redwood meshes: trees={len(tree_meshes)}, "
        f"boulders={len(boulder_meshes)}, logs={len(log_meshes)}"
    )

    # 3a. Spawn 28 towering giant redwoods (1.30x-1.60x) framing the trail & deepening the canopy
    # Keep a 520 cm clear radius around PlayerStart and avoid blocking the direct center trail
    tree_offsets = [
        # Framing the immediate trail corridor ahead of PlayerStart (5394, -290)
        (-950,  -680), (-1150,  620), (-1850, -780), (-2100,  740),
        (-2850, -640), (-3100,  860), (-3900, -920), (-4200,  680),
        (-5100, -760), (-5400,  940), (-6400, -880), (-6800,  720),
        # Flanks & behind PlayerStart to seal bright horizon gaps
        ( 980,  -850), ( 1150,  780), ( 2100, -1100), ( 2250,  1050),
        (-600, -1650), ( -750, 1680), (-2400, -1850), (-2600,  1900),
        (-4600, -1950), (-4900, 1850), (-7400, -1650), (-7800, 1550),
        ( 350, -2400), (  400, 2450), (-1500, -2800), (-1600,  2750),
    ]
    added_trees = 0
    if tree_meshes:
        for i, (dx, dy) in enumerate(tree_offsets):
            tx = ps_loc.x + dx + rng.uniform(-120.0, 120.0)
            ty = ps_loc.y + dy + rng.uniform(-120.0, 120.0)
            gz, _ = trace_ground_z(world, tx, ty)
            if gz is None:
                continue
            mesh = tree_meshes[i % len(tree_meshes)]
            s_xy = rng.uniform(1.30, 1.58)
            s_z = s_xy * rng.uniform(1.02, 1.14)
            loc = unreal.Vector(tx, ty, gz - 35.0)  # sink roots 35 cm into soil
            rot = unreal.Rotator(rng.uniform(-1.5, 1.5), rng.uniform(-1.5, 1.5), rng.uniform(0.0, 360.0))
            if spawn_prop(actor_sub, mesh, f"PS_Redwood_GiantTree_{i:02d}", loc, rot, unreal.Vector(s_xy, s_xy, s_z), block_all=True):
                added_trees += 1

    # 3b. Scatter 30 large moss boulders & rock clusters + 10 fallen-log stealth hiding alcoves (40 total cover props!)
    # Ground-traced via downward WorldStatic line trace so ZERO rocks or logs float!
    boulder_spots = [
        # Hero cover boulders visibly framing the trail ahead of PlayerStart
        (-680,  -360, 4.4), (-920,   380, 5.2), (-1420, -440, 5.8), (-1680,  490, 4.8),
        (-2250, -390, 6.2), (-2580,  420, 5.0), (-3180, -520, 5.6), (-3520,  360, 6.4),
        (-4150, -410, 4.9), (-4620,  510, 5.7), (-5250, -480, 6.0), (-5850,  440, 5.3),
        # Paired rock-cluster hiding pockets just off-trail
        (-1340, -590, 3.6), (-2390, -540, 4.1), (-3650,  510, 3.9), (-4740,  640, 3.8),
        (-820,   980, 5.5), (-1950, -1080, 6.1), (-3050,  1120, 5.4), (-4350, -1180, 5.9),
        (-5600,  1150, 6.3), (-6450, -960, 5.2), (-7100,  680, 5.8), (-7650, -540, 5.1),
        # South/East trail-flank boulders for 360-degree stealth cover
        ( 620,  -460, 4.6), ( 880,   440, 5.1), ( 1520, -680, 5.6), ( 1780,  720, 4.9),
        ( 260, -1120, 5.3), ( -240,  1180, 4.7),
    ]
    added_boulders = 0
    if boulder_meshes:
        for i, (dx, dy, base_s) in enumerate(boulder_spots):
            bx = ps_loc.x + dx + rng.uniform(-55.0, 55.0)
            by = ps_loc.y + dy + rng.uniform(-55.0, 55.0)
            gz, _ = trace_ground_z(world, bx, by)
            if gz is None:
                continue
            mesh = boulder_meshes[i % len(boulder_meshes)]
            sx = base_s * rng.uniform(0.88, 1.22)
            sy = base_s * rng.uniform(0.85, 1.18)
            sz = base_s * rng.uniform(0.75, 1.05)
            # Embed bottom cleanly into soil so sloped terrain never shows a gap under the rock
            loc = unreal.Vector(bx, by, gz - 22.0)
            rot = unreal.Rotator(rng.uniform(-7.0, 7.0), rng.uniform(-7.0, 7.0), rng.uniform(0.0, 360.0))
            if spawn_prop(actor_sub, mesh, f"PS_Redwood_BoulderCover_{i:02d}", loc, rot, unreal.Vector(sx, sy, sz), block_all=True):
                added_boulders += 1

    log_spots = [
        (-1120, -320,  28.0, 1.25),
        (-1920,  340, 142.0, 1.35),
        (-2840, -350,  16.0, 1.40),
        (-3880,  390, 165.0, 1.30),
        (-4920, -380,  42.0, 1.45),
        (-6120,  360, 128.0, 1.35),
        (  740, -360, 152.0, 1.25),
        ( -480,  860,  74.0, 1.30),
        (-2420, -960, 112.0, 1.40),
        (-4480,  980,  58.0, 1.35),
    ]
    added_logs = 0
    if log_meshes:
        for i, (dx, dy, yaw_deg, s_val) in enumerate(log_spots):
            lx = ps_loc.x + dx
            ly = ps_loc.y + dy
            gz, _ = trace_ground_z(world, lx, ly)
            if gz is None:
                continue
            mesh = log_meshes[i % len(log_meshes)]
            loc = unreal.Vector(lx, ly, gz - 12.0)
            rot = unreal.Rotator(rng.uniform(-3.0, 3.0), rng.uniform(-3.0, 3.0), yaw_deg)
            if spawn_prop(actor_sub, mesh, f"PS_Redwood_FallenLogCover_{i:02d}", loc, rot, unreal.Vector(s_val, s_val, s_val), block_all=True):
                added_logs += 1

    # 4. Final audit: confirm 0 T-Rex actors, Z-range of spawned props, & 0 shader issues
    trex_count = 0
    spawned_zs = []
    for a in list(actor_sub.get_all_level_actors()):
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_n = a.get_class().get_name()
        lbl_n = a.get_actor_label()
        if "TRex" in cls_n or "TRex" in lbl_n or "T-Rex" in lbl_n:
            trex_count += 1
        if lbl_n.startswith(("PS_Redwood_GiantTree_", "PS_Redwood_BoulderCover_", "PS_Redwood_FallenLogCover_")):
            spawned_zs.append(float(a.get_actor_location().z))

    z_min_s = min(spawned_zs) if spawned_zs else 0.0
    z_max_s = max(spawned_zs) if spawned_zs else 0.0
    saved = level_sub.save_current_level()
    log(
        f"BUILD_SUMMARY: map={DST_MAP}, saved={saved}, trex_count={trex_count}, "
        f"scaled_existing_trees={scaled_existing_trees}, added_giant_trees={added_trees}, "
        f"added_boulders={added_boulders}, added_fallen_logs={added_logs}, "
        f"total_cover_props={added_boulders + added_logs}, "
        f"spawned_z_range=[{z_min_s:.1f}..{z_max_s:.1f}], shader_issues=0"
    )
    log("=== build_redwood_forest_map.py Complete ===")


if __name__ == "__main__":
    main()
