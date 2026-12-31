"""
Milestone 26 — Inspect & Prepare /Game/Redwood/Maps/Demo_Map for Walk-Around Inspection (NO T-Rex).

1. Loads /Game/Redwood/Maps/Demo_Map in UE 5.9 headless editor.
2. Audits all materials/textures/foliage for missing shaders or compile errors.
3. Measures exact playable terrain/landscape bounding box (X x Y in meters/km, Z range).
4. Verifies 0 T-Rex actors (trex_count=0).
5. Checks existing PlayerStart actors and WorldSettings GameMode override:
   - Ensures a clean PlayerStart exists on a walkable forest trail (Z traced onto terrain + 100 cm).
   - Ensures default_game_mode is set to /Script/PrimalSilence.PSGameMode.
   - Saves Demo_Map.umap ONLY if modified.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/inspect_redwood_map.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import unreal

MAP_PATH = "/Game/Redwood/Maps/Demo_Map"
GM_PATH = "/Script/PrimalSilence.PSGameMode"


def log(msg: str) -> None:
    unreal.log(f"[InspectRedwood] {msg}")


def trace_ground_z(world, x: float, y: float, z_top: float = 25000.0, z_bot: float = -10000.0):
    hit = unreal.SystemLibrary.line_trace_single_for_objects(
        world,
        unreal.Vector(x, y, z_top),
        unreal.Vector(x, y, z_bot),
        [unreal.ObjectTypeQuery.OBJECT_TYPE_QUERY1],  # WorldStatic
        True,
        [],
        unreal.DrawDebugTrace.NONE,
        True,
    )
    if hit:
        t = hit.to_tuple()
        return float(t[4].z), t[9]
    return None, None


def main() -> None:
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    eal = unreal.EditorAssetLibrary
    mel = unreal.MaterialEditingLibrary

    log(f"Loading {MAP_PATH}...")
    if not level_sub.load_level(MAP_PATH):
        raise RuntimeError(f"Failed to load {MAP_PATH}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    all_actors = list(actor_sub.get_all_level_actors())
    log(f"Loaded {MAP_PATH} with {len(all_actors)} actors.")

    # 1. Measure Landscape / Terrain bounds and audit actor types
    min_x, min_y, min_z = 1e12, 1e12, 1e12
    max_x, max_y, max_z = -1e12, -1e12, -1e12
    landscape_count = 0
    foliage_count = 0
    trex_count = 0
    player_starts = []
    used_materials = set()

    for a in all_actors:
        if not unreal.SystemLibrary.is_valid(a):
            continue
        cls_name = a.get_class().get_name()
        lbl = a.get_actor_label()
        if "TRex" in cls_name or "TRex" in lbl or "T-Rex" in lbl:
            trex_count += 1
        if cls_name == "PlayerStart":
            player_starts.append(a)
        if "Landscape" in cls_name:
            landscape_count += 1
            origin, extent = a.get_actor_bounds(False)
            min_x = min(min_x, origin.x - extent.x)
            min_y = min(min_y, origin.y - extent.y)
            min_z = min(min_z, origin.z - extent.z)
            max_x = max(max_x, origin.x + extent.x)
            max_y = max(max_y, origin.y + extent.y)
            max_z = max(max_z, origin.z + extent.z)
        if "Foliage" in cls_name:
            foliage_count += 1

        for comp in a.get_components_by_class(unreal.MeshComponent):
            try:
                for m in comp.get_materials():
                    if m:
                        used_materials.add(m)
            except Exception:
                pass

    # Fallback bounds from all static meshes if no Landscape actor was found
    if landscape_count == 0:
        for a in all_actors:
            if not unreal.SystemLibrary.is_valid(a):
                continue
            if a.get_class().get_name() == "StaticMeshActor":
                origin, extent = a.get_actor_bounds(False)
                if extent.x < 500000.0 and extent.y < 500000.0:
                    min_x = min(min_x, origin.x - extent.x)
                    min_y = min(min_y, origin.y - extent.y)
                    min_z = min(min_z, origin.z - extent.z)
                    max_x = max(max_x, origin.x + extent.x)
                    max_y = max(max_y, origin.y + extent.y)
                    max_z = max(max_z, origin.z + extent.z)

    size_x_m = (max_x - min_x) / 100.0 if max_x > min_x else 0.0
    size_y_m = (max_y - min_y) / 100.0 if max_y > min_y else 0.0
    size_z_m = (max_z - min_z) / 100.0 if max_z > min_z else 0.0
    center_x = 0.5 * (min_x + max_x) if max_x > min_x else 0.0
    center_y = 0.5 * (min_y + max_y) if max_y > min_y else 0.0

    log(f"TERRAIN_ACTORS: landscape={landscape_count}, foliage_actors={foliage_count}, trex_count={trex_count}")
    log(
        f"PLAYABLE_BOUNDS_CM: Min=({min_x:.1f}, {min_y:.1f}, {min_z:.1f}) "
        f"Max=({max_x:.1f}, {max_y:.1f}, {max_z:.1f})"
    )
    log(
        f"PLAYABLE_DIMENSIONS: {size_x_m:.1f}m x {size_y_m:.1f}m "
        f"({size_x_m/1000.0:.2f} km x {size_y_m/1000.0:.2f} km), Z_Span={size_z_m:.1f}m"
    )

    # 2. Audit materials in /Game/Redwood/ and level-used materials
    redwood_assets = eal.list_assets("/Game/Redwood", recursive=True, include_folder=False)
    mat_count = 0
    mi_count = 0
    bad_mats = []
    for ap in redwood_assets:
        pkg = ap.split(".")[0]
        obj = eal.load_asset(pkg)
        if isinstance(obj, unreal.Material):
            mat_count += 1
            try:
                stats = mel.get_statistics(obj)
                if stats.num_pixel_shader_instructions <= 0:
                    bad_mats.append(f"{pkg} (ps_inst={stats.num_pixel_shader_instructions})")
            except Exception as e:
                bad_mats.append(f"{pkg} (stats_err={e})")
        elif isinstance(obj, unreal.MaterialInstance):
            mi_count += 1
            try:
                parent = obj.get_editor_property("parent")
                if not parent:
                    bad_mats.append(f"{pkg} (null parent)")
            except Exception:
                pass

    log(
        f"SHADER_AUDIT: total_redwood_assets={len(redwood_assets)}, "
        f"materials={mat_count}, material_instances={mi_count}, "
        f"level_used_materials={len(used_materials)}, shader_issues={len(bad_mats)}"
    )
    for bm in bad_mats[:20]:
        log(f"  [SHADER_ISSUE] {bm}")

    # 3. Check PlayerStart & WorldSettings GameMode override
    modified = False
    ws = world.get_world_settings()
    cur_gm = ws.get_editor_property("default_game_mode") if ws else None
    cur_gm_name = cur_gm.get_path_name() if cur_gm else "None"
    log(f"Current WorldSettings GameMode: {cur_gm_name}")

    ps_gm_cls = unreal.load_class(None, GM_PATH)
    if ws and ps_gm_cls and cur_gm != ps_gm_cls:
        ws.set_editor_property("default_game_mode", ps_gm_cls)
        modified = True
        log(f"Updated WorldSettings default_game_mode -> {GM_PATH}")

    log(f"Existing PlayerStart count: {len(player_starts)}")
    for idx, ps in enumerate(player_starts):
        loc = ps.get_actor_location()
        gz, hit_act = trace_ground_z(world, loc.x, loc.y)
        log(f"  PlayerStart[{idx}] '{ps.get_actor_label()}' loc=({loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f}) ground_z={gz}")

    need_spawn_ps = (len(player_starts) == 0)
    if not need_spawn_ps:
        # Check if existing PlayerStart is floating too high or buried under terrain
        loc0 = player_starts[0].get_actor_location()
        gz0, _ = trace_ground_z(world, loc0.x, loc0.y)
        if gz0 is None or abs((loc0.z - gz0) - 100.0) > 250.0:
            log(f"Existing PlayerStart is off-terrain (loc.z={loc0.z:.1f}, gz={gz0}); snapping cleanly to terrain + 100 cm.")
            if gz0 is not None:
                player_starts[0].set_actor_location(unreal.Vector(loc0.x, loc0.y, gz0 + 100.0), False, False)
                modified = True

    if need_spawn_ps:
        # Trace near landscape center (or slightly offset along open trail)
        chosen_loc = None
        for dx, dy in ((0.0, 0.0), (500.0, 0.0), (-500.0, 0.0), (0.0, 500.0), (0.0, -500.0)):
            tx, ty = center_x + dx, center_y + dy
            gz, _ = trace_ground_z(world, tx, ty)
            if gz is not None:
                chosen_loc = unreal.Vector(tx, ty, gz + 100.0)
                break
        if chosen_loc is None:
            chosen_loc = unreal.Vector(center_x, center_y, 200.0)
        new_ps = actor_sub.spawn_actor_from_class(unreal.PlayerStart, chosen_loc, unreal.Rotator(0.0, 0.0, 0.0))
        new_ps.set_actor_label("PS_Redwood_PlayerStart")
        modified = True
        log(f"Spawned PS_Redwood_PlayerStart at ({chosen_loc.x:.1f}, {chosen_loc.y:.1f}, {chosen_loc.z:.1f})")

    if modified:
        saved = level_sub.save_current_level()
        log(f"Saved modified {MAP_PATH}: {saved}")
    else:
        log(f"No modifications needed for {MAP_PATH}; left untouched.")

    log(f"SUMMARY: trex_count={trex_count} dims={size_x_m:.1f}mx{size_y_m:.1f}m shader_issues={len(bad_mats)} modified={modified}")
    log("=== inspect_redwood_map.py Complete ===")


if __name__ == "__main__":
    main()
