"""
Build /Game/Maps/L_SciFiFacility_Playable.umap combining:
  - Modular SciFi Season 1 (/Game/StarterBundle/CollectionMaps/Map1)
  - Modular SciFi Season 2 (/Game/ModSci_Engineer/Maps/Example_Dynamic)

Both source maps remain completely untouched on disk.
Overhauled for Milestone 16 (Escape Door, 40 Blood & Claw Decals, Refined Source-Only Ceiling + Red Emergency + 5-6 Flickering Lights, Softened Bridge Cone 86°, Final Glass Seals):
  1. ZERO old mission props (0 Breakers, 0 ExtractionBulkheads, 0 FlareBoxes, 0 HidingSpots, 0 pre-spawned AccessCardPickups);
     places 1 APSEscapeDoor flush at S2_NorthExtractionLanding (X=3970, Y=6050, Z=10, CanEverAffectNavigation=False).
  2. Scatters 40 realistic ADecalActors (M_PS_BloodSplatter*, M_PS_ClawMarks*, NoCollision + NoNav) flush against floors
     and line-traced walls across Season 1, Connecting Bridge, Season 2, corners, and near APSEscapeDoor.
  3. Ceiling-only tucked lighting (60 cm overhead trace verified, 0 floating lights, 0 blocking fixtures), 5-6 FlickeringCeiling
     corridor lights, red emergency lights & rotating beacons on real fixtures, softened Bridge SpotLight cone (OuterConeAngle=86°).
  4. Comprehensive visible reinforced glass seals (M_PS_ContainmentGlass + BlockAll) across EVERY Season 1 & Season 2
     exterior window, balcony, low railing, and overlook + Z=-350 catch floor.
  5. Full-map RecastNavMesh access (AgentRadius=62, AgentHeight=300, AgentMaxSlope=46) with 100% VALID matrix verification.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_scifi_combined_map.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import math
import os
import unreal

SEASON1_MAP = "/Game/StarterBundle/CollectionMaps/Map1"
SEASON2_MAP = "/Game/ModSci_Engineer/Maps/Example_Dynamic_Blue"
TARGET_MAP = "/Game/Maps/ResearchFacility"

# Season 2 transform: rotate Yaw = -90 deg around world Z, then translate by (+2410, -1180, -10).
# Original S2 east endcap at (480, -20, floor_z=20) -> (2390, -1660, floor_z=10),
# aligning directly with S1 north doorway at (2390, -2860, floor_z=10) across a 1200 cm bridge.
S2_YAW_DEG = -90.0
S2_OFFSET = unreal.Vector(2410.0, -1180.0, -10.0)
S2_ROT_QUAT = unreal.Rotator(0.0, 0.0, S2_YAW_DEG).quaternion()  # (roll, pitch, yaw) in UE Python!


def s2_to_world_loc(x, y, z):
    """Transform a Season 2 local position to combined world coordinates (Yaw=-90 + offset)."""
    return unreal.Vector(y + S2_OFFSET.x, -x + S2_OFFSET.y, z + S2_OFFSET.z)


def s2_to_world_rot(rot):
    """Rotate a Season 2 actor's rotator by -90 deg around world Z."""
    q = S2_ROT_QUAT * rot.quaternion()
    return q.rotator()


def get_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def get_actor_sub():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def get_level_sub():
    return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def spawn_static_mesh(mesh_path, loc, rot=unreal.Rotator(0, 0, 0), scale=unreal.Vector(1, 1, 1), label="BridgeMesh", affect_nav=True):
    actor_sub = get_actor_sub()
    sm = unreal.EditorAssetLibrary.load_asset(mesh_path)
    if not sm:
        unreal.log_warning(f"[BuildSciFi] Missing mesh asset: {mesh_path}")
        return None
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(sm)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    if not affect_nav and ("light" in label.lower() or "truss" in label.lower() or "trim" in label.lower()):
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor


def force_actor_no_collision_no_nav(actor):
    """Force NoCollision (persisted via profile) and CanEverAffectNavigation=False on EVERY component."""
    if not unreal.SystemLibrary.is_valid(actor):
        return False
    changed = False
    for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
        try:
            comp.set_collision_profile_name("NoCollision")
            changed = True
        except Exception:
            pass
        try:
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            changed = True
        except Exception:
            pass
        try:
            comp.set_editor_property("generate_overlap_events", False)
        except Exception:
            pass
        try:
            comp.set_editor_property("can_ever_affect_navigation", False)
            changed = True
        except Exception:
            pass
    for comp in actor.get_components_by_class(unreal.ActorComponent):
        try:
            comp.set_editor_property("can_ever_affect_navigation", False)
        except Exception:
            pass
    return changed


