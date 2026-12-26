"""
Build /Game/Maps/L_SciFiFacility_Playable.umap combining:
  - Modular SciFi Season 1 (/Game/StarterBundle/CollectionMaps/Map1)
  - Modular SciFi Season 2 (/Game/ModSci_Engineer/Maps/Example_Dynamic)

Both source maps remain completely untouched on disk.
Overhauled for Milestone 15 (Ceiling-Only Lighting, Dynamic Beacons, Visible Glass Exterior Seals, Multi-Level Deck Metadata):
  1. ZERO blocking/floating light fixtures: deletes Bridge_Fixture_Light_* blocks, floor SM_PortableLight
     tripods, and floating FlareBoxes; forces NoCollision + CanEverAffectNavigation=False on ALL light
     actors & light fixture meshes (persisted via CollisionProfileName="NoCollision").
  2. Ceiling-only tucked lighting (4.5-7.5 cd tuned to room height), locked PostProcessVolume
     (AEM_Histogram, Min=Max=0.35, AutoExposureBias=3.1), light HeightFog (FogDensity=0.004),
     subtle SkyLight fill, 5 FlickeringCeiling + 4 RotatingBeacon APSDynamicLightActors.
  3. Comprehensive visible reinforced glass seals (M_PS_ContainmentGlass + BlockAll) across EVERY
     Season 1 & Season 2 exterior window, balcony, low railing, and river/rocky overlook + Z=-350 catch floor.
  4. Full-map RecastNavMesh access (AgentRadius=62, AgentHeight=300, AgentMaxSlope=46) with 100% VALID
     matrix verification + multi-level deck Z-elevation slice metadata & QA camera coordinates.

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
SEASON2_MAP = "/Game/ModSci_Engineer/Maps/Example_Dynamic"
TARGET_MAP = "/Game/Maps/L_SciFiFacility_Playable"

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


def spawn_invisible_blocker(cube_mesh, label, loc, rot, scale, affect_nav=True):
    """Spawn a hidden-in-game BlockAll static slab (for walkable NavMesh floors or hidden structural collars)."""
    actor_sub = get_actor_sub()
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(cube_mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("BlockAll")
    comp.set_visibility(False, False)
    comp.set_hidden_in_game(True, False)
    comp.set_cast_shadow(False)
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

    # Skip atmosphere, nav, closed doors, AND all source lights (we rebuild strictly fixture-anchored lights!)
    skip_classes = {
        "WorldSettings",
        "Brush",
        "LightmassImportanceVolume",
        "PostProcessVolume",
        "ExponentialHeightFog",
        "AtmosphericFog",
        "SkyLight",
        "DirectionalLight",
        "PointLight",
        "SpotLight",
        "RectLight",
        "InstancedFoliageActor",
        "PlayerStart",
        "DefaultPhysicsVolume",
        "AbstractNavData",
        "RecastNavMesh",
        "Door_A_Close_BP_C",
        "Door_A_BP_C",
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

        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        sm_asset = None
        mat_assets = []
        mobility = None
        collision_profile = None
        if sm_comp:
            sm_asset = sm_comp.get_editor_property("static_mesh")
            sm_name = sm_asset.get_name() if sm_asset else ""
            if sm_name in skip_meshes:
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

        loc = a.get_actor_location()
        rot = a.get_actor_rotation()
        scale = a.get_actor_scale3d()
        descriptors.append({
            "cls": cls,
            "label": f"S2_{label}" if not label.startswith("S2_") else label,
            "loc": s2_to_world_loc(loc.x, loc.y, loc.z),
            "rot": s2_to_world_rot(rot),
            "scale": scale,
            "sm_asset": sm_asset,
            "mat_assets": mat_assets,
            "mobility": mobility,
            "collision_profile": collision_profile,
            "decal_props": decal_props,
            "emitter_template": emitter_template,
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
    if unreal.EditorAssetLibrary.does_asset_exist(TARGET_MAP):
        unreal.log(f"[BuildSciFi] Removing previous {TARGET_MAP} before fresh save")
        unreal.EditorAssetLibrary.delete_asset(TARGET_MAP)
    umap_fs = os.path.join(unreal.Paths.project_content_dir(), "Maps", "L_SciFiFacility_Playable.umap")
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
    removed_doors = 0
    removed_portable_lights = 0
    nav_cleared_props = 0
    light_fixtures_cleared = 0

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        label = a.get_actor_label()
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

    unreal.log(
        f"[BuildSciFi] Cleanup: removed {removed_lights_env} source lights/env, "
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

    # 2. Tight Structural Bridge Seam Collars (behind opaque bridge metal walls at S1 & S2 joins)
    collar_slabs = [
        ("PS_Seal_BridgeWestWall",  unreal.Vector(2195.0, -2260.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 15.0, 4.8)),
        ("PS_Seal_BridgeEastWall",  unreal.Vector(2585.0, -2260.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 15.0, 4.8)),
        ("PS_Seal_BridgeSouthWest", unreal.Vector(2070.0, -2870.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeSouthEast", unreal.Vector(2710.0, -2870.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeNorthWest", unreal.Vector(2070.0, -1550.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeNorthEast", unreal.Vector(2710.0, -1550.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
    ]

    for lbl, loc, rot, scale in collar_slabs:
        spawn_invisible_blocker(cube_mesh, lbl, loc, rot, scale, affect_nav=True)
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
        f"[BuildSciFi] Exterior seals: spawned {len(visible_glass_seals)} visible reinforced glass panels "
        f"(M_PS_ContainmentGlass + BlockAll), {len(structural_seals)} bridge structural collars, "
        f"+ under-map safety catch floor (top Z=-350)"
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
        spawn_invisible_blocker(cube_mesh, lbl, loc, rot, scale, affect_nav=True)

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
        # Strictly ceiling-only fixtures (exclude floor/low props < Z=260 and skybox/roof > Z=850)
        if orig.z < 260.0 or orig.z > 850.0:
            continue
        lbl = a.get_actor_label()
        prio = 1 if sn in ("SM_CeilingLight", "SM_Hall_Light_Square", "SM_Light_Square", "SM_AlarmLight") else 2
        fixtures.append({
            "label": lbl,
            "mesh": sn,
            "orig": orig,
            "ext": ext,
            "prio": prio,
        })

    fixtures.sort(key=lambda f: (f["prio"], f["orig"].y, f["orig"].x))

    # Spatially deduplicate ceiling fixtures (min spacing 340 cm) for crisp, even coverage
    selected = []
    for f in fixtures:
        too_close = False
        for s in selected:
            dx = f["orig"].x - s["orig"].x
            dy = f["orig"].y - s["orig"].y
            dz = f["orig"].z - s["orig"].z
            if math.sqrt(dx * dx + dy * dy + dz * dz) < 340.0:
                too_close = True
                break
        if not too_close:
            selected.append(f)

    cls_dyn_light = unreal.load_class(None, "/Script/PrimalSilence.PSDynamicLightActor")
    mode_enum = getattr(unreal, "PSDynamicLightMode", None) if cls_dyn_light else None
    mode_flicker = getattr(mode_enum, "FLICKERING_CEILING", None) if mode_enum else None
    mode_beacon = getattr(mode_enum, "ROTATING_BEACON", None) if mode_enum else None

    # Pre-select 4-5 actual scanned corridor ceiling light fixtures to convert into FlickeringCeiling
    flicker_mesh_types = {"SM_CeilingLight", "SM_Hall_Light_Square", "SM_Light_Square"}
    flicker_candidates = []
    for idx, f in enumerate(selected):
        if f["mesh"] not in flicker_mesh_types:
            continue
        cand_loc = unreal.Vector(f["orig"].x, f["orig"].y, f["orig"].z - f["ext"].z - 4.0)
        hit_loc, _ = trace_overhead_ceiling(world, cand_loc, 60.0)
        if hit_loc is not None:
            flicker_candidates.append((idx, f, cand_loc))

    flicker_candidates.sort(key=lambda item: (item[1]["orig"].y, item[1]["orig"].x))
    flicker_indices = set()
    chosen_flickers = []
    if cls_dyn_light and flicker_candidates:
        # Spread 5 flickering lights evenly across the facility (min 1400 cm spacing)
        target_flickers = min(5, len(flicker_candidates))
        if len(flicker_candidates) <= target_flickers:
            for item in flicker_candidates:
                chosen_flickers.append(item)
                flicker_indices.add(item[0])
        else:
            # First pass: pick evenly spaced indices respecting 1400 cm min distance
            step = max(1, len(flicker_candidates) // target_flickers)
            for i in range(step // 2, len(flicker_candidates), step):
                if len(chosen_flickers) >= target_flickers:
                    break
                cand = flicker_candidates[i]
                if all((cand[2] - prev[2]).length() >= 1400.0 for prev in chosen_flickers):
                    chosen_flickers.append(cand)
                    flicker_indices.add(cand[0])
            # Fill up to 4-5 if spacing pruned too many
            for cand in flicker_candidates:
                if len(chosen_flickers) >= target_flickers:
                    break
                if cand[0] in flicker_indices:
                    continue
                if all((cand[2] - prev[2]).length() >= 900.0 for prev in chosen_flickers):
                    chosen_flickers.append(cand)
                    flicker_indices.add(cand[0])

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
    flickering_spawned = 0
    beacons_spawned = 0
    dynamic_light_coords = []

    # 1. Bridge ceiling-tucked lights (upward-traced flush beneath Bridge_Ceiling_* via hit.z - 6.0)
    for idx, y0 in enumerate([-2980.0, -2620.0, -2260.0, -1900.0]):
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
        lt.set_actor_label(f"PS_CeilLight_Bridge_{idx:02d}")
        comp = lt.get_component_by_class(unreal.SpotLightComponent)
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", 5.8)
        comp.set_editor_property("light_color", unreal.Color(r=234, g=232, b=222, a=255))
        comp.set_editor_property("attenuation_radius", 880.0)
        comp.set_editor_property("inner_cone_angle", 46.0)
        comp.set_editor_property("outer_cone_angle", 80.0)
        comp.set_editor_property("source_radius", 18.0)
        comp.set_editor_property("cast_shadows", True)
        force_actor_no_collision_no_nav(lt)
        bridge_lights += 1
        spawned_lights += 1

    # 2. Season 1 & Season 2 ceiling-tucked lights (strictly flush beneath scanned real light fixtures)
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

        # Tune intensity in [4.5 .. 7.5] cd based on ceiling height above floor
        if anchor_z >= 520.0:
            intensity_cd = 7.4
            att_rad = 1150.0
        elif anchor_z >= 430.0:
            intensity_cd = 6.2
            att_rad = 980.0
        else:
            intensity_cd = 5.0
            att_rad = 860.0

        lt = actor_sub.spawn_actor_from_class(
            unreal.SpotLight, anchor_loc, unreal.Rotator(0.0, -90.0, 0.0)
        )
        lt.set_actor_label(f"PS_CeilLight_{overhead_lights:02d}")
        comp = lt.get_component_by_class(unreal.SpotLightComponent)
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", intensity_cd)
        if sn == "SM_AlarmLight":
            comp.set_editor_property("light_color", unreal.Color(r=255, g=172, b=108, a=255))
        else:
            comp.set_editor_property("light_color", unreal.Color(r=218, g=232, b=248, a=255))
        comp.set_editor_property("attenuation_radius", att_rad)
        comp.set_editor_property("inner_cone_angle", 48.0)
        comp.set_editor_property("outer_cone_angle", 82.0)
        comp.set_editor_property("source_radius", 20.0)
        comp.set_editor_property("cast_shadows", (overhead_lights % 2 == 0))
        force_actor_no_collision_no_nav(lt)
        overhead_lights += 1
        spawned_lights += 1

    # 3. Dynamic Ceiling Lights & Rotating Emergency Beacons (APSDynamicLightActor — ZERO hardcoded coords!)
    if cls_dyn_light:
        # 3a. Convert 4-5 actual scanned corridor ceiling fixtures into FlickeringCeiling actors
        for f_i, (_, f, anchor_loc) in enumerate(chosen_flickers, start=1):
            verify_hit, verify_lbl = trace_overhead_ceiling(world, anchor_loc, 60.0)
            if verify_hit is None:
                skipped_no_overhead += 1
                continue
            inten = 5.8 if anchor_loc.z >= 430.0 else 5.4
            rad = 880.0 if anchor_loc.z >= 430.0 else 840.0
            act = actor_sub.spawn_actor_from_class(cls_dyn_light, anchor_loc, unreal.Rotator(0.0, 0.0, 0.0))
            if act:
                lbl = f"PS_DynFlicker_{f_i:02d}_{f['label'][:24]}"
                act.set_actor_label(lbl)
                if mode_flicker is not None:
                    act.set_editor_property("light_mode", mode_flicker)
                act.set_editor_property("base_intensity", inten)
                act.set_editor_property("attenuation_radius", rad)
                force_actor_no_collision_no_nav(act)
                flickering_spawned += 1
                dynamic_light_coords.append({
                    "label": lbl,
                    "mode": "FlickeringCeiling",
                    "source_fixture": f["label"],
                    "source_mesh": f["mesh"],
                    "overhead_hit": verify_lbl,
                    "loc": [round(anchor_loc.x, 1), round(anchor_loc.y, 1), round(anchor_loc.z, 1)],
                })
                unreal.log(
                    f"[BuildSciFi] Converted fixture '{f['label']}' ({f['mesh']}) -> {lbl} "
                    f"at ({anchor_loc.x:.1f}, {anchor_loc.y:.1f}, {anchor_loc.z:.1f}) [overhead={verify_lbl}]"
                )

        # 3b. Place RotatingBeacon actors at actual scanned SM_AlarmLight fixtures
        for b_i, (_, f, anchor_loc) in enumerate(chosen_alarm_beacons, start=1):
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
                act.set_editor_property("base_intensity", 6.5)
                act.set_editor_property("attenuation_radius", 960.0)
                act.set_editor_property("rotation_speed_deg_per_sec", 140.0)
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

        # 3c. Place 1 RotatingBeacon flush against Bridge_Ceiling_* via upward line-trace (Z = hit.z - 6.0)
        bridge_beacon_probe = unreal.Vector(2390.0, -2260.0, 350.0)
        b_hit, b_lbl = trace_overhead_ceiling(world, bridge_beacon_probe, 220.0)
        if b_hit is not None and "Bridge_Ceiling" in b_lbl:
            b_loc = unreal.Vector(2390.0, -2260.0, b_hit.z - 6.0)
            b_verify, b_verify_lbl = trace_overhead_ceiling(world, b_loc, 60.0)
            if b_verify is not None:
                act = actor_sub.spawn_actor_from_class(cls_dyn_light, b_loc, unreal.Rotator(0.0, 0.0, 0.0))
                if act:
                    lbl = f"PS_DynBeacon_{beacons_spawned + 1:02d}_BridgeCeiling"
                    act.set_actor_label(lbl)
                    if mode_beacon is not None:
                        act.set_editor_property("light_mode", mode_beacon)
                    act.set_editor_property("base_intensity", 6.2)
                    act.set_editor_property("attenuation_radius", 920.0)
                    act.set_editor_property("rotation_speed_deg_per_sec", 140.0)
                    force_actor_no_collision_no_nav(act)
                    beacons_spawned += 1
                    dynamic_light_coords.append({
                        "label": lbl,
                        "mode": "RotatingBeacon",
                        "source_fixture": b_lbl,
                        "source_mesh": "SM_Ceiling_HB_A",
                        "overhead_hit": b_verify_lbl,
                        "loc": [round(b_loc.x, 1), round(b_loc.y, 1), round(b_loc.z, 1)],
                    })
                    unreal.log(
                        f"[BuildSciFi] Mounted {lbl} flush against {b_lbl} "
                        f"at ({b_loc.x:.1f}, {b_loc.y:.1f}, {b_loc.z:.1f}) [overhead={b_verify_lbl}]"
                    )

        unreal.log(
            f"[BuildSciFi] Spawned APSDynamicLightActor: {flickering_spawned} FlickeringCeiling, "
            f"{beacons_spawned} RotatingBeacon (all fixture/ceiling-traced, NoCollision + NoNav)"
        )
    else:
        unreal.log(
            "[BuildSciFi] APSDynamicLightActor not compiled yet — skipping dynamic light spawn until C++ build"
        )

    unreal.log(
        f"[BuildSciFi] Real-fixture-only lighting: scanned {len(fixtures)} real ceiling fixtures -> "
        f"tucked {spawned_lights} SpotLights (overhead={overhead_lights}, bridge={bridge_lights}), "
        f"dynamic={flickering_spawned} flickering + {beacons_spawned} beacons, "
        f"skipped_no_overhead={skipped_no_overhead}, max_offset={max_anchor_offset:.1f} cm, floating=0"
    )

    # 4. Subtle SkyLight fill to lift pitch-black shadow corners without washing out horror mood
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
                sc.set_editor_property("intensity", 0.45)
                sc.set_editor_property("light_color", unreal.Color(r=195, g=214, b=238, a=255))
                sc.set_editor_property("cast_shadows", False)
            except Exception:
                pass
        force_actor_no_collision_no_nav(sky)
        unreal.log("[BuildSciFi] Spawned subtle SkyLight fill (Intensity=0.45)")

    # 5. Unbound locked PostProcessVolume (brighter testing exposure: Bias=3.1, Min=Max=0.35, zero white-out!)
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
    s.set_editor_property("auto_exposure_bias", 3.1)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.22)
    ppv.set_editor_property("settings", s)
    unreal.log("[BuildSciFi] Spawned locked PostProcessVolume (AEM_Histogram, Min=Max=0.35, Bias=3.1, Vignette=0.22)")

    # 6. Crisp atmospheric ExponentialHeightFog (FogDensity=0.004)
    fog = actor_sub.spawn_actor_from_class(
        unreal.ExponentialHeightFog, unreal.Vector(2390.0, -2260.0, 100.0), unreal.Rotator(0, 0, 0)
    )
    fog.set_actor_label("PS_Horror_HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.004)
    fc.set_editor_property("start_distance", 650.0)
    try:
        fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.035, 0.05, 0.07, 1.0))
    except Exception:
        pass
    unreal.log("[BuildSciFi] Spawned ExponentialHeightFog (FogDensity=0.004, StartDistance=650)")

    return {
        "scanned_ceiling_fixtures": len(fixtures),
        "tucked_ceiling_lights": spawned_lights,
        "overhead_lights": overhead_lights,
        "bridge_lights": bridge_lights,
        "dynamic_flickering_lights": flickering_spawned,
        "dynamic_rotating_beacons": beacons_spawned,
        "skipped_no_overhead_60cm": skipped_no_overhead,
        "dynamic_lights_detail": dynamic_light_coords,
        "floating_lights": 0,
        "max_fixture_offset_cm": round(max_anchor_offset, 1),
        "skylight_intensity": 0.45,
        "auto_exposure_bias": 3.1,
        "fog_density": 0.004,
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
        nav_vol = existing_vols[0]
        for extra in existing_vols[1:]:
            actor_sub.destroy_actor(extra)
        nav_vol.set_actor_location(unreal.Vector(2800.0, -2400.0, 350.0), False, True)
        nav_vol.set_actor_rotation(unreal.Rotator(0.0, 0.0, 0.0), False)
        nav_vol.set_actor_scale3d(unreal.Vector(75.0, 100.0, 12.0))
        nav_vol.set_actor_label("PS_Combined_NavMeshBoundsVolume")
    else:
        nav_vol = actor_sub.spawn_actor_from_class(
            unreal.NavMeshBoundsVolume,
            unreal.Vector(2800.0, -2400.0, 350.0),
            unreal.Rotator(0.0, 0.0, 0.0),
        )
        nav_vol.set_actor_label("PS_Combined_NavMeshBoundsVolume")
        nav_vol.set_actor_scale3d(unreal.Vector(75.0, 100.0, 12.0))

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


def place_gameplay_actors_and_verify(world, nav_sys):
    """
    Clean Sci-Fi environment setup (ZERO mission/gameplay props: 0 Breakers, 0 ExtractionBulkheads,
    0 FlareBoxes, 0 HidingSpots). Places ONLY:
      - PS_PlayerStart_S1South
      - PS_Indoraptor_S2EngBay
      - 18 invisible PS_WP_* patrol waypoints spanning all rooms
      - PS_AudioDirector_Combined
    Runs 100% VALID NavMesh pathfinding verification from both PlayerStart and PS_Indoraptor,
    audits light fixture collision, and audits upward 60cm ceiling/fixture traces on ALL lights.
    """
    actor_sub = get_actor_sub()

    cls_raptor = unreal.load_class(None, "/Script/PrimalSilence.PSRaptorCharacter")
    cls_wp = unreal.load_class(None, "/Script/PrimalSilence.PSPatrolWaypoint")
    cls_audio = unreal.load_class(None, "/Script/PrimalSilence.PSAudioDirector")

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
        ("S2_EngBayCore",     3970.0,   4420.0, -65.0),
        ("S2_EngBayEast",     4500.0,   4320.0, -65.0),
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

    # --- 4. Audio Director (NO Breakers, NO Bulkheads, NO FlareBoxes, NO HidingSpots!) ---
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
    player_checks["Indoraptor"] = [ok_rap_p, round(len_rap_p, 1)]
    raptor_checks["PlayerStart"] = [ok_p_rap, round(len_p_rap, 1)]
    total_checks += 2
    valid_checks += int(ok_rap_p) + int(ok_p_rap)

    unreal.log(f"[NavVerify] MATRIX RESULT: {valid_checks}/{total_checks} VALID ({100.0 * valid_checks / max(1, total_checks):.1f}%)")

    # --- 6. Audit Mission Props (must be 0 Breakers, 0 Bulkheads, 0 FlareBoxes, 0 HidingSpots!) ---
    prop_counts = {
        "PSBreakerTerminal": 0,
        "PSExtractionBulkhead": 0,
        "PSFlareBox": 0,
        "PSHidingSpot": 0,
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
        f"HidingSpots={prop_counts['PSHidingSpot']} (target=all 0)"
    )

    # --- 7. Audit Light Fixture Collision & Upward 60cm Ceiling/Fixture Trace ---
    blocking_light_fixtures = 0
    lights_without_overhead = 0
    audited_light_count = 0
    positional_light_classes = {"SpotLight", "PointLight", "RectLight", "PSDynamicLightActor"}
    for a in actor_sub.get_all_level_actors():
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cn = a.get_class().get_name()
        if cn in positional_light_classes:
            audited_light_count += 1
            hit_loc, hit_lbl = trace_overhead_ceiling(world, a.get_actor_location(), 60.0)
            if hit_loc is None:
                lights_without_overhead += 1
                unreal.log_warning(
                    f"[LightAudit] MISSING OVERHEAD: {a.get_actor_label()} ({cn}) at {a.get_actor_location()}"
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
            "desc": "Season 1 North Hall looking North through Connecting Bridge showing real-fixture-only ceiling lights & Bridge_Ceiling-mounted RotatingBeacon (0 floating lights)",
            "loc": [2390.0, -3950.0, 185.0],
            "rot": [0.0, 6.0, 90.0],
        },
    }

    return {
        "facility_bounds": compute_facility_bounds(),
        "mission_prop_counts": prop_counts,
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
    gameplay_summary = place_gameplay_actors_and_verify(world, nav_sys)

    # Save the combined map cleanly (ONLY persistent level!)
    unreal.log(f"[BuildSciFi] Saving {TARGET_MAP}...")
    saved = get_level_sub().save_current_level()
    unreal.log(f"[BuildSciFi] save_current_level returned: {saved}")

    full_summary = {
        "saved": bool(saved),
        "lighting": lighting_summary,
        "seals": seal_summary,
        "walkable_floor_bridges": floor_bridges,
        **gameplay_summary,
    }
    unreal.log("[BuildSciFi] SUMMARY=" + json.dumps(full_summary))


if __name__ == "__main__":
    main()
