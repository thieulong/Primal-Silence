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


def spawn_opaque_hull_slab(cube_mesh, hull_mat, label, loc, rot, scale):
    """Spawn a visible two-sided opaque dark hull backing/skirt slab (NoCollision + CanEverAffectNavigation=False).
    Offset cleanly 18-25 cm outside interior walls/floors so it NEVER intrudes into rooms or touches NavMesh."""
    actor_sub = get_actor_sub()
    actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(scale)
    comp = actor.get_component_by_class(unreal.StaticMeshComponent)
    comp.set_static_mesh(cube_mesh)
    comp.set_mobility(unreal.ComponentMobility.STATIC)
    comp.set_collision_profile_name("NoCollision")
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_visibility(True, False)
    comp.set_hidden_in_game(False, False)
    comp.set_cast_shadow(False)
    if hull_mat:
        comp.set_material(0, hull_mat)
    try:
        comp.set_editor_property("can_ever_affect_navigation", False)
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

    # 4. Full Opaque Exterior Wall Backing & Under-Floor Hull/Skirt Occlusion (M_PS_OpaqueHullDark)
    #    Eliminates single-sided modular wall backface X-ray spoiling and under-map void views.
    #    All slabs are NoCollision + CanEverAffectNavigation=False and offset 18-25 cm outside interior walls.
    hull_mat = unreal.EditorAssetLibrary.load_asset("/Game/Materials/M_PS_OpaqueHullDark")
    if not hull_mat:
        unreal.log_warning("[BuildSciFi] Missing /Game/Materials/M_PS_OpaqueHullDark — run build_blood_and_hull_assets.py first!")
    else:
        unreal.log(f"[BuildSciFi] Opaque hull occlusion material: {hull_mat.get_path_name()}")

    wall_backing_slabs = [
        # Connecting Bridge outer wall backs & transition infill backs
        ("PS_HullBack_Bridge_West",         unreal.Vector(2188.0, -2260.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.16, 14.8, 5.4)),
        ("PS_HullBack_Bridge_East",         unreal.Vector(2592.0, -2260.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.16, 14.8, 5.4)),
        ("PS_HullBack_Bridge_SouthWest",    unreal.Vector(2070.0, -2884.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8,  0.16, 5.4)),
        ("PS_HullBack_Bridge_SouthEast",    unreal.Vector(2710.0, -2884.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8,  0.16, 5.4)),
        ("PS_HullBack_Bridge_NorthWest",    unreal.Vector(2070.0, -1516.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8,  0.16, 5.4)),
        ("PS_HullBack_Bridge_NorthEast",    unreal.Vector(2710.0, -1516.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(2.8,  0.16, 5.4)),
        # S1 Central Hub & South Hall solid outer wall backs (visible from North Hall / Atrium / Lab windows)
        ("PS_HullBack_S1CentralHub_West",   unreal.Vector(1930.0, -5000.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 13.0, 4.9)),
        ("PS_HullBack_S1CentralHub_East",   unreal.Vector(2850.0, -5000.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 13.0, 4.9)),
        ("PS_HullBack_S1SouthHall_West",    unreal.Vector(1930.0, -9422.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 31.0, 4.9)),
        ("PS_HullBack_S1SouthJunc_West",    unreal.Vector(1930.0, -7085.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  5.8, 4.9)),
        ("PS_HullBack_S1SouthHall_East",    unreal.Vector(2850.0, -9998.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 19.6, 4.9)),
        ("PS_HullBack_S1SouthJunc_East",    unreal.Vector(2850.0, -7085.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  5.8, 4.9)),
        # S1 West Corridor outer backs (visible from North/South Hall West windows)
        ("PS_HullBack_S1WestCorr_North",    unreal.Vector(1015.0, -5780.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(18.5, 0.18, 4.9)),
        ("PS_HullBack_S1WestCorr_South",    unreal.Vector(1015.0, -6380.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(18.5, 0.18, 4.9)),
        # S1 East Corridor, East Lab & Upper Mezzanine solid outer backs
        ("PS_HullBack_S1EastCorr_North",    unreal.Vector(3250.0, -5950.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector( 8.0, 0.18, 4.9)),
        ("PS_HullBack_S1EastCorr_South",    unreal.Vector(3250.0, -6800.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector( 8.0, 0.18, 4.9)),
        ("PS_HullBack_S1EastLab_North",     unreal.Vector(4670.0, -6020.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector( 8.0, 0.18, 4.9)),
        ("PS_HullBack_S1EastLab_South",     unreal.Vector(4670.0, -6840.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector( 8.0, 0.18, 4.9)),
        ("PS_HullBack_S1EastLab_East",      unreal.Vector(5080.0, -6430.0, 235.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  8.4, 4.9)),
        ("PS_HullBack_S1UpperMezz_East",    unreal.Vector(7545.0, -5720.0, 760.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  8.8, 7.2)),
        # Season 2 exterior corridor & room outer backs (prevents X-ray into S2 & Indoraptor bay!)
        ("PS_HullBack_S2SouthCorr_West",    unreal.Vector(2186.0,  -610.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 18.8, 5.2)),
        ("PS_HullBack_S2SouthCorr_East",    unreal.Vector(2594.0,  -800.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 14.8, 5.2)),
        ("PS_HullBack_S2Corner_North",      unreal.Vector(2390.0,   344.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.2, 0.18, 5.2)),
        ("PS_HullBack_S2CrossHall_South",   unreal.Vector(3360.0,   -64.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(16.4, 0.18, 5.2)),
        ("PS_HullBack_S2CrossHall_North",   unreal.Vector(3170.0,   344.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(12.2, 0.18, 5.2)),
        ("PS_HullBack_S2EngJunc_East",      unreal.Vector(4174.0,   140.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  4.2, 5.2)),
        ("PS_HullBack_S2EngApp_West",       unreal.Vector(3766.0,  2060.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 35.0, 5.2)),
        ("PS_HullBack_S2EngApp_East",       unreal.Vector(4174.0,  2060.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 35.0, 5.2)),
        ("PS_HullBack_S2EngBay_West",       unreal.Vector(3326.0,  4440.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 13.0, 6.2)),
        ("PS_HullBack_S2EngBay_East",       unreal.Vector(5174.0,  4440.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 13.0, 6.2)),
        ("PS_HullBack_S2EngBay_SouthWest",  unreal.Vector(3550.0,  3776.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.6, 0.18, 6.2)),
        ("PS_HullBack_S2EngBay_SouthEast",  unreal.Vector(4670.0,  3776.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.2, 0.18, 6.2)),
        ("PS_HullBack_S2EngBay_NorthWest",  unreal.Vector(3550.0,  5074.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.6, 0.18, 6.2)),
        ("PS_HullBack_S2EngBay_NorthEast",  unreal.Vector(4670.0,  5074.0, 220.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.2, 0.18, 6.2)),
        ("PS_HullBack_S2NorthLand_West",    unreal.Vector(3766.0,  5660.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 12.0, 5.2)),
        ("PS_HullBack_S2NorthLand_East",    unreal.Vector(4174.0,  5660.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 12.0, 5.2)),
        ("PS_HullBack_S2NorthLand_North",   unreal.Vector(3970.0,  6244.0, 240.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.4, 0.18, 5.2)),
    ]

    underfloor_and_skirt_slabs = [
        # Lower exterior window skirts (Z in [-360..0]) so looking downward out ANY window never reveals under-map void
        ("PS_HullSkirt_S1NorthWin_West",    unreal.Vector(1932.0, -3680.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 14.0, 3.6)),
        ("PS_HullSkirt_S1NorthWin_East",    unreal.Vector(2848.0, -3680.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 14.0, 3.6)),
        ("PS_HullSkirt_S1SouthWin_West",    unreal.Vector(1932.0, -7620.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  5.2, 3.6)),
        ("PS_HullSkirt_S1SouthWin_East",    unreal.Vector(2848.0, -7620.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18,  5.2, 3.6)),
        ("PS_HullSkirt_S1SouthEastAtrium",  unreal.Vector(2984.0, -8500.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 10.6, 3.6)),
        ("PS_HullSkirt_S1FarSouthWin",      unreal.Vector(2400.0,-11000.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.0, 0.18, 3.6)),
        ("PS_HullSkirt_S1WestLab_West",     unreal.Vector(-554.0, -6080.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 14.6, 3.6)),
        ("PS_HullSkirt_S1WestLab_South",    unreal.Vector(-240.0, -6800.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector( 6.6, 0.18, 3.6)),
        ("PS_HullSkirt_S1WestLab_North",    unreal.Vector(-240.0, -5360.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector( 6.6, 0.18, 3.6)),
        ("PS_HullSkirt_S1EastWalk_South",   unreal.Vector(3970.0, -6790.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector( 6.6, 0.18, 3.6)),
        ("PS_HullSkirt_S1EastWalk_North",   unreal.Vector(3970.0, -6250.0, -180.0), unreal.Rotator(0, 0, 0), unreal.Vector( 6.6, 0.18, 3.6)),
        ("PS_HullSkirt_S1UpperMezz_North",  unreal.Vector(7020.0, -5286.0,  205.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.6, 0.18, 4.3)),
        ("PS_HullSkirt_S1UpperMezz_South",  unreal.Vector(7020.0, -6154.0,  205.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.6, 0.18, 4.3)),
        ("PS_HullSkirt_Bridge_West",        unreal.Vector(2188.0, -2260.0, -190.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 15.2, 3.4)),
        ("PS_HullSkirt_Bridge_East",        unreal.Vector(2592.0, -2260.0, -190.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 15.2, 3.4)),
        # Under-floor opaque hull slabs beneath corridors, rooms, bridge seams & upper decks
        ("PS_HullUnder_Bridge",             unreal.Vector(2390.0, -2260.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.2, 15.2, 0.35)),
        ("PS_HullUnder_S1NorthAndHub",      unreal.Vector(2390.0, -4230.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector( 9.4, 28.0, 0.35)),
        ("PS_HullUnder_S1SouthHall",        unreal.Vector(2450.0, -8310.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector(11.5, 54.4, 0.35)),
        ("PS_HullUnder_S1WestWing",         unreal.Vector( 700.0, -6080.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector(25.4, 15.0, 0.35)),
        ("PS_HullUnder_S1EastWing",         unreal.Vector(3960.0, -6400.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector(23.0, 12.0, 0.35)),
        ("PS_HullUnder_S1UpperMezz",        unreal.Vector(7020.0, -5720.0,  398.0), unreal.Rotator(0, 0, 0), unreal.Vector(10.6,  8.8, 0.34)),
        ("PS_HullUnder_S1UpperObs",         unreal.Vector(2145.0, -4450.0,  998.0), unreal.Rotator(0, 0, 0), unreal.Vector(22.4,  8.0, 0.34)),
        ("PS_HullUnder_S2SouthCorr",        unreal.Vector(2390.0,  -610.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.4, 19.8, 0.35)),
        ("PS_HullUnder_S2CrossHall",        unreal.Vector(3360.0,   140.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector(16.6,  4.4, 0.35)),
        ("PS_HullUnder_S2EngApp",           unreal.Vector(3970.0,  2060.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.4, 35.4, 0.35)),
        ("PS_HullUnder_S2EngBayPit",        unreal.Vector(4250.0,  4425.0, -120.0), unreal.Rotator(0, 0, 0), unreal.Vector(18.8, 13.4, 0.35)),
        ("PS_HullUnder_S2NorthLand",        unreal.Vector(3970.0,  5640.0,  -45.0), unreal.Rotator(0, 0, 0), unreal.Vector( 4.4, 12.2, 0.35)),
        # Broad opaque abyss deck beneath entire facility (Z = -345) so looking downward NEVER reveals void
        ("PS_HullUnder_GlobalAbyssDeck",    unreal.Vector(3200.0, -2500.0, -345.0), unreal.Rotator(0, 0, 0), unreal.Vector(140.0, 210.0, 0.10)),
    ]

    for lbl, loc, rot, scale in wall_backing_slabs:
        spawn_opaque_hull_slab(cube_mesh, hull_mat, lbl, loc, rot, scale)
    for lbl, loc, rot, scale in underfloor_and_skirt_slabs:
        spawn_opaque_hull_slab(cube_mesh, hull_mat, lbl, loc, rot, scale)

    unreal.log(
        f"[BuildSciFi] Exterior seals & hull occlusion: spawned {len(visible_glass_seals)} visible glass panels, "
        f"{len(structural_seals)} bridge structural collars, {len(wall_backing_slabs)} opaque exterior wall backs, "
        f"and {len(underfloor_and_skirt_slabs)} opaque under-floor/skirt hull panels (M_PS_OpaqueHullDark, NoNav)"
    )
    return {
        "visible_glass_seals": len(visible_glass_seals),
        "visible_glass_seal_names": visible_glass_seals,
        "structural_bridge_seals": len(structural_seals),
        "opaque_wall_backing_slabs": len(wall_backing_slabs),
        "opaque_underfloor_and_skirt_slabs": len(underfloor_and_skirt_slabs),
        "total_opaque_hull_panels": len(wall_backing_slabs) + len(underfloor_and_skirt_slabs),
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

    # Pre-select 6-8 actual scanned corridor ceiling light fixtures across S1 & S2 to convert into FlickeringCeiling
    flicker_mesh_types = {"SM_CeilingLight", "SM_Hall_Light_Square", "SM_Light_Square", "SM_Light_A", "SM_Light_B"}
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
        # Spread 7 flickering ceiling lights (within 6-8 target) evenly across key S1 & S2 corridors
        target_flickers = min(7, len(flicker_candidates))
        if len(flicker_candidates) <= target_flickers:
            for item in flicker_candidates:
                chosen_flickers.append(item)
                flicker_indices.add(item[0])
        else:
            step = max(1, len(flicker_candidates) // target_flickers)
            for i in range(step // 2, len(flicker_candidates), step):
                if len(chosen_flickers) >= target_flickers:
                    break
                cand = flicker_candidates[i]
                if all((cand[2] - prev[2]).length() >= 950.0 for prev in chosen_flickers):
                    chosen_flickers.append(cand)
                    flicker_indices.add(cand[0])
            for cand in flicker_candidates:
                if len(chosen_flickers) >= target_flickers:
                    break
                if cand[0] in flicker_indices:
                    continue
                if all((cand[2] - prev[2]).length() >= 680.0 for prev in chosen_flickers):
                    chosen_flickers.append(cand)
                    flicker_indices.add(cand[0])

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
        comp.set_editor_property("attenuation_radius", 920.0)
        comp.set_editor_property("inner_cone_angle", 52.0)
        comp.set_editor_property("outer_cone_angle", 86.0)
        comp.set_editor_property("source_radius", 22.0)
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
        comp.set_editor_property("intensity", 5.6 if is_red_emergency else intensity_cd)
        if is_red_emergency:
            comp.set_editor_property("light_color", unreal.Color(r=255, g=42, b=34, a=255))
            red_emergency_lights += 1
        else:
            comp.set_editor_property("light_color", unreal.Color(r=218, g=232, b=248, a=255))
        comp.set_editor_property("attenuation_radius", att_rad)
        comp.set_editor_property("inner_cone_angle", 48.0)
        comp.set_editor_property("outer_cone_angle", 84.0 if is_red_emergency else 82.0)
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
        "red_emergency_lights": red_emergency_lights,
        "bridge_lights": bridge_lights,
        "bridge_outer_cone_angle": 86.0,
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
    Scatter 40 high-detail horror ADecalActors (M_PS_BloodSplatter*, M_PS_ClawMarks*)
    across Season 1, Connecting Bridge, Season 2, corners, and near APSEscapeDoor.
    All decals are strictly NoCollision + CanEverAffectNavigation=False and oriented
    flush against line-traced floors and walls.
    """
    actor_sub = get_actor_sub()
    eal = unreal.EditorAssetLibrary

    m_blood_a = eal.load_asset("/Game/Materials/Decals/M_PS_BloodSplatter")
    m_blood_b = eal.load_asset("/Game/Materials/Decals/M_PS_BloodSplatter_B") or m_blood_a
    m_claw_a = eal.load_asset("/Game/Materials/Decals/M_PS_ClawMarks")
    m_claw_b = eal.load_asset("/Game/Materials/Decals/M_PS_ClawMarks_B") or m_claw_a

    if not m_blood_a or not m_claw_a:
        unreal.log_warning("[Decals] Missing M_PS_BloodSplatter or M_PS_ClawMarks — run import_access_card_and_decals.py first!")
        return {"total_decals": 0, "blood_decals": 0, "claw_decals": 0}

    mat_lookup = {
        "blood_a": m_blood_a,
        "blood_b": m_blood_b,
        "claw_a": m_claw_a,
        "claw_b": m_claw_b,
    }

    # 24 Floor decals (x, y, z_hint, kind, yaw_deg, size_y, size_z)
    floor_specs = [
        # Season 1 Wing (10 floor decals)
        (2360.0, -9650.0,  10.0, "blood_a",  22.0,  82.0,  82.0),
        (2440.0, -8620.0,  10.0, "claw_a",  -18.0,  78.0,  96.0),
        (2310.0, -7450.0,  10.0, "blood_b",  64.0,  74.0,  86.0),
        (2415.0, -6740.0,  10.0, "blood_a", 142.0,  92.0,  92.0),
        (1320.0, -6080.0,  10.0, "claw_b",   85.0,  84.0,  98.0),
        ( -90.0, -6040.0,  10.0, "blood_a", -45.0,  98.0,  98.0),
        (3460.0, -6360.0,  10.0, "blood_b", 110.0,  76.0,  84.0),
        (4560.0, -6480.0,  10.0, "blood_a",  15.0,  95.0,  95.0),
        (2370.0, -5180.0,  10.0, "claw_a",   38.0,  82.0,  94.0),
        (2430.0, -3720.0,  10.0, "blood_a", -72.0,  88.0,  88.0),
        # Connecting Bridge (3 floor decals)
        (2355.0, -2640.0,  10.0, "blood_a",  14.0,  86.0,  86.0),
        (2435.0, -2250.0,  10.0, "claw_b",   -6.0,  88.0, 102.0),
        (2385.0, -1860.0,  10.0, "blood_b", 168.0,  78.0,  86.0),
        # Season 2 Wing & EscapeDoor approach (11 floor decals)
        (2395.0, -1380.0,  10.0, "blood_a",  52.0,  84.0,  84.0),
        (2420.0,  -560.0,  10.0, "claw_a",  -28.0,  76.0,  90.0),
        (2375.0,   145.0,  10.0, "blood_a", 124.0,  94.0,  94.0),
        (3210.0,   130.0,  10.0, "blood_b",  88.0,  78.0,  88.0),
        (3985.0,   155.0,  10.0, "claw_b",   42.0,  86.0,  98.0),
        (3950.0,  1480.0,  10.0, "blood_a", -15.0,  90.0,  90.0),
        (3995.0,  2680.0,  10.0, "claw_a",   18.0,  80.0,  96.0),
        (3960.0,  4380.0, -65.0, "blood_a",  75.0, 108.0, 108.0),
        (4480.0,  4300.0, -65.0, "blood_b", -55.0,  92.0,  98.0),
        (3945.0,  5830.0,  10.0, "blood_a",  30.0,  92.0,  92.0),
        (4015.0,  5940.0,  10.0, "claw_b",  -12.0,  82.0,  96.0),
    ]

    # 16 Wall decals: (trace_origin_x, trace_origin_y, trace_origin_z, dir_x, dir_y, kind, roll_deg, size_y, size_z)
    wall_specs = [
        # Season 1 walls & corners (6 wall decals)
        (2390.0, -8850.0, 145.0, -1.0,  0.0, "claw_a",  -10.0,  72.0,  88.0),
        (2390.0, -6850.0, 140.0,  1.0,  0.0, "blood_b",   4.0,  78.0,  92.0),
        (1150.0, -6080.0, 148.0,  0.0, -1.0, "claw_b",   12.0,  78.0,  92.0),
        ( -150.0, -6080.0, 145.0,  0.0,  1.0, "blood_b",  -6.0,  84.0,  96.0),
        (4550.0, -6450.0, 150.0,  0.0, -1.0, "claw_a",    8.0,  74.0,  88.0),
        (2390.0, -5120.0, 150.0, -1.0,  0.0, "claw_b",  -14.0,  80.0,  94.0),
        # Connecting Bridge walls (2 wall decals)
        (2390.0, -2420.0, 152.0, -1.0,  0.0, "claw_b",  -12.0,  76.0,  92.0),
        (2390.0, -2080.0, 148.0,  1.0,  0.0, "blood_b",   5.0,  78.0,  94.0),
        # Season 2 walls, corners & EscapeDoor flanking walls (8 wall decals)
        (2390.0,  -920.0, 145.0,  1.0,  0.0, "claw_a",   10.0,  74.0,  88.0),
        (2390.0,   140.0, 150.0, -1.0,  0.0, "blood_b",  -5.0,  82.0,  96.0),
        (3210.0,   140.0, 148.0,  0.0,  1.0, "claw_b",   14.0,  78.0,  94.0),
        (3970.0,   920.0, 145.0, -1.0,  0.0, "claw_a",   -8.0,  74.0,  90.0),
        (3970.0,  2180.0, 145.0,  1.0,  0.0, "blood_b",   6.0,  80.0,  94.0),
        (3970.0,  3120.0, 150.0, -1.0,  0.0, "claw_b",  -11.0,  80.0,  96.0),
        (3970.0,  5930.0, 148.0, -1.0,  0.0, "claw_b",  -12.0,  78.0,  94.0),
        (3970.0,  5930.0, 142.0,  1.0,  0.0, "blood_b",   4.0,  76.0,  92.0),
    ]

    total = 0
    blood_count = 0
    claw_count = 0
    wall_placed = 0
    floor_placed = 0

    for idx, (x, y, z_hint, kind, yaw_deg, sy, sz) in enumerate(floor_specs):
        fz = trace_floor_z(world, x, y, start_z=z_hint + 160.0, end_z=z_hint - 180.0)
        z = (fz if fz is not None else z_hint) + 1.0
        loc = unreal.Vector(x, y, z)
        # UE DecalComponent projects along +X; Pitch=-90 projects straight downward onto floor
        rot = unreal.Rotator(0.0, -90.0, yaw_deg)
        da = actor_sub.spawn_actor_from_class(unreal.DecalActor, loc, rot)
        if not da:
            continue
        da.set_actor_label(f"PS_Decal_Floor_{idx:02d}_{kind}")
        dc = da.get_component_by_class(unreal.DecalComponent)
        dc.set_editor_property("decal_material", mat_lookup[kind])
        dc.set_editor_property("decal_size", unreal.Vector(32.0, sy, sz))
        dc.set_editor_property("sort_order", 2 if "blood" in kind else 1)
        force_actor_no_collision_no_nav(da)
        total += 1
        floor_placed += 1
        if "blood" in kind:
            blood_count += 1
        else:
            claw_count += 1

    for idx, (ox, oy, oz, dx, dy, kind, roll_deg, sy, sz) in enumerate(wall_specs):
        origin = unreal.Vector(ox, oy, oz)
        direction = unreal.Vector(dx, dy, 0.0)
        hit_loc, hit_norm = trace_wall_hit(world, origin, direction, max_dist=380.0)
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
            dc.set_editor_property("decal_size", unreal.Vector(36.0, sy, sz))
            dc.set_editor_property("sort_order", 2 if "blood" in kind else 1)
            force_actor_no_collision_no_nav(da)
            total += 1
            wall_placed += 1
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
            dc.set_editor_property("decal_size", unreal.Vector(32.0, sy, sz))
            dc.set_editor_property("sort_order", 2 if "blood" in kind else 1)
            force_actor_no_collision_no_nav(da)
            total += 1
            floor_placed += 1

        if "blood" in kind:
            blood_count += 1
        else:
            claw_count += 1

    unreal.log(
        f"[Decals] Scattered {total} horror decals (blood={blood_count}, claw={claw_count}, "
        f"floor={floor_placed}, wall={wall_placed}, all NoCollision + NoNav)"
    )
    return {
        "total_decals": total,
        "blood_decals": blood_count,
        "claw_decals": claw_count,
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

    # --- 4b. Scatter 40 Realistic Blood & Claw Decals ---
    decal_summary = scatter_blood_and_claw_decals(world)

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
        "40_SciFiMap_WindowOcclusion_NoXRay": {
            "desc": "S1 North Hall exterior window view looking diagonally outward & downward toward Bridge/East/S2 walls — verifies opaque M_PS_OpaqueHullDark backing & under-floor skirts (ZERO backface X-ray spoiling or under-map void)",
            "loc": [2190.0, -3690.0, 165.0],
            "rot": [0.0, -10.0, 32.0],
        },
    }
    for cam_name in ("37_Realistic_Blood_And_FlareSmoke", "40_SciFiMap_WindowOcclusion_NoXRay"):
        c = cameras[cam_name]
        unreal.log(f"[RecommendedCamera] {cam_name}: loc={c['loc']} rot={c['rot']} ({c['desc']})")

    return {
        "facility_bounds": compute_facility_bounds(),
        "mission_prop_counts": prop_counts,
        "escape_door": escape_door_coords,
        "decals": decal_summary,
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