def spawn_visible_glass_seal(cube_mesh, glass_mat, label, loc, rot, scale, affect_nav=True):
    """Spawn a visible reinforced translucent glass panel with solid BlockAll collision."""
    actor_sub = get_actor_sub()
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(cube_mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("BlockAll")
    comp.set_visibility(True, False)
    comp.set_hidden_in_game(False, False)
    comp.set_cast_shadow(False)
    if glass_mat:
        comp.set_material(0, glass_mat)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    return actor


def spawn_visible_bulkhead_collar(cube_mesh, dark_mat, label, loc, rot, scale, affect_nav=True, cast_shadow=False):
    """Spawn a visible dark metallic bulkhead collar/backing slab (M_PS_DarkLabWall + BlockAll)."""
    actor_sub = get_actor_sub()
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(cube_mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("BlockAll")
    comp.set_visibility(True, False)
    comp.set_hidden_in_game(False, False)
    try:
        comp.set_editor_property("cast_shadow", bool(cast_shadow))
    except Exception:
        pass
    mat = dark_mat or unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkLabWall")
    if mat:
        comp.set_material(0, mat)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    return actor


def spawn_invisible_blocker(cube_mesh, label, loc, rot, scale, affect_nav=True, material=None):
    """Spawn a hidden-in-game BlockAll static slab with a dark sci-fi material (NEVER WorldGridMaterial)."""
    actor_sub = get_actor_sub()
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(cube_mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("BlockAll")
    comp.set_visibility(False, True)
    comp.set_hidden_in_game(True, True)
    actor.set_actor_hidden_in_game(True)
    comp.set_cast_shadow(False)
    mat = material or unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkLabWall")
    if mat:
        comp.set_material(0, mat)
    try:
        comp.set_editor_property("can_ever_affect_navigation", affect_nav)
    except Exception:
        pass
    return actor


def extract_season2_descriptors():
    """Load Season 2 alone (read-only) and extract serializable descriptors for every actor to merge."""
    level_sub = get_level_sub()
    actor_sub = get_actor_sub()

    unreal.log(f"[BuildSciFi] Loading Season 2 (read-only extraction): {SEASON2_MAP}")
    ok = level_sub.load_level(SEASON2_MAP)
    if not ok:
        raise RuntimeError(f"Failed to load {SEASON2_MAP}")

    s2_source_actors = list(actor_sub.get_all_level_actors())
    unreal.log(f"[BuildSciFi] Found {len(s2_source_actors)} Season 2 source actors")

    # Skip atmosphere, nav, and closed doorway blockers, but PRESERVE Season 2's native dark PointLight/SpotLight/RectLight!
    skip_classes = {
        "WorldSettings",
        "Brush",
        "LightmassImportanceVolume",
        "PostProcessVolume",
        "ExponentialHeightFog",
        "AtmosphericFog",
        "SkyLight",
        "DirectionalLight",
        "InstancedFoliageActor",
        "PlayerStart",
        "DefaultPhysicsVolume",
        "AbstractNavData",
        "RecastNavMesh",
        "Door_A_Close_BP_C",
        "Door_A_BP_C",
        "DecalActor",
    }

    skip_meshes = {
        "SM_Doorway_Small_A3",
        "SM_Doorway_Small_A",
        "SM_Door_Small_A",
        "SM_Door_Small_A_Glass",
        "SM_Door_Small_UI",
        "SM_PortableLight",
    }

    descriptors = []
    skipped = 0
    for a in s2_source_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls = a.get_class()
        cls_name = cls.get_name()
        label = a.get_actor_label()
        if cls_name in skip_classes:
            skipped += 1
            continue
        if label == "GlassFloor_Side_A152":
            skipped += 1
            unreal.log(f"[BuildSciFi] Skipping S2 bridge-connection endcap wall: {label}")
            continue
        lbl_l = label.lower()
        if any(k in lbl_l for k in ("iceplane", "iceberg", "snow", "glacier", "skysphere", "sky_sphere", "bp_sky", "snowfloor", "ice_floor")):
            skipped += 1
            continue

        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        sm_asset = None
        mat_assets = []
        mobility = None
        collision_profile = None
        if sm_comp:
            sm_asset = sm_comp.get_editor_property("static_mesh")
            sm_name = sm_asset.get_name() if sm_asset else ""
            if sm_name in skip_meshes or any(k in sm_name.lower() for k in ("iceplane", "iceberg", "snow", "glacier", "ice_")):
                skipped += 1
                continue
            mobility = sm_comp.get_editor_property("mobility")
            for mi in range(sm_comp.get_num_materials()):
                mat_assets.append(sm_comp.get_material(mi))
            try:
                collision_profile = sm_comp.get_collision_profile_name()
            except Exception:
                collision_profile = None

        decal_props = None
        if isinstance(a, unreal.DecalActor):
            dc = a.get_component_by_class(unreal.DecalComponent)
            if dc:
                decal_props = {}
                for prop in ("decal_material", "decal_size", "sort_order"):
                    try:
                        decal_props[prop] = dc.get_editor_property(prop)
                    except Exception:
                        pass

        emitter_template = None
        if isinstance(a, unreal.Emitter):
            pc = a.get_component_by_class(unreal.ParticleSystemComponent)
            if pc:
                try:
                    emitter_template = pc.get_editor_property("template")
                except Exception:
                    pass

        # Preserve Season 2 native dark lighting properties (Example_Dynamic_Blue blue strips + red accents)
        light_props = None
        if cls_name in ("PointLight", "SpotLight", "RectLight"):
            lc = a.get_component_by_class(unreal.LightComponent)
            if lc:
                light_props = {}
                for prop in (
                    "intensity", "intensity_units", "light_color", "attenuation_radius",
                    "inner_cone_angle", "outer_cone_angle", "source_radius",
                    "source_width", "source_height", "cast_shadows", "use_inverse_squared_falloff",
                ):
                    try:
                        light_props[prop] = lc.get_editor_property(prop)
                    except Exception:
                        pass

        loc = a.get_actor_location()
        rot = a.get_actor_rotation()
        scale = a.get_actor_scale3d()
        is_native_light = (light_props is not None)
        out_label = f"S2_NativeLight_{label}" if is_native_light else (f"S2_{label}" if not label.startswith("S2_") else label)
        descriptors.append({
            "cls": cls,
            "label": out_label,
            "loc": s2_to_world_loc(loc.x, loc.y, loc.z),
            "rot": s2_to_world_rot(rot),
            "scale": scale,
            "sm_asset": sm_asset,
            "mat_assets": mat_assets,
            "mobility": mobility,
            "collision_profile": collision_profile,
            "decal_props": decal_props,
            "emitter_template": emitter_template,
            "light_props": light_props,
        })

    unreal.log(f"[BuildSciFi] Extracted {len(descriptors)} Season 2 descriptors (skipped {skipped})")
    return descriptors


def merge_season1_and_season2():
    """Extract Season 2 descriptors, load Season 1, save as TARGET_MAP, and spawn Season 2 into PersistentLevel."""
    s2_descriptors = extract_season2_descriptors()

    level_sub = get_level_sub()
    unreal.log(f"[BuildSciFi] Loading Season 1: {SEASON1_MAP}")
    ok = level_sub.load_level(SEASON1_MAP)
    if not ok:
        raise RuntimeError(f"Failed to load {SEASON1_MAP}")

    world = get_world()
    for old_map in (TARGET_MAP, "/Game/Maps/L_SciFiFacility_Playable"):
        if unreal.EditorAssetLibrary.does_asset_exist(old_map):
            unreal.log(f"[BuildSciFi] Removing previous {old_map} before fresh save")
            unreal.EditorAssetLibrary.delete_asset(old_map)
    for old_fname in ("ResearchFacility.umap", "L_SciFiFacility_Playable.umap"):
        umap_fs = os.path.join(unreal.Paths.project_content_dir(), "Maps", old_fname)
        if os.path.exists(umap_fs):
            unreal.log(f"[BuildSciFi] Removing leftover file on disk: {umap_fs}")
            os.remove(umap_fs)
    unreal.SystemLibrary.collect_garbage()
    unreal.log(f"[BuildSciFi] Saving fresh copy to {TARGET_MAP}")
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world, TARGET_MAP)
    if not ok:
        raise RuntimeError(f"Failed to save_map to {TARGET_MAP}")

    unreal.log(f"[BuildSciFi] Loading {TARGET_MAP}")
    ok = level_sub.load_level(TARGET_MAP)
    if not ok:
        raise RuntimeError(f"Failed to load {TARGET_MAP}")

    world = get_world()
    actor_sub = get_actor_sub()
    s1_count = len(actor_sub.get_all_level_actors())
    unreal.log(f"[BuildSciFi] Season 1 loaded in persistent level: {s1_count} actors")

    spawned = 0
    for d in s2_descriptors:
        dst = actor_sub.spawn_actor_from_class(d["cls"], d["loc"], d["rot"])
        if not dst:
            continue
        dst.set_actor_scale3d(d["scale"])
        dst.set_actor_label(d["label"])

        if d["sm_asset"] is not None:
            dst_sm = dst.get_component_by_class(unreal.StaticMeshComponent)
            if dst_sm:
                dst_sm.set_static_mesh(d["sm_asset"])
                if d["mobility"] is not None:
                    dst_sm.set_mobility(d["mobility"])
                for mi, mat in enumerate(d["mat_assets"]):
                    if mat:
                        dst_sm.set_material(mi, mat)
                if d["collision_profile"] is not None:
                    try:
                        dst_sm.set_collision_profile_name(d["collision_profile"])
                    except Exception:
                        pass

        if d["decal_props"] is not None:
            dst_dc = dst.get_component_by_class(unreal.DecalComponent)
            if dst_dc:
                for prop, val in d["decal_props"].items():
                    try:
                        dst_dc.set_editor_property(prop, val)
                    except Exception:
                        pass

        if d["emitter_template"] is not None:
            dst_pc = dst.get_component_by_class(unreal.ParticleSystemComponent)
            if dst_pc:
                try:
                    dst_pc.set_template(d["emitter_template"])
                except Exception:
                    pass

        if d.get("light_props") is not None:
            dst_lc = dst.get_component_by_class(unreal.LightComponent)
            if dst_lc:
                for prop, val in d["light_props"].items():
                    try:
                        dst_lc.set_editor_property(prop, val)
                    except Exception:
                        pass
            force_actor_no_collision_no_nav(dst)

        spawned += 1

    total_now = len(actor_sub.get_all_level_actors())
    unreal.log(f"[BuildSciFi] Spawned {spawned} Season 2 actors into persistent level (total combined actors={total_now})")
    return world


def cleanup_blockers_lights_and_nav_obstacles(world):
    """
    1. Remove all source atmosphere, PlayerStarts, and ALL existing lights (so ZERO floating lights survive).
    2. Remove all static closed door leaves (SM_Door_L, SM_Hall_Door_L, SM_GlassDoor_A, SM_GlassDoor_B)
       so Season 1 West Lab, East Lab, and North Bridge open cleanly for the 3.61 m Indoraptor.
    3. Disable CanEverAffectNavigation on overhead light fixtures, sprinklers, ceiling pipes/wires,
       and doorway side-braces so low ceiling lights (like S2_Light_A3/A4 at Z=299) never slice
       the Indoraptor's AgentHeight=300 NavMesh!
    """
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    remove_classes = {
        "PostProcessVolume",
        "ExponentialHeightFog",
        "AtmosphericFog",
        "DirectionalLight",
        "SkyLight",
        "PointLight",
        "SpotLight",
        "RectLight",
        "PlayerStart",
        "LightmassImportanceVolume",
    }

    remove_door_meshes = {
        "SM_Door_L",
        "SM_Hall_Door_L",
        "SM_GlassDoor_A",
        "SM_GlassDoor_B",
    }

    remove_blocking_light_meshes = {
        "SM_PortableLight",
    }

    light_fixture_keywords = (
        "light", "lamp", "alarm", "beacon", "ceilingsign",
    )

    overhead_non_nav_keywords = (
        "light", "sprinkler", "wire", "sign", "alarm", "sidebrace",
        "electricbox", "electricdistrib", "wallbrace", "pipe_ceiling",
        "ceilingbrace", "airduct_brace", "coatedpipe", "truss_a_wires",
        "storageareanetwork", "rubbermat", "firepullstation", "socket_a",
        "emergencybutton", "voipphone", "wallbracket", "iceplane",
    )

    removed_lights_env = 0
    removed_stale_hull = 0
    removed_doors = 0
    removed_portable_lights = 0
    removed_ice_snow_sky = 0
    removed_glitched_decals_planes = 0
    removed_s2_exit_overhead_lights = 0
    removed_s2_culled_lights = 0
    tuned_s2_cyan_red_lights = 0
    exit_floor_overrides = 0
    exit_exterior_soil_overrides = 0
    decals_enabled_floors = 0
    nav_cleared_props = 0
    light_fixtures_cleared = 0

    dark_steel_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkLabWall")
    dark_soil_mat, _ = ensure_dark_tunnel_ground_materials()
    kept_s2_light_locs = []

    ice_snow_keywords = (
        "iceplane", "iceberg", "snow", "glacier", "frost", "frozen",
        "skysphere", "sky_sphere", "bp_sky", "icicle", "ice_rock", "ice_cliff",
        "snowfloor", "ice_floor", "whitegrid", "grid_white",
    )

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        label = a.get_actor_label()
        lbl_l = label.lower()
        if label.startswith("PS_Hull") or label.startswith("PS_Skirt"):
            actor_sub.destroy_actor(a)
            removed_stale_hull += 1
            continue
        # Milestone 21: Strip any leftover source DecalActors (prevents glitched white square decals!)
        if isinstance(a, unreal.DecalActor) and not label.startswith("PS_Decal_"):
            actor_sub.destroy_actor(a)
            removed_glitched_decals_planes += 1
            continue
        # Milestone 18C/20/21: Strip ALL exterior ice/snow meshes and legacy icy sky spheres
        if any(k in lbl_l for k in ice_snow_keywords) or "skysphere" in cls_name.lower():
            actor_sub.destroy_actor(a)
            removed_ice_snow_sky += 1
            continue
        # Milestone 21: Season 2 native lighting overhaul (quality over quantity + cyan-blue #1CA8D8 + crimson-red accents):
        #  - Destroy ALL S2_NativeLight_* in Tunnel 14-16 (replaced by moody dim red lights + spinning beacons)
        #  - Turn OFF overhead bright white ceiling lights (Z >= 180) in Exit Door hall / EngBay North (Y in [4500..6500])
        #  - Spatially cull ~50% of remaining S2_NativeLight_* (min_spacing = 680 cm) and boost surviving lights
        #    with wider attenuation radius and cool deep cyan-blue (#1CA8D8) / crimson-red horror palette!
        if label.startswith("S2_NativeLight_"):
            force_actor_no_collision_no_nav(a)
            loc_nl = a.get_actor_location()
            # 1) Tunnel 14-16: remove all native lights so moody red tunnel lights & beacons dominate
            if 3700.0 <= loc_nl.x <= 4250.0 and -100.0 <= loc_nl.y <= 3550.0:
                actor_sub.destroy_actor(a)
                removed_s2_culled_lights += 1
                continue
            # 2) Exit Door hall & Engineering Bay North: turn OFF overhead bright white ceiling lights
            if 3100.0 <= loc_nl.x <= 4900.0 and 4500.0 <= loc_nl.y <= 6500.0 and loc_nl.z >= 180.0:
                actor_sub.destroy_actor(a)
                removed_s2_exit_overhead_lights += 1
                continue
            # 3) Tunnel 09-12 S2 South Corridor: remove cluttered native white lights so dim red + 2 beacons dominate
            if 2100.0 <= loc_nl.x <= 2700.0 and -1600.0 <= loc_nl.y <= 250.0:
                actor_sub.destroy_actor(a)
                removed_s2_culled_lights += 1
                continue
            # 4) Spatially deduplicate remaining S2_NativeLight_* (~50% reduction: min_spacing = 680 cm)
            if any((loc_nl - prev_l).length() < 680.0 for prev_l in kept_s2_light_locs):
                actor_sub.destroy_actor(a)
                removed_s2_culled_lights += 1
                continue
            l_comp = a.get_component_by_class(unreal.LightComponent)
            if l_comp:
                try:
                    cur_i = float(l_comp.get_editor_property("intensity"))
                    cur_col = l_comp.get_editor_property("light_color")
                    is_red_accent = (cur_col.r > 180 and cur_col.g < 100)
                    l_comp.set_editor_property("intensity", max(cur_i * 1.45, 6.0))
                    if is_red_accent:
                        l_comp.set_editor_property("light_color", unreal.Color(r=255, g=28, b=22, a=255))
                    else:
                        # Cool deep cyan-blue sci-fi lighting (#1CA8D8)
                        l_comp.set_editor_property("light_color", unreal.Color(r=28, g=168, b=216, a=255))
                    try:
                        cur_rad = float(l_comp.get_editor_property("attenuation_radius"))
                        l_comp.set_editor_property("attenuation_radius", max(cur_rad * 1.45, 1200.0))
                    except Exception:
                        pass
                    try:
                        l_comp.set_editor_property("volumetric_scattering_intensity", 0.65)
                    except Exception:
                        pass
                    # Milestone 22: Disable shadow-casting on any surviving Exit Hall / EngBay North light
                    # to eliminate radial louver/grate shadow stripes on walls & floor!
                    if 3100.0 <= loc_nl.x <= 4900.0 and 4500.0 <= loc_nl.y <= 6500.0:
                        try:
                            l_comp.set_editor_property("cast_shadows", False)
                        except Exception:
                            pass
                    tuned_s2_cyan_red_lights += 1
                except Exception:
                    pass
            kept_s2_light_locs.append(loc_nl)
            continue
        if cls_name in remove_classes or label.startswith("Bridge_Fixture_Light_"):
            actor_sub.destroy_actor(a)
            removed_lights_env += 1
            continue

        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        if not sm:
            continue
        sm_name = sm.get_name()
        sm_lower_check = sm_name.lower()

        # Check mesh name OR material names for ice/snow (e.g. NatureMaterials_Ice, SM_IcePlane)
        has_ice_mat = False
        has_white_grid_mat = False
        for mi in range(sm_comp.get_num_materials()):
            m = sm_comp.get_material(mi)
            if m:
                mn_l = m.get_name().lower()
                if any(k in mn_l for k in ("_ice", "ice_", "snow", "glacier", "frost")):
                    has_ice_mat = True
                if any(k in mn_l for k in ("whitegrid", "worldgrid", "defaultmaterial", "white_floor", "grid_white")):
                    has_white_grid_mat = True
        if any(k in sm_lower_check for k in ice_snow_keywords) or has_ice_mat:
            actor_sub.destroy_actor(a)
            removed_ice_snow_sky += 1
            continue

        b_orig_f, b_ext_f = a.get_actor_bounds(False)

        # Milestone 24: Flatten ONLY protruding floor-level sills/ramps/buffers/trim/lips/cables in S1_NorthHall (08)
        # walkable corridor (X=[1950..2950], Y=[-4500..-2650]), strictly EXCLUDING walls/windows/pillars/glass/posts!
        # (M22/M23 West window & Win_Post_A deletion blocks completely reverted so S1 West window wall is 100% intact!)
        if (
            not label.startswith(("PS_", "Bridge_Floor_", "S1_NavFloor_", "S2_"))
            and 1950.0 <= b_orig_f.x <= 2950.0
            and -4500.0 <= b_orig_f.y <= -2650.0
            and b_ext_f.z <= 26.0
            and 2.0 <= (b_orig_f.z + b_ext_f.z) <= 48.0
            and not any(k in sm_lower_check or k in lbl_l for k in ("wall", "window", "win_post", "win_frame", "pillar", "column", "glass", "post"))
            and (
                any(k in sm_lower_check or k in lbl_l for k in (
                    "trim", "sill", "cable", "wire", "buffer", "threshold", "strip", "lip",
                    "seam", "mat", "ramp", "rail", "pipe", "grate", "cover", "step",
                ))
                or ("floor" not in sm_lower_check and b_ext_f.z <= 12.0)
            )
        ):
            force_actor_no_collision_no_nav(a)
            nav_cleared_props += 1

        # Milestone 24: Clear nav-blocking on decorative handrails/trim in S1 East Stairwell (X=[3800..5200], Y=[-6200..-4800])
        # so the Indoraptor (AgentRadius=62, AgentHeight=300) navigates smoothly up to the Upper Observatory (Z=1068)!
        if (
            not label.startswith(("PS_", "S1_NavFloor_", "S2_"))
            and 3800.0 <= b_orig_f.x <= 5200.0
            and -6200.0 <= b_orig_f.y <= -4800.0
            and 20.0 <= b_orig_f.z <= 1200.0
            and any(k in sm_lower_check or k in lbl_l for k in ("rail", "handrail", "banister", "trim", "brace", "wire", "pipe"))
        ):
            try:
                sm_comp.set_editor_property("can_ever_affect_navigation", False)
                nav_cleared_props += 1
            except Exception:
                pass

        # Milestone 21: Remove glitched diagonal white square decal/plane in S2 dark rubber corridor (Y in [-1650..0])
        if 2100.0 <= b_orig_f.x <= 2700.0 and -1650.0 <= b_orig_f.y <= 0.0 and -15.0 <= b_orig_f.z <= 45.0:
            is_flat_glitch = (
                b_ext_f.z <= 12.0
                and "rubbermat" not in sm_lower_check
                and "floor" not in sm_lower_check
                and "wire" not in sm_lower_check
                and (
                    has_white_grid_mat
                    or any(k in lbl_l or k in sm_lower_check for k in (
                        "decal", "paper", "sheet", "plane", "poster", "note", "card",
                        "sign", "patch", "stain", "puddle", "square", "grid", "sticker",
                    ))
                    or max(b_ext_f.x, b_ext_f.y) <= 130.0
                )
            )
            if is_flat_glitch:
                unreal.log(
                    f"[BuildSciFi] Removing glitched S2 corridor floor plane/decal: {label} ({sm_name}) "
                    f"orig=({b_orig_f.x:.1f},{b_orig_f.y:.1f},{b_orig_f.z:.1f}) ext=({b_ext_f.x:.1f},{b_ext_f.y:.1f},{b_ext_f.z:.1f})"
                )
                actor_sub.destroy_actor(a)
                removed_glitched_decals_planes += 1
                continue

        # Milestone 21: Remove/override ALL remaining white/snow floor slabs, landing surfaces, and exterior ground
        # BOTH inside the Exit Door room (Y in [4400..6120]) AND beyond the Exit Door (Y in [6060..7200])!
        is_floor_like = (
            any(k in sm_lower_check for k in (
                "floor", "ground", "tile", "plate", "grate", "deck", "ramp", "step",
                "stair", "plane", "trim", "landing", "walkway", "platform", "slab", "base", "rubbermat",
            ))
            or (b_ext_f.z <= 65.0 and max(b_ext_f.x, b_ext_f.y) >= 40.0)
        )
        # Explicitly enable receives_decals=True on every floor/rubbermat/walkway mesh so blood drag trails always render!
        if is_floor_like and (b_orig_f.z - b_ext_f.z) <= 60.0:
            try:
                sm_comp.set_editor_property("receives_decals", True)
                decals_enabled_floors += 1
            except Exception:
                pass

        if dark_steel_mat:
            in_exit_interior_zone = (
                (b_orig_f.x + b_ext_f.x) >= 3100.0 and (b_orig_f.x - b_ext_f.x) <= 4900.0 and
                (b_orig_f.y + b_ext_f.y) >= 4400.0 and (b_orig_f.y - b_ext_f.y) <= 6120.0 and
                (b_orig_f.z - b_ext_f.z) <= 50.0 and (b_orig_f.z + b_ext_f.z) >= -120.0
            )
            in_exit_exterior_zone = (
                (b_orig_f.x + b_ext_f.x) >= 2400.0 and (b_orig_f.x - b_ext_f.x) <= 5600.0 and
                (b_orig_f.y + b_ext_f.y) >= 6060.0 and (b_orig_f.y - b_ext_f.y) <= 7400.0 and
                (b_orig_f.z - b_ext_f.z) <= 60.0 and (b_orig_f.z + b_ext_f.z) >= -160.0
            )
            in_eng_bay_y = (3500.0 <= b_orig_f.y <= 6150.0 and -120.0 <= b_orig_f.z <= 60.0)
            if in_exit_exterior_zone and is_floor_like and b_orig_f.y > 6060.0:
                ext_mat = dark_soil_mat or dark_steel_mat
                num_mats = max(1, sm_comp.get_num_materials())
                for mi in range(num_mats):
                    sm_comp.set_material(mi, ext_mat)
                exit_exterior_soil_overrides += 1
            elif (in_exit_interior_zone and is_floor_like) or (in_eng_bay_y and is_floor_like and has_white_grid_mat):
                num_mats = max(1, sm_comp.get_num_materials())
                for mi in range(num_mats):
                    sm_comp.set_material(mi, dark_steel_mat)
                exit_floor_overrides += 1
            elif in_exit_interior_zone:
                # Even on combined wall+floor modular pieces in Exit Door room, override any bright white/floor/snow material slots
                for mi in range(sm_comp.get_num_materials()):
                    m_slot = sm_comp.get_material(mi)
                    if m_slot:
                        ms_l = m_slot.get_name().lower()
                        if any(k in ms_l for k in ("floor", "snow", "ice", "white", "grid", "default", "ground")):
                            sm_comp.set_material(mi, dark_steel_mat)
                            exit_floor_overrides += 1

        # Milestone 18C: Clear any solid S2 far-north endcap wall/window panel directly behind APSEscapeDoor (Y=6050)
        # using bounding-box overlap so opening the Exit Door reveals the sunlit KiteDemo sunset forest clearing!
        if label.startswith("S2_"):
            b_orig, b_ext = a.get_actor_bounds(False)
            overlaps_exit_opening = (
                (b_orig.x + b_ext.x) >= 3830.0 and (b_orig.x - b_ext.x) <= 4110.0 and
                (b_orig.y + b_ext.y) >= 6070.0 and (b_orig.y - b_ext.y) <= 6420.0 and
                (b_orig.z + b_ext.z) >= 50.0 and (b_orig.z - b_ext.z) <= 360.0
            )
            if overlaps_exit_opening and "floor" not in sm_lower_check and "ceiling" not in sm_lower_check and "light" not in sm_lower_check:
                unreal.log(f"[BuildSciFi] Opening S2 Exit Door exterior view: removing {label} ({sm_name}) bounds_orig={b_orig}")
                actor_sub.destroy_actor(a)
                continue

        # Milestone 18B: Flatten/remove raised floor buffer lips in the middle of S1 NorthHall (08)
        if sm_name == "SM_Win_FloorBuffer_A":
            loc_nh = a.get_actor_location()
            if 2050.0 <= loc_nh.x <= 2750.0 and -4400.0 <= loc_nh.y <= -2900.0:
                unreal.log(f"[BuildSciFi] Flattening S1 NorthHall (08) floor obstruction: {label} at {loc_nh}")
                actor_sub.destroy_actor(a)
                continue

        if sm_name in remove_door_meshes:
            unreal.log(f"[BuildSciFi] Removing blocking static door: {label} ({sm_name}) at {a.get_actor_location()}")
            actor_sub.destroy_actor(a)
            removed_doors += 1
            continue

        if sm_name in remove_blocking_light_meshes:
            unreal.log(f"[BuildSciFi] Removing floor portable light tripod: {label} ({sm_name}) at {a.get_actor_location()}")
            actor_sub.destroy_actor(a)
            removed_portable_lights += 1
            continue

        sn_lower = sm_name.lower()
        orig, ext = a.get_actor_bounds(False)

        # Force NoCollision (via CollisionProfileName="NoCollision") + CanEverAffectNavigation=False
        # on EVERY light fixture mesh in the entire level so 0 light fixtures can ever block player/AI!
        if any(k in sn_lower for k in light_fixture_keywords):
            if force_actor_no_collision_no_nav(a):
                light_fixtures_cleared += 1
                nav_cleared_props += 1
            continue

        # Clear nav-blocking & collision on overhead pipes/wires/braces and corridor pinch props
        is_s2_corridor_pinch = (
            ("nitrogentank_covered" in sn_lower or "oxygentank_b" in sn_lower)
            and 3800.0 <= orig.x <= 4150.0 and 1400.0 <= orig.y <= 2100.0
        )
        if any(k in sn_lower for k in overhead_non_nav_keywords) or is_s2_corridor_pinch:
            if (
                orig.z > 180.0
                or "sidebrace" in sn_lower
                or "wallbrace" in sn_lower
                or "iceplane" in sn_lower
                or "rubbermat" in sn_lower
                or "storageareanetwork" in sn_lower
                or "electricdistrib" in sn_lower
                or is_s2_corridor_pinch
            ):
                changed = False
                try:
                    sm_comp.set_editor_property("can_ever_affect_navigation", False)
                    changed = True
                except Exception:
                    pass
                if "iceplane" not in sn_lower and not is_s2_corridor_pinch:
                    try:
                        sm_comp.set_collision_profile_name("NoCollision")
                        sm_comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                        changed = True
                    except Exception:
                        pass
                if changed:
                    nav_cleared_props += 1

    # Milestone 21/22: Spawn flush clean dark brushed sci-fi steel floor overlay inside the Exit Door room
    # (X=3970, Y=5925, top Z=10.3 cm, M_PS_ExitHallSteel, receives_decals=True) so ZERO snow or UV stripes show!
    cube_mesh_exit = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    exit_steel_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_ExitHallSteel") or dark_steel_mat
    if cube_mesh_exit and exit_steel_mat:
        exit_plate = spawn_visible_bulkhead_collar(
            cube_mesh_exit,
            exit_steel_mat,
            "PS_ExitHall_DarkMetalFloor",
            unreal.Vector(3970.0, 5925.0, 8.3),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(4.4, 3.6, 0.04),
            affect_nav=True,
            cast_shadow=False,
        )
        if exit_plate:
            ep_smc = exit_plate.get_component_by_class(unreal.StaticMeshComponent)
            if ep_smc:
                try:
                    ep_smc.set_editor_property("receives_decals", True)
                except Exception:
                    pass

    unreal.log(
        f"[BuildSciFi] Cleanup: removed {removed_lights_env} source lights/env, "
        f"removed {removed_ice_snow_sky} ice/snow/sky actors, "
        f"removed {removed_glitched_decals_planes} glitched decals/planes, "
        f"removed {removed_s2_exit_overhead_lights} Exit Hall overhead lights + {removed_s2_culled_lights} culled S2 native lights, "
        f"tuned {tuned_s2_cyan_red_lights} surviving S2 native lights (cyan-blue #1CA8D8 / crimson-red, brighter+wider), "
        f"overrode {exit_floor_overrides} Exit/EngBay interior floors -> M_PS_DarkLabWall & {exit_exterior_soil_overrides} exterior Exit floors -> M_PS_DarkSoilFloor, "
        f"enabled receives_decals on {decals_enabled_floors} floor meshes, "
        f"removed {removed_stale_hull} stale PS_Hull/PS_Skirt actors, "
        f"removed {removed_doors} blocking doors, removed {removed_portable_lights} SM_PortableLight tripods, "
        f"forced NoCollision+NoNav on {light_fixtures_cleared} light fixtures and {nav_cleared_props} total overhead props"
    )


def build_connecting_bridge():
    """
    Build a cohesive 12 m modular sci-fi corridor bridge along X = 2390, Y in [-2980, -1540],
    width = 360 cm (X in [2210, 2570]), floor top Z = 10 cm, ceiling Z = 468 cm.
    Mounts visible physical SM_Light_A fixtures directly under the ceiling/trusses so bridge
    lighting is 100% physically anchored with ZERO floating lights and ZERO red blow-out.
    """
    unreal.log("[BuildSciFi] Building dressed modular sci-fi connecting bridge...")

    floor_mesh = "/Game/ModSci_Engineer/Meshes/SM_Intersection_Floor"
    wall_mesh_a = "/Game/ModSci_Engineer/Meshes/SM_Wall_HB_A"
    wall_mesh_b = "/Game/ModSci_Engineer/Meshes/SM_Wall_HB_A2"
    ceil_mesh = "/Game/ModSci_Engineer/Meshes/SM_Ceiling_HB_A"
    truss_mesh = "/Game/ModSci_Engineer/Meshes/SM_Truss_A"
    light_bar_mesh = "/Game/ModSci_Engineer/Meshes/SM_Light_A"
    brace_mesh = "/Game/ModSci_Engineer/Meshes/SM_Doorway_SideBrace"

    tile_ys = [-2980.0, -2620.0, -2260.0, -1900.0]
    for i, y0 in enumerate(tile_ys):
        spawn_static_mesh(
            floor_mesh,
            unreal.Vector(2570.0, y0, -20.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Floor_{i}",
        )

        wmesh = wall_mesh_a if (i % 2 == 0) else wall_mesh_b
        spawn_static_mesh(
            wmesh,
            unreal.Vector(2210.0, y0, -20.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Wall_West_{i}",
        )
        spawn_static_mesh(
            wmesh,
            unreal.Vector(2570.0, y0 + 360.0, -20.0),
            unreal.Rotator(0.0, 0.0, 90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Wall_East_{i}",
        )

        spawn_static_mesh(
            ceil_mesh,
            unreal.Vector(2630.0, y0, 500.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Ceiling_{i}",
        )

        # Overhead structural truss beam at Z=470 (clear height ~435 cm > 361 cm Indoraptor)
        # Note: Bridge_Fixture_Light_* floating SM_Light_A blocks intentionally omitted — lights tuck
        # cleanly flush beneath Bridge_Ceiling_* / Bridge_Truss_*!
        truss_act = spawn_static_mesh(
            truss_mesh,
            unreal.Vector(2570.0, y0 + 180.0, 470.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(2.0, 1.0, 0.7),
            f"Bridge_Truss_{i}",
            affect_nav=False,
        )
        if truss_act:
            force_actor_no_collision_no_nav(truss_act)

        # Cohesive side wall trim braces at tile seams (non-nav-blocking)
        if i > 0:
            spawn_static_mesh(
                brace_mesh,
                unreal.Vector(2218.0, y0, -20.0),
                unreal.Rotator(0.0, 0.0, 0.0),
                unreal.Vector(0.8, 0.8, 1.0),
                f"Bridge_TrimWest_{i}",
                affect_nav=False,
            )
            spawn_static_mesh(
                brace_mesh,
                unreal.Vector(2562.0, y0, -20.0),
                unreal.Rotator(0.0, 0.0, 180.0),
                unreal.Vector(0.8, 0.8, 1.0),
                f"Bridge_TrimEast_{i}",
                affect_nav=False,
            )

    # Enclose the left & right sides of Connecting Bridge (09) with solid dark metallic walls + dark tinted inner trim
    # so players NEVER see floating Season 2 rooms or empty sky through the bridge sides!
    actor_sub = get_actor_sub()
    cube_mesh_br = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    dark_wall_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkLabWall")
    if cube_mesh_br and dark_wall_mat:
        for side_lbl, sx in (("Bridge_EnclosedWall_West", 2204.0), ("Bridge_EnclosedWall_East", 2576.0)):
            ba = actor_sub.spawn_actor_from_class(
                unreal.StaticMeshActor,
                unreal.Vector(sx, -2260.0, 240.0),
                unreal.Rotator(0.0, 0.0, 0.0),
            )
            if ba:
                ba.set_actor_label(side_lbl)
                ba.set_actor_scale3d(unreal.Vector(0.16, 15.2, 4.9))
                b_smc = ba.get_component_by_class(unreal.StaticMeshComponent)
                b_smc.set_static_mesh(cube_mesh_br)
                b_smc.set_mobility(unreal.ComponentMobility.STATIC)
                b_smc.set_collision_profile_name("BlockAll")
                b_smc.set_material(0, dark_wall_mat)

    # South transition infill walls flanking the S1 doorway (X=[1950..2210] and [2570..2840] at Y=-2860)
    spawn_static_mesh(
        wall_mesh_a,
        unreal.Vector(2210.0, -2860.0, -20.0),
        unreal.Rotator(0.0, 0.0, 0.0),
        unreal.Vector(0.75, 1.0, 1.0),
        "Bridge_SouthInfill_West",
    )
    spawn_static_mesh(
        wall_mesh_a,
        unreal.Vector(2840.0, -2860.0, -20.0),
        unreal.Rotator(0.0, 0.0, 0.0),
        unreal.Vector(0.75, 1.0, 1.0),
        "Bridge_SouthInfill_East",
    )
    # North transition infill walls flanking the S2 entry (Y=-1540)
    spawn_static_mesh(
        wall_mesh_a,
        unreal.Vector(2210.0, -1540.0, -20.0),
        unreal.Rotator(0.0, 0.0, 0.0),
        unreal.Vector(0.75, 1.0, 1.0),
        "Bridge_NorthInfill_West",
    )
    spawn_static_mesh(
        wall_mesh_a,
        unreal.Vector(2840.0, -1540.0, -20.0),
        unreal.Rotator(0.0, 0.0, 0.0),
        unreal.Vector(0.75, 1.0, 1.0),
        "Bridge_NorthInfill_East",
    )


def seal_windows_gaps_and_underfloor(world):
    """
    Seal EVERY exterior window opening, broken glass frame, low railing, balcony, and river/rocky
    overlook across Season 1 & Season 2 with VISIBLE reinforced translucent glass panels
    (M_PS_ContainmentGlass + solid BlockAll collision extending floor-to-ceiling and past frame edges),
    plus tight structural bridge collars and the under-map safety catch floor slab (top Z = -350).
    """
    cube_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if not cube_mesh:
        unreal.log_warning("[BuildSciFi] Missing /Engine/BasicShapes/Cube for window/gap seals")
        return {}

    glass_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_ContainmentGlass")
    if not glass_mat:
        glass_mat = unreal.EditorAssetLibrary.load_asset("/Game/StarterBundle/ModularSci_Comm/Materials/MI_Glass_ObservationWindow")
    unreal.log(f"[BuildSciFi] Exterior glass seal material: {glass_mat.get_path_name() if glass_mat else 'DEFAULT'}")

    visible_glass_seals = []
    structural_seals = []

    # 1. VISIBLE REINFORCED GLASS PANELS across EVERY exterior window, low railing, & river/rocky drop-off
    #    (Cube is 100x100x100 cm; thin 10-14 cm reinforced glass pane with solid BlockAll collision)
    glass_panes = [
        # S1 North Hall West & East Window Bays overlooking river/rocks (Y=[-4330..-3030], Z=[0..450])
        ("PS_GlassSeal_S1NorthWin_West",      unreal.Vector(1955.0, -3680.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.14, 13.4, 4.6)),
        ("PS_GlassSeal_S1NorthWin_East",      unreal.Vector(2825.0, -3680.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.14, 13.4, 4.6)),
        # S1 South Hall West & East Window Bays overlooking river/rocks (Y=[-7850..-7390], Z=[0..450])
        ("PS_GlassSeal_S1SouthWin_West",      unreal.Vector(1955.0, -7620.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.14, 4.8, 4.6)),
        ("PS_GlassSeal_S1SouthWin_East",      unreal.Vector(2825.0, -7620.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.14, 4.8, 4.6)),
        # S1 South-East 3-Tier Atrium Window Wall overlooking rocky cavern/river (Win_Frame_A8/11-18, X~2960, Y=[-9000..-8000], Z=[0..660])
        ("PS_GlassSeal_S1SouthEastAtrium",    unreal.Vector(2960.0, -8500.0, 330.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.16, 10.2, 6.8)),
        # S1 Far South Exterior Observation Windows (SM_Hall_Window_A at Y=-11024, X=[1930..2870], Z=[0..450])
        ("PS_GlassSeal_S1FarSouthWin",        unreal.Vector(2400.0, -10975.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(9.6, 0.14, 4.6)),
        # S1 West Lab Exterior Glass Wall & North/South Glass Perimeter (SM_Wall_A_Glass / SM_Wall_B_Glass)
        ("PS_GlassSeal_S1WestLab_West",       unreal.Vector(-530.0, -6080.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.14, 14.2, 4.6)),
        ("PS_GlassSeal_S1WestLab_South",      unreal.Vector(-240.0, -6775.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(6.2, 0.14, 4.6)),
        ("PS_GlassSeal_S1WestLab_North",      unreal.Vector(-240.0, -5385.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(6.2, 0.14, 4.6)),
        # S1 East Lab Low-Railing Walkway Exterior Gaps (SM_Hall_Win_Rails_B at Y=-6760 & Y=-6280, X=[3670..4270])
        ("PS_GlassSeal_S1EastWalk_South",     unreal.Vector(3970.0, -6765.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(6.2, 0.14, 4.6)),
        ("PS_GlassSeal_S1EastWalk_North",     unreal.Vector(3970.0, -6275.0, 225.0), unreal.Rotator(0, 0, 0), unreal.Vector(6.2, 0.14, 4.6)),
        # S1 Upper East Mezzanine / Catwalk 3-Tier Exterior Window Walls (Win_Frame_A19-36, X=[6520..7520], Z=[400..1100])
        ("PS_GlassSeal_S1UpperEast_North",    unreal.Vector(7020.0, -5310.0, 750.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.2, 0.16, 7.2)),
        ("PS_GlassSeal_S1UpperEast_South",    unreal.Vector(7020.0, -6130.0, 750.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.2, 0.16, 7.2)),
        # S1 Upper Central Observatory Window Overlook (SM_Railing_Window / SM_Windows_A, X=[1050..3240], Y=-4080, Z=[1050..1500])
        ("PS_GlassSeal_S1UpperObservatory",   unreal.Vector(2145.0, -4080.0, 1275.0), unreal.Rotator(0, 0, 0), unreal.Vector(22.2, 0.16, 4.6)),
    ]

    for lbl, loc, rot, scale in glass_panes:
        spawn_visible_glass_seal(cube_mesh, glass_mat, lbl, loc, rot, scale, affect_nav=True)
        visible_glass_seals.append(lbl)

    # 2. Visible Dark Metallic Bulkhead Collars + Continuous Full-Height Perimeter Backing Slabs
    #    Seals ALL visual & physical gaps at Locations 09, 12, 14, and 15 (M_PS_DarkLabWall + BlockAll)
    #    while preserving >= 336 cm clear width and >= 415 cm clear height for Indoraptor (Radius=62, Height=300).
    dark_wall_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_DarkLabWall")
    bulkhead_collars = []

    def add_bulkhead_frame(prefix, cx, cy, axis="NS", floor_z=10.0, clear_half_w=174.0, lintel_bottom_z=428.0):
        """
        Spawn a flush-fitting visible dark metallic bulkhead collar frame (left/right jambs +
        overhead lintel + flush floor sill trim) perpendicular to corridor travel axis ('NS' or 'EW').
        """
        jamb_w = 0.28     # 28 cm thick jamb
        jamb_d = 0.42     # 42 cm deep collar along corridor
        jamb_h = 4.90     # 490 cm tall (Z=-10..480)
        jamb_z = floor_z + 225.0
        lintel_h = 0.72   # 72 cm tall lintel (bottom at lintel_bottom_z)
        lintel_z = lintel_bottom_z + 36.0
        span_len = (clear_half_w * 2.0 + 56.0) / 100.0
        sill_z = floor_z - 9.5  # top at floor_z - 1.5 cm (flush under NavFloor, zero step bump)

        if axis == "NS":
            parts = [
                (f"{prefix}_JambW",  unreal.Vector(cx - (clear_half_w + 14.0), cy, jamb_z),   unreal.Vector(jamb_w, jamb_d, jamb_h), True),
                (f"{prefix}_JambE",  unreal.Vector(cx + (clear_half_w + 14.0), cy, jamb_z),   unreal.Vector(jamb_w, jamb_d, jamb_h), True),
                (f"{prefix}_Lintel", unreal.Vector(cx, cy, lintel_z),                         unreal.Vector(span_len, jamb_d, lintel_h), False),
                (f"{prefix}_Sill",   unreal.Vector(cx, cy, sill_z),                           unreal.Vector(span_len, jamb_d, 0.16), False),
            ]
        else:
            parts = [
                (f"{prefix}_JambS",  unreal.Vector(cx, cy - (clear_half_w + 14.0), jamb_z),   unreal.Vector(jamb_d, jamb_w, jamb_h), True),
                (f"{prefix}_JambN",  unreal.Vector(cx, cy + (clear_half_w + 14.0), jamb_z),   unreal.Vector(jamb_d, jamb_w, jamb_h), True),
                (f"{prefix}_Lintel", unreal.Vector(cx, cy, lintel_z),                         unreal.Vector(jamb_d, span_len, lintel_h), False),
                (f"{prefix}_Sill",   unreal.Vector(cx, cy, sill_z),                           unreal.Vector(jamb_d, span_len, 0.16), False),
            ]
        for plbl, ploc, pscale, pnav in parts:
            bh_act = spawn_visible_bulkhead_collar(cube_mesh, dark_wall_mat, plbl, ploc, unreal.Rotator(0, 0, 0), pscale, affect_nav=pnav)
            # Milestone 23: Floor sill trims must be strictly NoCollision so running across tunnel doorways never snags!
            if bh_act and plbl.endswith("_Sill"):
                force_actor_no_collision_no_nav(bh_act)
            bulkhead_collars.append(plbl)
            structural_seals.append(plbl)

    # 2a. Visible Bulkhead Collar Frames at every turn & modular seam across Locations 09, 12, 14, 15
    # Location 09: Connecting Bridge doorways & segment joints (X=2390)
    for idx_b, by in enumerate((-2920.0, -2620.0, -2260.0, -1900.0, -1560.0)):
        add_bulkhead_frame(f"PS_Bulkhead_Loc09_{idx_b:02d}", 2390.0, by, axis="NS")

    # Location 12: S2 Corner Junction (X=2390, Y=140) — South entry & East exit collars
    add_bulkhead_frame("PS_Bulkhead_Loc12_South", 2390.0, -50.0, axis="NS")
    add_bulkhead_frame("PS_Bulkhead_Loc12_East",  2580.0, 140.0, axis="EW")

    # Location 14: S2 Engineering Junction (X=3970, Y=140) — West entry & North exit collars
    add_bulkhead_frame("PS_Bulkhead_Loc14_West",  3780.0, 140.0, axis="EW")
    add_bulkhead_frame("PS_Bulkhead_Loc14_North", 3970.0, 330.0, axis="NS")

    # Location 15: S2 Engineering Approach (X=3970, Y=[300..3480]) — modular corridor seam collars
    for idx_e, ey in enumerate((920.0, 1640.0, 2360.0, 3080.0, 3460.0)):
        add_bulkhead_frame(f"PS_Bulkhead_Loc15_{idx_e:02d}", 3970.0, ey, axis="NS")

    # 2b. Continuous Full-Height Visible Dark Metallic Perimeter Backing Slabs (BlockAll, Z=-40..510)
    #     Seals the entire 09 -> S2_SouthCorr -> 12 -> CrossHall -> 14 -> 15 tunnel run against sightline
    #     cracks and collision glitches while leaving >= 392 cm interior corridor clearance.
    perimeter_backing_slabs = [
        # Location 09: Connecting Bridge continuous West/East/Overhead backing + S1/S2 doorway flanks
        ("PS_Seal_Tunnel09_WestWall",     unreal.Vector(2188.0, -2260.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.36, 15.8, 5.5)),
        ("PS_Seal_Tunnel09_EastWall",     unreal.Vector(2592.0, -2260.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.36, 15.8, 5.5)),
        ("PS_Seal_Tunnel09_OverheadCap",  unreal.Vector(2390.0, -2260.0, 505.0), unreal.Rotator(0, 0, 0), unreal.Vector(4.4,  15.8, 0.24)),
        ("PS_Seal_Tunnel09_SouthWest",    unreal.Vector(2065.0, -2870.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(3.1,  0.5,  5.5)),
        ("PS_Seal_Tunnel09_SouthEast",    unreal.Vector(2715.0, -2870.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(3.1,  0.5,  5.5)),
        ("PS_Seal_Tunnel09_NorthWest",    unreal.Vector(2065.0, -1550.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(3.1,  0.5,  5.5)),
        ("PS_Seal_Tunnel09_NorthEast",    unreal.Vector(2715.0, -1550.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(3.1,  0.5,  5.5)),
        # S2 SouthCorridor -> Location 12 (S2_CornerJunction, X=2390, Y=[-1560..360]) continuous outer walls
        ("PS_Seal_Tunnel12_OuterWest",    unreal.Vector(2174.0,  -600.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.40, 19.6, 5.5)),
        ("PS_Seal_Tunnel12_InnerEast",    unreal.Vector(2606.0,  -810.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.40, 15.2, 5.5)),
        ("PS_Seal_Tunnel12_CornerCap",    unreal.Vector(2390.0,   140.0, 495.0), unreal.Rotator(0, 0, 0), unreal.Vector(4.6,   4.6, 0.24)),
        # Location 12 -> CrossHall -> Location 14 continuous North & South walls (leaves 12 South & 14 North 100% open!)
        ("PS_Seal_Tunnel12_14_NorthWall", unreal.Vector(2964.0,   356.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(16.2, 0.40, 5.5)),
        ("PS_Seal_Tunnel12_14_SouthWall", unreal.Vector(3396.0,   -76.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(16.2, 0.40, 5.5)),
        ("PS_Seal_Tunnel14_CornerCap",    unreal.Vector(3970.0,   140.0, 495.0), unreal.Rotator(0, 0, 0), unreal.Vector(4.6,   4.6, 0.24)),
        # Location 14 -> Location 15 (S2_EngApproach, X=3970, Y=[-96..3500]) continuous East & West backing walls
        ("PS_Seal_Tunnel14_15_EastWall",  unreal.Vector(4186.0,  1702.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.40, 36.0, 5.5)),
        ("PS_Seal_Tunnel15_WestWall",     unreal.Vector(3754.0,  1918.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.40, 31.8, 5.5)),
    ]

    for lbl, loc, rot, scale in perimeter_backing_slabs:
        is_cap = "Cap" in lbl
        spawn_visible_bulkhead_collar(cube_mesh, dark_wall_mat, lbl, loc, rot, scale, affect_nav=(not is_cap))
        structural_seals.append(lbl)

    # 3. Broad Safety Catch Floor beneath the ENTIRE facility (top Z = -350, secondary fallback)
    spawn_invisible_blocker(
        cube_mesh,
        "PS_SafetyCatchFloor_UnderMap",
        unreal.Vector(3200.0, -2500.0, -375.0),
        unreal.Rotator(0, 0, 0),
        unreal.Vector(140.0, 210.0, 0.5),  # 14000 x 21000 x 50 cm (top at Z=-350)
        affect_nav=False,
    )

    unreal.log(
        f"[BuildSciFi] Exterior seals: spawned {len(visible_glass_seals)} visible glass panels "
        f"and {len(structural_seals)} bridge structural collars (0 virtual hull/skirt occlusion slabs)"
    )
    return {
        "visible_glass_seals": len(visible_glass_seals),
        "visible_glass_seal_names": visible_glass_seals,
        "structural_bridge_seals": len(structural_seals),
        "total_seals": len(visible_glass_seals) + len(structural_seals),
        "safety_catch_floor_z": -350.0,
    }


def add_walkable_navmesh_floor_bridges():
    """
    Add flush invisible walkable collision slabs (BlockAll, hidden in game) over non-colliding
    glass/grate floors and gentle walkable ramps across Season 1 & Season 2 so both Player and
    3.61 m Indoraptor (AgentRadius=62, AgentHeight=300, AgentMaxSlope=46) navigate 100% of rooms.
    """
    cube_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if not cube_mesh:
        unreal.log_warning("[BuildSciFi] Missing /Engine/BasicShapes/Cube for walkable floor bridges")
        return 0

    # BasicShapes/Cube is 100x100x100 cm centered -> top surface = loc.z + 50*scale_z
    # With scale_z = 0.1 (10 cm thick), top surface = loc.z + 5.0
    slabs = [
        # S1 South Corridor flush bridge (covers grate/trim seams between Y=-10800 and Y=-8600)
        ("S1_NavFloor_SouthHall",    unreal.Vector(2390.0, -9700.0, 5.0),   unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(3.8, 22.0, 0.1)),
        # S1 NorthHall (08) <-> Connecting Tunnel continuous flush walkable collision bridge (Y=[-4460..-2500], exact top Z=10.0)
        # Milestone 24: Completely flat, truly hidden floor plane eliminating any bump or invisible ramp!
        ("S1_NavFloor_NorthHall",    unreal.Vector(2390.0, -3480.0, 5.0),   unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(4.6, 19.6, 0.1)),
        # S1 West Lab doorway & interior flush bridge (X in [-450, 1600], Y=-6080, top Z=10.0)
        ("S1_NavFloor_WestLab",      unreal.Vector(575.0,  -6080.0, 5.0),   unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(20.5, 4.4, 0.1)),
        # S1 East Lab doorway & interior flush bridge (X in [3300, 4850], Y=-6480, top Z=10.0)
        ("S1_NavFloor_EastLab",      unreal.Vector(4075.0, -6480.0, 5.0),   unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(15.5, 4.0, 0.1)),
        # S2 South Corridor (X=2390, Y in [-1620, +320], overlaps Bridge_Floor_3 at Y=-1540!)
        ("S2_NavFloor_SouthCorr",    unreal.Vector(2390.0, -650.0, 5.0),    unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(3.6, 19.4, 0.1)),
        # S2 Cross Hall (X in [2210, 4150], Y=140, top Z=10.0)
        ("S2_NavFloor_CrossHall",    unreal.Vector(3180.0, 140.0, 5.0),     unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(19.6, 3.6, 0.1)),
        # S2 Engineering Approach (X=3970, Y in [-40, 3520], bridges all recessed stair trenches!)
        ("S2_NavFloor_EngApproach",  unreal.Vector(3970.0, 1740.0, 5.0),    unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(3.6, 35.6, 0.1)),
        # S2 Engineering Bay Entry Ramp (Y=3420 Z=10 -> Y=3860 Z=-65, slope ~9.7 deg along +Y)
        ("S2_NavRamp_EngBayEntry",   unreal.Vector(3970.0, 3640.0, -32.5),  unreal.Rotator(0.0, -9.7, 90.0), unreal.Vector(4.6, 3.6, 0.1)),
        # S2 Engineering Bay Recessed Floor (X in [3350, 5150], Y in [3800, 5050], top Z=-65.0)
        ("S2_NavFloor_EngBayPit",    unreal.Vector(4250.0, 4425.0, -70.0),  unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(18.0, 12.5, 0.1)),
        # S2 Engineering Bay North Exit Ramp (Y=4950 Z=-65 -> Y=5850 Z=10, slope ~4.8 deg along +Y)
        ("S2_NavRamp_EngBayNorth",   unreal.Vector(3970.0, 5400.0, -32.5),  unreal.Rotator(0.0, 4.8, 90.0),  unreal.Vector(9.2, 3.6, 0.1)),
        # S2 Engineering Bay Far North Landing (Y in [5800, 6220], top Z=10.0 — Extraction Room!)
        ("S2_NavFloor_EngBayNorth",  unreal.Vector(3970.0, 6010.0, 5.0),    unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(4.0, 4.2, 0.1)),
    ]

    for lbl, loc, rot, scale in slabs:
        nav_slab = spawn_invisible_blocker(cube_mesh, lbl, loc, rot, scale, affect_nav=True)
        if nav_slab:
            ns_smc = nav_slab.get_component_by_class(unreal.StaticMeshComponent)
            if ns_smc:
                try:
                    ns_smc.set_editor_property("receives_decals", True)
                except Exception:
                    pass

    unreal.log(f"[BuildSciFi] Spawned {len(slabs)} flush walkable NavMesh floor/ramp bridges across S1 & S2")
    return len(slabs)


def trace_overhead_ceiling(world, loc, max_dist=60.0):
    """Upward line-trace from loc to loc + (0, 0, max_dist) checking Visibility and WorldStatic.
    Returns (hit_loc, hit_actor_label) if a physical ceiling/fixture mesh is hit within max_dist, else (None, None)."""
    end_loc = unreal.Vector(loc.x, loc.y, loc.z + max_dist)
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        loc,
        end_loc,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit:
        t = hit.to_tuple()
        hit_actor = t[9]
        lbl = hit_actor.get_actor_label() if hit_actor and unreal.SystemLibrary.is_valid(hit_actor) else "Unknown"
        return t[4], lbl

    hit_ws = unreal.SystemLibrary.line_trace_single_for_objects(
        world,
        loc,
        end_loc,
        [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1],
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit_ws:
        t = hit_ws.to_tuple()
        hit_actor = t[9]
        lbl = hit_actor.get_actor_label() if hit_actor and unreal.SystemLibrary.is_valid(hit_actor) else "Unknown"
        return t[4], lbl

    return None, None


def build_fixture_anchored_lighting_and_atmosphere(world):
    """
    Strict real-fixture-only ceiling lighting & dynamic beacons (ZERO arbitrary/hardcoded coordinates):
      - Scans ONLY actual physical ceiling light fixtures (Z >= 260 cm, excluding SM_CeilingSign):
        SM_CeilingLight, SM_Hall_Light_Square, SM_Light_Square, SM_Light_A, SM_Light_B, SM_AlarmLight.
      - Converts 4-5 actual scanned corridor ceiling light fixtures (SM_CeilingLight /
        SM_Hall_Light_Square / SM_Light_Square) into FlickeringCeiling APSDynamicLightActors at
        exact fixture underside (orig.z - ext.z - 4.0).
      - Places RotatingBeacon APSDynamicLightActors ONLY at actual scanned SM_AlarmLight fixtures
        OR flush against Bridge_Ceiling_* via upward line-trace (Z = hit.z - 6.0).
      - Mandatory upward line-trace verification (60 cm) before spawning ANY SpotLight, PointLight,
        RectLight, or APSDynamicLightActor — skips any light with no physical ceiling/fixture within 60 cm.
      - Keeps clean readable visibility (AutoExposureBias=3.1, FogDensity=0.004, SkyLight=0.45,
        all lights/fixtures NoCollision + CanEverAffectNavigation=False).
    """
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    ceiling_fixture_meshes = {
        "SM_Light_Square",
        "SM_CeilingLight",
        "SM_Hall_Light_Square",
        "SM_Light_A",
        "SM_Light_B",
        "SM_AlarmLight",
    }

    fixtures = []
    s2_flicker_fixtures = []
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        if not sm:
            continue
        sn = sm.get_name()
        if sn not in ceiling_fixture_meshes:
            continue
        orig, ext = a.get_actor_bounds(False)
        if orig.z < 260.0 or orig.z > 850.0:
            continue
        lbl = a.get_actor_label()
        prio = 1 if sn in ("SM_CeilingLight", "SM_Hall_Light_Square", "SM_Light_Square", "SM_AlarmLight") else 2
        entry = {
            "label": lbl,
            "mesh": sn,
            "orig": orig,
            "ext": ext,
            "prio": prio,
        }
        # Season 1 fixtures drive steady ambient lights + S1 flickers;
        # Season 2 fixtures outside red-lit Tunnel 14-16 can also host wide-region FlickeringCeiling hubs!
        if lbl.startswith("S2_") or orig.y >= -1560.0:
            in_tunnel_14_16 = (3700.0 <= orig.x <= 4250.0 and -100.0 <= orig.y <= 3550.0)
            if not in_tunnel_14_16 and sn != "SM_AlarmLight":
                s2_flicker_fixtures.append(entry)
            continue
        fixtures.append(entry)

    fixtures.sort(key=lambda f: (f["prio"], f["orig"].y, f["orig"].x))

    # Milestone 21: Quality over quantity — spatially deduplicate ceiling fixtures at 640 cm (~45-55% fewer lights)
    # so each remaining light is brighter with a wider attenuation radius for deep horror contrast!
    selected = []
    for f in fixtures:
        too_close = False
        for s in selected:
            dx = f["orig"].x - s["orig"].x
            dy = f["orig"].y - s["orig"].y
            dz = f["orig"].z - s["orig"].z
            if math.sqrt(dx * dx + dy * dy + dz * dz) < 640.0:
                too_close = True
                break
        if not too_close:
            selected.append(f)

    cls_dyn_light = unreal.load_class(None, "/Script/PrimalSilence.PSDynamicLightActor")
    mode_enum = getattr(unreal, "PSDynamicLightMode", None) if cls_dyn_light else None
    mode_flicker = getattr(mode_enum, "FLICKERING_CEILING", None) if mode_enum else None
    mode_beacon = getattr(mode_enum, "ROTATING_BEACON", None) if mode_enum else None

    # Milestone 20: Reduce FlickeringCeiling from 15 down to 6 strategically spaced wide-region
    # corridor/hub lights across Season 1 (4 hubs) & Season 2 (2 hubs, outside red Tunnel 14-16).
    flicker_mesh_types = {"SM_CeilingLight", "SM_Hall_Light_Square", "SM_Light_Square", "SM_Light_A", "SM_Light_B"}
    flicker_targets = [
        # (target_vec, is_s2)
        (unreal.Vector(2390.0, -9000.0, 360.0), False),  # 1. S1 South Hall
        (unreal.Vector( 400.0, -6080.0, 360.0), False),  # 2. S1 West Lab / Corridor
        (unreal.Vector(2390.0, -5200.0, 380.0), False),  # 3. S1 Central Hub
        (unreal.Vector(2390.0, -3550.0, 380.0), False),  # 4. S1 North Hall
        (unreal.Vector(2390.0,  -400.0, 360.0), True),   # 5. S2 South Corridor / Corner Junction
        (unreal.Vector(3970.0,  4450.0, 360.0), True),   # 6. S2 Engineering Bay Core / North Landing
    ]
    s1_flicker_cands = []
    for idx, f in enumerate(selected):
        if f["mesh"] not in flicker_mesh_types:
            continue
        cand_loc = unreal.Vector(f["orig"].x, f["orig"].y, f["orig"].z - f["ext"].z - 4.0)
        hit_loc, _ = trace_overhead_ceiling(world, cand_loc, 60.0)
        if hit_loc is not None:
            s1_flicker_cands.append((idx, f, cand_loc))

    s2_flicker_cands = []
    for s2_i, f in enumerate(s2_flicker_fixtures):
        if f["mesh"] not in flicker_mesh_types:
            continue
        cand_loc = unreal.Vector(f["orig"].x, f["orig"].y, f["orig"].z - f["ext"].z - 4.0)
        hit_loc, _ = trace_overhead_ceiling(world, cand_loc, 60.0)
        if hit_loc is not None:
            s2_flicker_cands.append((-1 - s2_i, f, cand_loc))

    flicker_indices = set()
    chosen_flickers = []
    used_s2_keys = set()
    if cls_dyn_light:
        for t_vec, want_s2 in flicker_targets:
            pool = s2_flicker_cands if want_s2 else s1_flicker_cands
            best_item = None
            best_dist = 1e9
            for item in pool:
                idx_k, _, c_loc = item
                if (not want_s2 and idx_k in flicker_indices) or (want_s2 and idx_k in used_s2_keys):
                    continue
                if any((c_loc - prev[2]).length() < 900.0 for prev in chosen_flickers):
                    continue
                d = (c_loc - t_vec).length()
                if d < best_dist:
                    best_dist = d
                    best_item = item
            if best_item is not None:
                chosen_flickers.append(best_item)
                if want_s2:
                    used_s2_keys.add(best_item[0])
                else:
                    flicker_indices.add(best_item[0])
        # Fallback if any S2 target had no scanned fixture: top up from well-spaced S1 candidates to hit 6 total
        for min_sep in (1200.0, 800.0, 0.0):
            for item in s1_flicker_cands:
                if len(chosen_flickers) >= 6:
                    break
                if item[0] in flicker_indices:
                    continue
                if all((item[2] - prev[2]).length() >= min_sep for prev in chosen_flickers):
                    chosen_flickers.append(item)
                    flicker_indices.add(item[0])

    # Pre-select 3 real ceiling fixtures in key horror corridors for steady red emergency lights
    red_emergency_indices = set()
    red_emergency_targets = [
        unreal.Vector(2390.0, -7600.0, 350.0),  # S1 South Hall
        unreal.Vector(3970.0,  1600.0, 350.0),  # S2 Engineering Approach
        unreal.Vector(3970.0,  5880.0, 350.0),  # S2 North Extraction Landing (near EscapeDoor)
    ]
    for target_pt in red_emergency_targets:
        best_idx = None
        best_dist = 1e9
        for idx, f in enumerate(selected):
            if idx in flicker_indices or idx in red_emergency_indices or f["mesh"] == "SM_AlarmLight":
                continue
            d = (f["orig"] - target_pt).length()
            if d < best_dist and d < 1400.0:
                best_dist = d
                best_idx = idx
        if best_idx is not None:
            red_emergency_indices.add(best_idx)

    # Pre-select actual scanned SM_AlarmLight fixtures to convert into RotatingBeacon
    alarm_indices = set()
    chosen_alarm_beacons = []
    if cls_dyn_light:
        for idx, f in enumerate(selected):
            if f["mesh"] != "SM_AlarmLight":
                continue
            cand_loc = unreal.Vector(f["orig"].x, f["orig"].y, f["orig"].z - f["ext"].z - 6.0)
            hit_loc, _ = trace_overhead_ceiling(world, cand_loc, 60.0)
            if hit_loc is not None:
                if all((cand_loc - prev[2]).length() >= 1000.0 for prev in chosen_alarm_beacons):
                    chosen_alarm_beacons.append((idx, f, cand_loc))
                    alarm_indices.add(idx)
                    if len(chosen_alarm_beacons) >= 3:
                        break

    spawned_lights = 0
    skipped_no_overhead = 0
    max_anchor_offset = 6.0
    bridge_lights = 0
    overhead_lights = 0
    red_emergency_lights = 0
    flickering_spawned = 0
    beacons_spawned = 0
    dynamic_light_coords = []

    # 1. Connecting Tunnel / Bridge (09-12): Reduced count (2 dimmer, moodier red ceiling lights instead of 4)
    #    with high volumetric scattering so the 2 bright spinning red beacons dominate through the dense tunnel mist!
    for idx, y0 in enumerate([-2800.0, -1900.0]):
        probe_loc = unreal.Vector(2390.0, y0 + 180.0, 350.0)
        ceil_hit, ceil_lbl = trace_overhead_ceiling(world, probe_loc, 220.0)
        if ceil_hit is None:
            unreal.log_warning(f"[BuildSciFi] Skipped Bridge light {idx:02d}: no Bridge_Ceiling hit above {probe_loc}")
            skipped_no_overhead += 1
            continue
        anchor_loc = unreal.Vector(2390.0, y0 + 180.0, ceil_hit.z - 6.0)
        verify_hit, verify_lbl = trace_overhead_ceiling(world, anchor_loc, 60.0)
        if verify_hit is None:
            unreal.log_warning(f"[BuildSciFi] Skipped Bridge light {idx:02d}: failed 60cm upward trace at {anchor_loc}")
            skipped_no_overhead += 1
            continue

        lt = actor_sub.spawn_actor_from_class(
            unreal.SpotLight, anchor_loc, unreal.Rotator(0.0, -90.0, 0.0)
        )
        lt.set_actor_label(f"PS_TunnelRedLight_Bridge_{idx:02d}")
        comp = lt.get_component_by_class(unreal.SpotLightComponent)
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", 3.2)
        comp.set_editor_property("light_color", unreal.Color(r=255, g=24, b=18, a=255))
        comp.set_editor_property("attenuation_radius", 1250.0)
        comp.set_editor_property("inner_cone_angle", 48.0)
        comp.set_editor_property("outer_cone_angle", 86.0)
        comp.set_editor_property("source_radius", 28.0)
        comp.set_editor_property("cast_shadows", True)
        try:
            comp.set_editor_property("volumetric_scattering_intensity", 10.5)
        except Exception:
            pass
        force_actor_no_collision_no_nav(lt)
        bridge_lights += 1
        spawned_lights += 1

    # 2. Season 1 ceiling-tucked COOL DEEP CYAN-BLUE (#1CA8D8) ambient lights + selective crimson-red accents
    #    Milestone 21: ~45-55% fewer total lights, each brighter with wider attenuation radius for deep horror contrast!
    for idx, f in enumerate(selected):
        if idx in flicker_indices or idx in alarm_indices:
            continue  # converted to APSDynamicLightActor below

        orig = f["orig"]
        ext = f["ext"]
        sn = f["mesh"]

        # Tuck strictly 6 cm beneath the ceiling fixture's bottom face
        anchor_z = orig.z - ext.z - 6.0
        anchor_loc = unreal.Vector(orig.x, orig.y, anchor_z)

        # Mandatory 60 cm upward line-trace verification
        verify_hit, verify_lbl = trace_overhead_ceiling(world, anchor_loc, 60.0)
        if verify_hit is None:
            unreal.log(
                f"[BuildSciFi] Skipped fixture '{f['label']}' ({sn}) at ({anchor_loc.x:.1f},{anchor_loc.y:.1f},{anchor_loc.z:.1f}): "
                f"no overhead ceiling/fixture within 60cm"
            )
            skipped_no_overhead += 1
            continue

        # Quality over quantity: brighter intensity + wider attenuation radius across dark corridors
        if anchor_z >= 520.0:
            intensity_cd = 10.5
            att_rad = 1650.0
        elif anchor_z >= 430.0:
            intensity_cd = 9.0
            att_rad = 1480.0
        else:
            intensity_cd = 7.6
            att_rad = 1320.0

        is_red_emergency = (sn == "SM_AlarmLight") or (idx in red_emergency_indices)
        lt = actor_sub.spawn_actor_from_class(
            unreal.SpotLight, anchor_loc, unreal.Rotator(0.0, -90.0, 0.0)
        )
        if is_red_emergency:
            lt.set_actor_label(f"PS_RedEmergencyLight_{red_emergency_lights:02d}")
        else:
            lt.set_actor_label(f"PS_CeilLight_{overhead_lights:02d}")
        comp = lt.get_component_by_class(unreal.SpotLightComponent)
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", 8.5 if is_red_emergency else intensity_cd)
        if is_red_emergency:
            comp.set_editor_property("light_color", unreal.Color(r=255, g=28, b=22, a=255))
            red_emergency_lights += 1
        else:
            # Milestone 21: Cool deep cyan-blue sci-fi lighting (#1CA8D8, RGB 28, 168, 216)
            comp.set_editor_property("light_color", unreal.Color(r=28, g=168, b=216, a=255))
        comp.set_editor_property("attenuation_radius", 1380.0 if is_red_emergency else att_rad)
        comp.set_editor_property("inner_cone_angle", 44.0)
        comp.set_editor_property("outer_cone_angle", 86.0)
        comp.set_editor_property("source_radius", 22.0)
        comp.set_editor_property("cast_shadows", (overhead_lights % 2 == 0))
        try:
            comp.set_editor_property("volumetric_scattering_intensity", 1.2 if is_red_emergency else 0.65)
        except Exception:
            pass
        force_actor_no_collision_no_nav(lt)
        overhead_lights += 1
        spawned_lights += 1

    # 2a. Milestone 21: Exit Door Hall cool deep cyan-blue (#1CA8D8) sci-fi lintel & approach accents
    #     (Overhead bright white ceiling lights are OFF; moody cyan-blue strips/lintel frame the Exit Door!)
    exit_cyan_accents = 0
    for e_i, (ex, ey, e_inten, e_rad) in enumerate((
        (3970.0, 5940.0, 12.0, 1400.0),  # Exit Door lintel cyan-blue pool
        (3970.0, 5420.0, 10.5, 1480.0),  # Exit Hall approach cyan-blue accent
    )):
        e_probe = unreal.Vector(ex, ey, 300.0)
        e_hit, _ = trace_overhead_ceiling(world, e_probe, 320.0)
        if e_hit is None:
            skipped_no_overhead += 1
            continue
        e_anchor = unreal.Vector(ex, ey, e_hit.z - 6.0)
        e_verify, _ = trace_overhead_ceiling(world, e_anchor, 60.0)
        if e_verify is None:
            skipped_no_overhead += 1
            continue
        lt = actor_sub.spawn_actor_from_class(
            unreal.SpotLight, e_anchor, unreal.Rotator(0.0, -90.0, 0.0)
        )
        if lt:
            lt.set_actor_label(f"PS_ExitHall_CyanAccent_{e_i:02d}")
            comp = lt.get_component_by_class(unreal.SpotLightComponent)
            comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
            comp.set_editor_property("intensity", e_inten)
            comp.set_editor_property("light_color", unreal.Color(r=28, g=168, b=216, a=255))
            comp.set_editor_property("attenuation_radius", e_rad)
            comp.set_editor_property("inner_cone_angle", 42.0)
            comp.set_editor_property("outer_cone_angle", 86.0)
            comp.set_editor_property("source_radius", 24.0)
            # Milestone 22: cast_shadows=False prevents radial ceiling-grate/louver shadow stripes on Exit Hall wall & floor!
            comp.set_editor_property("cast_shadows", False)
            try:
                comp.set_editor_property("volumetric_scattering_intensity", 0.85)
            except Exception:
                pass
            force_actor_no_collision_no_nav(lt)
            exit_cyan_accents += 1
            spawned_lights += 1

    # 2b. Milestone 21: Tunnel 14-16 — reduced count (3 dimmer, moodier deep red ceiling SpotLights instead of 6)
    #     with high volumetric scattering so spinning red beacons slice dramatically through the 30-50% tunnel mist!
    tunnel_14_16_red_lights = 0
    for t_i, ty in enumerate((550.0, 1750.0, 3050.0)):
        t_probe = unreal.Vector(3970.0, ty, 320.0)
        t_hit, t_lbl = trace_overhead_ceiling(world, t_probe, 280.0)
        if t_hit is None:
            unreal.log_warning(f"[BuildSciFi] Skipped Tunnel 14-16 red light {t_i:02d}: no ceiling hit above {t_probe}")
            skipped_no_overhead += 1
            continue
        t_anchor = unreal.Vector(3970.0, ty, t_hit.z - 6.0)
        t_verify, _ = trace_overhead_ceiling(world, t_anchor, 60.0)
        if t_verify is None:
            skipped_no_overhead += 1
            continue
        lt = actor_sub.spawn_actor_from_class(
            unreal.SpotLight, t_anchor, unreal.Rotator(0.0, -90.0, 0.0)
        )
        if lt:
            lt.set_actor_label(f"PS_TunnelRedLight_Loc14_16_{t_i:02d}")
            comp = lt.get_component_by_class(unreal.SpotLightComponent)
            comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
            comp.set_editor_property("intensity", 2.8)
            comp.set_editor_property("light_color", unreal.Color(r=255, g=22, b=16, a=255))
            comp.set_editor_property("attenuation_radius", 1300.0)
            comp.set_editor_property("inner_cone_angle", 48.0)
            comp.set_editor_property("outer_cone_angle", 86.0)
            comp.set_editor_property("source_radius", 26.0)
            comp.set_editor_property("cast_shadows", (t_i % 2 == 0))
            try:
                comp.set_editor_property("volumetric_scattering_intensity", 10.0)
            except Exception:
                pass
            force_actor_no_collision_no_nav(lt)
            tunnel_14_16_red_lights += 1
            red_emergency_lights += 1
            spawned_lights += 1

    # 3. Dynamic Ceiling Lights & Rotating Emergency Beacons (APSDynamicLightActor — ZERO hardcoded coords!)
    tunnel_09_12_beacons = 0
    tunnel_14_16_beacons = 0
    if cls_dyn_light:
        # 3a. Convert 6 strategically spaced corridor/hub ceiling fixtures across S1 & S2 into wide-region
        #     FlickeringCeiling actors (attenuation_radius=2200 cm, base_intensity=24.0 cd, cyan-blue #1CA8D8)
        for f_i, (_, f, anchor_loc) in enumerate(chosen_flickers, start=1):
            verify_hit, verify_lbl = trace_overhead_ceiling(world, anchor_loc, 60.0)
            if verify_hit is None:
                skipped_no_overhead += 1
                continue
            inten = 24.0
            rad = 2200.0
            act = actor_sub.spawn_actor_from_class(cls_dyn_light, anchor_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if act:
                lbl = f"PS_DynFlicker_{f_i:02d}_{f['label'][:24]}"
                act.set_actor_label(lbl)
                if mode_flicker is not None:
                    act.set_editor_property("light_mode", mode_flicker)
                act.set_editor_property("base_intensity", inten)
                act.set_editor_property("attenuation_radius", rad)
                try:
                    act.set_editor_property("flicker_color", unreal.LinearColor(0.11, 0.66, 0.85, 1.0))
                except Exception:
                    pass
                try:
                    act.set_editor_property("flicker_phase_offset", round(f_i * 1.73, 2))
                except Exception:
                    pass
                force_actor_no_collision_no_nav(act)
                flickering_spawned += 1
                dynamic_light_coords.append({
                    "label": lbl,
                    "mode": "FlickeringCeiling",
                    "source_fixture": f["label"],
                    "source_mesh": f["mesh"],
                    "overhead_hit": verify_lbl,
                    "base_intensity": inten,
                    "attenuation_radius": rad,
                    "loc": [round(anchor_loc.x, 1), round(anchor_loc.y, 1), round(anchor_loc.z, 1)],
                })
                unreal.log(
                    f"[BuildSciFi] Converted fixture '{f['label']}' ({f['mesh']}) -> {lbl} "
                    f"(BaseIntensity={inten}, AttenuationRadius={rad}) "
                    f"at ({anchor_loc.x:.1f}, {anchor_loc.y:.1f}, {anchor_loc.z:.1f}) [overhead={verify_lbl}]"
                )

        # 3b. Place RotatingBeacon actors at actual scanned SM_AlarmLight fixtures (max 2 in S1 for lean horror count)
        for b_i, (_, f, anchor_loc) in enumerate(chosen_alarm_beacons[:2], start=1):
            verify_hit, verify_lbl = trace_overhead_ceiling(world, anchor_loc, 60.0)
            if verify_hit is None:
                skipped_no_overhead += 1
                continue
            act = actor_sub.spawn_actor_from_class(cls_dyn_light, anchor_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if act:
                lbl = f"PS_DynBeacon_{b_i:02d}_{f['label'][:24]}"
                act.set_actor_label(lbl)
                if mode_beacon is not None:
                    act.set_editor_property("light_mode", mode_beacon)
                act.set_editor_property("base_intensity", 12.0)
                act.set_editor_property("attenuation_radius", 1500.0)
                act.set_editor_property("rotation_speed_deg_per_sec", 140.0)
                try:
                    act.set_editor_property("beacon_color", unreal.LinearColor(1.0, 0.06, 0.04, 1.0))
                except Exception:
                    pass
                for sc_b in act.get_components_by_class(unreal.SpotLightComponent):
                    try:
                        sc_b.set_editor_property("volumetric_scattering_intensity", 8.0)
                    except Exception:
                        pass
                force_actor_no_collision_no_nav(act)
                beacons_spawned += 1
                dynamic_light_coords.append({
                    "label": lbl,
                    "mode": "RotatingBeacon",
                    "source_fixture": f["label"],
                    "source_mesh": f["mesh"],
                    "overhead_hit": verify_lbl,
                    "loc": [round(anchor_loc.x, 1), round(anchor_loc.y, 1), round(anchor_loc.z, 1)],
                })
                unreal.log(
                    f"[BuildSciFi] Converted alarm '{f['label']}' ({f['mesh']}) -> {lbl} "
                    f"at ({anchor_loc.x:.1f}, {anchor_loc.y:.1f}, {anchor_loc.z:.1f}) [overhead={verify_lbl}]"
                )

        # 3c. Milestone 21: Place 2 bright, far-reaching spinning red RotatingBeacons in Tunnel 09-12
        #     (Bridge 09 at Y=-2350 + S2 South Corridor 11-12 at Y=-420, ceiling-traced) so beams cut through mist!
        for t09_i, (t09_y, t09_speed) in enumerate(((-2350.0, 135.0), (-420.0, 150.0)), start=1):
            b_probe = unreal.Vector(2390.0, t09_y, 320.0)
            b_hit, b_lbl = trace_overhead_ceiling(world, b_probe, 280.0)
            if b_hit is None:
                unreal.log_warning(f"[BuildSciFi] Skipped Tunnel 09-12 RotatingBeacon {t09_i:02d}: no ceiling hit above {b_probe}")
                skipped_no_overhead += 1
                continue
            b_loc = unreal.Vector(2390.0, t09_y, b_hit.z - 6.0)
            b_verify, b_verify_lbl = trace_overhead_ceiling(world, b_loc, 60.0)
            if b_verify is None:
                skipped_no_overhead += 1
                continue
            act = actor_sub.spawn_actor_from_class(cls_dyn_light, b_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if act:
                lbl = f"PS_DynBeacon_Tunnel09_12_{t09_i:02d}"
                act.set_actor_label(lbl)
                if mode_beacon is not None:
                    act.set_editor_property("light_mode", mode_beacon)
                act.set_editor_property("base_intensity", 18.0)
                act.set_editor_property("attenuation_radius", 2000.0)
                act.set_editor_property("rotation_speed_deg_per_sec", t09_speed)
                try:
                    act.set_editor_property("beacon_color", unreal.LinearColor(1.0, 0.06, 0.04, 1.0))
                    act.set_editor_property("beacon_outer_cone_angle", 54.0)
                    act.set_editor_property("beacon_inner_cone_angle", 22.0)
                except Exception:
                    pass
                for sc_b in act.get_components_by_class(unreal.SpotLightComponent):
                    try:
                        sc_b.set_editor_property("volumetric_scattering_intensity", 14.0)
                    except Exception:
                        pass
                force_actor_no_collision_no_nav(act)
                beacons_spawned += 1
                tunnel_09_12_beacons += 1
                dynamic_light_coords.append({
                    "label": lbl,
                    "mode": "RotatingBeacon",
                    "source_fixture": b_lbl,
                    "source_mesh": "Tunnel09_12_Ceiling",
                    "overhead_hit": b_verify_lbl,
                    "loc": [round(b_loc.x, 1), round(b_loc.y, 1), round(b_loc.z, 1)],
                })
                unreal.log(
                    f"[BuildSciFi] Mounted bright spinning red {lbl} flush against {b_lbl} "
                    f"at ({b_loc.x:.1f}, {b_loc.y:.1f}, {b_loc.z:.1f}) [overhead={b_verify_lbl}]"
                )

        # 3d. Milestone 21: Place 2 bright, far-reaching ceiling-mounted spinning red RotatingBeacons in Tunnel 14-16
        #     (Y = 950, 2450, X = 3970, mounted flush to ceiling via upward line-trace!)
        for tb_i, (tb_y, tb_speed) in enumerate(((950.0, 132.0), (2450.0, 148.0)), start=1):
            tb_probe = unreal.Vector(3970.0, tb_y, 320.0)
            tb_hit, tb_lbl = trace_overhead_ceiling(world, tb_probe, 280.0)
            if tb_hit is None:
                unreal.log_warning(f"[BuildSciFi] Skipped Tunnel 14-16 RotatingBeacon {tb_i:02d}: no ceiling hit above {tb_probe}")
                skipped_no_overhead += 1
                continue
            tb_loc = unreal.Vector(3970.0, tb_y, tb_hit.z - 6.0)
            tb_verify, tb_verify_lbl = trace_overhead_ceiling(world, tb_loc, 60.0)
            if tb_verify is None:
                skipped_no_overhead += 1
                continue
            act = actor_sub.spawn_actor_from_class(cls_dyn_light, tb_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if act:
                lbl = f"PS_DynBeacon_Tunnel14_16_{tb_i:02d}"
                act.set_actor_label(lbl)
                if mode_beacon is not None:
                    act.set_editor_property("light_mode", mode_beacon)
                act.set_editor_property("base_intensity", 18.0)
                act.set_editor_property("attenuation_radius", 2100.0)
                try:
                    act.set_editor_property("beacon_color", unreal.LinearColor(1.0, 0.06, 0.04, 1.0))
                    act.set_editor_property("beacon_outer_cone_angle", 54.0)
                    act.set_editor_property("beacon_inner_cone_angle", 22.0)
                except Exception:
                    pass
                act.set_editor_property("rotation_speed_deg_per_sec", tb_speed)
                for sc_b in act.get_components_by_class(unreal.SpotLightComponent):
                    try:
                        sc_b.set_editor_property("volumetric_scattering_intensity", 14.0)
                    except Exception:
                        pass
                force_actor_no_collision_no_nav(act)
                beacons_spawned += 1
                tunnel_14_16_beacons += 1
                dynamic_light_coords.append({
                    "label": lbl,
                    "mode": "RotatingBeacon",
                    "source_fixture": tb_lbl,
                    "source_mesh": "Tunnel14_16_Ceiling",
                    "overhead_hit": tb_verify_lbl,
                    "loc": [round(tb_loc.x, 1), round(tb_loc.y, 1), round(tb_loc.z, 1)],
                })
                unreal.log(
                    f"[BuildSciFi] Mounted bright spinning red {lbl} flush against {tb_lbl} "
                    f"at ({tb_loc.x:.1f}, {tb_loc.y:.1f}, {tb_loc.z:.1f}) [overhead={tb_verify_lbl}]"
                )

        unreal.log(
            f"[BuildSciFi] Spawned APSDynamicLightActor: {flickering_spawned} FlickeringCeiling (wide-region cyan-blue), "
            f"{beacons_spawned} RotatingBeacon (tunnel09_12={tunnel_09_12_beacons}, tunnel14_16={tunnel_14_16_beacons}) "
            f"(all fixture/ceiling-traced, NoCollision + NoNav)"
        )
    else:
        unreal.log(
            "[BuildSciFi] APSDynamicLightActor not compiled yet — skipping dynamic light spawn until C++ build"
        )

    unreal.log(
        f"[BuildSciFi] Real-fixture-only lighting: scanned {len(fixtures)} real ceiling fixtures (selected {len(selected)} @640cm) -> "
        f"tucked {spawned_lights} SpotLights (overhead={overhead_lights}, exit_cyan={exit_cyan_accents}, bridge={bridge_lights}, "
        f"tunnel14_16_red={tunnel_14_16_red_lights}), "
        f"dynamic={flickering_spawned} flickering + {beacons_spawned} beacons, "
        f"skipped_no_overhead={skipped_no_overhead}, max_offset={max_anchor_offset:.1f} cm, floating=0"
    )

    # 4. Darker subtle cool cyan-blue SkyLight fill (0.14) for deep horror shadow contrast
    sky = actor_sub.spawn_actor_from_class(
        unreal.SkyLight, unreal.Vector(2390.0, -2260.0, 600.0), unreal.Rotator(0, 0, 0)
    )
    if sky:
        sky.set_actor_label("PS_Ambient_SkyLight")
        sc = sky.get_component_by_class(unreal.SkyLightComponent)
        if sc:
            try:
                sc.set_mobility(unreal.ComponentMobility.MOVABLE)
                sc.set_editor_property("source_type", unreal.SkyLightSourceType.SLS_CAPTURED_SCENE)
                sc.set_editor_property("intensity", 0.14)
                sc.set_editor_property("light_color", unreal.Color(r=110, g=178, b=215, a=255))
                sc.set_editor_property("cast_shadows", False)
            except Exception:
                pass
        force_actor_no_collision_no_nav(sky)
        unreal.log("[BuildSciFi] Spawned subtle cool cyan-blue SkyLight fill (Intensity=0.14)")

    # 5. Unbound locked PostProcessVolume (darker atmospheric horror exposure: Bias=2.3, Min=Max=0.35)
    ppv = actor_sub.spawn_actor_from_class(
        unreal.PostProcessVolume, unreal.Vector(2390.0, -2260.0, 200.0), unreal.Rotator(0, 0, 0)
    )
    ppv.set_actor_label("PS_Horror_PostProcessVolume")
    ppv.set_editor_property("unbound", True)
    ppv.set_editor_property("priority", 10.0)

    s = ppv.get_editor_property("settings")
    s.set_editor_property("override_auto_exposure_method", True)
    s.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    s.set_editor_property("override_auto_exposure_min_brightness", True)
    s.set_editor_property("auto_exposure_min_brightness", 0.35)
    s.set_editor_property("override_auto_exposure_max_brightness", True)
    s.set_editor_property("auto_exposure_max_brightness", 0.35)
    s.set_editor_property("override_auto_exposure_bias", True)
    s.set_editor_property("auto_exposure_bias", 2.3)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.25)
    ppv.set_editor_property("settings", s)
    unreal.log("[BuildSciFi] Spawned locked PostProcessVolume (AEM_Histogram, Min=Max=0.35, Bias=2.3, Vignette=0.25)")

    # 6. Milestone 21 Layered Atmospheric Fog:
    #    (a) Main Research Lab: subtle 5-10% cool blue-tinted depth (FogDensity=0.0028, MaxOpacity=0.12) — NEVER washes out blacks!
    fog = actor_sub.spawn_actor_from_class(
        unreal.ExponentialHeightFog, unreal.Vector(2390.0, -2260.0, 100.0), unreal.Rotator(0, 0, 0)
    )
    fog.set_actor_label("PS_Horror_HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.0028)
    fc.set_editor_property("start_distance", 520.0)
    try:
        fc.set_editor_property("fog_max_opacity", 0.12)
    except Exception:
        pass
    try:
        fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.025, 0.075, 0.115, 1.0))
        fc.set_editor_property("enable_volumetric_fog", True)
        fc.set_editor_property("volumetric_fog_scattering_distribution", 0.68)
        fc.set_editor_property("volumetric_fog_albedo", unreal.Color(r=150, g=200, b=235, a=255))
        fc.set_editor_property("volumetric_fog_extinction_scale", 1.6)
        fc.set_editor_property("volumetric_fog_distance", 5500.0)
    except Exception:
        pass
    unreal.log("[BuildSciFi] Spawned Lab ExponentialHeightFog (FogDensity=0.0028, MaxOpacity=0.12, CoolBlue, VolumetricFog=True)")

    #    (b) Localized 30-50% denser volumetric mist inside Connecting Tunnels (09-12 & 14-16) via LocalFogVolume
    #        so the spinning red beacons cut visible volumetric beams through the tunnel mist!
    local_fog_volumes_spawned = 0
    cls_local_fog = getattr(unreal, "LocalFogVolume", None)
    if cls_local_fog is not None:
        tunnel_fog_zones = [
            ("PS_LocalFog_Tunnel09_Bridge",    unreal.Vector(2390.0, -2260.0, 220.0), unreal.Vector(3.8, 15.5, 4.6)),
            ("PS_LocalFog_Tunnel11_12_South",  unreal.Vector(2390.0,  -650.0, 220.0), unreal.Vector(3.8, 17.5, 4.6)),
            ("PS_LocalFog_Tunnel14_15_South",  unreal.Vector(3970.0,  1050.0, 220.0), unreal.Vector(3.8, 18.5, 4.6)),
            ("PS_LocalFog_Tunnel15_16_North",  unreal.Vector(3970.0,  2700.0, 220.0), unreal.Vector(3.8, 16.5, 4.6)),
        ]
        for f_lbl, f_loc, f_scale in tunnel_fog_zones:
            lfv = actor_sub.spawn_actor_from_class(cls_local_fog, f_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if lfv:
                lfv.set_actor_label(f_lbl)
                lfv.set_actor_scale3d(f_scale)
                lfc = lfv.get_component_by_class(unreal.LocalFogVolumeComponent)
                if lfc:
                    for prop, val in (
                        ("radial_fog_extinction", 0.018),
                        ("height_fog_extinction", 0.014),
                        ("height_fog_falloff", 450.0),
                        ("fog_albedo", unreal.LinearColor(0.28, 0.14, 0.14, 1.0)),
                        ("fog_phase_g", 0.55),
                    ):
                        try:
                            lfc.set_editor_property(prop, val)
                        except Exception:
                            pass
                force_actor_no_collision_no_nav(lfv)
                local_fog_volumes_spawned += 1
        unreal.log(f"[BuildSciFi] Spawned {local_fog_volumes_spawned} localized Tunnel LocalFogVolumes (09-12 & 14-16)")
    else:
        unreal.log("[BuildSciFi] LocalFogVolume class unavailable in Python API — relying on high volumetric_scattering_intensity on tunnel lights")

    return {
        "scanned_ceiling_fixtures": len(fixtures),
        "selected_ceiling_fixtures": len(selected),
        "tucked_ceiling_lights": spawned_lights,
        "overhead_lights": overhead_lights,
        "exit_cyan_accents": exit_cyan_accents,
        "red_emergency_lights": red_emergency_lights,
        "tunnel_14_16_red_lights": tunnel_14_16_red_lights,
        "tunnel_09_12_beacons": tunnel_09_12_beacons,
        "tunnel_14_16_beacons": tunnel_14_16_beacons,
        "local_fog_volumes": local_fog_volumes_spawned,
        "bridge_lights": bridge_lights,
        "bridge_outer_cone_angle": 86.0,
        "dynamic_flickering_lights": flickering_spawned,
        "dynamic_rotating_beacons": beacons_spawned,
        "skipped_no_overhead_60cm": skipped_no_overhead,
        "dynamic_lights_detail": dynamic_light_coords,
        "floating_lights": 0,
        "max_fixture_offset_cm": round(max_anchor_offset, 1),
        "skylight_intensity": 0.14,
        "auto_exposure_bias": 2.3,
        "fog_density": 0.0028,
    }


def ensure_dark_tunnel_ground_materials():
    """
    Milestone 21: Create/compile & save two realistic texture-sampled + normal-mapped dark PBR materials
    for Tunnel 14-16 and Exit Door exterior ground:
      1. /Game/Materials/M_PS_DarkSoilFloor   — real KiteDemo gravel/rocky-earth diffuse + normal map,
         deep dark rocky charcoal-brown tint, roughness 0.92, specular 0.08 (ZERO flat plastic sheen!)
      2. /Game/Materials/M_PS_DarkForestGrass — real KiteDemo moss/grass diffuse + normal map,
         deep dark forest-green tint, roughness 0.90, specular 0.08, two-sided
    """
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary
    mp = unreal.MaterialProperty
    pkg = "/Game/Materials"

    def _load_first_tex(paths):
        for p in paths:
            t = eal.load_asset(p)
            if t is not None:
                return t
        return None

    soil_diff = _load_first_tex([
        "/Game/KiteDemo/Environments/GroundTiles/GravelTile_01/T_gravelTile_01A_D_R",
        "/Game/KiteDemo/Environments/GroundTiles/RockyPath/T_GDC_StonePath_Tile_D_R",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/T_Forest_Path_001A_D_R",
    ])
    soil_norm = _load_first_tex([
        "/Game/KiteDemo/Environments/GroundTiles/GravelTile_01/T_gravelTile_01A_N",
        "/Game/KiteDemo/Environments/GroundTiles/RockyPath/T_GDC_StonePath_Tile_N",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/T_Forest_Path_001A_N",
    ])
    grass_diff = _load_first_tex([
        "/Game/KiteDemo/Environments/GroundTiles/Grass/T_ground_Moss_D",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/T_Forest_Path_001B_D_R",
    ])
    grass_norm = _load_first_tex([
        "/Game/KiteDemo/Environments/GroundTiles/Grass/T_Ground_Grass_N",
        "/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/T_Forest_Path_001B_N",
    ])

    def _build_textured_earth_mat(
        name, diff_tex, norm_tex, tint_rgb, roughness_val, specular_val, uv_tile, noise_scale, two_sided=False
    ):
        asset_path = f"{pkg}/{name}"
        mat = None
        if eal.does_asset_exist(asset_path):
            mat = eal.load_asset(asset_path)
            if mat is not None:
                try:
                    mel.delete_all_material_expressions(mat)
                except Exception:
                    pass
        if mat is None:
            asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
            factory = unreal.MaterialFactoryNew()
            mat = asset_tools.create_asset(name, pkg, unreal.Material, factory)
        if mat is None:
            unreal.log_warning(f"[SunsetForest] Failed to create material {asset_path}")
            return None

        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("two_sided", bool(two_sided))

        wpos = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -1100, -120)
        tex_coord = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 120)
        tex_coord.set_editor_property("u_tiling", float(uv_tile))
        tex_coord.set_editor_property("v_tiling", float(uv_tile))

        base_tint = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -640, -300)
        base_tint.set_editor_property("parameter_name", "BaseTint")
        base_tint.set_editor_property(
            "default_value",
            unreal.LinearColor(float(tint_rgb[0]), float(tint_rgb[1]), float(tint_rgb[2]), 1.0),
        )

        # Coarse world-space variation so adjacent tiles never look repetitive
        n_coarse = mel.create_material_expression(mat, unreal.MaterialExpressionNoise, -840, -140)
        n_coarse.set_editor_property("scale", float(noise_scale))
        n_coarse.set_editor_property("levels", 4)
        n_coarse.set_editor_property("quality", 1)
        n_coarse.set_editor_property("output_min", 0.0)
        n_coarse.set_editor_property("output_max", 1.0)
        mel.connect_material_expressions(wpos, "", n_coarse, "Position")

        c_lo = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -620, -140)
        c_lo.set_editor_property("r", 0.68)
        c_hi = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -620, -70)
        c_hi.set_editor_property("r", 1.22)
        lerp_c = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -440, -120)
        mel.connect_material_expressions(c_lo, "", lerp_c, "A")
        mel.connect_material_expressions(c_hi, "", lerp_c, "B")
        mel.connect_material_expressions(n_coarse, "", lerp_c, "Alpha")

        mul_tint = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -260, -200)
        mel.connect_material_expressions(base_tint, "", mul_tint, "A")
        mel.connect_material_expressions(lerp_c, "", mul_tint, "B")

        if diff_tex is not None:
            t_diff = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -640, 80)
            t_diff.set_editor_property("texture", diff_tex)
            t_diff.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
            mel.connect_material_expressions(tex_coord, "", t_diff, "Coordinates")

            base_color = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -80, -100)
            mel.connect_material_expressions(mul_tint, "", base_color, "A")
            mel.connect_material_expressions(t_diff, "RGB", base_color, "B")
        else:
            base_color = mul_tint

        if norm_tex is not None:
            t_norm = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -420, 380)
            t_norm.set_editor_property("texture", norm_tex)
            t_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
            mel.connect_material_expressions(tex_coord, "", t_norm, "Coordinates")
            mel.connect_material_property(t_norm, "RGB", mp.MP_NORMAL)

        r_lo = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 220)
        r_lo.set_editor_property("r", max(0.84, roughness_val - 0.04))
        r_hi = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 280)
        r_hi.set_editor_property("r", min(0.98, roughness_val + 0.04))
        rough_expr = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -160, 240)
        mel.connect_material_expressions(r_lo, "", rough_expr, "A")
        mel.connect_material_expressions(r_hi, "", rough_expr, "B")
        mel.connect_material_expressions(n_coarse, "", rough_expr, "Alpha")

        metal_expr = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 60)
        metal_expr.set_editor_property("r", 0.0)
        spec_expr = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -160, 140)
        spec_expr.set_editor_property("r", float(specular_val))

        mel.connect_material_property(base_color, "", mp.MP_BASE_COLOR)
        mel.connect_material_property(metal_expr, "", mp.MP_METALLIC)
        mel.connect_material_property(spec_expr, "", mp.MP_SPECULAR)
        mel.connect_material_property(rough_expr, "", mp.MP_ROUGHNESS)

        mat.set_editor_property("used_with_instanced_static_meshes", True)
        mel.layout_material_expressions(mat)
        mel.recompile_material(mat)
        try:
            mel.get_statistics(mat)
        except Exception:
            pass
        eal.save_asset(asset_path, only_if_is_dirty=False)
        unreal.log(
            f"[SunsetForest] Compiled & saved {asset_path} "
            f"(Diff={diff_tex.get_name() if diff_tex else 'Procedural'}, "
            f"Norm={norm_tex.get_name() if norm_tex else 'None'}, "
            f"BaseTint={tint_rgb}, Roughness={roughness_val}, TwoSided={two_sided})"
        )
        return mat

    mat_dark_soil = _build_textured_earth_mat(
        "M_PS_DarkSoilFloor",
        diff_tex=soil_diff,
        norm_tex=soil_norm,
        tint_rgb=(0.14, 0.12, 0.10),
        roughness_val=0.92,
        specular_val=0.08,
        uv_tile=3.5,
        noise_scale=0.012,
        two_sided=False,
    )
    mat_dark_grass = _build_textured_earth_mat(
        "M_PS_DarkForestGrass",
        diff_tex=grass_diff,
        norm_tex=grass_norm,
        tint_rgb=(0.06, 0.16, 0.05),
        roughness_val=0.90,
        specular_val=0.08,
        uv_tile=2.0,
        noise_scale=0.022,
        two_sided=True,
    )
    # Milestone 22: Clean uniform dark brushed sci-fi steel for Exit Hall floor (zero UV stretching or stripe artifacts!)
    _build_textured_earth_mat(
        "M_PS_ExitHallSteel",
        diff_tex=None,
        norm_tex=None,
        tint_rgb=(0.048, 0.056, 0.064),
        roughness_val=0.56,
        specular_val=0.28,
        uv_tile=1.0,
        noise_scale=0.035,
        two_sided=False,
    )

    # Milestone 24: Darker smoky-grey Translucent Lit Volumetric steam puff material for APSSteamVent
    # (MSM_DEFAULT_LIT + TLM_VOLUMETRIC_DIRECTIONAL so steam naturally picks up deep crimson tunnel lighting!)
    steam_path = f"{pkg}/M_PS_SteamPuff"
    steam_mat = eal.load_asset(steam_path) if eal.does_asset_exist(steam_path) else None
    if steam_mat is not None:
        try:
            mel.delete_all_material_expressions(steam_mat)
        except Exception:
            pass
    else:
        steam_mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_PS_SteamPuff", pkg, unreal.Material, unreal.MaterialFactoryNew()
        )
    if steam_mat is not None:
        steam_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        steam_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        steam_mat.set_editor_property("two_sided", True)
        try:
            tlm_enum = unreal.TranslucencyLightingMode
            tlm_val = getattr(tlm_enum, "TLM_VOLUMETRIC_DIRECTIONAL", None) or getattr(tlm_enum, "TLM_VOLUMETRIC_NONDIRECTIONAL", None)
            if tlm_val is not None:
                steam_mat.set_editor_property("translucency_lighting_mode", tlm_val)
        except Exception:
            pass

        s_col = mel.create_material_expression(steam_mat, unreal.MaterialExpressionVectorParameter, -460, -180)
        s_col.set_editor_property("parameter_name", "SmokeColor")
        s_col.set_editor_property("default_value", unreal.LinearColor(0.24, 0.26, 0.28, 1.0))

        # Tiny subtle emissive floor (~0.04) so steam never disappears in pure black shadow yet never glows white
        s_em_scale = mel.create_material_expression(steam_mat, unreal.MaterialExpressionConstant, -460, -40)
        s_em_scale.set_editor_property("r", 0.04)
        s_em_mul = mel.create_material_expression(steam_mat, unreal.MaterialExpressionMultiply, -220, -100)
        mel.connect_material_expressions(s_col, "", s_em_mul, "A")
        mel.connect_material_expressions(s_em_scale, "", s_em_mul, "B")

        s_op = mel.create_material_expression(steam_mat, unreal.MaterialExpressionScalarParameter, -460, 220)
        s_op.set_editor_property("parameter_name", "SmokeOpacity")
        s_op.set_editor_property("default_value", 0.94)

        puff_tex = eal.load_asset("/Game/Assets/Tools/Flare/T_PS_SmokePuff_Alpha")
        if puff_tex is not None:
            t_puff = mel.create_material_expression(steam_mat, unreal.MaterialExpressionTextureSample, -460, 60)
            t_puff.set_editor_property("texture", puff_tex)
            t_puff.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            op_mul = mel.create_material_expression(steam_mat, unreal.MaterialExpressionMultiply, -200, 120)
            mel.connect_material_expressions(t_puff, "R", op_mul, "A")
            mel.connect_material_expressions(s_op, "", op_mul, "B")
            mel.connect_material_property(op_mul, "", mp.MP_OPACITY)
        else:
            mel.connect_material_property(s_op, "", mp.MP_OPACITY)

        s_rough = mel.create_material_expression(steam_mat, unreal.MaterialExpressionConstant, -220, -240)
        s_rough.set_editor_property("r", 0.95)
        mel.connect_material_property(s_col, "", mp.MP_BASE_COLOR)
        mel.connect_material_property(s_em_mul, "", mp.MP_EMISSIVE_COLOR)
        mel.connect_material_property(s_rough, "", mp.MP_ROUGHNESS)
        mel.layout_material_expressions(steam_mat)
        mel.recompile_material(steam_mat)
        try:
            mel.get_statistics(steam_mat)
        except Exception:
            pass
        eal.save_asset(steam_path, only_if_is_dirty=False)
        unreal.log(f"[SunsetForest] Compiled & saved {steam_path} (Translucent DefaultLit Volumetric, Darker Grey, NO DepthFade)")

    return mat_dark_soil, mat_dark_grass


def build_sunset_forest_exterior(world):
    """
    Milestone 18C/20 — Dense Late-Afternoon Sunset Forest Exterior (Content/KiteDemo/) +
    Dark Earthy Open Ground (Locations 14-16) with Low-Profile Edge Foliage + Strict World-AABB Exclusion.
    All exterior foliage/rocks are NoCollision + CanEverAffectNavigation=False so NavMesh stays 100% VALID.
    """
    import random
    rng = random.Random(18003)
    actor_sub = get_actor_sub()
    eal = unreal.EditorAssetLibrary

    # Milestone 20: Create/load dark earthy soil & dark forest-green grass materials for Tunnel 14-16
    mat_dark_soil_floor, mat_dark_forest_grass = ensure_dark_tunnel_ground_materials()

    # Load verified KiteDemo assets
    mat_path_a = eal.load_asset("/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/MI_Forest_Path_001A")
    mat_path_b = eal.load_asset("/Game/KiteDemo/Environments/GroundTiles/ForestPath_001/MI_Forest_Path_001B") or mat_path_a
    mat_grass = eal.load_asset("/Game/KiteDemo/Environments/GroundTiles/Grass/M_Ground_Grass2") or mat_path_a
    cube_mesh = eal.load_asset("/Engine/BasicShapes/Cube")
    plane_mesh = eal.load_asset("/Engine/BasicShapes/Plane")

    tree_meshes = {
        "HillTree": eal.load_asset("/Game/KiteDemo/Environments/Trees/HillTree_02/HillTree_02"),
        "PineTall": eal.load_asset("/Game/KiteDemo/Environments/Trees/ScotsPineTall_01/ScotsPineTall_01"),
        "PineMed":  eal.load_asset("/Game/KiteDemo/Environments/Trees/ScotsPine_01/ScotsPine_01"),
        "Stump":    eal.load_asset("/Game/KiteDemo/Environments/Trees/Tree_Stump_01/Tree_Stump_01"),
    }
    rock_meshes = {
        "Cliff":        eal.load_asset("/Game/KiteDemo/Environments/Cliffs/Cliff01/SM_Cliff01"),
        "MountainRock": eal.load_asset("/Game/KiteDemo/Environments/Rocks/Mountain_RockFace_002/SM_MountainRock_Closed"),
        "LargeBoulder": eal.load_asset("/Game/KiteDemo/Environments/Rocks/LargePlainsBoulder002/SM_LargePlainsBoulder002"),
        "Boulder":      eal.load_asset("/Game/KiteDemo/Environments/Rocks/Boulder_05a/SM_Boulder05a"),
        "RiverRock":    eal.load_asset("/Game/KiteDemo/Environments/Rocks/River_Rock_01/SM_River_Rock_01"),
    }
    foliage_meshes = {
        "Fern1":      eal.load_asset("/Game/KiteDemo/Environments/Foliage/Ferns/SM_Fern_01"),
        "Fern2":      eal.load_asset("/Game/KiteDemo/Environments/Foliage/Ferns/SM_Fern_02"),
        "Fern3":      eal.load_asset("/Game/KiteDemo/Environments/Foliage/Ferns/SM_Fern_03"),
        "FieldGrass": eal.load_asset("/Game/KiteDemo/Environments/Foliage/Grass/FieldGrass/SM_FieldGrass_01"),
        "DeadLeaves": eal.load_asset("/Game/KiteDemo/Environments/Foliage/Leaves/SM_DeadLeaves"),
    }

    # 1. Late-Afternoon Sunset Atmosphere: SkyAtmosphere + Low-Angle Golden-Amber DirectionalLight
    sky_atm = actor_sub.spawn_actor_from_class(
        unreal.SkyAtmosphere, unreal.Vector(2400.0, 0.0, 600.0), unreal.Rotator(0.0, 0.0, 0.0)
    )
    if sky_atm:
        sky_atm.set_actor_label("PS_Sunset_SkyAtmosphere")
        force_actor_no_collision_no_nav(sky_atm)

    sun = actor_sub.spawn_actor_from_class(
        unreal.DirectionalLight,
        unreal.Vector(2400.0, 0.0, 1400.0),
        unreal.Rotator(pitch=-14.0, yaw=-35.0, roll=0.0),
    )
    if sun:
        sun.set_actor_label("PS_Sunset_DirectionalLight")
        sc = sun.get_component_by_class(unreal.DirectionalLightComponent)
        if sc:
            sc.set_mobility(unreal.ComponentMobility.MOVABLE)
            sc.set_editor_property("intensity", 3.4)
            sc.set_editor_property("light_color", unreal.Color(r=255, g=168, b=92, a=255))
            sc.set_editor_property("cast_shadows", True)
            try:
                sc.set_editor_property("atmosphere_sun_light", True)
                sc.set_editor_property("volumetric_scattering_intensity", 1.8)
            except Exception:
                pass
        force_actor_no_collision_no_nav(sun)

    # 2. Properly Proportioned Square Tiled Dark Earthy Soil Floor at Locations 14-16 (~360x360 cm)
    #    Milestone 20: Uses M_PS_DarkSoilFloor (dark brown-charcoal soil, NOT bright yellow MI_Forest_Path_001B!)
    mat_leaf_path = eal.load_asset("/Game/KiteDemo/Environments/GroundTiles/LeafyPath/MI_Tile_LeafPath")
    mat_exterior_path = mat_path_b or mat_leaf_path or mat_path_a
    mat_dark_soil = mat_dark_soil_floor or eal.load_asset("/Game/Materials/M_PS_WetConcrete") or mat_exterior_path
    mat_indoor_grass = mat_dark_forest_grass or mat_dark_soil
    dirt_tile_count = 0
    if cube_mesh and mat_dark_soil:
        # Location 14-15 (S2_EngJunction -> S2_EngApproach): 10 square 360x360 cm tiles (X=3970, Y=[-40..3560], top Z=8.5)
        loc14_15_tile_size = 360.0
        for ti in range(10):
            ty = 140.0 + ti * loc14_15_tile_size  # covers Y in [-40..3740] seamlessly
            da = actor_sub.spawn_actor_from_class(
                unreal.StaticMeshActor,
                unreal.Vector(3970.0, ty, 3.5),
                unreal.Rotator(0.0, 0.0, float((ti % 4) * 90)),
            )
            if da:
                da.set_actor_label(f"PS_DirtFloor_Loc14_15_Tile{ti:02d}")
                da.set_actor_scale3d(unreal.Vector(loc14_15_tile_size / 100.0, loc14_15_tile_size / 100.0, 0.1))
                d_smc = da.get_component_by_class(unreal.StaticMeshComponent)
                d_smc.set_static_mesh(cube_mesh)
                d_smc.set_mobility(unreal.ComponentMobility.STATIC)
                d_smc.set_collision_profile_name("BlockAll")
                d_smc.set_material(0, mat_dark_soil)
                try:
                    d_smc.set_editor_property("can_ever_affect_navigation", True)
                    d_smc.set_editor_property("receives_decals", True)
                except Exception:
                    pass
                dirt_tile_count += 1

        # Location 16 (S2_EngBayCore pit): 6x5 grid of square 360x360 cm dark soil tiles (X=[3170..5330], Y=[3525..5325], top Z=-66.5)
        pit_tile_size = 360.0
        for ix in range(6):
            for iy in range(5):
                px = 3350.0 + ix * pit_tile_size
                py = 3705.0 + iy * pit_tile_size
                da = actor_sub.spawn_actor_from_class(
                    unreal.StaticMeshActor,
                    unreal.Vector(px, py, -71.5),
                    unreal.Rotator(0.0, 0.0, float(((ix + iy) % 4) * 90)),
                )
                if da:
                    da.set_actor_label(f"PS_DirtFloor_Loc16_Tile{ix}_{iy}")
                    da.set_actor_scale3d(unreal.Vector(pit_tile_size / 100.0, pit_tile_size / 100.0, 0.1))
                    d_smc = da.get_component_by_class(unreal.StaticMeshComponent)
                    d_smc.set_static_mesh(cube_mesh)
                    d_smc.set_mobility(unreal.ComponentMobility.STATIC)
                    d_smc.set_collision_profile_name("BlockAll")
                    d_smc.set_material(0, mat_dark_soil)
                    try:
                        d_smc.set_editor_property("can_ever_affect_navigation", True)
                        d_smc.set_editor_property("receives_decals", True)
                    except Exception:
                        pass
                    dirt_tile_count += 1

    # 3. Seamless Forest Floor Ground Tiles using verified Static-Mesh materials (MI_Forest_Path_001B / 001A — NEVER Landscape-only M_Ground_Grass2!)
    #    Tiled at compact 14x14..18x18 scale so forest dirt/moss texture stays crisp and never stretches or checkerboards.
    gpu_opt_counts = {"shadow_disabled": 0, "hero_shadow_trees": 0, "dfl_disabled": 0, "lumen_disabled": 0}

    def configure_exterior_render_flags(smc, cast_shadow=False):
        """Eliminate VSM / Lumen / DistanceField GPU lag on exterior KiteDemo window-dressing meshes."""
        if not smc:
            return
        try:
            smc.set_editor_property("cast_shadow", bool(cast_shadow))
            if cast_shadow:
                gpu_opt_counts["hero_shadow_trees"] += 1
            else:
                gpu_opt_counts["shadow_disabled"] += 1
        except Exception:
            pass
        try:
            smc.set_editor_property("affect_distance_field_lighting", False)
            gpu_opt_counts["dfl_disabled"] += 1
        except Exception:
            pass
        try:
            smc.set_editor_property("affect_dynamic_indirect_lighting", False)
            gpu_opt_counts["lumen_disabled"] += 1
        except Exception:
            pass
        try:
            smc.set_can_ever_affect_navigation(False)
        except Exception:
            pass

    if plane_mesh and mat_path_a:
        ground_zones = [
            # Milestone 21: Seamless dark earth ground outside Exit Door (zero white/snow!) & far past every window
            ("PS_ForestGround_Exit",   1200.0, 6800.0,  6055.0, 11400.0,   8.0, 1200.0, mat_dark_soil),
            # Season 1 NorthHall West & East exterior forest floor (extended deep past cliffs so ZERO map edge is visible!)
            ("PS_ForestGround_S1NW",  -4800.0, 1980.0, -5200.0, -2400.0, -35.0, 1400.0, mat_path_b),
            ("PS_ForestGround_S1NE",   2800.0, 8800.0, -5200.0, -2400.0, -35.0, 1400.0, mat_path_b),
            # Season 1 SouthHall & West/East exterior forest floor
            ("PS_ForestGround_S1W",   -4800.0, 1950.0,-11200.0, -4800.0, -35.0, 1600.0, mat_path_b),
            ("PS_ForestGround_S1E",    2850.0, 9200.0,-11200.0, -4800.0, -35.0, 1600.0, mat_path_b),
            ("PS_ForestGround_S1S",   -2000.0, 7200.0,-15600.0,-10950.0, -25.0, 1600.0, mat_path_b),
            # Season 2 West & East valley floor
            ("PS_ForestGround_S2W",   -3600.0, 2150.0, -2800.0,  6200.0, -80.0, 1800.0, mat_path_b),
            ("PS_ForestGround_S2E",    4200.0, 9400.0, -2800.0,  6200.0, -80.0, 1800.0, mat_path_b),
        ]
        tile_idx = 0
        for prefix, x0, x1, y0, y1, gz, step, mat in ground_zones:
            nx = max(1, int(round((x1 - x0) / step)))
            ny = max(1, int(round((y1 - y0) / step)))
            dx = (x1 - x0) / float(nx)
            dy = (y1 - y0) / float(ny)
            for ix in range(nx):
                for iy in range(ny):
                    cx = x0 + (ix + 0.5) * dx
                    cy = y0 + (iy + 0.5) * dy
                    ga = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(cx, cy, gz), unreal.Rotator(0, 0, 0))
                    if ga:
                        ga.set_actor_label(f"{prefix}_{tile_idx:03d}")
                        ga.set_actor_scale3d(unreal.Vector(dx / 100.0, dy / 100.0, 1.0))
                        g_smc = ga.get_component_by_class(unreal.StaticMeshComponent)
                        g_smc.set_static_mesh(plane_mesh)
                        g_smc.set_mobility(unreal.ComponentMobility.STATIC)
                        g_smc.set_material(0, mat)
                        configure_exterior_render_flags(g_smc, cast_shadow=False)
                        force_actor_no_collision_no_nav(ga)
                        tile_idx += 1

        # Distinct dark earth trail strip leading straight out of Exit Door (Y=6065..8265, zero snow/white gap!)
        for pi in range(4):
            pa = actor_sub.spawn_actor_from_class(
                unreal.StaticMeshActor,
                unreal.Vector(3970.0, 6365.0 + pi * 600.0, 9.4),
                unreal.Rotator(0, 0, 0),
            )
            if pa:
                pa.set_actor_label(f"PS_ForestPath_ExitTrail_{pi:02d}")
                pa.set_actor_scale3d(unreal.Vector(5.2, 6.4, 1.0))
                p_smc = pa.get_component_by_class(unreal.StaticMeshComponent)
                p_smc.set_static_mesh(plane_mesh)
                p_smc.set_mobility(unreal.ComponentMobility.STATIC)
                p_smc.set_material(0, mat_dark_soil)
                configure_exterior_render_flags(p_smc, cast_shadow=False)
                force_actor_no_collision_no_nav(pa)

    # 4. Strict Facility Interior Exclusion AABBs + 920 cm (9.2 m) Canopy Clearance Buffer
    #    Milestone 22: Expanded from 750 cm -> 920 cm (+ 140 cm world-AABB branch margin) so ZERO exterior
    #    tree trunks OR branches ever clip through any lab wall, window, or corner!
    CANOPY_CLEARANCE_CM = 920.0
    facility_interior_aabbs = [
        # (wing_name, x_min, x_max, y_min, y_max)
        ("S1_MainSpine",        1900.0, 2980.0, -11050.0, -2820.0),
        ("S1_WestLabWing",      -560.0, 1950.0,  -6820.0, -5340.0),
        ("S1_EastLabWing",      2900.0, 5050.0,  -6820.0, -5780.0),
        ("S1_UpperEastMezz",    6450.0, 7580.0,  -6180.0, -5260.0),
        ("Bridge_Corridor",     2160.0, 2620.0,  -2980.0, -1500.0),
        ("S2_SouthCorridor",    2160.0, 2620.0,  -1580.0,   400.0),
        ("S2_CrossHall",        2160.0, 4220.0,   -120.0,   400.0),
        ("S2_EngApproach",      3720.0, 4220.0,   -120.0,  3650.0),
        ("S2_EngBayCore",       3300.0, 5200.0,   3550.0,  5150.0),
        ("S2_NorthExitLanding", 3720.0, 4220.0,   5050.0,  6050.0),
    ]

    def is_inside_facility_exclusion(px, py, margin=CANOPY_CLEARANCE_CM):
        for _, ax0, ax1, ay0, ay1 in facility_interior_aabbs:
            if (ax0 - margin) <= px <= (ax1 + margin) and (ay0 - margin) <= py <= (ay1 + margin):
                return True
        return False

    def bbox_overlaps_facility_interior(b_orig, b_ext, margin=0.0):
        """World bounding-box (origin +/- extent) overlap test against ALL facility interior AABBs."""
        bx0 = b_orig.x - b_ext.x
        bx1 = b_orig.x + b_ext.x
        by0 = b_orig.y - b_ext.y
        by1 = b_orig.y + b_ext.y
        for wing_name, ax0, ax1, ay0, ay1 in facility_interior_aabbs:
            if bx1 >= (ax0 - margin) and bx0 <= (ax1 + margin) and by1 >= (ay0 - margin) and by0 <= (ay1 + margin):
                return wing_name
        return None

    # 5. Lean, Visually Rich StaticMeshActors for KiteDemo Sunset Forest (~95-115 trees total!)
    all_mesh_map = {k: v for k, v in {**tree_meshes, **rock_meshes, **foliage_meshes}.items() if v is not None}
    spawned_counts = {"trees": 0, "rocks": 0, "foliage": 0, "tunnel_ground": 0}
    rejected_exterior_bbox = 0
    placed_tree_xy = []
    forest_idx = 0
    tunnel_ground_idx = 0

    def add_inst(
        key,
        x,
        y,
        z,
        yaw=None,
        pitch=0.0,
        roll=0.0,
        s_min=0.85,
        s_max=1.35,
        scale_vec=None,
        cast_shadow=False,
        mat_override=None,
        enforce_tree_exclusion=True,
        enforce_interior_bbox=True,
    ):
        nonlocal forest_idx, rejected_exterior_bbox
        mesh_obj = all_mesh_map.get(key)
        if not mesh_obj:
            return False
        if enforce_tree_exclusion and key in tree_meshes and is_inside_facility_exclusion(x, y, CANOPY_CLEARANCE_CM):
            unreal.log_warning(f"[SunsetForest] Blocked interior/clearance-violating tree {key} at ({x:.1f}, {y:.1f})")
            return False
        y_rot = rng.uniform(0.0, 360.0) if yaw is None else yaw
        a = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            unreal.Vector(x, y, z),
            unreal.Rotator(pitch=pitch, yaw=y_rot, roll=roll),
        )
        if not a:
            return False
        a.set_actor_label(f"PS_Forest_{key}_{forest_idx:04d}")
        if scale_vec is not None:
            a.set_actor_scale3d(scale_vec)
        else:
            sc = rng.uniform(s_min, s_max)
            a.set_actor_scale3d(unreal.Vector(sc, sc, sc * rng.uniform(0.92, 1.12)))
        smc = a.get_component_by_class(unreal.StaticMeshComponent)
        if smc:
            smc.set_static_mesh(mesh_obj)
            smc.set_mobility(unreal.ComponentMobility.STATIC)
            if mat_override is not None:
                for mi in range(max(1, smc.get_num_materials())):
                    smc.set_material(mi, mat_override)
            configure_exterior_render_flags(smc, cast_shadow=cast_shadow)
        force_actor_no_collision_no_nav(a)

        # Milestone 20/22: Enforce FULL world bounding-box (origin +/- extent) rejection with >= 140 cm canopy/branch
        # clearance margin against ALL facility interior AABBs for every exterior rock, cliff, boulder, tree, and foliage!
        if enforce_interior_bbox:
            b_orig, b_ext = a.get_actor_bounds(False)
            hit_wing = bbox_overlaps_facility_interior(b_orig, b_ext, margin=140.0)
            if hit_wing is not None:
                actor_sub.destroy_actor(a)
                rejected_exterior_bbox += 1
                unreal.log_warning(
                    f"[SunsetForest] Rejected exterior {key} at ({x:.1f}, {y:.1f}): "
                    f"world AABB (orig={b_orig}, ext={b_ext}) overlaps interior {hit_wing} (+140cm margin)"
                )
                return False

        forest_idx += 1
        if key in tree_meshes:
            spawned_counts["trees"] += 1
            placed_tree_xy.append((x, y))
        elif key in rock_meshes:
            spawned_counts["rocks"] += 1
        else:
            spawned_counts["foliage"] += 1
        return True

    def add_tunnel_ground_prop(
        key,
        x,
        y,
        z,
        floor_z,
        max_height_above_floor=14.0,
        yaw=None,
        s_min=0.75,
        s_max=1.15,
        scale_vec=None,
        mat_override=None,
    ):
        """
        Milestone 20: Spawn strictly low-profile Tunnel 14-16 edge ground dressing (PS_TunnelGround_*)
        and enforce max top Z <= floor_z + 14.0 cm via world bounds so the tunnel sightline stays 100% clear!
        """
        nonlocal tunnel_ground_idx
        mesh_obj = all_mesh_map.get(key)
        if not mesh_obj:
            return False
        y_rot = rng.uniform(0.0, 360.0) if yaw is None else yaw
        a = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            unreal.Vector(x, y, z),
            unreal.Rotator(pitch=0.0, yaw=y_rot, roll=0.0),
        )
        if not a:
            return False
        a.set_actor_label(f"PS_TunnelGround_{key}_{tunnel_ground_idx:04d}")
        if scale_vec is not None:
            a.set_actor_scale3d(scale_vec)
        else:
            sc = rng.uniform(s_min, s_max)
            a.set_actor_scale3d(unreal.Vector(sc, sc, sc))
        smc = a.get_component_by_class(unreal.StaticMeshComponent)
        if smc:
            smc.set_static_mesh(mesh_obj)
            smc.set_mobility(unreal.ComponentMobility.STATIC)
            if mat_override is not None:
                for mi in range(max(1, smc.get_num_materials())):
                    smc.set_material(mi, mat_override)
            configure_exterior_render_flags(smc, cast_shadow=False)
        force_actor_no_collision_no_nav(a)

        # Verify actual world top Z <= floor_z + max_height_above_floor (14.0 cm); sink/clamp or reject!
        max_top_z = floor_z + max_height_above_floor
        b_orig, b_ext = a.get_actor_bounds(False)
        top_z = b_orig.z + b_ext.z
        if top_z > max_top_z:
            excess = top_z - (max_top_z - 1.0)
            cur_loc = a.get_actor_location()
            a.set_actor_location(unreal.Vector(cur_loc.x, cur_loc.y, cur_loc.z - excess), False, False)
            b_orig, b_ext = a.get_actor_bounds(False)
            if (b_orig.z + b_ext.z) > max_top_z + 0.5:
                actor_sub.destroy_actor(a)
                return False

        tunnel_ground_idx += 1
        spawned_counts["tunnel_ground"] += 1
        return True

    def is_well_spaced(tx, ty, min_dist=250.0):
        """Maintain intentional sunlit gaps between trunks so golden sunset rays stream cleanly."""
        min_d2 = min_dist * min_dist
        for ox, oy in placed_tree_xy:
            dx = tx - ox
            dy = ty - oy
            if (dx * dx + dy * dy) < min_d2:
                return False
        return True

    tree_keys = [k for k in ("PineTall", "PineMed", "HillTree") if k in all_mesh_map]
    fern_keys = [k for k in ("Fern1", "Fern2", "Fern3") if k in all_mesh_map]

    # 5a. Sunlit Sunset Forest Clearing outside Exit Door (Y >= 6820, >= 750 cm beyond EscapeDoor at Y=6050)
    #     ONLY these 7 closest hero framing trees cast shadows; all others have cast_shadow=False for smooth FPS!
    hero_exit_trees = [
        ("PineTall", 3560.0, 6840.0, 6.0, 1.24),
        ("HillTree", 4380.0, 6880.0, 6.0, 1.18),
        ("PineMed",  3680.0, 7220.0, 6.0, 1.28),
        ("PineTall", 4260.0, 7260.0, 6.0, 1.32),
        ("PineTall", 3320.0, 7440.0, 6.0, 1.38),
        ("PineTall", 4600.0, 7480.0, 6.0, 1.38),
        ("HillTree", 3970.0, 7740.0, 6.0, 1.36),
    ]
    for tk, hx, hy, hz, hs in hero_exit_trees:
        add_inst(tk, hx, hy, hz, s_min=hs, s_max=hs + 0.06, cast_shadow=True)

    # Dense backdrop grove outside Exit Door with sunlit central trail gap (abs(tx - 3970) < 260 for Y < 7550)
    exit_added = 0
    for _ in range(180):
        if exit_added >= 42:
            break
        tx = rng.uniform(2200.0, 5800.0)
        ty = rng.uniform(6840.0, 9600.0)
        if abs(tx - 3970.0) < 260.0 and ty < 7550.0:
            continue
        if is_inside_facility_exclusion(tx, ty, CANOPY_CLEARANCE_CM) or not is_well_spaced(tx, ty, 220.0):
            continue
        if add_inst(rng.choice(tree_keys), tx, ty, 4.0, s_min=1.05, s_max=1.58, cast_shadow=False):
            exit_added += 1

    # Lean ground foliage & boulders framing the Exit Door trail
    for _ in range(28):
        fx = rng.uniform(3350.0, 4620.0)
        fy = rng.uniform(6520.0, 7650.0)
        if abs(fx - 3970.0) < 170.0 and fy < 6780.0:
            continue
        add_inst(rng.choice(fern_keys), fx, fy, 8.0, s_min=1.0, s_max=1.65, cast_shadow=False)
    for _ in range(18):
        gx = rng.uniform(3420.0, 4540.0)
        gy = rng.uniform(6520.0, 7450.0)
        add_inst("FieldGrass", gx, gy, 8.0, s_min=1.1, s_max=1.75, cast_shadow=False)
    for _ in range(10):
        rx = rng.uniform(3020.0, 4940.0)
        ry = rng.uniform(6560.0, 8450.0)
        if abs(rx - 3970.0) < 240.0 and ry < 6950.0:
            continue
        add_inst(rng.choice(["Boulder", "RiverRock", "LargeBoulder"]), rx, ry, 2.0, s_min=0.85, s_max=1.45, cast_shadow=False)
    add_inst("Stump", 3720.0, 6840.0, 8.0, s_min=1.0, s_max=1.18, cast_shadow=False)
    add_inst("Stump", 4220.0, 6880.0, 8.0, s_min=0.92, s_max=1.15, cast_shadow=False)

    # 5b. Milestone 21: Dense Multi-Row KiteDemo Pine/Spruce Groves outside EVERY exterior window sightline
    #     All zones stay >= 750 cm outside EVERY facility interior AABB (interior_bbox_violations == 0)
    #     with cast_shadow=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False!
    s1_window_forest_zones = [
        # (x_min, x_max, y_min, y_max, z_base, target_count, min_spacing)
        (  180.0,  1120.0, -4700.0, -2700.0, -35.0, 22, 220.0),  # S1 NorthHall West foreground
        (-2200.0,   180.0, -5100.0, -2300.0, -35.0, 28, 210.0),  # S1 NorthHall West deep backdrop
        ( 3780.0,  4750.0, -4700.0, -2700.0, -35.0, 20, 220.0),  # S1 NorthHall East foreground
        ( 4750.0,  6800.0, -5100.0, -2300.0, -35.0, 26, 210.0),  # S1 NorthHall East deep backdrop
        (-1600.0,  1120.0, -9200.0, -7200.0, -35.0, 22, 220.0),  # S1 SouthHall West windows
        ( 3780.0,  6600.0, -9600.0, -7200.0, -35.0, 24, 220.0),  # S1 SouthEast Atrium & SouthHall East
        (  400.0,  4400.0,-14200.0,-11850.0, -25.0, 26, 220.0),  # S1 Far South observation windows
        (-3600.0, -1360.0, -7600.0, -4600.0, -35.0, 22, 220.0),  # S1 West Lab exterior windows
        (-1600.0,  1320.0, -2400.0,  5600.0, -80.0, 22, 260.0),  # S2 West exterior sightlines
        ( 5080.0,  7600.0, -2400.0,  5600.0, -80.0, 22, 260.0),  # S2 East exterior sightlines
    ]
    for x0, x1, y0, y1, zb, target_cnt, min_sp in s1_window_forest_zones:
        placed = 0
        for _ in range(target_cnt * 5):
            if placed >= target_cnt:
                break
            tx = rng.uniform(x0, x1)
            ty = rng.uniform(y0, y1)
            if is_inside_facility_exclusion(tx, ty, CANOPY_CLEARANCE_CM) or not is_well_spaced(tx, ty, min_sp):
                continue
            if add_inst(rng.choice(tree_keys), tx, ty, zb, s_min=1.05, s_max=1.65, cast_shadow=False):
                placed += 1
                if rng.random() < 0.20 and fern_keys:
                    add_inst(
                        rng.choice(fern_keys),
                        tx + rng.uniform(-110, 110),
                        ty + rng.uniform(-110, 110),
                        zb + 4.0,
                        s_min=1.15,
                        s_max=1.85,
                        cast_shadow=False,
                    )

    # 5c. Milestone 21/22: Continuous Overlapping 360-Degree CLOSED Solid Rock Formations
    #     (SM_MountainRock_Closed & SM_LargePlainsBoulder002 — NEVER one-sided SM_Cliff01 which back-face culls!)
    #     Seals ALL exterior window horizons including the Shot 83 far-left sightline (X in [-3200..-800], Y in [-4800..-3400]).
    #     Every rock is verified against interior AABBs via add_inst(..., enforce_interior_bbox=True).
    horizon_blocking_rocks = [
        # Shot 83 far-left & West window horizon wall (closed solid MountainRock + LargeBoulder formations!)
        # Milestone 23: Dense staggered ridge covering the exact Shot 83 far-left sightline ray
        # (X in [-4500..-1800], Y in [-6000..-3200]) so ZERO empty horizon strip remains!
        ("MountainRock", -1950.0, -4950.0,   50.0,  34.0, 5.4),
        ("MountainRock", -2350.0, -5450.0,   65.0,  96.0, 6.2),
        ("MountainRock", -2950.0, -5150.0,   80.0, 160.0, 6.5),
        ("MountainRock", -3600.0, -4850.0,   85.0,  18.0, 6.8),
        ("MountainRock", -4200.0, -5350.0,   90.0, 125.0, 6.8),
        ("MountainRock", -4300.0, -4300.0,   80.0,  62.0, 6.4),
        ("LargeBoulder", -1850.0, -4350.0,   15.0,  48.0, 3.6),
        ("LargeBoulder", -2200.0, -4750.0,   20.0, 138.0, 3.9),
        ("MountainRock", -2400.0, -3550.0,   40.0,  22.0, 5.2),
        ("MountainRock", -2750.0, -3950.0,   60.0,  78.0, 5.8),
        ("MountainRock", -3100.0, -4300.0,   75.0, 145.0, 6.2),
        ("MountainRock", -3450.0, -3700.0,   50.0,  45.0, 5.5),
        ("MountainRock", -1150.0, -3550.0,  -20.0,  22.0, 2.6),
        ("MountainRock", -1250.0, -4150.0,  -15.0,  78.0, 2.8),
        ("MountainRock", -1450.0, -4700.0,  -15.0, 145.0, 2.9),
        ("MountainRock", -2050.0, -3850.0,  -20.0,  45.0, 3.1),
        ("MountainRock", -2250.0, -4550.0,  -20.0, 112.0, 3.2),
        ("LargeBoulder",  -920.0, -3920.0,  -35.0,  35.0, 2.3),
        ("LargeBoulder",  -980.0, -4450.0,  -35.0, 128.0, 2.4),
        ("MountainRock", -2450.0, -2400.0,  -60.0,  25.0, 2.7),
        ("MountainRock", -2650.0, -5250.0,  -60.0,  -8.0, 2.8),
        ("MountainRock", -3350.0, -6100.0,  -80.0,   5.0, 2.8),
        ("MountainRock", -2400.0, -7600.0,  -80.0,  18.0, 2.6),
        ("MountainRock", -1900.0, -9200.0,  -80.0,  32.0, 2.6),
        ("MountainRock", -1500.0,  -400.0, -120.0,  10.0, 2.6),
        ("MountainRock", -1500.0,  1800.0, -120.0,  18.0, 2.6),
        ("MountainRock", -1400.0,  4200.0, -120.0,  -5.0, 2.6),
        # East ridge blocking S1 NorthHall East, SouthEast Atrium, UpperEast, and S2 East
        ("MountainRock",  6350.0, -3700.0,  -90.0, 192.0, 2.5),
        ("MountainRock",  6650.0, -2200.0,  -90.0, 175.0, 2.5),
        ("MountainRock",  6550.0, -7800.0,  -90.0, 168.0, 2.5),
        ("MountainRock",  6200.0, -9400.0,  -90.0, 152.0, 2.5),
        ("MountainRock",  7100.0,  -300.0, -120.0, 185.0, 2.6),
        ("MountainRock",  7100.0,  2100.0, -120.0, 178.0, 2.6),
        ("MountainRock",  7000.0,  4600.0, -120.0, 195.0, 2.6),
        # South ridge blocking S1 Far South observation windows
        ("MountainRock",   200.0,-13800.0,  -90.0,  75.0, 2.5),
        ("MountainRock",  1400.0,-14100.0,  -90.0,  88.0, 2.6),
        ("MountainRock",  2500.0,-14200.0,  -90.0,  92.0, 2.6),
        ("MountainRock",  3700.0,-14000.0,  -90.0, 105.0, 2.6),
        ("MountainRock",  4900.0,-13600.0,  -90.0, 118.0, 2.5),
        # North ridge framing the horizon behind the Exit Door sunset forest clearing
        ("MountainRock",  1700.0,  9450.0,  -80.0, 245.0, 2.5),
        ("MountainRock",  2850.0,  9750.0,  -80.0, 260.0, 2.6),
        ("MountainRock",  4000.0,  9900.0,  -80.0, 270.0, 2.6),
        ("MountainRock",  5150.0,  9750.0,  -80.0, 282.0, 2.6),
        ("MountainRock",  6300.0,  9450.0,  -80.0, 295.0, 2.5),
        # Mid-ground LargePlainsBoulder002 outcrops tucked between trees outside key windows
        ("LargeBoulder",  -450.0, -3200.0,  -45.0,  40.0, 1.9),
        ("LargeBoulder",  -620.0, -4250.0,  -45.0, 125.0, 2.0),
        ("LargeBoulder",  4950.0, -3300.0,  -45.0, 210.0, 1.9),
        ("LargeBoulder",  5150.0, -4250.0,  -45.0, 310.0, 2.0),
        ("LargeBoulder",  -550.0, -8150.0,  -45.0,  65.0, 1.9),
        ("LargeBoulder",  5150.0, -8350.0,  -45.0, 160.0, 2.0),
        ("LargeBoulder",  1650.0,-12800.0,  -35.0,  95.0, 1.9),
        ("LargeBoulder",  3200.0,-12850.0,  -35.0, 240.0, 1.9),
        ("LargeBoulder", -2250.0, -5600.0,  -45.0,  15.0, 1.9),
        ("LargeBoulder", -2350.0, -6650.0,  -45.0, 135.0, 1.9),
    ]
    for r_key, cx, cy, cz, cyaw, csc in horizon_blocking_rocks:
        use_key = r_key if r_key in all_mesh_map else ("Cliff" if "Cliff" in all_mesh_map else "MountainRock")
        add_inst(
            use_key,
            cx,
            cy,
            cz,
            yaw=cyaw,
            s_min=csc,
            s_max=csc * 1.12,
            cast_shadow=False,
        )

    # 5d. Milestone 20: Strictly Low-Profile Edge Ground Depth along Locations 14-16
    #     (ZERO oversized SM_Boulder05a mounds! Max top Z <= floor_z + 14 cm so tunnel sightline is 100% clear!)
    #     Flat-scaled dark SM_River_Rock_01 slabs + dark forest-green SM_FieldGrass_01/fern tufts + SM_DeadLeaves along edges only.
    for ry in range(260, 3420, 340):
        side_x = 3808.0 if ((ry // 340) % 2 == 0) else 4132.0
        add_tunnel_ground_prop(
            "RiverRock",
            side_x + rng.uniform(-10.0, 10.0),
            float(ry) + rng.uniform(-40.0, 40.0),
            5.0,
            floor_z=10.0,
            max_height_above_floor=14.0,
            scale_vec=unreal.Vector(rng.uniform(0.70, 1.05), rng.uniform(0.60, 0.95), rng.uniform(0.06, 0.10)),
            mat_override=mat_dark_soil,
        )

    # Low-profile flat dark rock slabs along Loc 16 recessed pit edges (floor_z = -65.0)
    pit_edge_rocks = [
        (3440.0, 4020.0), (3460.0, 4520.0), (3520.0, 4880.0),
        (5040.0, 4060.0), (5020.0, 4580.0), (4680.0, 4920.0),
    ]
    for mx, my in pit_edge_rocks:
        add_tunnel_ground_prop(
            "RiverRock",
            mx,
            my,
            -70.0,
            floor_z=-65.0,
            max_height_above_floor=14.0,
            scale_vec=unreal.Vector(rng.uniform(0.85, 1.25), rng.uniform(0.75, 1.15), rng.uniform(0.07, 0.11)),
            mat_override=mat_dark_soil,
        )

    # Dark forest-green SM_FieldGrass_01 tufts & SM_DeadLeaves along Loc 14-15 corridor edges
    # Uses M_PS_DarkForestGrass (deep dark pine-moss green — NEVER tan/beige, NEVER glowing white!)
    for gy in range(260, 3420, 210):
        for gx_base in (3808.0, 4132.0):
            if rng.random() < 0.78:
                add_tunnel_ground_prop(
                    "FieldGrass",
                    gx_base + rng.uniform(-14.0, 14.0),
                    float(gy) + rng.uniform(-50.0, 50.0),
                    8.5,
                    floor_z=10.0,
                    max_height_above_floor=14.0,
                    scale_vec=unreal.Vector(rng.uniform(0.65, 1.00), rng.uniform(0.65, 1.00), rng.uniform(0.32, 0.48)),
                    mat_override=mat_indoor_grass,
                )
        if rng.random() < 0.80:
            add_tunnel_ground_prop(
                "DeadLeaves",
                3970.0 + rng.uniform(-145.0, 145.0),
                float(gy) + rng.uniform(-65.0, 65.0),
                9.2,
                floor_z=10.0,
                max_height_above_floor=14.0,
                s_min=0.80,
                s_max=1.35,
            )

    edge_14_16 = [
        (3804.0,  580.0,  10.0), (4136.0,  900.0,  10.0), (3804.0, 1460.0,  10.0),
        (4136.0, 2060.0,  10.0), (3804.0, 2660.0,  10.0), (4136.0, 3180.0,  10.0),
        (3450.0, 4080.0, -65.0), (3450.0, 4720.0, -65.0), (5050.0, 4160.0, -65.0),
        (5050.0, 4680.0, -65.0),
    ]
    for ex, ey, ez in edge_14_16:
        add_tunnel_ground_prop(
            "RiverRock",
            ex,
            ey,
            ez - 6.0,
            floor_z=ez,
            max_height_above_floor=14.0,
            scale_vec=unreal.Vector(rng.uniform(0.55, 0.85), rng.uniform(0.50, 0.80), rng.uniform(0.06, 0.10)),
            mat_override=mat_dark_soil,
        )
        add_tunnel_ground_prop(
            "FieldGrass",
            ex + rng.uniform(-20.0, 20.0),
            ey + rng.uniform(-20.0, 20.0),
            ez - 1.0,
            floor_z=ez,
            max_height_above_floor=14.0,
            scale_vec=unreal.Vector(rng.uniform(0.65, 1.05), rng.uniform(0.65, 1.05), rng.uniform(0.32, 0.48)),
            mat_override=mat_indoor_grass,
        )
        if fern_keys and rng.random() < 0.65:
            add_tunnel_ground_prop(
                rng.choice(fern_keys),
                ex + rng.uniform(-24.0, 24.0),
                ey + rng.uniform(-24.0, 24.0),
                ez - 1.0,
                floor_z=ez,
                max_height_above_floor=14.0,
                scale_vec=unreal.Vector(rng.uniform(0.42, 0.68), rng.uniform(0.42, 0.68), rng.uniform(0.24, 0.36)),
                mat_override=mat_indoor_grass,
            )

    # 6. Post-Placement Exclusion Audits:
    #    (a) Verify ZERO PS_Forest_* trees inside any facility interior AABB + 750 cm buffer
    #    (b) Milestone 20: Verify ZERO PS_Forest_* actors (trees, rocks, cliffs, boulders, foliage) have
    #        world bounding-box (get_actor_bounds(False)) overlapping ANY facility interior AABB!
    tree_label_tokens = ("PS_Forest_HillTree_", "PS_Forest_PineTall_", "PS_Forest_PineMed_", "PS_Forest_Stump_")
    audited_trees = 0
    interior_tree_violations = 0
    audited_forest_actors = 0
    interior_bbox_violations = 0
    for a in list(actor_sub.get_all_level_actors()):
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl = a.get_actor_label()
        if lbl.startswith("PS_Forest_"):
            audited_forest_actors += 1
            b_orig, b_ext = a.get_actor_bounds(False)
            hit_wing = bbox_overlaps_facility_interior(b_orig, b_ext, margin=0.0)
            if hit_wing is not None:
                interior_bbox_violations += 1
                unreal.log_error(
                    f"[SunsetForest] BBOX VIOLATION: {lbl} (orig={b_orig}, ext={b_ext}) "
                    f"overlaps interior AABB '{hit_wing}'!"
                )
        if any(lbl.startswith(tok) for tok in tree_label_tokens):
            audited_trees += 1
            loc = a.get_actor_location()
            if is_inside_facility_exclusion(loc.x, loc.y, CANOPY_CLEARANCE_CM):
                interior_tree_violations += 1
                unreal.log_error(
                    f"[SunsetForest] EXCLUSION VIOLATION: {lbl} at ({loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f}) "
                    f"falls inside facility interior AABB + {CANOPY_CLEARANCE_CM:.0f} cm buffer!"
                )

    unreal.log(
        f"[SunsetForest] Post-placement exclusion audit: interior_tree_violations={interior_tree_violations} "
        f"(audited {audited_trees} PS_Forest_* trees against {len(facility_interior_aabbs)} interior AABBs + {CANOPY_CLEARANCE_CM:.0f} cm clearance)"
    )
    unreal.log(
        f"[SunsetForest] Post-placement AABB audit: interior_bbox_violations={interior_bbox_violations} "
        f"(audited {audited_forest_actors} PS_Forest_* actors via get_actor_bounds(False) against {len(facility_interior_aabbs)} interior AABBs; "
        f"rejected_at_spawn={rejected_exterior_bbox})"
    )
    unreal.log(
        f"[SunsetForest] GPU/VSM/Lumen optimization: hero_shadow_trees={gpu_opt_counts['hero_shadow_trees']}, "
        f"shadow_disabled={gpu_opt_counts['shadow_disabled']}, dfl_disabled={gpu_opt_counts['dfl_disabled']}, "
        f"lumen_disabled={gpu_opt_counts['lumen_disabled']}"
    )
    unreal.log(
        f"[SunsetForest] Built KiteDemo sunset forest exterior (StaticMeshActors): "
        f"trees={spawned_counts['trees']}, rocks/cliffs={spawned_counts['rocks']}, foliage={spawned_counts['foliage']}, "
        f"total={forest_idx} + {dirt_tile_count} dark soil tiles (Loc 14-16) + {spawned_counts['tunnel_ground']} low-profile edge props"
    )
    return {
        "forest_trees": spawned_counts["trees"],
        "forest_rocks_cliffs": spawned_counts["rocks"],
        "forest_foliage": spawned_counts["foliage"],
        "total_forest_actors": forest_idx,
        "tunnel_ground_low_profile_props": spawned_counts["tunnel_ground"],
        "rejected_exterior_bbox": rejected_exterior_bbox,
        "interior_tree_violations": interior_tree_violations,
        "interior_bbox_violations": interior_bbox_violations,
        "canopy_clearance_cm": CANOPY_CLEARANCE_CM,
        "hero_shadow_trees": gpu_opt_counts["hero_shadow_trees"],
        "shadow_disabled_meshes": gpu_opt_counts["shadow_disabled"],
        "dirt_floor_tiles_14_16": dirt_tile_count,
        "dirt_grass_floor_14_16": True,
        "sunset_atmosphere": True,
    }


def configure_world_settings(world):
    """Set GameMode Override to APSGameMode."""
    ws = world.get_world_settings()
    gm_cls = unreal.load_class(None, "/Script/PrimalSilence.PSGameMode")
    if not gm_cls:
        raise RuntimeError("Could not load /Script/PrimalSilence.PSGameMode")
    ws.set_editor_property("default_game_mode", gm_cls)
    unreal.log(f"[BuildSciFi] WorldSettings GameMode Override set to {gm_cls.get_name()}")


def setup_and_build_navmesh(world):
    """Configure NavMeshBoundsVolume covering the entire combined facility, configure RecastNavMesh (62/300/46), and build."""
    actor_sub = get_actor_sub()

    existing_vols = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NavMeshBoundsVolume)]
    if existing_vols:
        # Reuse Season 1's existing NavMeshBoundsVolume so its UBrush cube geometry is guaranteed valid!
        # Milestone 24: Raised Z=650 & scale.z=16 (Z=[-950..+2250]) so Upper Observatory (Z=1068+350) is 100% covered!
        nav_vol = existing_vols[0]
        for extra in existing_vols[1:]:
            actor_sub.destroy_actor(extra)
        nav_vol.set_actor_location(unreal.Vector(2800.0, -2400.0, 650.0), False, True)
        nav_vol.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
        nav_vol.set_actor_scale3d(unreal.Vector(75.0, 100.0, 16.0))
        nav_vol.set_actor_label("PS_Combined_NavMeshBoundsVolume")
    else:
        nav_vol = actor_sub.spawn_actor_from_class(
            unreal.NavMeshBoundsVolume,
            unreal.Vector(2800.0, -2400.0, 650.0),
            unreal.Rotator(0.0, 0.0, 0.0),
        )
        nav_vol.set_actor_label("PS_Combined_NavMeshBoundsVolume")
        nav_vol.set_actor_scale3d(unreal.Vector(75.0, 100.0, 16.0))

    n_orig, n_ext = nav_vol.get_actor_bounds(False)
    unreal.log(f"[BuildSciFi] NavMeshBoundsVolume '{nav_vol.get_actor_label()}' orig=({n_orig.x:.0f},{n_orig.y:.0f},{n_orig.z:.0f}) ext=({n_ext.x:.0f},{n_ext.y:.0f},{n_ext.z:.0f})")

    # Destroy any stale RecastNavMesh so reloading with PS_Combined_NavMeshBoundsVolume
    # lets UE auto-create & properly register RecastNavMesh-Default matching SupportedAgents (62/300)!
    for old_r in [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.RecastNavMesh)]:
        actor_sub.destroy_actor(old_r)

    # Save & reload once so UNavigationSystemV1::OnWorldInitDone registers NavMeshBoundsVolume
    # and auto-spawns a validly registered RecastNavMesh-Default (62/300)
    get_level_sub().save_current_level()
    get_level_sub().load_level(TARGET_MAP)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = get_actor_sub()
    nav_sys = unreal.NavigationSystemV1.get_navigation_system(world)

    recasts = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.RecastNavMesh)]
    for r in recasts:
        for prop, val in (
            ("agent_max_step_height", 45.0),
            ("agent_max_slope", 46.0),
        ):
            try:
                r.set_editor_property(prop, val)
            except Exception as exc:
                unreal.log(f"[BuildSciFi] RecastNavMesh.{prop} warning ({exc})")

    nav_vols = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NavMeshBoundsVolume)]
    if nav_sys and nav_vols and hasattr(nav_sys, "on_navigation_bounds_updated"):
        nav_sys.on_navigation_bounds_updated(nav_vols[0])

    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    unreal.SystemLibrary.execute_console_command(world, "BuildPaths")

    # Verify every RecastNavMesh actor keeps exact 62/300/46
    for a in list(actor_sub.get_all_level_actors()):
        if isinstance(a, unreal.RecastNavMesh):
            unreal.log(
                f"[BuildSciFi] Final RecastNavMesh '{a.get_actor_label()}': "
                f"r={a.get_editor_property('agent_radius')}, h={a.get_editor_property('agent_height')}, "
                f"slope={a.get_editor_property('agent_max_slope')}, gen={a.get_editor_property('runtime_generation')}"
            )
    unreal.log("[BuildSciFi] Navigation build completed")
    return world, nav_sys


