"""
Milestone 17 — Fix Tail-Blocking Rear Wall in /Game/Maps/L_DinoGym_Showcase.umap:

Inspects PS_DinoGym_Indoraptor (facing -X, so its tail extends toward +X up to ~+602 cm)
and locates the Scale Reference Wall ISM instances on PS_DinoGym_Builder at X ~ 305..335 cm
that clip/block the Indoraptor's tail.

Shifts ONLY that rear Scale Reference Wall assembly (wall slab, steel frame columns/header,
ruler ticks, 1m/2m/3m/4m hazard bars, and emissive meter pips) cleanly +450 cm in +X
(to X ~ 755..785 cm, > 150 cm clear behind the tail tip), verifies ZERO tail clipping,
rebuilds NavMesh, and saves /Game/Maps/L_DinoGym_Showcase.

Idempotent: if the rear wall is already >= 120 cm clear behind the tail tip, no double-shift occurs.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/fix_gym_rear_wall.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import unreal


GYM_MAP = "/Game/Maps/L_DinoGym_Showcase"
SHIFT_X_CM = 450.0  # Moves wall face from X=305 cm -> X=755 cm (>150 cm behind tail tip at ~602 cm)

# Bounding filter matching ONLY the Scale Reference Wall assembly in PSDinoGymBuilder::BuildScaleReferenceWall():
#   WallFaceX=305, WallBackX=335, MinY=-500..MaxY=500 (frames to +-516), Z=0..496.
#   Excludes: center showcase ring (X<=203), glass test corner (Y>=650), studio softbox rigs (Z>=520),
#   perimeter walls (X=+-2000), floor/ceiling/grid (Z<=2 or Z>=600).
REAR_WALL_X_MIN = 275.0
REAR_WALL_X_MAX = 365.0
REAR_WALL_Y_ABS_MAX = 535.0
REAR_WALL_Z_MIN = 5.0
REAR_WALL_Z_MAX = 510.0

TARGET_ISM_NAMES = (
    "WallInstances",
    "TrimFrameInstances",
    "HazardBarInstances",
    "BeaconCyanInstances",
    "BeaconAmberInstances",
)


def log(msg: str) -> None:
    unreal.log(f"[FixGymRearWall] {msg}")


def get_world():
    return unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def main():
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    log(f"Loading {GYM_MAP}...")
    if not level_sub.load_level(GYM_MAP):
        raise RuntimeError(f"Failed to load {GYM_MAP}")

    all_actors = list(actor_sub.get_all_level_actors())
    raptor = None
    builder = None
    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        lbl = a.get_actor_label()
        if lbl == "PS_DinoGym_Indoraptor" or a.get_class().get_name() == "PSRaptorCharacter":
            raptor = a
        elif lbl == "PS_DinoGym_Builder" or a.get_class().get_name() == "PSDinoGymBuilder":
            builder = a

    if not raptor:
        raise RuntimeError("Could not find PS_DinoGym_Indoraptor in L_DinoGym_Showcase!")
    if not builder:
        raise RuntimeError("Could not find PS_DinoGym_Builder in L_DinoGym_Showcase!")

    rap_loc = raptor.get_actor_location()
    rap_rot = raptor.get_actor_rotation()
    rap_orig, rap_ext = raptor.get_actor_bounds(False)
    tail_tip_x = rap_orig.x + rap_ext.x
    log(
        f"Indoraptor '{raptor.get_actor_label()}': loc=({rap_loc.x:.1f},{rap_loc.y:.1f},{rap_loc.z:.1f}) "
        f"yaw={rap_rot.yaw:.1f} bounds_o=({rap_orig.x:.1f},{rap_orig.y:.1f},{rap_orig.z:.1f}) "
        f"bounds_e=({rap_ext.x:.1f},{rap_ext.y:.1f},{rap_ext.z:.1f}) -> tail_tip_x={tail_tip_x:.1f} cm"
    )

    isms = builder.get_components_by_class(unreal.InstancedStaticMeshComponent)
    shifted_by_comp = {}
    total_shifted = 0
    wall_min_x_after = None

    for comp in isms:
        cname = comp.get_name()
        if cname not in TARGET_ISM_NAMES:
            continue
        count = comp.get_instance_count()
        shifted_here = 0
        for idx in range(count):
            xf = comp.get_instance_transform(idx, world_space=True)
            loc = xf.translation
            if (
                REAR_WALL_X_MIN <= loc.x <= REAR_WALL_X_MAX
                and abs(loc.y) <= REAR_WALL_Y_ABS_MAX
                and REAR_WALL_Z_MIN <= loc.z <= REAR_WALL_Z_MAX
            ):
                new_loc = unreal.Vector(loc.x + SHIFT_X_CM, loc.y, loc.z)
                new_xf = unreal.Transform(new_loc, xf.rotation.rotator(), xf.scale3d)
                comp.update_instance_transform(idx, new_xf, world_space=True, mark_render_state_dirty=True, teleport=True)
                shifted_here += 1
                total_shifted += 1
        if shifted_here > 0:
            shifted_by_comp[cname] = shifted_here
            log(f"Shifted {shifted_here} rear-wall instances in {cname} by +{SHIFT_X_CM:.0f} cm in +X")

    # Verify ZERO wall instances clip the Indoraptor's tail (check WallInstances in Y=[-535..+535], Z=[5..510], X in [0..1500])
    clipping_instances = []
    nearest_rear_wall_face_x = 1e9
    for comp in isms:
        if comp.get_name() != "WallInstances":
            continue
        for idx in range(comp.get_instance_count()):
            xf = comp.get_instance_transform(idx, world_space=True)
            loc = xf.translation
            half_x = abs(xf.scale3d.x) * 50.0
            face_x = loc.x - half_x
            if loc.x > 0.0 and loc.x < 1500.0 and abs(loc.y) <= REAR_WALL_Y_ABS_MAX and REAR_WALL_Z_MIN <= loc.z <= REAR_WALL_Z_MAX:
                if face_x < nearest_rear_wall_face_x:
                    nearest_rear_wall_face_x = face_x
                if face_x <= tail_tip_x + 20.0:
                    clipping_instances.append((idx, round(loc.x, 1), round(face_x, 1)))

    clearance_cm = nearest_rear_wall_face_x - tail_tip_x
    log(
        f"Verification: nearest rear wall front face X = {nearest_rear_wall_face_x:.1f} cm, "
        f"Indoraptor tail tip X = {tail_tip_x:.1f} cm -> clearance = {clearance_cm:.1f} cm, "
        f"clipping_instances = {len(clipping_instances)}"
    )
    if clipping_instances:
        raise RuntimeError(f"Rear wall still clips Indoraptor tail: {clipping_instances}")

    # Mark builder dirty & rebuild navigation so updated wall position is reflected in NavMesh
    world = get_world()
    if total_shifted > 0:
        builder.modify()
        unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
        unreal.SystemLibrary.execute_console_command(world, "BuildPaths")

    saved = level_sub.save_current_level()
    log(f"save_current_level({GYM_MAP}) returned: {saved}")

    summary = {
        "map": GYM_MAP,
        "saved": bool(saved),
        "tail_tip_x_cm": round(tail_tip_x, 1),
        "nearest_rear_wall_face_x_cm": round(nearest_rear_wall_face_x, 1),
        "tail_clearance_cm": round(clearance_cm, 1),
        "clipping_instances": len(clipping_instances),
        "total_instances_shifted": total_shifted,
        "shifted_by_component": shifted_by_comp,
    }
    log("SUMMARY=" + json.dumps(summary))


if __name__ == "__main__":
    main()
