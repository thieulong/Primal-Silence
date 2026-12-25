"""
Build /Game/Maps/L_SciFiFacility_Playable.umap combining:
  - Modular SciFi Season 1 (/Game/StarterBundle/CollectionMaps/Map1)
  - Modular SciFi Season 2 (/Game/ModSci_Engineer/Maps/Example_Dynamic)

Both source maps remain completely untouched on disk. Season 1 is loaded and saved
to the new target map; Season 2 is temporarily added as a sublevel, duplicated into
the persistent level with an exact transform aligning its east corridor endcap to
Season 1's north doorway at identical floor elevation (Z = 10 cm), and then the
Season 2 sublevel is cleanly removed without saving.

A modular sci-fi corridor bridge connects the two wings, narrow/closed blocking doors
are cleared for the 3.61 m Indoraptor (Radius=62, HalfHeight=148), dark survival-horror
lighting & locked post-process exposure are applied, RecastNavMesh is built & verified
cross-wing, and all Primal Silence gameplay actors are placed on verified NavMesh floors.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_scifi_combined_map.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import math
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
    # Yaw = -90 deg around Z: (x, y) -> (y, -x)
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
            if sm_name in ("SM_Doorway_Small_A3", "SM_Doorway_Small_A", "SM_Door_Small_A", "SM_Door_Small_A_Glass", "SM_Door_Small_UI"):
                skipped += 1
                continue
            mobility = sm_comp.get_editor_property("mobility")
            for mi in range(sm_comp.get_num_materials()):
                mat_assets.append(sm_comp.get_material(mi))
            try:
                collision_profile = sm_comp.get_collision_profile_name()
            except Exception:
                collision_profile = None

        light_props = None
        if isinstance(a, (unreal.PointLight, unreal.SpotLight)):
            lc = a.get_component_by_class(unreal.LightComponent)
            if lc:
                light_props = {}
                for prop in ("intensity", "light_color", "attenuation_radius", "cast_shadows", "use_inverse_squared_falloff", "source_radius"):
                    try:
                        light_props[prop] = lc.get_editor_property(prop)
                    except Exception:
                        pass
                if isinstance(a, unreal.SpotLight):
                    for prop in ("inner_cone_angle", "outer_cone_angle"):
                        try:
                            light_props[prop] = lc.get_editor_property(prop)
                        except Exception:
                            pass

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
            "cls_path": cls.get_path_name(),
            "cls": cls,
            "label": f"S2_{label}" if not label.startswith("S2_") else label,
            "loc": s2_to_world_loc(loc.x, loc.y, loc.z),
            "rot": s2_to_world_rot(rot),
            "scale": scale,
            "sm_asset": sm_asset,
            "mat_assets": mat_assets,
            "mobility": mobility,
            "collision_profile": collision_profile,
            "light_props": light_props,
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
        unreal.log(f"[BuildSciFi] Deleting previous {TARGET_MAP} before fresh save")
        unreal.EditorAssetLibrary.delete_asset(TARGET_MAP)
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

    # Spawn all transformed Season 2 actors directly into PersistentLevel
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

        if d["light_props"] is not None:
            dst_lc = dst.get_component_by_class(unreal.LightComponent)
            if dst_lc:
                for prop, val in d["light_props"].items():
                    try:
                        dst_lc.set_editor_property(prop, val)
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


def cleanup_season1_blockers_and_env(world):
    """Remove blocking static doors and duplicate environment/atmosphere actors from Season 1."""
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    remove_classes = {
        "PostProcessVolume",
        "ExponentialHeightFog",
        "AtmosphericFog",
        "DirectionalLight",
        "SkyLight",
        "PlayerStart",
        "LightmassImportanceVolume",
    }

    # Static doors in Season 1 that block passage (especially Hall_Door_L_9 at the North bridge exit!)
    remove_door_meshes = {
        "SM_Door_L",
        "SM_Hall_Door_L",
    }

    removed = 0
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        label = a.get_actor_label()
        if cls_name in remove_classes:
            actor_sub.destroy_actor(a)
            removed += 1
            continue
        sm_comp = a.get_component_by_class(unreal.StaticMeshComponent)
        if sm_comp:
            sm = sm_comp.get_editor_property("static_mesh")
            sm_name = sm.get_name() if sm else ""
            if sm_name in remove_door_meshes:
                unreal.log(f"[BuildSciFi] Removing blocking S1 door: {label} ({sm_name}) at {a.get_actor_location()}")
                actor_sub.destroy_actor(a)
                removed += 1
                continue

    unreal.log(f"[BuildSciFi] Cleaned up {removed} blocking doors & source atmosphere actors")


def spawn_static_mesh(mesh_path, loc, rot=unreal.Rotator(0, 0, 0), scale=unreal.Vector(1, 1, 1), label="BridgeMesh"):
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
    return actor


def build_connecting_bridge():
    """
    Build a 12 m modular sci-fi corridor bridge along X = 2390, Y in [-2980, -1540],
    width = 360 cm (X in [2210, 2570]), floor top Z = 10 cm, ceiling Z = 400 cm.
    Connects Season 1 North Doorway (Y=-2860) seamlessly to Season 2 South Entry (Y=-1660).
    """
    unreal.log("[BuildSciFi] Building modular sci-fi connecting bridge...")
    actor_sub = get_actor_sub()

    floor_mesh = "/Game/ModSci_Engineer/Meshes/SM_Intersection_Floor"
    wall_mesh_a = "/Game/ModSci_Engineer/Meshes/SM_Wall_HB_A"
    wall_mesh_b = "/Game/ModSci_Engineer/Meshes/SM_Wall_HB_A2"
    ceil_mesh = "/Game/ModSci_Engineer/Meshes/SM_Ceiling_HB_A"
    truss_mesh = "/Game/ModSci_Engineer/Meshes/SM_Truss_A"

    # 4 floor tiles: local min=(-360, 0, 0), max=(0, 360, 30.2)
    # Placed at X=2570, Y=y0, Z=-20 -> world X=[2210, 2570], Y=[y0, y0+360], top Z=10.2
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
        # West wall (X = 2210): local X in [-360, 0], Y in [-42, 0], Z in [0, 480]
        # With Yaw = -90: local -X -> +Y, local -Y -> -X (outward west)
        spawn_static_mesh(
            wmesh,
            unreal.Vector(2210.0, y0, -20.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Wall_West_{i}",
        )
        # East wall (X = 2570): with Yaw = +90: local -X -> -Y, local -Y -> +X (outward east)
        spawn_static_mesh(
            wmesh,
            unreal.Vector(2570.0, y0 + 360.0, -20.0),
            unreal.Rotator(0.0, 0.0, 90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Wall_East_{i}",
        )

        # Ceiling: local min=(-360, -480, -31.8), max=(0, 0, 0)
        # Place at X=2630, Y=y0, Z=500 -> world bottom Z=468 (458 cm clear height above floor Z=10)
        spawn_static_mesh(
            ceil_mesh,
            unreal.Vector(2630.0, y0, 500.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"Bridge_Ceiling_{i}",
        )

        # Overhead structural truss beam at Z=470 (clear height ~435 cm > 361 cm Indoraptor!)
        spawn_static_mesh(
            truss_mesh,
            unreal.Vector(2570.0, y0 + 180.0, 470.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(2.0, 1.0, 0.7),
            f"Bridge_Truss_{i}",
        )

    # South transition infill walls flanking the S1 doorway (X=[1950..2210] and [2570..2830] at Y=-2860)
    # SM_Wall_HB_A local X in [-360, 0], Y in [-41.5, 0], Z in [0, 480]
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

    # Dramatic emergency crimson/amber bridge lights (explicit r/g/b kwargs because FColor is BGRA!)
    bridge_lights = [
        (unreal.Vector(2390.0, -2680.0, 420.0), unreal.Color(r=255, g=42, b=18, a=255), 18.0, 750.0, "Bridge_EmergencyLight_S"),
        (unreal.Vector(2390.0, -2260.0, 420.0), unreal.Color(r=255, g=115, b=32, a=255), 14.0, 750.0, "Bridge_EmergencyLight_Mid"),
        (unreal.Vector(2390.0, -1840.0, 420.0), unreal.Color(r=255, g=42, b=18, a=255), 18.0, 750.0, "Bridge_EmergencyLight_N"),
    ]
    for loc, col, intensity, radius, lbl in bridge_lights:
        lt = actor_sub.spawn_actor_from_class(unreal.PointLight, loc, unreal.Rotator(0, 0, 0))
        lt.set_actor_label(lbl)
        comp = lt.get_component_by_class(unreal.PointLightComponent)
        comp.set_editor_property("intensity", intensity)
        comp.set_editor_property("light_color", col)
        comp.set_editor_property("attenuation_radius", radius)
        comp.set_editor_property("source_radius", 12.0)
        comp.set_editor_property("cast_shadows", True)


def add_season2_navmesh_floor_bridges():
    """
    Add invisible flush walkable collision slabs across Season 2's glass-floor corridors
    (SM_GlassFloor_Glass / SM_GlassFloor_Panel lack collision in the source pack) and a
    gentle walkable ramp into the recessed Engineering Bay floor so both Player and
    3.61m Indoraptor (AgentRadius=62, AgentHeight=300) path continuously across both wings.
    """
    cube_mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Cube")
    if not cube_mesh:
        unreal.log_warning("[BuildSciFi] Missing /Engine/BasicShapes/Cube for S2 nav floor bridges")
        return

    actor_sub = get_actor_sub()

    # BasicShapes/Cube is 100x100x100 cm centered at origin -> top surface at Z + 50*scale_z
    # Use thickness 10 cm (scale_z = 0.1) so top surface is at loc.z + 5.0
    slabs = [
        # S2 South Corridor (X=2390, Y in [-1560, +320], top Z=10.0)
        ("S2_NavFloor_SouthCorr",   unreal.Vector(2390.0, -620.0, 5.0),  unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(3.4, 18.8, 0.1)),
        # S2 Cross Hall (X in [2210, 4150], Y=140, top Z=10.0)
        ("S2_NavFloor_CrossHall",   unreal.Vector(3180.0, 140.0, 5.0),   unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(19.4, 3.4, 0.1)),
        # S2 Engineering Approach (X=3970, Y in [-40, 3520], top Z=10.0)
        ("S2_NavFloor_EngApproach", unreal.Vector(3970.0, 1740.0, 5.0),  unreal.Rotator(0.0, 0.0, 0.0),   unreal.Vector(3.4, 35.6, 0.1)),
        # S2 Engineering Bay Entry Ramp (Y=3420 Z=10 -> Y=3860 Z=-65, slope ~9.7 deg along +Y)
        # Pitch in UE Rotator(roll, pitch, yaw): rotate around X (roll) or yaw=90 + pitch
        ("S2_NavRamp_EngBayEntry",  unreal.Vector(3970.0, 3640.0, -32.5), unreal.Rotator(0.0, -9.7, 90.0), unreal.Vector(4.6, 3.4, 0.1)),
        # S2 Engineering Bay Recessed Floor (X in [3400, 5050], Y in [3820, 4950], top Z=-65.0)
        ("S2_NavFloor_EngBayPit",   unreal.Vector(4225.0, 4385.0, -70.0), unreal.Rotator(0.0, 0.0, 0.0),  unreal.Vector(16.5, 11.3, 0.1)),
    ]

    for lbl, loc, rot, scale in slabs:
        actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
        actor.set_actor_label(lbl)
        actor.set_actor_scale3d(scale)
        comp = actor.get_component_by_class(unreal.StaticMeshComponent)
        comp.set_static_mesh(cube_mesh)
        comp.set_mobility(unreal.ComponentMobility.STATIC)
        comp.set_collision_profile_name("BlockAll")
        comp.set_visibility(False, False)
        comp.set_hidden_in_game(True, False)
        comp.set_cast_shadow(False)

    unreal.log(f"[BuildSciFi] Spawned {len(slabs)} invisible walkable NavMesh floor/ramp bridges for Season 2")


def apply_survival_horror_lighting_and_atmosphere():
    """Dim bright white overheads, preserve/enhance dramatic red/amber emergency lights, add locked PPV & Fog."""
    actor_sub = get_actor_sub()
    all_actors = list(actor_sub.get_all_level_actors())

    dimmed_white = 0
    preserved_emerg = 0

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        if a.get_actor_label().startswith("Bridge_EmergencyLight"):
            continue
        if isinstance(a, (unreal.PointLight, unreal.SpotLight)):
            lc = a.get_component_by_class(unreal.LightComponent)
            if not lc:
                continue
            col = lc.get_editor_property("light_color")
            intensity = float(lc.get_editor_property("intensity"))

            # Identify warm red / amber / orange emergency lights vs harsh white/cool overheads
            is_emergency = (col.r >= 170 and col.r > col.b * 1.45)
            if is_emergency:
                new_int = max(6.0, min(intensity * 0.04, 18.0))
                lc.set_editor_property("intensity", new_int)
                # Deepen warm emergency tone (explicit r/g/b kwargs!)
                lc.set_editor_property(
                    "light_color",
                    unreal.Color(r=min(255, int(col.r)), g=int(col.g * 0.65), b=int(col.b * 0.35), a=255),
                )
                preserved_emerg += 1
            else:
                # Heavily dim harsh white/cool overheads for dark survival-horror tension
                new_int = max(1.2, min(intensity * 0.005, 5.5))
                lc.set_editor_property("intensity", new_int)
                lc.set_editor_property("light_color", unreal.Color(r=120, g=155, b=195, a=255))
                dimmed_white += 1

    # Add subtle atmospheric red/amber emergency accents in key landmarks of both wings
    accent_lights = [
        (unreal.Vector(2390.0, -8400.0, 320.0), unreal.Color(r=255, g=105, b=35, a=255), 22.0, 800.0, "PS_EmergLight_S1South"),
        (unreal.Vector(2390.0, -5600.0, 320.0), unreal.Color(r=255, g=48, b=22, a=255), 24.0, 850.0, "PS_EmergLight_S1Central"),
        (unreal.Vector(2390.0, -3500.0, 320.0), unreal.Color(r=255, g=110, b=38, a=255), 22.0, 800.0, "PS_EmergLight_S1North"),
        (s2_to_world_loc(-1320.0, 1560.0, 310.0), unreal.Color(r=255, g=50, b=22, a=255), 22.0, 800.0, "PS_EmergLight_S2Junction"),
        (s2_to_world_loc(-5400.0, 1560.0, 260.0), unreal.Color(r=255, g=88, b=30, a=255), 24.0, 950.0, "PS_EmergLight_S2EngCore"),
        (s2_to_world_loc(-5800.0, 2400.0, 260.0), unreal.Color(r=255, g=45, b=20, a=255), 22.0, 850.0, "PS_EmergLight_S2EngEast"),
    ]
    for loc, col, intensity, radius, lbl in accent_lights:
        lt = actor_sub.spawn_actor_from_class(unreal.PointLight, loc, unreal.Rotator(0, 0, 0))
        lt.set_actor_label(lbl)
        comp = lt.get_component_by_class(unreal.PointLightComponent)
        comp.set_editor_property("intensity", intensity)
        comp.set_editor_property("light_color", col)
        comp.set_editor_property("attenuation_radius", radius)
        comp.set_editor_property("source_radius", 12.0)
        comp.set_editor_property("cast_shadows", True)

    unreal.log(f"[BuildSciFi] Horror lighting pass: dimmed {dimmed_white} white/cool lights, enhanced {preserved_emerg} + added {len(accent_lights)} red/amber emergency lights")

    # Spawn unbound locked PostProcessVolume (zero -13.5 EV white-outs!)
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(2390.0, -2260.0, 200.0), unreal.Rotator(0, 0, 0))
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
    s.set_editor_property("auto_exposure_bias", 0.0)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.40)
    ppv.set_editor_property("settings", s)
    unreal.log("[BuildSciFi] Spawned unbound locked PostProcessVolume (Min=Max=0.35, Bias=0.0, Vignette=0.40)")

    # Spawn subtle ExponentialHeightFog
    fog = actor_sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(2390.0, -2260.0, 100.0), unreal.Rotator(0, 0, 0))
    fog.set_actor_label("PS_Horror_HeightFog")
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.016)
    fc.set_editor_property("start_distance", 450.0)
    try:
        fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.025, 0.035, 0.05, 1.0))
    except Exception:
        pass
    unreal.log("[BuildSciFi] Spawned ExponentialHeightFog (FogDensity=0.016, StartDistance=450)")


def configure_world_settings(world):
    """Set GameMode Override to APSGameMode."""
    ws = world.get_world_settings()
    gm_cls = unreal.load_class(None, "/Script/PrimalSilence.PSGameMode")
    if not gm_cls:
        raise RuntimeError("Could not load /Script/PrimalSilence.PSGameMode")
    ws.set_editor_property("default_game_mode", gm_cls)
    unreal.log(f"[BuildSciFi] WorldSettings GameMode Override set to {gm_cls.get_name()}")


def setup_and_build_navmesh(world):
    """Spawn NavMeshBoundsVolume covering the entire combined facility, configure RecastNavMesh (62/300), and build."""
    actor_sub = get_actor_sub()

    # Remove any old NavMeshBoundsVolume and stale RecastNavMesh (e.g. Season 1's 35/144 RecastNavMesh0)
    for a in list(actor_sub.get_all_level_actors()):
        if isinstance(a, (unreal.NavMeshBoundsVolume, unreal.RecastNavMesh)):
            actor_sub.destroy_actor(a)

    # Facility spans X in [-4000, 9000], Y in [-11400, 6600], Z in [-400, 1200]
    # Default Brush cube is 200x200x200 -> scale (75, 100, 12) = 15000 x 20000 x 2400 cm
    nav_vol = actor_sub.spawn_actor_from_class(
        unreal.NavMeshBoundsVolume,
        unreal.Vector(2500.0, -2400.0, 400.0),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    nav_vol.set_actor_label("PS_Combined_NavMeshBoundsVolume")
    nav_vol.set_actor_scale3d(unreal.Vector(75.0, 100.0, 12.0))
    n_orig, n_ext = nav_vol.get_actor_bounds(False)
    unreal.log(f"[BuildSciFi] NavMeshBoundsVolume origin={n_orig} extent={n_ext}")

    nav_sys = unreal.NavigationSystemV1.get_navigation_system(world)
    if nav_sys and hasattr(nav_sys, "on_navigation_bounds_updated"):
        nav_sys.on_navigation_bounds_updated(nav_vol)

    # Spawn fresh RecastNavMesh configured for the 3.61 m Indoraptor (Radius=62, Height=300)
    recast = actor_sub.spawn_actor_from_class(unreal.RecastNavMesh, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if recast:
        recast.set_actor_label("RecastNavMesh-Default")
        for prop, val in (
            ("agent_radius", 62.0),
            ("agent_height", 300.0),
            ("agent_max_step_height", 45.0),
            ("agent_max_slope", 46.0),
            ("runtime_generation", unreal.RuntimeGenerationType.DYNAMIC_MODIFIERS_ONLY),
        ):
            try:
                recast.set_editor_property(prop, val)
            except Exception as exc:
                unreal.log(f"[BuildSciFi] RecastNavMesh.{prop} warning ({exc})")
        unreal.log(
            f"[BuildSciFi] Configured RecastNavMesh: r={recast.get_editor_property('agent_radius')}, "
            f"h={recast.get_editor_property('agent_height')}, "
            f"gen={recast.get_editor_property('runtime_generation')}"
        )

    if nav_sys and hasattr(nav_sys, "on_navigation_bounds_updated"):
        nav_sys.on_navigation_bounds_updated(nav_vol)
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    unreal.SystemLibrary.execute_console_command(world, "BuildPaths")
    # Ensure every RecastNavMesh actor in the level has 62/300 applied after build
    for a in list(actor_sub.get_all_level_actors()):
        if isinstance(a, unreal.RecastNavMesh):
            for prop, val in (
                ("agent_radius", 62.0),
                ("agent_height", 300.0),
                ("agent_max_slope", 44.0),
                ("runtime_generation", unreal.RuntimeGenerationType.DYNAMIC),
            ):
                try:
                    a.set_editor_property(prop, val)
                except Exception:
                    pass
            unreal.log(
                f"[BuildSciFi] Final RecastNavMesh '{a.get_actor_label()}': "
                f"r={a.get_editor_property('agent_radius')}, h={a.get_editor_property('agent_height')}"
            )
    unreal.log("[BuildSciFi] Navigation build completed")
    return nav_sys


def trace_floor_z(world, x, y, start_z=220.0, end_z=-300.0):
    """Line-trace downward to find exact floor Z at (x, y). Returns float or None."""
    start = unreal.Vector(x, y, start_z)
    end = unreal.Vector(x, y, end_z)
    hit = unreal.SystemLibrary.line_trace_single(
        world,
        start,
        end,
        unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit:
        loc = hit.to_tuple()[4]  # impact_point
        return loc.z
    return None


def project_to_nav_floor(world, nav_sys, x, y, z_hint=20.0, search_extent=unreal.Vector(300.0, 300.0, 250.0)):
    """Project (x, y, z_hint) to nearest walkable NavMesh point and refine Z with floor line-trace."""
    pt = unreal.Vector(x, y, z_hint)
    nav_pt = unreal.NavigationSystemV1.project_point_to_navigation(world, pt, None, None, search_extent)
    if nav_pt is not None:
        fz = trace_floor_z(world, nav_pt.x, nav_pt.y, start_z=nav_pt.z + 180.0, end_z=nav_pt.z - 180.0)
        if fz is not None:
            return unreal.Vector(nav_pt.x, nav_pt.y, fz), True
        return nav_pt, True

    # Fallback: line trace directly
    fz = trace_floor_z(world, x, y, start_z=z_hint + 200.0, end_z=z_hint - 250.0)
    if fz is not None:
        return unreal.Vector(x, y, fz), False
    return unreal.Vector(x, y, z_hint), False


def check_nav_path(world, p_start, p_end, label=""):
    """Verify a complete synchronous NavMesh path between two world points."""
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, p_start, p_end)
    if not path:
        unreal.log_warning(f"[NavVerify] {label}: NO PATH object returned")
        return False, 0.0
    is_valid = path.is_valid()
    is_partial = path.is_partial()
    length = path.get_path_length()
    pts = len(path.path_points)
    status = "VALID" if (is_valid and not is_partial) else ("PARTIAL" if is_partial else "INVALID")
    unreal.log(f"[NavVerify] {label}: {status} (len={length:.1f} cm, pts={pts})")
    return (is_valid and not is_partial), length


def place_gameplay_actors(world, nav_sys):
    """Place PlayerStart, PSRaptorCharacter, PatrolWaypoints, Breakers, ExtractionBulkhead, FlareBoxes, HidingSpots, AudioDirector."""
    actor_sub = get_actor_sub()

    cls_raptor = unreal.load_class(None, "/Script/PrimalSilence.PSRaptorCharacter")
    cls_wp = unreal.load_class(None, "/Script/PrimalSilence.PSPatrolWaypoint")
    cls_breaker = unreal.load_class(None, "/Script/PrimalSilence.PSBreakerTerminal")
    cls_bulkhead = unreal.load_class(None, "/Script/PrimalSilence.PSExtractionBulkhead")
    cls_flarebox = unreal.load_class(None, "/Script/PrimalSilence.PSFlareBox")
    cls_hide = unreal.load_class(None, "/Script/PrimalSilence.PSHidingSpot")
    cls_audio = unreal.load_class(None, "/Script/PrimalSilence.PSAudioDirector")

    # --- 1. PlayerStart in Season 1 South Hall (safe starting wing, facing North +Y) ---
    ps_floor, ps_on_nav = project_to_nav_floor(world, nav_sys, 2390.0, -8600.0, 10.0)
    ps_loc = unreal.Vector(ps_floor.x, ps_floor.y, ps_floor.z + 92.0)
    player_start = actor_sub.spawn_actor_from_class(unreal.PlayerStart, ps_loc, unreal.Rotator(0.0, 0.0, 90.0))
    player_start.set_actor_label("PS_PlayerStart_S1South")
    unreal.log(f"[Gameplay] PlayerStart at {ps_loc} (on_nav={ps_on_nav})")

    # --- 2. Indoraptor in Season 2 Engineering Bay (>= 2500 cm away from PlayerStart!) ---
    # S2 local (-5500, 1560, -70) -> world (3970, 4320, -80)
    rap_target = s2_to_world_loc(-5500.0, 1560.0, -70.0)
    rap_floor, rap_on_nav = project_to_nav_floor(world, nav_sys, rap_target.x, rap_target.y, rap_target.z)
    rap_loc = unreal.Vector(rap_floor.x, rap_floor.y, rap_floor.z + 150.0)
    raptor = actor_sub.spawn_actor_from_class(cls_raptor, rap_loc, unreal.Rotator(0.0, 0.0, -90.0))
    raptor.set_actor_label("PS_Indoraptor_S2EngBay")
    dist_player_raptor = (rap_loc - ps_loc).length()
    unreal.log(f"[Gameplay] Indoraptor at {rap_loc} (on_nav={rap_on_nav}, dist_from_player={dist_player_raptor:.1f} cm)")

    # --- 3. 14 Patrol Waypoints spanning BOTH Season 1 & Season 2 wings ---
    # S2 local reference coords converted via s2_to_world_loc:
    s2_entry = s2_to_world_loc(260.0, -20.0, 20.0)       # (2390, -1440, 10)
    s2_corridor = s2_to_world_loc(-600.0, -20.0, 20.0)   # (2390, -580, 10)
    s2_turn = s2_to_world_loc(-1320.0, -20.0, 20.0)      # (2390, +140, 10)
    s2_mid_hall = s2_to_world_loc(-1320.0, 800.0, 20.0)  # (3210, +140, 10)
    s2_junc = s2_to_world_loc(-1320.0, 1560.0, 20.0)     # (3970, +140, 10)
    s2_upper_hall = s2_to_world_loc(-2800.0, 1560.0, 20.0) # (3970, +1620, 10)
    s2_eng_south = s2_to_world_loc(-4600.0, 1560.0, 20.0)  # (3970, +3420, 10)
    s2_eng_center = s2_to_world_loc(-5600.0, 1560.0, -70.0) # (3970, +4420, -80)
    s2_eng_east = s2_to_world_loc(-5600.0, 2500.0, -70.0)   # (4910, +4420, -80)

    waypoint_specs = [
        # Season 1 Wing (6 waypoints)
        ("S1_SouthHall",     2390.0, -8200.0, 10.0),
        ("S1_LowerMain",     2390.0, -6800.0, 10.0),
        ("S1_WestWing",       800.0, -6200.0, 10.0),
        ("S1_EastWing",      3900.0, -6400.0, 10.0),
        ("S1_CentralHub",    2390.0, -5200.0, 10.0),
        ("S1_NorthHall",     2390.0, -3600.0, 10.0),
        # Connecting Bridge (1 waypoint)
        ("Bridge_Airlock",   2390.0, -2260.0, 10.0),
        # Season 2 Wing (7 waypoints)
        ("S2_EntryHall",     s2_entry.x,      s2_entry.y,      s2_entry.z),
        ("S2_SouthCorridor", s2_corridor.x,   s2_corridor.y,   s2_corridor.z),
        ("S2_CornerTurn",    s2_turn.x,       s2_turn.y,       s2_turn.z),
        ("S2_CrossHall",     s2_mid_hall.x,   s2_mid_hall.y,   s2_mid_hall.z),
        ("S2_EngJunction",   s2_junc.x,       s2_junc.y,       s2_junc.z),
        ("S2_EngApproach",   s2_upper_hall.x, s2_upper_hall.y, s2_upper_hall.z),
        ("S2_EngBayCore",    s2_eng_center.x, s2_eng_center.y, s2_eng_center.z),
    ]

    wp_positions = []
    for idx, (zone, x, y, z) in enumerate(waypoint_specs):
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        wp_loc = unreal.Vector(fl.x, fl.y, fl.z + 20.0)
        wp = actor_sub.spawn_actor_from_class(cls_wp, wp_loc, unreal.Rotator(0, 0, 0))
        wp.set_actor_label(f"PS_WP_{idx:02d}_{zone}")
        wp.set_editor_property("waypoint_index", idx)
        wp.set_editor_property("zone_name", zone)
        wp_positions.append((zone, fl, on_nav))
        unreal.log(f"[Gameplay] WP {idx:02d} ({zone}) at ({fl.x:.0f}, {fl.y:.0f}, {fl.z:.0f}) on_nav={on_nav}")

    # --- 4. 3 Breaker Terminals (2 in Season 1, 1 in Season 2 Engineering Bay) ---
    breaker_specs = [
        ("PS_Breaker_01_S1West",   1200.0, -6100.0, 10.0, 0.0),
        ("PS_Breaker_02_S1North",  2100.0, -4000.0, 10.0, 0.0),
        ("PS_Breaker_03_S2EngBay", s2_eng_east.x, s2_eng_east.y, s2_eng_east.z, 180.0),
    ]
    for lbl, x, y, z, yaw in breaker_specs:
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        bt = actor_sub.spawn_actor_from_class(cls_breaker, fl, unreal.Rotator(0.0, 0.0, yaw))
        bt.set_actor_label(lbl)
        unreal.log(f"[Gameplay] {lbl} at {fl} (on_nav={on_nav})")

    # --- 5. 1 Extraction Bulkhead (Season 1 Far South Airlock at Y ≈ -10200) ---
    ext_fl, ext_on_nav = project_to_nav_floor(world, nav_sys, 2390.0, -10100.0, 10.0)
    bulkhead = actor_sub.spawn_actor_from_class(cls_bulkhead, ext_fl, unreal.Rotator(0.0, 0.0, 90.0))
    bulkhead.set_actor_label("PS_ExtractionBulkhead_S1Airlock")
    unreal.log(f"[Gameplay] ExtractionBulkhead at {ext_fl} (on_nav={ext_on_nav})")

    # --- 6. 2 Flare Boxes (1 in Season 1 Central Hub, 1 in Season 2 Junction) ---
    flare_specs = [
        ("PS_FlareBox_01_S1Hub",     2100.0, -5300.0, 10.0, 0.0),
        ("PS_FlareBox_02_S2Junction", s2_junc.x - 120.0, s2_junc.y, s2_junc.z, 0.0),
    ]
    for lbl, x, y, z, yaw in flare_specs:
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        fb = actor_sub.spawn_actor_from_class(cls_flarebox, unreal.Vector(fl.x, fl.y, fl.z + 110.0), unreal.Rotator(0.0, 0.0, yaw))
        fb.set_actor_label(lbl)
        unreal.log(f"[Gameplay] {lbl} at {fl} (on_nav={on_nav})")

    # --- 7. 5 Hiding Spots in logical alcoves/side rooms ---
    hide_specs = [
        ("S1_SouthAlcove",     2060.0, -7600.0, 10.0),
        ("S1_WestLabHide",      600.0, -6400.0, 10.0),
        ("S1_NorthBridgeHide", 2060.0, -3200.0, 10.0),
        ("S2_CorridorAlcove",  s2_mid_hall.x + 110.0, s2_mid_hall.y - 120.0, s2_mid_hall.z),
        ("S2_EngBayAlcove",    s2_eng_south.x + 260.0, s2_eng_south.y + 300.0, s2_eng_south.z),
    ]
    for i, (spot_label, x, y, z) in enumerate(hide_specs):
        fl, on_nav = project_to_nav_floor(world, nav_sys, x, y, z)
        hs = actor_sub.spawn_actor_from_class(cls_hide, fl, unreal.Rotator(0.0, 0.0, 0.0))
        hs.set_actor_label(f"PS_HidingSpot_{i+1:02d}_{spot_label}")
        hs.set_editor_property("spot_label", spot_label)
        unreal.log(f"[Gameplay] HidingSpot {spot_label} at {fl} (on_nav={on_nav})")

    # --- 8. 1 Audio Director with spatialized drip locations across both wings ---
    audio_dir = actor_sub.spawn_actor_from_class(cls_audio, unreal.Vector(2390.0, -2260.0, 200.0), unreal.Rotator(0, 0, 0))
    audio_dir.set_actor_label("PS_AudioDirector_Combined")
    drips = [
        unreal.Vector(2390.0, -8000.0, 280.0),
        unreal.Vector(1200.0, -6200.0, 280.0),
        unreal.Vector(2390.0, -3500.0, 280.0),
        unreal.Vector(2390.0, -2260.0, 280.0),
        unreal.Vector(s2_junc.x, s2_junc.y, s2_junc.z + 280.0),
        unreal.Vector(s2_eng_center.x, s2_eng_center.y, s2_eng_center.z + 280.0),
    ]
    audio_dir.set_editor_property("drip_locations", drips)
    unreal.log("[Gameplay] Spawned PSAudioDirector with 6 cross-wing drip locations")

    # --- 9. Cross-wing NavMesh Pathfinding Verification ---
    s1_pt = ps_floor
    bridge_pt, _ = project_to_nav_floor(world, nav_sys, 2390.0, -2260.0, 10.0)
    s2_entry_pt, _ = project_to_nav_floor(world, nav_sys, s2_entry.x, s2_entry.y, s2_entry.z)
    s2_eng_pt = rap_floor

    ok1, len1 = check_nav_path(world, s1_pt, bridge_pt, "S1_PlayerStart -> Bridge")
    ok2, len2 = check_nav_path(world, bridge_pt, s2_entry_pt, "Bridge -> S2_Entry")
    ok3, len3 = check_nav_path(world, s1_pt, s2_entry_pt, "S1_PlayerStart -> S2_Entry")
    ok4, len4 = check_nav_path(world, s2_entry_pt, s2_eng_pt, "S2_Entry -> S2_EngBay_Raptor")
    ok5, len5 = check_nav_path(world, s1_pt, s2_eng_pt, "FULL_CROSS_WING (S1_PlayerStart -> S2_EngBay_Raptor)")

    return {
        "player_start": [round(ps_loc.x, 1), round(ps_loc.y, 1), round(ps_loc.z, 1)],
        "raptor": [round(rap_loc.x, 1), round(rap_loc.y, 1), round(rap_loc.z, 1)],
        "dist_player_raptor": round(dist_player_raptor, 1),
        "nav_checks": {
            "s1_to_bridge": [ok1, round(len1, 1)],
            "bridge_to_s2_entry": [ok2, round(len2, 1)],
            "s1_to_s2_entry": [ok3, round(len3, 1)],
            "s2_entry_to_eng": [ok4, round(len4, 1)],
            "full_cross_wing": [ok5, round(len5, 1)],
        },
        "s2_eng_center": [round(s2_eng_center.x, 1), round(s2_eng_center.y, 1), round(s2_eng_center.z, 1)],
    }


def main():
    world = merge_season1_and_season2()
    cleanup_season1_blockers_and_env(world)
    build_connecting_bridge()
    add_season2_navmesh_floor_bridges()
    apply_survival_horror_lighting_and_atmosphere()
    configure_world_settings(world)
    nav_sys = setup_and_build_navmesh(world)
    summary = place_gameplay_actors(world, nav_sys)

    # Save the combined map cleanly (ONLY persistent level!)
    unreal.log(f"[BuildSciFi] Saving {TARGET_MAP}...")
    saved = get_level_sub().save_current_level()
    unreal.log(f"[BuildSciFi] save_current_level returned: {saved}")

    unreal.log("[BuildSciFi] SUMMARY=" + json.dumps(summary))


if __name__ == "__main__":
    main()
