"""
Milestone 23 — Rebuild /Game/Maps/DinoGym using the expanded 50m x 50m x 16m APSDinoGymBuilder
(ready for Map 2's much larger dinosaur, bright 360-deg studio lighting +3.6 EV, 10m scale wall).

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_dinogym_map.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import unreal

DINOGYM_MAP = "/Game/Maps/DinoGym"


def main():
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    unreal.log(f"[BuildDinoGym] Loading {DINOGYM_MAP}...")
    if not level_sub.load_level(DINOGYM_MAP):
        raise RuntimeError(f"Failed to load {DINOGYM_MAP}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    cls_builder = unreal.load_class(None, "/Script/PrimalSilence.PSDinoGymBuilder")
    if not cls_builder:
        raise RuntimeError("Could not load /Script/PrimalSilence.PSDinoGymBuilder — compile C++ first!")

    # Remove any stale spawned DinoGym actors before fresh rebuild
    builders = []
    for a in list(actor_sub.get_all_level_actors()):
        if not unreal.SystemLibrary.is_valid(a):
            continue
        if a.get_class() == cls_builder:
            builders.append(a)
        elif a.get_actor_label().startswith("PS_DinoGym_"):
            actor_sub.destroy_actor(a)

    if builders:
        builder = builders[0]
        for extra in builders[1:]:
            actor_sub.destroy_actor(extra)
    else:
        builder = actor_sub.spawn_actor_from_class(cls_builder, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
        builder.set_actor_label("PS_DinoGymBuilder")

    # Ensure NavMeshBoundsVolume exists
    nav_vols = [a for a in actor_sub.get_all_level_actors() if isinstance(a, unreal.NavMeshBoundsVolume)]
    if not nav_vols:
        nv = actor_sub.spawn_actor_from_class(
            unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 750), unreal.Rotator(0, 0, 0)
        )
        if nv:
            nv.set_actor_label("PS_DinoGym_NavMeshBoundsVolume")
            nv.set_actor_scale3d(unreal.Vector(26.0, 26.0, 8.5))

    unreal.log("[BuildDinoGym] Executing APSDinoGymBuilder::BuildDinoGym() (50m x 50m x 16m)...")
    builder.build_dino_gym()

    # Rebuild navigation synchronously
    try:
        nav_cdo = unreal.get_default_object(unreal.NavigationSystemV1)
        nav_cdo.set_editor_property("wait_for_async_loading_before_building_navigation_automatically", False)
    except Exception:
        pass
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")
    unreal.SystemLibrary.execute_console_command(world, "BuildPaths")

    saved = level_sub.save_current_level()
    unreal.log(f"[BuildDinoGym] Saved {DINOGYM_MAP}: {saved} (total actors={len(actor_sub.get_all_level_actors())})")


if __name__ == "__main__":
    main()