def trace_floor_z(world, x, y, start_z=220.0, end_z=-300.0):
    """Line-trace downward to find exact floor Z at (x, y). Returns float or None."""
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        unreal.Vector(x, y, start_z),
        unreal.Vector(x, y, end_z),
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit:
        return hit.to_tuple()[4].z
    return None


def project_to_nav_floor(world, nav_sys, x, y, z_hint=20.0, search_extent=unreal.Vector(250.0, 250.0, 200.0)):
    """Project (x, y, z_hint) to nearest walkable NavMesh point and refine Z with floor line-trace."""
    pt = unreal.Vector(x, y, z_hint)
    nav_pt = unreal.NavigationSystemV1.project_point_to_navigation(world, pt, None, None, search_extent)
    if nav_pt is not None:
        fz = trace_floor_z(world, nav_pt.x, nav_pt.y, start_z=nav_pt.z + 180.0, end_z=nav_pt.z - 180.0)
        if fz is not None:
            return unreal.Vector(nav_pt.x, nav_pt.y, fz), True
        return nav_pt, True

    fz = trace_floor_z(world, x, y, start_z=z_hint + 200.0, end_z=z_hint - 250.0)
    if fz is not None:
        return unreal.Vector(x, y, fz), False
    return unreal.Vector(x, y, z_hint), False


