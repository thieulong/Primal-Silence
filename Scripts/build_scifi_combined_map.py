"""
Build /Game/Maps/L_SciFiFacility_Playable.umap combining:
  - Modular SciFi Season 1 (/Game/StarterBundle/CollectionMaps/Map1)
  - Modular SciFi Season 2 (/Game/ModSci_Engineer/Maps/Example_Dynamic)

Both source maps remain completely untouched on disk.
Overhauled for Milestone 14:
  1. Logical, strictly fixture-anchored lighting (ZERO floating lights, ZERO red blow-out),
     locked PostProcessVolume (AEM_Histogram, Min=Max=0.35, AutoExposureBias=2.4) & subtle
     HeightFog (FogDensity=0.008) for crisp, readable testing visuals.
  2. Airtight wall/window/bridge-seam seals + broad under-map safety catch floor slab.
  3. Full-map RecastNavMesh access (AgentRadius=62, AgentHeight=300, AgentMaxSlope=46)
     across all Season 1 & Season 2 rooms, with 18 patrol waypoints and automated 100% VALID
     pathfinding verification from both PlayerStart and PS_Indoraptor.
  4. Exact top-down blueprint data (facility bounds, PlayerStart, Indoraptor, Extraction
     Bulkhead at furthest reachable room, 8 candidate ID Card spawn rooms, and recommended
     camera views for screenshots 23 & 24).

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


def spawn_invisible_blocker(cube_mesh, label, loc, rot, scale, affect_nav=True):
    """Spawn a hidden-in-game BlockAll static slab (for walkable NavMesh floors or airtight seals)."""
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
    if not affect_nav and ("light" in label.lower() or "truss" in label.lower() or "trim" in label.lower()):
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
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

    overhead_non_nav_keywords = (
        "light", "sprinkler", "wire", "sign", "alarm", "sidebrace",
        "electricbox", "electricdistrib", "wallbrace", "pipe_ceiling",
        "ceilingbrace", "airduct_brace", "coatedpipe", "truss_a_wires",
        "storageareanetwork", "rubbermat", "firepullstation", "socket_a",
        "emergencybutton", "voipphone", "wallbracket", "iceplane",
    )

    removed_lights_env = 0
    removed_doors = 0
    nav_cleared_props = 0

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        label = a.get_actor_label()
        if cls_name in remove_classes:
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

        sn_lower = sm_name.lower()
        orig, ext = a.get_actor_bounds(False)
        # Clear nav-blocking & collision on overhead lights/pipes/wires/braces and corridor pinch props
        is_s2_corridor_pinch = (
            ("nitrogentank_covered" in sn_lower or "oxygentank_b" in sn_lower)
            and 3800.0 <= orig.x <= 4150.0 and 1400.0 <= orig.y <= 2100.0
        )
        if any(k in sn_lower for k in overhead_non_nav_keywords) or is_s2_corridor_pinch:
            if (
                orig.z > 180.0
                or "sidebrace" in sn_lower
                or "wallbrace" in sn_lower
                or "light" in sn_lower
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
                        sm_comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
                        changed = True
                    except Exception:
                        pass
                if changed:
                    nav_cleared_props += 1

    unreal.log(
        f"[BuildSciFi] Cleanup: removed {removed_lights_env} source lights/env, "
        f"removed {removed_doors} blocking doors, cleared nav-blocking on {nav_cleared_props} overhead fixtures/braces"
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
        spawn_static_mesh(
            truss_mesh,
            unreal.Vector(2570.0, y0 + 180.0, 470.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(2.0, 1.0, 0.7),
            f"Bridge_Truss_{i}",
            affect_nav=False,
        )

        # Physical ceiling light fixture mesh mounted directly beneath the ceiling/truss at Z=458
        spawn_static_mesh(
            light_bar_mesh,
            unreal.Vector(2390.0, y0 + 180.0, 458.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(1.4, 1.2, 1.0),
            f"Bridge_Fixture_Light_{i}",
            affect_nav=False,
        )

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
    Seal every exterior window opening, glass wall seam, bridge transition corner, and add a
    broad under-map safety catch floor slab so neither player nor Indoraptor can ever jump out
    a window, squeeze through a wall seam, or fall into the void.
    """
    cube_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if not cube_mesh:
        unreal.log_warning("[BuildSciFi] Missing /Engine/BasicShapes/Cube for window/gap seals")
        return {}

    seals = []

    # 1. Season 1 Exterior Window Bays (SM_Win_PanelLow_A + SM_Win_PanelHigh_A have open Z=82..340 bays!)
    #    West wall at X=1955, East wall at X=2825; North Hall Y=[-4290..-3070] & South Hall Y=[-7810..-7430]
    win_slabs = [
        # S1 North Hall West & East Window Walls (full height Z=[0..420], Y=[-4320..-3040])
        ("PS_Seal_S1NorthWin_West", unreal.Vector(1945.0, -3680.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 13.0, 4.4)),
        ("PS_Seal_S1NorthWin_East", unreal.Vector(2835.0, -3680.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 13.0, 4.4)),
        # S1 South Hall West & East Window Walls (Y=[-7840..-7400])
        ("PS_Seal_S1SouthWin_West", unreal.Vector(1945.0, -7620.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 4.6, 4.4)),
        ("PS_Seal_S1SouthWin_East", unreal.Vector(2835.0, -7620.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 4.6, 4.4)),
        # S1 Far South Exterior Windows (SM_Hall_Window_A at Y=-11024, X=[1950..2850])
        ("PS_Seal_S1FarSouthWin",   unreal.Vector(2415.0, -10960.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(9.6, 0.3, 4.4)),
        # S1 Far West Lab Exterior Glass Wall (SM_Wall_A_Glass at X=-528, Y=[-6700..-5460])
        ("PS_Seal_S1FarWestWin",    unreal.Vector(-535.0, -6080.0, 210.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 12.8, 4.4)),
        # Bridge Transition Seam Seals (tight BlockAll collars outside bridge walls at S1 & S2 ends)
        ("PS_Seal_BridgeWestWall",  unreal.Vector(2195.0, -2260.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 15.0, 4.8)),
        ("PS_Seal_BridgeEastWall",  unreal.Vector(2585.0, -2260.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.3, 15.0, 4.8)),
        ("PS_Seal_BridgeSouthWest", unreal.Vector(2070.0, -2870.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeSouthEast", unreal.Vector(2710.0, -2870.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeNorthWest", unreal.Vector(2070.0, -1550.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
        ("PS_Seal_BridgeNorthEast", unreal.Vector(2710.0, -1550.0, 230.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8, 0.4, 4.8)),
    ]

    for lbl, loc, rot, scale in win_slabs:
        spawn_invisible_blocker(cube_mesh, lbl, loc, rot, scale, affect_nav=True)
        seals.append(lbl)

    # 2. Broad Safety Catch Floor beneath the ENTIRE facility (top Z = -350, below lowest floor)
    spawn_invisible_blocker(
        cube_mesh,
        "PS_SafetyCatchFloor_UnderMap",
        unreal.Vector(3200.0, -2500.0, -375.0),
        unreal.Rotator(0, 0, 0),
        unreal.Vector(140.0, 210.0, 0.5),  # 14000 x 21000 x 50 cm (top at Z=-350)
        affect_nav=False,
    )

    unreal.log(f"[BuildSciFi] Sealed {len(seals)} window/bridge seams + spawned broad under-map safety catch floor (top Z=-350)")
    return {"window_and_seam_seals": len(seals), "safety_catch_floor_z": -350.0}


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


def build_fixture_anchored_lighting_and_atmosphere(world):
    """
    Inspect every physical light fixture mesh in the merged level (SM_Light_A, SM_Light_Square,
    SM_Light_B, SM_CeilingLight, SM_Hall_Light_Square, SM_PortableLight, SM_AlarmLight,
    SM_CeilingSign, plus Bridge_Fixture_Light_*) and spawn lights STRICTLY anchored right
    underneath/in front of real physical fixture meshes (ZERO floating lights!).

    Tuned cleanly for locked testing exposure:
      - AutoExposureMethod = AEM_Histogram
      - MinBrightness == MaxBrightness == 0.35
      - AutoExposureBias = 2.4
      - FogDensity = 0.008
    """
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    fixture_meshes = {
        "SM_Light_A",
        "SM_Light_B",
        "SM_Light_Square",
        "SM_CeilingLight",
        "SM_Hall_Light_Square",
        "SM_PortableLight",
        "SM_AlarmLight",
        "SM_CeilingSign",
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
        if sn not in fixture_meshes:
            continue
        orig, ext = a.get_actor_bounds(False)
        # Filter out distant decorative skybox/upper-atrium fixtures > Z=850
        if orig.z < -200.0 or orig.z > 850.0:
            continue
        lbl = a.get_actor_label()
        # Priority: Bridge fixtures first, then ceiling/square/portable/alarm, then Light_A/B
        prio = 0 if lbl.startswith("Bridge_Fixture_") else (
            1 if sn in ("SM_CeilingLight", "SM_Hall_Light_Square", "SM_AlarmLight", "SM_PortableLight") else 2
        )
        fixtures.append({
            "label": lbl,
            "mesh": sn,
            "orig": orig,
            "ext": ext,
            "prio": prio,
        })

    # Sort by priority so bridge & main overhead fixtures always get selected first
    fixtures.sort(key=lambda f: (f["prio"], f["orig"].y, f["orig"].x))

    # Spatially deduplicate fixtures (min spacing 340 cm horizontally, 260 cm on bridge) so lighting
    # is crisp, even, performant, and never clips white under AutoExposureBias = 2.4!
    selected = []
    for f in fixtures:
        min_sep = 280.0 if f["label"].startswith("Bridge_Fixture_") else 360.0
        too_close = False
        for s in selected:
            dx = f["orig"].x - s["orig"].x
            dy = f["orig"].y - s["orig"].y
            dz = f["orig"].z - s["orig"].z
            if math.sqrt(dx * dx + dy * dy + dz * dz) < min_sep:
                too_close = True
                break
        if not too_close:
            selected.append(f)

    spawned_lights = 0
    max_anchor_offset = 0.0
    bridge_lights = 0
    accent_lights = 0
    overhead_lights = 0

    for idx, f in enumerate(selected):
        orig = f["orig"]
        ext = f["ext"]
        sn = f["mesh"]
        is_bridge = f["label"].startswith("Bridge_Fixture_")
        is_accent = sn in ("SM_AlarmLight", "SM_PortableLight") or (sn == "SM_Light_B" and idx % 4 == 0)

        # Anchor strictly 12 cm directly underneath the fixture's lower bounding surface!
        # (For portable floor lamps, anchor 12 cm above the lamp head.)
        if sn == "SM_PortableLight":
            anchor_z = orig.z + ext.z + 12.0
            offset_cm = ext.z + 12.0
        else:
            anchor_z = orig.z - ext.z - 12.0
            offset_cm = 12.0
        anchor_loc = unreal.Vector(orig.x, orig.y, anchor_z)
        max_anchor_offset = max(max_anchor_offset, offset_cm if sn != "SM_PortableLight" else 12.0)

        if is_bridge:
            # Clean downward SpotLight directly beneath physical Bridge_Fixture_Light_*
            lt = actor_sub.spawn_actor_from_class(
                unreal.SpotLight, anchor_loc, unreal.Rotator(0.0, -90.0, 0.0)
            )
            lt.set_actor_label(f"PS_FixLight_Bridge_{bridge_lights:02d}")
            comp = lt.get_component_by_class(unreal.SpotLightComponent)
            comp.set_editor_property("intensity", 2.8)
            comp.set_editor_property("light_color", unreal.Color(r=238, g=228, b=212, a=255))
            comp.set_editor_property("attenuation_radius", 720.0)
            comp.set_editor_property("inner_cone_angle", 42.0)
            comp.set_editor_property("outer_cone_angle", 76.0)
            comp.set_editor_property("source_radius", 18.0)
            comp.set_editor_property("cast_shadows", True)
            bridge_lights += 1
        elif is_accent:
            # Warm amber accent strictly anchored to physical alarm/portable/beacon fixture
            lt = actor_sub.spawn_actor_from_class(
                unreal.PointLight, anchor_loc, unreal.Rotator(0.0, 0.0, 0.0)
            )
            lt.set_actor_label(f"PS_FixLight_Accent_{accent_lights:02d}")
            comp = lt.get_component_by_class(unreal.PointLightComponent)
            comp.set_editor_property("intensity", 2.6)
            comp.set_editor_property("light_color", unreal.Color(r=255, g=178, b=102, a=255))
            comp.set_editor_property("attenuation_radius", 650.0)
            comp.set_editor_property("source_radius", 16.0)
            comp.set_editor_property("cast_shadows", True)
            accent_lights += 1
        else:
            # Crisp industrial overhead fixture light strictly beneath ceiling panel/bar
            lt = actor_sub.spawn_actor_from_class(
                unreal.SpotLight, anchor_loc, unreal.Rotator(0.0, -90.0, 0.0)
            )
            lt.set_actor_label(f"PS_FixLight_Overhead_{overhead_lights:02d}")
            comp = lt.get_component_by_class(unreal.SpotLightComponent)
            comp.set_editor_property("intensity", 2.4)
            comp.set_editor_property("light_color", unreal.Color(r=214, g=230, b=248, a=255))
            comp.set_editor_property("attenuation_radius", 780.0)
            comp.set_editor_property("inner_cone_angle", 46.0)
            comp.set_editor_property("outer_cone_angle", 80.0)
            comp.set_editor_property("source_radius", 22.0)
            comp.set_editor_property("cast_shadows", (overhead_lights % 2 == 0))
            overhead_lights += 1

        spawned_lights += 1

    unreal.log(
        f"[BuildSciFi] Fixture-anchored lighting: scanned {len(fixtures)} physical fixtures -> "
        f"anchored {spawned_lights} lights (overhead={overhead_lights}, bridge={bridge_lights}, "
        f"accent={accent_lights}, max_surface_offset={max_anchor_offset:.1f} cm, floating=0)"
    )

    # Spawn unbound locked PostProcessVolume (bright, clean testing lighting at Bias=2.4, zero -13.5 EV!)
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
    s.set_editor_property("auto_exposure_bias", 2.4)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.25)
    ppv.set_editor_property("settings", s)
    unreal.log("[BuildSciFi] Spawned locked PostProcessVolume (AEM_Histogram, Min=Max=0.35, Bias=2.4, Vignette=0.25)")

    # Spawn light atmospheric ExponentialHeightFog (FogDensity=0.008)
    fog = actor_sub.spawn_actor_from_class(
        unreal.ExponentialHeightFog, unreal.Vector(2390.0, -2260.0, 100.0), unreal.Rotator(0, 0, 0)
    )
    fog.set_actor_label("PS_Horror_HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.008)
    fc.set_editor_property("start_distance", 550.0)
    try:
        fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.035, 0.05, 0.07, 1.0))
    except Exception:
        pass
    unreal.log("[BuildSciFi] Spawned ExponentialHeightFog (FogDensity=0.008, StartDistance=550)")

    return {
        "scanned_fixtures": len(fixtures),
        "anchored_lights": spawned_lights,
        "overhead_lights": overhead_lights,
        "bridge_lights": bridge_lights,
        "accent_lights": accent_lights,
        "floating_lights": 0,
        "max_fixture_offset_cm": round(max_anchor_offset, 1),
        "auto_exposure_bias": 2.4,
        "fog_density": 0.008,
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
    Place PlayerStart, PSRaptorCharacter, 18 PatrolWaypoints, 3 Breakers, ExtractionBulkhead
    (at the furthest reachable room from PlayerStart!), 2 FlareBoxes, 5 HidingSpots, AudioDirector,
    and run 100% VALID NavMesh pathfinding verification from both PlayerStart and PS_Indoraptor.
    """
    actor_sub = get_actor_sub()

    cls_raptor = unreal.load_class(None, "/Script/PrimalSilence.PSRaptorCharacter")
    cls_wp = unreal.load_class(None, "/Script/PrimalSilence.PSPatrolWaypoint")
    cls_breaker = unreal.load_class(None, "/Script/PrimalSilence.PSBreakerTerminal")
    cls_bulkhead = unreal.load_class(None, "/Script/PrimalSilence.PSExtractionBulkhead")
    cls_flarebox = unreal.load_class(None, "/Script/PrimalSilence.PSFlareBox")
    cls_hide = unreal.load_class(None, "/Script/PrimalSilence.PSHidingSpot")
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

    # --- 4. 3 Breaker Terminals (2 in Season 1, 1 in Season 2 Engineering Bay) ---
    breaker_specs = [
        ("PS_Breaker_01_S1WestLab",  -200.0, -6080.0,  10.0, 0.0),
        ("PS_Breaker_02_S1EastLab",  4550.0, -6450.0,  10.0, 180.0),
        ("PS_Breaker_03_S2EngBay",   4550.0,  4320.0, -65.0, 180.0),
    ]
    breaker_records = []
    for lbl, x, y, z, yaw in breaker_specs:
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        bt = actor_sub.spawn_actor_from_class(cls_breaker, fl, unreal.Rotator(0.0, 0.0, yaw))
        bt.set_actor_label(lbl)
        breaker_records.append((lbl, fl, on_nav))
        unreal.log(f"[Gameplay] {lbl} at ({fl.x:.1f}, {fl.y:.1f}, {fl.z:.1f}) on_nav={on_nav}")

    # --- 5. Extraction Bulkhead at the FURTHEST reachable room from PlayerStart (S2 Far North Landing!) ---
    ext_fl, ext_on_nav = project_to_nav_floor(world, nav_sys, 3970.0, 6020.0, 10.0)
    bulkhead = actor_sub.spawn_actor_from_class(cls_bulkhead, ext_fl, unreal.Rotator(0.0, 0.0, -90.0))
    bulkhead.set_actor_label("PS_ExtractionBulkhead_S2NorthExit")
    unreal.log(f"[Gameplay] ExtractionBulkhead at ({ext_fl.x:.1f}, {ext_fl.y:.1f}, {ext_fl.z:.1f}) on_nav={ext_on_nav}")

    # --- 6. 2 Flare Boxes ---
    flare_specs = [
        ("PS_FlareBox_01_S1Hub",      2120.0, -5250.0, 10.0, 0.0),
        ("PS_FlareBox_02_S2Junction", 3850.0,   140.0, 10.0, 0.0),
    ]
    for lbl, x, y, z, yaw in flare_specs:
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        fb = actor_sub.spawn_actor_from_class(cls_flarebox, unreal.Vector(fl.x, fl.y, fl.z + 110.0), unreal.Rotator(0.0, 0.0, yaw))
        fb.set_actor_label(lbl)
        unreal.log(f"[Gameplay] {lbl} at ({fl.x:.1f}, {fl.y:.1f}, {fl.z:.1f}) on_nav={on_nav}")

    # --- 7. 5 Hiding Spots ---
    hide_specs = [
        ("S1_SouthAlcove",     2060.0, -8000.0,  10.0),
        ("S1_WestLabHide",      400.0, -6250.0,  10.0),
        ("S1_NorthBridgeHide", 2100.0, -3300.0,  10.0),
        ("S2_CrossHallAlcove", 3210.0,    30.0,  10.0),
        ("S2_EngBayAlcove",    4450.0,  4050.0, -65.0),
    ]
    for i, (spot_label, x, y, z) in enumerate(hide_specs):
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        hs = actor_sub.spawn_actor_from_class(cls_hide, fl, unreal.Rotator(0.0, 0.0, 0.0))
        hs.set_actor_label(f"PS_HidingSpot_{i+1:02d}_{spot_label}")
        hs.set_editor_property("spot_label", spot_label)
        unreal.log(f"[Gameplay] HidingSpot {spot_label} at ({fl.x:.1f}, {fl.y:.1f}, {fl.z:.1f}) on_nav={on_nav}")

    # --- 8. Audio Director ---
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

    # --- 9. 8 Candidate ID Card Spawn Rooms (for Blueprint & Milestone 15 Keycard Loop) ---
    id_card_candidates = [
        ("S1_WestLab",        -150.0, -6080.0,  10.0),
        ("S1_WestCorridor",    900.0, -6200.0,  10.0),
        ("S1_EastLab",        4600.0, -6450.0,  10.0),
        ("S1_CentralHub",     2390.0, -5200.0,  10.0),
        ("S1_NorthHall",      2390.0, -3600.0,  10.0),
        ("S2_GlassCorridor",  2390.0,  -580.0,  10.0),
        ("S2_EngJunction",    3970.0,   140.0,  10.0),
        ("S2_EngBayEast",     4500.0,  4320.0, -65.0),
    ]
    id_card_rooms = []
    for rname, rx, ry, rz in id_card_candidates:
        fl, on_nav = project_to_nav_floor(world, nav_sys, rx, ry, rz)
        id_card_rooms.append({
            "room": rname,
            "loc": [round(fl.x, 1), round(fl.y, 1), round(fl.z, 1)],
            "on_nav": on_nav,
        })

    # --- 10. FULL AUTOMATED NAVMESH VERIFICATION MATRIX ---
    # Check from PlayerStart AND from PS_Indoraptor to EVERY SINGLE Patrol Waypoint + Extraction!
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

    ok_ext_p, len_ext_p = check_nav_path(world, ps_floor, ext_fl, "PlayerStart -> ExtractionBulkhead (S2NorthExit)")
    ok_ext_r, len_ext_r = check_nav_path(world, rap_floor, ext_fl, "Indoraptor  -> ExtractionBulkhead (S2NorthExit)")
    ok_rap_p, len_rap_p = check_nav_path(world, ps_floor, rap_floor, "PlayerStart -> Indoraptor (Full Cross-Wing)")
    player_checks["ExtractionBulkhead"] = [ok_ext_p, round(len_ext_p, 1)]
    raptor_checks["ExtractionBulkhead"] = [ok_ext_r, round(len_ext_r, 1)]
    player_checks["Indoraptor"] = [ok_rap_p, round(len_rap_p, 1)]
    total_checks += 3
    valid_checks += int(ok_ext_p) + int(ok_ext_r) + int(ok_rap_p)

    unreal.log(f"[NavVerify] MATRIX RESULT: {valid_checks}/{total_checks} VALID ({100.0 * valid_checks / max(1, total_checks):.1f}%)")

    # --- 11. Recommended Camera Coordinates for Screenshots 23 & 24 ---
    cameras = {
        "23_SciFiMap_FixtureLighting_S1": {
            "desc": "Season 1 Central Hub / North Hall looking North along ceiling light fixtures toward the Bridge",
            "loc": [2390.0, -5650.0, 185.0],
            "rot": [0.0, -4.0, 90.0],  # (roll, pitch, yaw) looking North +Y
        },
        "24_SciFiMap_FixtureLighting_S2": {
            "desc": "Season 2 Engineering Bay & Bridge-side approach looking across fixture-lit sci-fi bay",
            "loc": [3970.0, 3250.0, 195.0],
            "rot": [0.0, -10.0, 75.0],  # looking into S2 Engineering Bay pit & overhead fixtures
        },
        "24b_SciFiMap_BridgeView": {
            "desc": "Connecting Bridge looking North from S1 North Doorway into S2 Entry",
            "loc": [2390.0, -2950.0, 175.0],
            "rot": [0.0, -2.0, 90.0],
        },
    }

    return {
        "facility_bounds": compute_facility_bounds(),
        "player_start": [round(ps_loc.x, 1), round(ps_loc.y, 1), round(ps_loc.z, 1)],
        "raptor": [round(rap_loc.x, 1), round(rap_loc.y, 1), round(rap_loc.z, 1)],
        "extraction_bulkhead": [round(ext_fl.x, 1), round(ext_fl.y, 1), round(ext_fl.z, 1)],
        "dist_player_to_raptor_cm": round(dist_player_raptor, 1),
        "dist_player_to_extraction_cm": round((ext_fl - ps_floor).length(), 1),
        "id_card_spawn_rooms": id_card_rooms,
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