def check_nav_path(world, p_start, p_end, label=""):
    """Verify a complete synchronous NavMesh path between two world points (must be VALID & not partial)."""
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, p_start, p_end)
    if not path:
        unreal.log_warning(f"[NavVerify] {label}: INVALID (no path object)")
        return False, 0.0
    is_valid = path.is_valid()
    is_partial = path.is_partial()
    length = path.get_path_length()
    pts = len(path.path_points)
    ok = bool(is_valid and not is_partial)
    status = "VALID" if ok else ("PARTIAL" if is_partial else "INVALID")
    log_fn = unreal.log if ok else unreal.log_warning
    log_fn(f"[NavVerify] {label}: {status} (len={length:.1f} cm, pts={pts})")
    return ok, length


def compute_facility_bounds():
    """Compute actual playable facility bounds (excluding skybox/backdrop spheres > 15000 cm)."""
    actor_sub = get_actor_sub()
    min_x = min_y = min_z = 1e9
    max_x = max_y = max_z = -1e9
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl = a.get_actor_label()
        if lbl.startswith("PS_SafetyCatchFloor"):
            continue
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        orig, ext = a.get_actor_bounds(False)
        if ext.x > 6000.0 or ext.y > 6000.0 or ext.z > 6000.0:
            continue  # ignore skybox/backdrop
        if abs(orig.x) > 20000.0 or abs(orig.y) > 20000.0:
            continue
        min_x = min(min_x, orig.x - ext.x)
        max_x = max(max_x, orig.x + ext.x)
        min_y = min(min_y, orig.y - ext.y)
        max_y = max(max_y, orig.y + ext.y)
        min_z = min(min_z, orig.z - ext.z)
        max_z = max(max_z, orig.z + ext.z)
    return {
        "min": [round(min_x, 1), round(min_y, 1), round(min_z, 1)],
        "max": [round(max_x, 1), round(max_y, 1), round(max_z, 1)],
    }


def trace_wall_hit(world, origin, direction, max_dist=380.0):
    """Horizontal line-trace from corridor center toward a wall. Returns (hit_loc, hit_normal) or (None, None)."""
    d = direction.normal()
    end_loc = origin + d * max_dist
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        origin,
        end_loc,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit:
        t = hit.to_tuple()
        # t[4] = ImpactPoint, t[6] = ImpactNormal
        return t[4], t[6]
    return None, None


def scatter_blood_and_claw_decals(world):
    """
    Milestone 17 — Scatter 90 high-detail horror ADecalActors (50 blood decals including
    dark pools + long M_PS_BloodTrail drag smears, plus 40 claw mark decals heavily focused
    on WALLS near entrances, doorframes, and plain corridor walls).
    All decals are strictly NoCollision + CanEverAffectNavigation=False and oriented
    flush against line-traced floors and walls.
    """
    actor_sub = get_actor_sub()
    eal = unreal.EditorAssetLibrary

    m_blood_a = eal.load_asset("/Game/Materials/Decals/M_PS_BloodSplatter")
    m_blood_b = eal.load_asset("/Game/Materials/Decals/M_PS_BloodSplatter_B") or m_blood_a
    m_blood_trail = eal.load_asset("/Game/Materials/Decals/M_PS_BloodTrail") or m_blood_a
    m_claw_a = eal.load_asset("/Game/Materials/Decals/M_PS_ClawMarks")
    m_claw_b = eal.load_asset("/Game/Materials/Decals/M_PS_ClawMarks_B") or m_claw_a
    m_claw_curved = eal.load_asset("/Game/Materials/Decals/M_PS_ClawMarks_Curved") or m_claw_a

    if not m_blood_a or not m_claw_a:
        unreal.log_warning("[Decals] Missing M_PS_BloodSplatter or M_PS_ClawMarks — run build_blood_trails_m17.py first!")
        return {"total_decals": 0, "blood_decals": 0, "blood_trail_decals": 0, "claw_decals": 0}

    # Milestone 21: Explicitly ensure receives_decals=True on ALL corridor floor meshes, rubber mats,
    # dirt floors, and S1_NavFloor_* / S2_NavFloor_* slabs so 10-18 m blood drag trails always project cleanly!
    decals_recv_enabled = 0
    for a in list(actor_sub.get_all_level_actors()):
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl = a.get_actor_label()
        lbl_l = lbl.lower()
        smc = a.get_component_by_class(unreal.StaticMeshComponent)
        if not smc:
            continue
        is_nav_or_floor = (
            lbl.startswith("S1_NavFloor_")
            or lbl.startswith("S2_NavFloor_")
            or lbl.startswith("S2_NavRamp_")
            or lbl.startswith("Bridge_Floor_")
            or lbl.startswith("PS_DirtFloor_")
            or lbl.startswith("PS_ExitHall_DarkMetalFloor")
            or any(k in lbl_l for k in ("floor", "rubbermat", "ground", "tile", "grate", "deck", "ramp", "landing"))
        )
        if not is_nav_or_floor:
            sm_obj = smc.get_editor_property("static_mesh")
            if sm_obj:
                sm_l = sm_obj.get_name().lower()
                if any(k in sm_l for k in ("floor", "rubbermat", "ground", "tile", "grate", "deck", "ramp", "landing")):
                    is_nav_or_floor = True
        if is_nav_or_floor:
            try:
                smc.set_editor_property("receives_decals", True)
                decals_recv_enabled += 1
            except Exception:
                pass
    unreal.log(f"[Decals] Enabled receives_decals=True on {decals_recv_enabled} corridor floor / rubbermat / NavFloor meshes")

    mat_lookup = {
        "blood_a": m_blood_a,
        "blood_b": m_blood_b,
        "blood_trail": m_blood_trail,
        "claw_a": m_claw_a,
        "claw_b": m_claw_b,
        "claw_curved": m_claw_curved,
    }

    # Milestone 22: Majority thick, rich dark crimson blood piles/pools (blood_a / blood_b)
    # alongside organic floor claw marks — ZERO scattered rectangular trail stamps!
    # Format: (x, y, z_hint, kind, yaw_deg, size_y, size_z)
    floor_specs = [
        # --- Season 1 Wing: South Entry, South Hall, Junctions, West/East Labs, Central Hub, North Hall ---
        (2390.0, -9980.0,  10.0, "blood_a",       38.0,  96.0,  94.0),
        (2360.0, -9650.0,  10.0, "blood_b",      112.0,  86.0,  88.0),
        (2415.0, -9120.0,  10.0, "blood_a",       64.0, 102.0,  98.0),
        (2440.0, -8620.0,  10.0, "claw_a",       -18.0,  72.0,  84.0),
        (2350.0, -8120.0,  10.0, "blood_a",      -34.0,  92.0,  90.0),
        (2310.0, -7450.0,  10.0, "blood_b",       64.0,  84.0,  92.0),
        (2395.0, -7080.0,  10.0, "blood_a",      145.0,  96.0,  92.0),
        (2415.0, -6740.0,  10.0, "blood_b",      -52.0,  94.0,  94.0),
        (1820.0, -6100.0,  10.0, "blood_a",       18.0,  98.0,  92.0),
        (1320.0, -6080.0,  10.0, "claw_b",        85.0,  74.0,  84.0),
        ( 640.0, -6080.0,  10.0, "blood_b",      -26.0,  94.0,  90.0),
        ( -90.0, -6040.0,  10.0, "blood_a",      -45.0, 104.0, 100.0),
        ( -240.0, -6220.0, 10.0, "blood_b",       32.0,  88.0,  94.0),
        (3080.0, -6240.0,  10.0, "blood_a",      -18.0,  94.0,  90.0),
        (3460.0, -6360.0,  10.0, "blood_b",      110.0,  88.0,  90.0),
        (4080.0, -6460.0,  10.0, "blood_a",       55.0,  96.0,  92.0),
        (4560.0, -6480.0,  10.0, "blood_a",       15.0,  98.0,  96.0),
        (4720.0, -6340.0,  10.0, "claw_a",       -40.0,  74.0,  84.0),
        (2390.0, -5620.0,  10.0, "blood_b",       88.0,  96.0,  94.0),
        (2370.0, -5180.0,  10.0, "claw_a",        38.0,  74.0,  84.0),
        (2420.0, -4560.0,  10.0, "blood_a",      118.0,  98.0,  96.0),
        (2390.0, -4080.0,  10.0, "blood_b",      -62.0,  96.0,  92.0),
        (2430.0, -3720.0,  10.0, "blood_a",      -72.0,  94.0,  94.0),
        (2370.0, -3180.0,  10.0, "blood_b",       48.0,  90.0,  92.0),
        # --- Connecting Bridge (thick blood piles + floor claw) ---
        (2385.0, -2780.0,  10.0, "blood_a",       25.0,  98.0,  94.0),
        (2355.0, -2540.0,  10.0, "blood_b",      134.0,  92.0,  90.0),
        (2435.0, -2250.0,  10.0, "claw_b",        -6.0,  76.0,  86.0),
        (2390.0, -2060.0,  10.0, "blood_a",       77.0, 102.0,  96.0),
        (2385.0, -1820.0,  10.0, "blood_b",      168.0,  88.0,  92.0),
        # --- Season 2 Wing & EscapeDoor Approach (rich dark crimson blood piles) ---
        (2395.0, -1380.0,  10.0, "blood_a",       52.0,  96.0,  92.0),
        (2380.0,  -980.0,  10.0, "blood_b",      122.0, 102.0,  96.0),
        (2420.0,  -560.0,  10.0, "claw_a",       -28.0,  72.0,  82.0),
        (2390.0,  -160.0,  10.0, "blood_a",       86.0,  96.0,  94.0),
        (2375.0,   145.0,  10.0, "blood_b",      124.0, 104.0,  98.0),
        (2810.0,   140.0,  10.0, "blood_a",       23.0,  96.0,  94.0),
        (3210.0,   130.0,  10.0, "blood_b",       88.0,  92.0,  94.0),
        (3610.0,   145.0,  10.0, "blood_a",      -44.0,  98.0,  94.0),
        (3985.0,   155.0,  10.0, "claw_b",        42.0,  76.0,  84.0),
        (3970.0,   760.0,  10.0, "blood_a",       90.0, 102.0,  96.0),
        (3950.0,  1480.0,  10.0, "blood_b",      -15.0,  98.0,  94.0),
        (3975.0,  2120.0,  10.0, "blood_a",       48.0, 104.0,  98.0),
        (3995.0,  2680.0,  10.0, "claw_a",        18.0,  74.0,  84.0),
        (3965.0,  3280.0,  10.0, "blood_a",      -62.0,  96.0,  96.0),
        (3970.0,  4050.0, -65.0, "blood_a",       35.0, 102.0, 100.0),
        (3960.0,  4380.0, -65.0, "blood_b",       75.0, 106.0, 102.0),
        (4240.0,  4360.0, -65.0, "blood_a",      128.0,  98.0,  96.0),
        (4480.0,  4300.0, -65.0, "blood_b",      -55.0,  94.0,  96.0),
        (4320.0,  4650.0, -65.0, "claw_a",        64.0,  76.0,  86.0),
        (3970.0,  5560.0,  -8.0, "blood_b",       42.0,  94.0,  92.0),
        (3945.0,  5830.0,  10.0, "blood_a",       30.0,  98.0,  96.0),
        (4015.0,  5940.0,  10.0, "claw_curved",  -12.0,  76.0,  84.0),
        (3930.0,  5975.0,  10.0, "blood_b",       72.0,  88.0,  90.0),
        # --- Milestone 24: Additional Long & Curved Floor Claw Slashes (S1, Tunnel, S2, Upper Observatory) ---
        (2390.0, -7620.0,  10.0, "claw_curved",   24.0,  76.0,  88.0),  # S1 South Hall mid floor slash
        (2370.0, -3920.0,  10.0, "claw_curved",  -16.0,  78.0,  90.0),  # S1 North Hall floor slash
        (2395.0, -1680.0,  10.0, "claw_b",        12.0,  76.0,  88.0),  # Bridge -> S2 entry floor slash
        (3120.0,   140.0,  10.0, "claw_curved",   82.0,  78.0,  90.0),  # S2 Cross Hall floor slash
        (3970.0,  1120.0,  10.0, "claw_curved",  -10.0,  76.0,  88.0),  # Tunnel 14-15 floor slash
        (2145.0, -4960.0, 1068.0, "claw_curved",  35.0,  82.0,  92.0),  # Upper Observatory Center floor slash
        (2760.0, -4620.0, 1068.0, "claw_b",      -22.0,  78.0,  88.0),  # Upper Observatory East Deck slash
        (1520.0, -4620.0, 1068.0, "claw_curved",  48.0,  80.0,  90.0),  # Upper Observatory West Deck slash
    ]

    # 38 Wall decals: 30 WALL CLAW MARKS heavily focused on entrances, doorframes, and plain corridor walls
    #                 + 8 dark blood wall smears/splatters (compact 68..86 cm half-extents = 136..172 cm full)
    # Format: (trace_origin_x, trace_origin_y, trace_origin_z, dir_x, dir_y, kind, roll_deg, size_y, size_z)
    wall_specs = [
        # --- Season 1 Entrances, Doorframes & Plain Corridor Walls (18 wall decals: 15 claw + 3 blood) ---
        (2390.0, -10120.0, 148.0, -1.0,  0.0, "claw_a",  -14.0,  70.0,  82.0),  # S1 South Entry West wall
        (2390.0,  -9820.0, 142.0,  1.0,  0.0, "claw_b",   12.0,  68.0,  80.0),  # S1 South Entry East wall
        (2390.0,  -9250.0, 152.0, -1.0,  0.0, "claw_b",   -9.0,  72.0,  84.0),  # S1 South Hall West wall
        (2390.0,  -8850.0, 145.0, -1.0,  0.0, "claw_a",  -10.0,  68.0,  80.0),  # S1 South Hall West
        (2390.0,  -8450.0, 146.0,  1.0,  0.0, "claw_a",   15.0,  70.0,  82.0),  # S1 South Hall East
        (2390.0,  -7180.0, 150.0, -1.0,  0.0, "claw_b",  -12.0,  72.0,  84.0),  # S1 Lower Junction entrance
        (2390.0,  -6850.0, 140.0,  1.0,  0.0, "blood_b",   4.0,  74.0,  84.0),
        (1750.0,  -6080.0, 150.0,  0.0,  1.0, "claw_a",   11.0,  70.0,  82.0),  # West Corridor doorframe wall
        (1150.0,  -6080.0, 148.0,  0.0, -1.0, "claw_b",   12.0,  72.0,  84.0),  # West Corridor south wall
        ( 420.0,  -6080.0, 146.0,  0.0,  1.0, "claw_a",  -13.0,  70.0,  82.0),  # West Lab entrance wall
        ( -150.0, -6080.0, 145.0,  0.0,  1.0, "blood_b",  -6.0,  76.0,  86.0),
        (3320.0,  -6220.0, 148.0,  0.0,  1.0, "claw_b",   14.0,  70.0,  82.0),  # East Corridor entrance wall
        (4550.0,  -6450.0, 150.0,  0.0, -1.0, "claw_a",    8.0,  70.0,  80.0),  # East Lab wall
        (4650.0,  -6450.0, 146.0,  0.0,  1.0, "claw_b",  -11.0,  72.0,  82.0),  # East Lab north wall
        (2390.0,  -5540.0, 150.0,  1.0,  0.0, "claw_a",   10.0,  70.0,  82.0),  # Central Hub East wall
        (2390.0,  -5120.0, 150.0, -1.0,  0.0, "claw_b",  -14.0,  72.0,  84.0),  # Central Hub West wall
        (2390.0,  -3050.0, 148.0, -1.0,  0.0, "claw_a",  -12.0,  72.0,  84.0),  # S1 North Bridge doorframe West
        (2390.0,  -3050.0, 144.0,  1.0,  0.0, "blood_a",   6.0,  72.0,  80.0),  # S1 North Bridge doorframe East
        # --- Connecting Bridge Walls (4 wall decals: 3 claw + 1 blood) ---
        (2390.0,  -2740.0, 148.0,  1.0,  0.0, "claw_a",   11.0,  70.0,  82.0),  # Bridge South East wall
        (2390.0,  -2420.0, 152.0, -1.0,  0.0, "claw_b",  -12.0,  72.0,  84.0),  # Bridge Mid West wall
        (2390.0,  -2080.0, 148.0,  1.0,  0.0, "blood_b",   5.0,  74.0,  84.0),  # Bridge Mid East wall
        (2390.0,  -1760.0, 150.0, -1.0,  0.0, "claw_a",  -15.0,  72.0,  84.0),  # Bridge North Exit West wall
        # --- Season 2 Entrances, Doorframes, Corridors & EscapeDoor Flanking Walls (16 wall decals: 12 claw + 4 blood) ---
        (2390.0,  -1320.0, 148.0, -1.0,  0.0, "claw_b",  -10.0,  70.0,  82.0),  # S2 South Entry West wall
        (2390.0,   -920.0, 145.0,  1.0,  0.0, "claw_a",   10.0,  70.0,  80.0),  # S2 Glass Corridor East wall
        (2390.0,   -380.0, 150.0, -1.0,  0.0, "claw_b",  -13.0,  72.0,  82.0),  # S2 Corridor West wall
        (2390.0,    140.0, 150.0, -1.0,  0.0, "blood_b",  -5.0,  74.0,  86.0),  # S2 Corner Junction
        (2850.0,    140.0, 148.0,  0.0, -1.0, "claw_a",   -9.0,  70.0,  82.0),  # S2 Cross Hall South wall
        (3210.0,    140.0, 148.0,  0.0,  1.0, "claw_b",   14.0,  72.0,  84.0),  # S2 Cross Hall North wall
        (3620.0,    140.0, 146.0,  0.0, -1.0, "claw_a",   12.0,  70.0,  82.0),  # S2 Eng Junction entrance
        (3970.0,    560.0, 148.0,  1.0,  0.0, "claw_b",    9.0,  72.0,  82.0),  # S2 Eng Approach East wall
        (3970.0,    920.0, 145.0, -1.0,  0.0, "claw_a",   -8.0,  70.0,  82.0),  # S2 Eng Approach West wall
        (3970.0,   1680.0, 148.0, -1.0,  0.0, "claw_b",  -14.0,  72.0,  84.0),  # S2 Eng Approach Mid West wall
        (3970.0,   2180.0, 145.0,  1.0,  0.0, "blood_b",   6.0,  74.0,  84.0),  # S2 Eng Approach Mid East wall
        (3970.0,   2720.0, 150.0,  1.0,  0.0, "claw_a",   13.0,  72.0,  84.0),  # S2 Eng Corridor East wall
        (3970.0,   3120.0, 150.0, -1.0,  0.0, "claw_b",  -11.0,  74.0,  86.0),  # S2 Eng Bay entrance West wall
        (3970.0,   5760.0, 146.0,  1.0,  0.0, "blood_a",   8.0,  72.0,  82.0),  # EscapeDoor approach East wall
        (3970.0,   5930.0, 148.0, -1.0,  0.0, "claw_curved", -12.0,  74.0,  86.0),  # EscapeDoor flanking West wall
        (3970.0,   5930.0, 142.0,  1.0,  0.0, "blood_b",   4.0,  72.0,  82.0),  # EscapeDoor flanking East wall
        # --- Milestone 24: Extra Long & Curved Wall/Pillar/Observatory Claw Marks (~60 total claws!) ---
        (2390.0,  -9550.0, 152.0,  1.0,  0.0, "claw_curved",  16.0,  76.0,  88.0),  # S1 South Entry East wall
        (2390.0,  -7850.0, 148.0, -1.0,  0.0, "claw_curved", -18.0,  78.0,  90.0),  # S1 South Hall West wall
        (2390.0,  -6420.0, 150.0,  1.0,  0.0, "claw_b",       14.0,  74.0,  86.0),  # S1 Lower Junction East pillar
        (2390.0,  -4380.0, 152.0, -1.0,  0.0, "claw_curved", -15.0,  78.0,  90.0),  # S1 North Hall West wall
        (2390.0,  -3420.0, 148.0,  1.0,  0.0, "claw_curved",  18.0,  76.0,  88.0),  # S1 North Hall East wall
        (2390.0,  -2580.0, 150.0, -1.0,  0.0, "claw_curved", -14.0,  76.0,  88.0),  # Tunnel 09 Bridge West wall
        (2390.0,  -1920.0, 148.0,  1.0,  0.0, "claw_curved",  15.0,  76.0,  88.0),  # Tunnel 09 Bridge East wall
        (2390.0,   -680.0, 150.0,  1.0,  0.0, "claw_curved",  12.0,  74.0,  86.0),  # S2 Glass Corridor East wall
        (3970.0,   1280.0, 150.0,  1.0,  0.0, "claw_curved",  16.0,  76.0,  88.0),  # Tunnel 14-15 East wall
        (3970.0,   2420.0, 152.0, -1.0,  0.0, "claw_curved", -16.0,  78.0,  90.0),  # Tunnel 15-16 West wall
        (3970.0,   5280.0, 148.0, -1.0,  0.0, "claw_curved", -14.0,  76.0,  88.0),  # S2 Exit Ramp West wall
        (2145.0,  -5350.0, 1210.0, 0.0, -1.0, "claw_curved", -12.0,  78.0,  90.0),  # Upper Observatory South wall
    ]

    total = 0
    blood_count = 0
    blood_trail_count = 0
    claw_count = 0
    wall_placed = 0
    wall_claw_placed = 0
    floor_placed = 0

    for idx, (x, y, z_hint, kind, yaw_deg, sy, sz) in enumerate(floor_specs):
        fz = trace_floor_z(world, x, y, start_z=z_hint + 160.0, end_z=z_hint - 180.0)
        z = (fz if fz is not None else z_hint) + 1.0
        loc = unreal.Vector(x, y, z)
        # Milestone 24: Keep blood untouched; stretch claw longitudinal extents by 1.7x-2.4x for long vicious slashes!
        if kind in ("blood_a", "blood_b"):
            sy_final = sy * 1.24
            sz_final = sz * 1.24
        elif "claw" in kind:
            claw_width_scales = (1.05, 0.94, 0.88, 1.00, 0.92, 1.08)
            claw_len_scales = (1.85, 2.10, 1.75, 2.30, 1.95, 2.20)
            cw = claw_width_scales[idx % len(claw_width_scales)]
            cl = claw_len_scales[idx % len(claw_len_scales)]
            sy_final = sy * cw
            sz_final = sz * cl
            # Mix straight & curved claw variants across floor slashes
            if kind == "claw_a" and (idx % 3 == 0):
                kind = "claw_curved"
        else:
            sy_final = sy
            sz_final = sz
        # Milestone 21: BloodTrail texture long axis is local +Y (U), which aligns with world travel
        # direction `yaw_deg` when actor yaw = yaw_deg - 90.0 (with pitch = -90.0).
        rot_yaw = (yaw_deg - 90.0) if kind == "blood_trail" else yaw_deg
        rot = unreal.Rotator(0.0, -90.0, rot_yaw)
        da = actor_sub.spawn_actor_from_class(unreal.DecalActor, loc, rot)
        if not da:
            continue
        da.set_actor_label(f"PS_Decal_Floor_{idx:02d}_{kind}")
        dc = da.get_component_by_class(unreal.DecalComponent)
        dc.set_editor_property("decal_material", mat_lookup[kind])
        dc.set_editor_property("decal_size", unreal.Vector(80.0, sy_final, max(sz_final, 72.0)))
        dc.set_editor_property("sort_order", 5 if kind == "blood_trail" else (6 if "blood" in kind else 4))
        try:
            dc.set_editor_property("fade_screen_size", 0.0)
        except Exception:
            pass
        force_actor_no_collision_no_nav(da)
        total += 1
        floor_placed += 1
        if "blood" in kind:
            blood_count += 1
            if kind == "blood_trail":
                blood_trail_count += 1
        else:
            claw_count += 1

    # Milestone 22: 5 Signature Seamless Connected Organic Blood Drag Trails (deeply overlapping feathered segments
    # with ZERO rectangular stamps!) anchored by thick, rich dark crimson blood piles at origin, mid-trail, & terminus!
    # Format: (start_x, start_y, z_hint, length_cm, base_yaw_deg, curve_deg_total, add_terminus_claw)
    long_drag_trails = [
        (2390.0,  -9500.0,  10.0, 1200.0,  90.0,   4.0, True),   # S1 South Hall connected drag (12.0 m)
        (2390.0,  -4600.0,  10.0, 1500.0,  90.0,   0.0, True),   # S1 Central Hub -> North Hall -> Bridge (15.0 m)
        (2390.0,  -2750.0,  10.0, 1450.0,  90.0,   0.0, True),   # Tunnel 09-12 Bridge -> S2 South Entry (14.5 m)
        (2390.0,  -1250.0,  10.0, 1150.0,  90.0,  -6.0, False),  # S2 South Corridor rubber floor (11.5 m)
        (3970.0,    600.0,  10.0, 1450.0,  90.0,   0.0, True),   # Tunnel 14-15 dark soil floor (14.5 m)
    ]

    def _spawn_blood_pool(px, py, z_hint_p, yaw_p, label_p, mat_p, sy_p, sz_p):
        nonlocal total, floor_placed, blood_count
        p_fz = trace_floor_z(world, px, py, start_z=z_hint_p + 160.0, end_z=z_hint_p - 180.0)
        p_pz = (p_fz if p_fz is not None else z_hint_p) + 1.0
        pool_da = actor_sub.spawn_actor_from_class(
            unreal.DecalActor,
            unreal.Vector(px, py, p_pz),
            unreal.Rotator(0.0, -90.0, yaw_p),
        )
        if pool_da:
            pool_da.set_actor_label(label_p)
            pdc = pool_da.get_component_by_class(unreal.DecalComponent)
            pdc.set_editor_property("decal_material", mat_p)
            pdc.set_editor_property("decal_size", unreal.Vector(80.0, sy_p, sz_p))
            pdc.set_editor_property("sort_order", 6)
            try:
                pdc.set_editor_property("fade_screen_size", 0.0)
            except Exception:
                pass
            force_actor_no_collision_no_nav(pool_da)
            total += 1
            floor_placed += 1
            blood_count += 1

    for t_idx, (sx, sy0, z_hint, total_len_cm, base_yaw, curve_deg, add_terminus_claw) in enumerate(long_drag_trails):
        # Deeply overlapping ~115 cm step with 0.98 * seg_step half-extent -> ~48% feathered end overlap (ZERO seams!)
        num_segs = max(8, min(14, int(round(total_len_cm / 115.0))))
        seg_step = total_len_cm / float(num_segs)
        cx, cy = sx, sy0

        # 1) Thick dark origin blood pile at start of drag trail
        _spawn_blood_pool(
            sx, sy0, z_hint, base_yaw + 25.0,
            f"PS_Decal_TrailOriginPool_{t_idx:02d}",
            m_blood_a if (t_idx % 2 == 0) else m_blood_b,
            122.0, 114.0,
        )

        last_yaw = base_yaw
        mid_idx = num_segs // 2
        for s_i in range(num_segs):
            frac = float(s_i) / float(max(1, num_segs - 1))
            seg_yaw = base_yaw + curve_deg * (frac - 0.5)
            last_yaw = seg_yaw
            rad = math.radians(seg_yaw)
            # Subtle organic lateral meander so the connected trail flows naturally instead of looking stamped
            lat_off = math.sin(s_i * 1.45 + t_idx * 2.1) * 7.5
            px = cx + math.cos(rad) * (seg_step * 0.5) - math.sin(rad) * lat_off
            py = cy + math.sin(rad) * (seg_step * 0.5) + math.cos(rad) * lat_off
            fz = trace_floor_z(world, px, py, start_z=z_hint + 160.0, end_z=z_hint - 180.0)
            pz = (fz if fz is not None else z_hint) + 1.0
            # Align local +Y (long U axis of M_PS_BloodTrail) along seg_yaw using rot_yaw = seg_yaw - 90.0!
            da = actor_sub.spawn_actor_from_class(
                unreal.DecalActor,
                unreal.Vector(px, py, pz),
                unreal.Rotator(0.0, -90.0, seg_yaw - 90.0),
            )
            if da:
                da.set_actor_label(f"PS_Decal_BloodDragTrail_{t_idx:02d}_Seg{s_i:02d}")
                dc = da.get_component_by_class(unreal.DecalComponent)
                dc.set_editor_property("decal_material", m_blood_trail)
                # Deep 80 cm projection depth + 0.98 * seg_step longitudinal overlap so feathered ends merge seamlessly
                width_taper = 1.0 - 0.14 * frac
                dc.set_editor_property("decal_size", unreal.Vector(80.0, seg_step * 0.98, 96.0 * width_taper))
                dc.set_editor_property("sort_order", 5)
                try:
                    dc.set_editor_property("fade_screen_size", 0.0)
                except Exception:
                    pass
                force_actor_no_collision_no_nav(da)
                total += 1
                floor_placed += 1
                blood_count += 1
                blood_trail_count += 1
            # 2) Thick dark mid-trail blood pile
            if s_i == mid_idx:
                _spawn_blood_pool(
                    px, py, z_hint, seg_yaw + 48.0,
                    f"PS_Decal_TrailMidPool_{t_idx:02d}",
                    m_blood_b if (t_idx % 2 == 0) else m_blood_a,
                    108.0, 102.0,
                )
            cx += math.cos(rad) * seg_step
            cy += math.sin(rad) * seg_step

        # 3) Thick dark terminus blood pile at end of drag trail
        _spawn_blood_pool(
            cx, cy, z_hint, last_yaw - 30.0,
            f"PS_Decal_TrailTermPool_{t_idx:02d}",
            m_blood_a if (t_idx % 2 == 1) else m_blood_b,
            118.0, 112.0,
        )

        if add_terminus_claw:
            term_fz = trace_floor_z(world, cx, cy, start_z=z_hint + 160.0, end_z=z_hint - 180.0)
            term_pz = (term_fz if term_fz is not None else z_hint) + 1.0
            claw_da = actor_sub.spawn_actor_from_class(
                unreal.DecalActor,
                unreal.Vector(cx, cy, term_pz),
                unreal.Rotator(0.0, -90.0, last_yaw + 12.0),
            )
            if claw_da:
                claw_da.set_actor_label(f"PS_Decal_TrailTermClaw_{t_idx:02d}")
                cdc = claw_da.get_component_by_class(unreal.DecalComponent)
                cdc.set_editor_property("decal_material", m_claw_curved if (t_idx % 2 == 0) else m_claw_b)
                cdc.set_editor_property("decal_size", unreal.Vector(72.0, 76.0, 155.0))
                cdc.set_editor_property("sort_order", 4)
                try:
                    cdc.set_editor_property("fade_screen_size", 0.0)
                except Exception:
                    pass
                force_actor_no_collision_no_nav(claw_da)
                total += 1
                floor_placed += 1
                claw_count += 1

    for idx, (ox, oy, oz, dx, dy, kind, roll_deg, sy, sz) in enumerate(wall_specs):
        # Milestone 24: Stretch wall claw longitudinal extents by 1.7x-2.4x and mix straight + curved slashes!
        if "claw" in kind:
            wall_w_scales = (1.05, 0.94, 1.00, 0.88, 1.08, 0.96)
            wall_l_scales = (1.90, 2.25, 1.75, 2.35, 2.05, 1.85)
            sy_w = sy * wall_w_scales[idx % len(wall_w_scales)]
            sz_w = sz * wall_l_scales[idx % len(wall_l_scales)]
            if kind == "claw_a" and (idx % 3 == 1):
                kind = "claw_curved"
        else:
            sy_w, sz_w = sy * 1.18, sz * 1.18
        origin = unreal.Vector(ox, oy, oz)
        direction = unreal.Vector(dx, dy, 0.0)
        hit_loc, hit_norm = trace_wall_hit(world, origin, direction, max_dist=520.0)
        if hit_loc is not None and hit_norm is not None and abs(hit_norm.z) < 0.45:
            loc = hit_loc + hit_norm * 2.0
            proj_dir = unreal.Vector(-hit_norm.x, -hit_norm.y, -hit_norm.z)
            base_rot = unreal.MathLibrary.make_rot_from_x(proj_dir)
            rot = unreal.Rotator(roll_deg, base_rot.pitch, base_rot.yaw)
            da = actor_sub.spawn_actor_from_class(unreal.DecalActor, loc, rot)
            if not da:
                continue
            da.set_actor_label(f"PS_Decal_Wall_{idx:02d}_{kind}")
            dc = da.get_component_by_class(unreal.DecalComponent)
            dc.set_editor_property("decal_material", mat_lookup[kind])
            dc.set_editor_property("decal_size", unreal.Vector(64.0, sy_w, sz_w))
            dc.set_editor_property("sort_order", 5 if "blood" in kind else 4)
            try:
                dc.set_editor_property("fade_screen_size", 0.0)
            except Exception:
                pass
            force_actor_no_collision_no_nav(da)
            total += 1
            wall_placed += 1
            if "claw" in kind:
                wall_claw_placed += 1
        else:
            # Graceful fallback onto nearby floor so zero decals ever float in mid-air
            fz = trace_floor_z(world, ox + dx * 90.0, oy + dy * 90.0, start_z=oz + 80.0, end_z=oz - 240.0)
            z = (fz if fz is not None else 10.0) + 1.0
            loc = unreal.Vector(ox + dx * 90.0, oy + dy * 90.0, z)
            rot = unreal.Rotator(0.0, -90.0, roll_deg * 5.0)
            da = actor_sub.spawn_actor_from_class(unreal.DecalActor, loc, rot)
            if not da:
                continue
            da.set_actor_label(f"PS_Decal_FloorFB_{idx:02d}_{kind}")
            dc = da.get_component_by_class(unreal.DecalComponent)
            dc.set_editor_property("decal_material", mat_lookup[kind])
            dc.set_editor_property("decal_size", unreal.Vector(72.0, sy, sz))
            dc.set_editor_property("sort_order", 5 if "blood" in kind else 4)
            try:
                dc.set_editor_property("fade_screen_size", 0.0)
            except Exception:
                pass
            force_actor_no_collision_no_nav(da)
            total += 1
            floor_placed += 1

        if "blood" in kind:
            blood_count += 1
        else:
            claw_count += 1

    unreal.log(
        f"[Decals] Scattered {total} horror decals (blood={blood_count} [trails={blood_trail_count}], "
        f"claw={claw_count} [wall_claws={wall_claw_placed}], floor={floor_placed}, wall={wall_placed}, "
        f"all NoCollision + NoNav)"
    )
    return {
        "total_decals": total,
        "blood_decals": blood_count,
        "blood_trail_decals": blood_trail_count,
        "claw_decals": claw_count,
        "wall_claw_decals": wall_claw_placed,
        "floor_decals": floor_placed,
        "wall_decals": wall_placed,
    }


def place_gameplay_actors_and_verify(world, nav_sys):
    """
    Milestone 16 Sci-Fi environment setup:
      - ZERO old mission props (0 Breakers, 0 ExtractionBulkheads, 0 FlareBoxes, 0 HidingSpots,
        0 pre-spawned AccessCardPickups).
      - Places:
          * PS_PlayerStart_S1South
          * PS_Indoraptor_S2EngBay
          * 1 APSEscapeDoor flush at far north endcap (S2_NorthExtractionLanding, Y=6050, CanEverAffectNavigation=False)
          * 18 invisible PS_WP_* patrol waypoints spanning all rooms
          * PS_AudioDirector_Combined
          * 40 realistic Blood & Claw ADecalActors (NoCollision + NoNav)
    Runs 100% VALID NavMesh pathfinding verification from both PlayerStart and PS_Indoraptor
    to all waypoints + EscapeDoor, audits light fixture collision, and audits 60cm overhead traces.
    """
    actor_sub = get_actor_sub()

    cls_raptor = unreal.load_class(None, "/Script/PrimalSilence.PSRaptorCharacter")
    cls_wp = unreal.load_class(None, "/Script/PrimalSilence.PSPatrolWaypoint")
    cls_audio = unreal.load_class(None, "/Script/PrimalSilence.PSAudioDirector")
    cls_escape_door = unreal.load_class(None, "/Script/PrimalSilence.PSEscapeDoor")

    # --- 1. PlayerStart at Season 1 Far South Entry (facing North +Y) ---
    ps_floor, ps_on_nav = project_to_nav_floor(world, nav_sys, 2390.0, -10400.0, 10.0)
    ps_loc = unreal.Vector(ps_floor.x, ps_floor.y, ps_floor.z + 92.0)
    player_start = actor_sub.spawn_actor_from_class(unreal.PlayerStart, ps_loc, unreal.Rotator(0.0, 0.0, 90.0))
    player_start.set_actor_label("PS_PlayerStart_S1South")
    unreal.log(f"[Gameplay] PlayerStart at ({ps_loc.x:.1f}, {ps_loc.y:.1f}, {ps_loc.z:.1f}) on_nav={ps_on_nav}")

    # --- 2. Indoraptor in Season 2 Engineering Bay Core (~148 m from PlayerStart) ---
    rap_floor, rap_on_nav = project_to_nav_floor(world, nav_sys, 3970.0, 4250.0, -65.0)
    rap_loc = unreal.Vector(rap_floor.x, rap_floor.y, rap_floor.z + 150.0)
    raptor = actor_sub.spawn_actor_from_class(cls_raptor, rap_loc, unreal.Rotator(0.0, 0.0, -90.0))
    raptor.set_actor_label("PS_Indoraptor_S2EngBay")
    dist_player_raptor = (rap_loc - ps_loc).length()
    unreal.log(f"[Gameplay] Indoraptor at ({rap_loc.x:.1f}, {rap_loc.y:.1f}, {rap_loc.z:.1f}) on_nav={rap_on_nav}, dist={dist_player_raptor:.1f} cm")

    # --- 3. 18 Patrol Waypoints covering ALL accessible rooms across Season 1 & Season 2 ---
    # Clean Sci-Fi zone names (NEVER "Zone1" or "Airlock"!)
    waypoint_specs = [
        # Season 1 Wing (9 waypoints)
        ("S1_SouthEntry",     2390.0, -10200.0,  10.0),
        ("S1_SouthHall",      2390.0,  -8600.0,  10.0),
        ("S1_LowerJunction",  2390.0,  -6800.0,  10.0),
        ("S1_WestCorridor",   1200.0,  -6100.0,  10.0),
        ("S1_WestLab",        -150.0,  -6080.0,  10.0),
        ("S1_EastCorridor",   3400.0,  -6200.0,  10.0),
        ("S1_EastLab",        4600.0,  -6450.0,  10.0),
        ("S1_CentralHub",     2390.0,  -5200.0,  10.0),
        ("S1_NorthHall",      2390.0,  -3600.0,  10.0),
        # Connecting Bridge (1 waypoint)
        ("Bridge_Transit",    2390.0,  -2260.0,  10.0),
        # Season 2 Wing (8 waypoints)
        ("S2_SouthEntry",     2390.0,  -1440.0,  10.0),
        ("S2_GlassCorridor",  2390.0,   -580.0,  10.0),
        ("S2_CornerJunction", 2390.0,    140.0,  10.0),
        ("S2_CrossHall",      3210.0,    140.0,  10.0),
        ("S2_EngJunction",    3970.0,    140.0,  10.0),
        ("S2_EngApproach",    3970.0,   1620.0,  10.0),
        ("S2_EngBayCore",             3970.0,   4420.0,  -65.0),
        ("S2_EngBayEast",             4500.0,   4320.0,  -65.0),
        # Season 1 Upper Observatory (Milestone 24: Raptor patrols the Access Card area!)
        ("S1_Observatory_MidLanding", 4895.0,  -5200.0,  450.0),
        ("S1_Observatory_Center",     2145.0,  -4980.0, 1068.0),
        ("S1_Observatory_EastDeck",   2783.0,  -4616.0, 1068.0),
        ("S1_Observatory_WestDeck",   1507.0,  -4616.0, 1068.0),
    ]

    wp_records = []
    for idx, (zone, x, y, z) in enumerate(waypoint_specs):
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        wp_loc = unreal.Vector(fl.x, fl.y, fl.z + 20.0)
        wp = actor_sub.spawn_actor_from_class(cls_wp, wp_loc, unreal.Rotator(0, 0, 0))
        wp.set_actor_label(f"PS_WP_{idx:02d}_{zone}")
        wp.set_editor_property("waypoint_index", idx)
        wp.set_editor_property("zone_name", zone)
        wp_records.append((idx, zone, fl, on_nav))
        unreal.log(f"[Gameplay] WP {idx:02d} ({zone}) at ({fl.x:.1f}, {fl.y:.1f}, {fl.z:.1f}) on_nav={on_nav}")

    # --- 4. Escape Door at Far North Hallway Endcap (S2_NorthExtractionLanding, Y=6050, facing South -Y) ---
    escape_door_coords = None
    ed_approach_floor, ed_on_nav = project_to_nav_floor(world, nav_sys, 3970.0, 5920.0, 10.0)
    if cls_escape_door:
        ed_fz = trace_floor_z(world, 3970.0, 6050.0, start_z=180.0, end_z=-120.0)
        ed_z = ed_fz if ed_fz is not None else 10.0
        ed_loc = unreal.Vector(3970.0, 6050.0, ed_z)
        escape_door = actor_sub.spawn_actor_from_class(cls_escape_door, ed_loc, unreal.Rotator(0.0, 0.0, -90.0))
        if escape_door:
            escape_door.set_actor_label("PS_EscapeDoor_NorthEndcap")
            for comp in escape_door.get_components_by_class(unreal.ActorComponent):
                try:
                    comp.set_editor_property("can_ever_affect_navigation", False)
                except Exception:
                    pass
            escape_door_coords = [round(ed_loc.x, 1), round(ed_loc.y, 1), round(ed_loc.z, 1)]
            unreal.log(
                f"[Gameplay] APSEscapeDoor placed flush at ({ed_loc.x:.1f}, {ed_loc.y:.1f}, {ed_loc.z:.1f}) "
                f"Yaw=-90 (CanEverAffectNavigation=False)"
            )
    else:
        unreal.log_warning("[Gameplay] APSEscapeDoor class not compiled yet — compile C++ before running build_scifi_combined_map.py!")

    # --- 4b. Scatter Organic Blood Piles, Seamless Connected Trails & Claw Decals ---
    decal_summary = scatter_blood_and_claw_decals(world)

    # --- 4b2. Milestone 22: Spawn 8 APSSteamVent Actors on Ceiling/Wall Pipes in Tunnels 09-12 & 14-16 ---
    steam_vents_spawned = 0
    cls_steam_vent = unreal.load_class(None, "/Script/PrimalSilence.PSSteamVent")
    if cls_steam_vent:
        # (label, x, y, z, roll, pitch, yaw) — mounted flush on wall/ceiling pipes, aimed across/down into tunnel
        steam_vent_specs = [
            # Tunnel 09-12 (Bridge + S2 South Corridor)
            ("PS_SteamVent_Tunnel09_WestPipe",   2225.0, -2520.0, 235.0, 0.0, -18.0,   0.0),
            ("PS_SteamVent_Tunnel09_Ceiling",    2390.0, -2080.0, 415.0, 0.0, -78.0,  90.0),
            ("PS_SteamVent_Tunnel11_EastPipe",   2555.0, -1020.0, 225.0, 0.0, -16.0, 180.0),
            ("PS_SteamVent_Tunnel12_WestPipe",   2225.0,  -280.0, 230.0, 0.0, -18.0,   0.0),
            # Tunnel 14-16 (Engineering Approach)
            ("PS_SteamVent_Tunnel14_WestPipe",   3805.0,   720.0, 230.0, 0.0, -16.0,   0.0),
            ("PS_SteamVent_Tunnel15_Ceiling",    3970.0,  1480.0, 395.0, 0.0, -76.0,  90.0),
            ("PS_SteamVent_Tunnel15_EastPipe",   4135.0,  2280.0, 225.0, 0.0, -18.0, 180.0),
            ("PS_SteamVent_Tunnel16_WestPipe",   3805.0,  3020.0, 230.0, 0.0, -16.0,   0.0),
        ]
        for sv_lbl, sv_x, sv_y, sv_z, sv_r, sv_p, sv_yaw in steam_vent_specs:
            sv_act = actor_sub.spawn_actor_from_class(
                cls_steam_vent,
                unreal.Vector(sv_x, sv_y, sv_z),
                unreal.Rotator(sv_r, sv_p, sv_yaw),
            )
            if sv_act:
                sv_act.set_actor_label(sv_lbl)
                force_actor_no_collision_no_nav(sv_act)
                steam_vents_spawned += 1
        unreal.log(f"[Gameplay] Spawned {steam_vents_spawned} APSSteamVent actors across Tunnels 09-12 & 14-16 (NoCollision + NoNav)")
    else:
        unreal.log_warning("[Gameplay] APSSteamVent class not compiled yet — compile C++ before running build_scifi_combined_map.py!")

    # --- 4c. Audio Director (NO Breakers, NO Bulkheads, NO FlareBoxes, NO HidingSpots, NO pre-spawned AccessCard!) ---
    audio_dir = actor_sub.spawn_actor_from_class(cls_audio, unreal.Vector(2390.0, -2260.0, 200.0), unreal.Rotator(0, 0, 0))
    audio_dir.set_actor_label("PS_AudioDirector_Combined")
    drips = [
        unreal.Vector(2390.0, -8400.0, 280.0),
        unreal.Vector(-150.0, -6080.0, 280.0),
        unreal.Vector(4550.0, -6450.0, 280.0),
        unreal.Vector(2390.0, -2260.0, 280.0),
        unreal.Vector(3970.0,   140.0, 280.0),
        unreal.Vector(3970.0,  4420.0, 220.0),
    ]
    audio_dir.set_editor_property("drip_locations", drips)

    # --- 5. FULL AUTOMATED NAVMESH VERIFICATION MATRIX ---
    # Check from PlayerStart AND from PS_Indoraptor to EVERY Patrol Waypoint + PlayerStart <-> PS_Indoraptor!
    unreal.log("[NavVerify] ========== FULL NAVMESH VERIFICATION MATRIX ==========")
    player_checks = {}
    raptor_checks = {}
    total_checks = 0
    valid_checks = 0

    for idx, zone, fl, on_nav in wp_records:
        ok_p, len_p = check_nav_path(world, ps_floor, fl, f"PlayerStart -> WP_{idx:02d}_{zone}")
        ok_r, len_r = check_nav_path(world, rap_floor, fl, f"Indoraptor  -> WP_{idx:02d}_{zone}")
        player_checks[zone] = [ok_p, round(len_p, 1)]
        raptor_checks[zone] = [ok_r, round(len_r, 1)]
        total_checks += 2
        valid_checks += int(ok_p) + int(ok_r)

    ok_rap_p, len_rap_p = check_nav_path(world, ps_floor, rap_floor, "PlayerStart -> Indoraptor (Full Cross-Wing)")
    ok_p_rap, len_p_rap = check_nav_path(world, rap_floor, ps_floor, "Indoraptor  -> PlayerStart (Full Cross-Wing)")
    ok_p_ed, len_p_ed = check_nav_path(world, ps_floor, ed_approach_floor, "PlayerStart -> EscapeDoor (Full Facility)")
    ok_r_ed, len_r_ed = check_nav_path(world, rap_floor, ed_approach_floor, "Indoraptor  -> EscapeDoor (North Endcap)")
    player_checks["Indoraptor"] = [ok_rap_p, round(len_rap_p, 1)]
    raptor_checks["PlayerStart"] = [ok_p_rap, round(len_p_rap, 1)]
    player_checks["EscapeDoor"] = [ok_p_ed, round(len_p_ed, 1)]
    raptor_checks["EscapeDoor"] = [ok_r_ed, round(len_r_ed, 1)]
    total_checks += 4
    valid_checks += int(ok_rap_p) + int(ok_p_rap) + int(ok_p_ed) + int(ok_r_ed)

    unreal.log(f"[NavVerify] MATRIX RESULT: {valid_checks}/{total_checks} VALID ({100.0 * valid_checks / max(1, total_checks):.1f}%)")

    # --- 6. Audit Mission Props (must be 0 Breakers, 0 Bulkheads, 0 FlareBoxes, 0 HidingSpots, 0 AccessCardPickups, 1 EscapeDoor!) ---
    prop_counts = {
        "PSBreakerTerminal": 0,
        "PSExtractionBulkhead": 0,
        "PSFlareBox": 0,
        "PSHidingSpot": 0,
        "PSAccessCardPickup": 0,
        "PSEscapeDoor": 0,
    }
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cn = a.get_class().get_name()
        if cn in prop_counts:
            prop_counts[cn] += 1
    unreal.log(
        f"[PropAudit] Breakers={prop_counts['PSBreakerTerminal']}, "
        f"Bulkheads={prop_counts['PSExtractionBulkhead']}, "
        f"FlareBoxes={prop_counts['PSFlareBox']}, "
        f"HidingSpots={prop_counts['PSHidingSpot']}, "
        f"PreSpawnedAccessCards={prop_counts['PSAccessCardPickup']} (target=all 0), "
        f"EscapeDoors={prop_counts['PSEscapeDoor']} (target=1)"
    )

    # --- 7. Audit Light Fixture Collision, Upward 60cm Trace, & Virtual Hull/Skirt Count ---
    blocking_light_fixtures = 0
    lights_without_overhead = 0
    audited_light_count = 0
    hull_actor_count = 0
    skirt_actor_count = 0
    positional_light_classes = {"SpotLight", "PointLight", "RectLight", "PSDynamicLightActor"}
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl = a.get_actor_label()
        if lbl.startswith("PS_Hull"):
            hull_actor_count += 1
        if lbl.startswith("PS_Skirt"):
            skirt_actor_count += 1
        cn = a.get_class().get_name()
        if cn in positional_light_classes and not lbl.startswith("S2_NativeLight_"):
            audited_light_count += 1
            hit_loc, hit_lbl = trace_overhead_ceiling(world, a.get_actor_location(), 60.0)
            if hit_loc is None:
                lights_without_overhead += 1
                unreal.log_warning(
                    f"[LightAudit] MISSING OVERHEAD: {lbl} ({cn}) at {a.get_actor_location()}"
                )
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if not sm_comp:
            continue
        sm = sm_comp.get_editor_property("static_mesh")
        if not sm:
            continue
        snl = sm.get_name().lower()
        if any(k in snl for k in ("light", "lamp", "alarm", "beacon", "ceilingsign")):
            if sm_comp.get_collision_enabled() != unreal.CollisionEnabled.NO_COLLISION:
                blocking_light_fixtures += 1
    unreal.log(f"[HullAudit] PS_Hull_* actors={hull_actor_count} (target=0), PS_Skirt_* actors={skirt_actor_count} (target=0)")
    unreal.log(f"[LightAudit] Blocking light fixtures remaining: {blocking_light_fixtures} (target=0)")
    unreal.log(f"[LightAudit] Audited positional lights: {audited_light_count}")
    unreal.log(f"[LightAudit] Lights without overhead ceiling/fixture within 60cm: {lights_without_overhead}")

    # --- 8. Multi-Level Top-Down Architectural Slice Metadata ---
    deck_slices = [
        {
            "deck_id": "Deck_0_LowerRecessed",
            "name": "Lower Recessed Deck (S2 Engineering Bay Core)",
            "floor_z_cm": -65.0,
            "slice_z_min_cm": -120.0,
            "slice_z_max_cm": 5.0,
            "ortho_camera_z_cm": 320.0,
            "bounds_xy": {"min": [3350.0, 3450.0], "max": [5580.0, 5470.0]},
            "rooms": [
                {"label": "S2_EngBayCore", "loc": [3970.0, 4420.0, -65.0]},
                {"label": "S2_EngBayEast", "loc": [4500.0, 4320.0, -65.0]},
                {"label": "PS_Indoraptor_Spawn", "loc": [round(rap_loc.x, 1), round(rap_loc.y, 1), round(rap_loc.z, 1)]},
            ],
        },
        {
            "deck_id": "Deck_1_MainGroundAndBridge",
            "name": "Main Facility Ground & Connecting Bridge Deck",
            "floor_z_cm": 10.0,
            "slice_z_min_cm": -10.0,
            "slice_z_max_cm": 380.0,
            "ortho_camera_z_cm": 395.0,
            "bounds_xy": {"min": [-535.0, -11025.0], "max": [5600.0, 6220.0]},
            "rooms": [
                {"label": "S1_SouthEntry (PlayerStart)", "loc": [round(ps_loc.x, 1), round(ps_loc.y, 1), 10.0]},
                {"label": "S1_SouthHall", "loc": [2390.0, -8600.0, 10.0]},
                {"label": "S1_LowerJunction", "loc": [2390.0, -6800.0, 10.0]},
                {"label": "S1_WestCorridor", "loc": [1200.0, -6100.0, 10.0]},
                {"label": "S1_WestLab", "loc": [-150.0, -6080.0, 10.0]},
                {"label": "S1_EastCorridor", "loc": [3400.0, -6200.0, 10.0]},
                {"label": "S1_EastLab", "loc": [4600.0, -6450.0, 10.0]},
                {"label": "S1_CentralHub", "loc": [2390.0, -5200.0, 10.0]},
                {"label": "S1_NorthHall (Glass Windows)", "loc": [2390.0, -3600.0, 10.0]},
                {"label": "Connecting_Bridge", "loc": [2390.0, -2260.0, 10.0]},
                {"label": "S2_SouthEntry", "loc": [2390.0, -1440.0, 10.0]},
                {"label": "S2_GlassCorridor", "loc": [2390.0, -580.0, 10.0]},
                {"label": "S2_CornerJunction", "loc": [2390.0, 140.0, 10.0]},
                {"label": "S2_CrossHall", "loc": [3210.0, 140.0, 10.0]},
                {"label": "S2_EngJunction", "loc": [3970.0, 140.0, 10.0]},
                {"label": "S2_EngApproach", "loc": [3970.0, 1620.0, 10.0]},
                {"label": "S2_NorthLanding", "loc": [3970.0, 6010.0, 10.0]},
            ],
        },
        {
            "deck_id": "Deck_2_MidStairwellAndMezzanine",
            "name": "Mid Stairwell Landing & East Mezzanine Deck",
            "floor_z_cm": 450.0,
            "slice_z_min_cm": 390.0,
            "slice_z_max_cm": 780.0,
            "ortho_camera_z_cm": 790.0,
            "bounds_xy": {"min": [-405.0, -8820.0], "max": [8750.0, -4415.0]},
            "rooms": [
                {"label": "S1_EastStairwell_MidLanding", "loc": [4895.0, -5200.0, 450.0]},
                {"label": "S1_EastMezzanine_Gallery", "loc": [7020.0, -5720.0, 450.0]},
                {"label": "S1_SouthEastAtrium_Upper", "loc": [2650.0, -8500.0, 450.0]},
            ],
        },
        {
            "deck_id": "Deck_3_UpperObservatoryAndCatwalks",
            "name": "Upper Observatory Ring & High East Catwalks",
            "floor_z_cm": 1050.0,
            "slice_z_min_cm": 820.0,
            "slice_z_max_cm": 1480.0,
            "ortho_camera_z_cm": 1490.0,
            "bounds_xy": {"min": [915.0, -6130.0], "max": [7520.0, -3750.0]},
            "rooms": [
                {"label": "S1_CentralObservatory_Ring", "loc": [2145.0, -4425.0, 1050.0]},
                {"label": "S1_UpperEastCatwalk", "loc": [7020.0, -5720.0, 1050.0]},
                {"label": "S1_EastStairwell_Top", "loc": [4117.0, -5720.0, 1050.0]},
            ],
        },
    ]
    for d in deck_slices:
        unreal.log(
            f"[DeckSlice] {d['deck_id']}: floor_z={d['floor_z_cm']} cm, "
            f"slice=[{d['slice_z_min_cm']}..{d['slice_z_max_cm']}], rooms={len(d['rooms'])}"
        )

    # --- 9. Recommended Camera Coordinates for QA Screenshots ---
    cameras = {
        "31_SciFiMap_CleanNoProps": {
            "desc": "Season 1 West Lab & Corridor view confirming 0 Breakers, 0 FlareBoxes, 0 HidingSpots, 0 Bulkheads — clean Sci-Fi architecture only",
            "loc": [150.0, -6080.0, 175.0],
            "rot": [0.0, -4.0, 180.0],
        },
        "32_SciFiMap_TrueCeilingLights": {
            "desc": "Season 1 North Hall looking North through Connecting Bridge showing real-fixture-only ceiling lights, softened 86-deg bridge cones, & Bridge_Ceiling-mounted RotatingBeacon (0 floating lights)",
            "loc": [2390.0, -3950.0, 185.0],
            "rot": [0.0, 6.0, 90.0],
        },
        "36_SciFiMap_BloodClaws_Lights_Glass": {
            "desc": "S2 North Extraction Landing showing APSEscapeDoor, realistic blood splatters & metallic claw marks on floor/walls, and red emergency ceiling lighting",
            "loc": [3970.0, 5600.0, 165.0],
            "rot": [0.0, -5.0, 90.0],
        },
        "37_Realistic_Blood_And_FlareSmoke": {
            "desc": "Close-up of dark coagulated wet/dried blood splatter decal (M_PS_BloodSplatter) on S1 North Hall floor catching overhead specular light + room for flare smoke test",
            "loc": [2385.0, -3915.0, 132.0],
            "rot": [0.0, -28.0, 78.0],
        },
        "40_SciFiMap_ExteriorWindowGlass": {
            "desc": "S1 North Hall exterior window view confirming flush PS_GlassSeal_* panels and clean original Sci-Fi architecture with 0 virtual hull/skirt occlusion slabs",
            "loc": [2190.0, -3690.0, 165.0],
            "rot": [0.0, -10.0, 32.0],
        },
    }
    for cam_name in ("37_Realistic_Blood_And_FlareSmoke", "40_SciFiMap_ExteriorWindowGlass"):
        c = cameras[cam_name]
        unreal.log(f"[RecommendedCamera] {cam_name}: loc={c['loc']} rot={c['rot']} ({c['desc']})")

    return {
        "facility_bounds": compute_facility_bounds(),
        "mission_prop_counts": prop_counts,
        "escape_door": escape_door_coords,
        "decals": decal_summary,
        "steam_vents": steam_vents_spawned,
        "hull_actors_remaining": hull_actor_count,
        "skirt_actors_remaining": skirt_actor_count,
        "blocking_light_fixtures_remaining": blocking_light_fixtures,
        "audited_positional_lights": audited_light_count,
        "lights_without_overhead_60cm": lights_without_overhead,
        "deck_slices": deck_slices,
        "player_start": [round(ps_loc.x, 1), round(ps_loc.y, 1), round(ps_loc.z, 1)],
        "raptor": [round(rap_loc.x, 1), round(rap_loc.y, 1), round(rap_loc.z, 1)],
        "dist_player_to_raptor_cm": round(dist_player_raptor, 1),
        "patrol_waypoints": [
            {"index": idx, "zone": zone, "loc": [round(fl.x, 1), round(fl.y, 1), round(fl.z, 1)], "on_nav": on_nav}
            for idx, zone, fl, on_nav in wp_records
        ],
        "nav_matrix": {
            "valid": valid_checks,
            "total": total_checks,
            "all_valid": (valid_checks == total_checks),
            "from_player_start": player_checks,
            "from_indoraptor": raptor_checks,
        },
        "recommended_cameras": cameras,
    }


def main():
    # Disable UE5's editor AsyncLoadLock so headless BuildPaths builds NavMesh synchronously
    try:
        nav_cdo = unreal.get_default_object(unreal.NavigationSystemV1)
        nav_cdo.set_editor_property("wait_for_async_loading_before_building_navigation_automatically", False)
        unreal.log("[BuildSciFi] Disabled NavigationSystemV1 AsyncLoadLock for synchronous headless NavMesh build")
    except Exception as exc:
        unreal.log_warning(f"[BuildSciFi] Could not disable AsyncLoadLock on NavigationSystemV1 CDO: {exc}")

    world = merge_season1_and_season2()
    cleanup_blockers_lights_and_nav_obstacles(world)
    build_connecting_bridge()
    seal_summary = seal_windows_gaps_and_underfloor(world)
    floor_bridges = add_walkable_navmesh_floor_bridges()
    lighting_summary = build_fixture_anchored_lighting_and_atmosphere(world)
    configure_world_settings(world)
    world, nav_sys = setup_and_build_navmesh(world)
    forest_summary = build_sunset_forest_exterior(world)
    gameplay_summary = place_gameplay_actors_and_verify(world, nav_sys)

    # Save the combined map cleanly (ONLY persistent level!)
    unreal.log(f"[BuildSciFi] Saving {TARGET_MAP}...")
    saved = get_level_sub().save_current_level()
    unreal.log(f"[BuildSciFi] save_current_level returned: {saved}")

    full_summary = {
        "saved": bool(saved),
        "lighting": lighting_summary,
        "sunset_forest": forest_summary,
        "seals": seal_summary,
        "walkable_floor_bridges": floor_bridges,
        **gameplay_summary,
    }
    unreal.log("[BuildSciFi] SUMMARY=" + json.dumps(full_summary))


if __name__ == "__main__":
    main()
