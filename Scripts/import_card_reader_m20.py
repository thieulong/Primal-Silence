"""
Milestone 20 — OMNY Card Reader GLB Importer (/Game/Props/CardReader/SM_OMNYCardReader).

Imports Models/lab-assets/card-reader/OMNYcard reader.glb into /Game/Props/CardReader/
via UE 5.9 Interchange with combine_static_meshes=True so all 32 sub-meshes combine into
one clean StaticMesh at /Game/Props/CardReader/SM_OMNYCardReader, saves all imported
assets in the folder, and logs exact asset path, triangle count, material slots,
local bounding box (X, Y, Z cm), and pivot offset for Phase 4 / PSEscapeDoor.cpp.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_card_reader_m20.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import os
import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SRC_GLB = os.path.join(REPO_ROOT, "Models/lab-assets/card-reader/OMNYcard reader.glb")
DEST_DIR = "/Game/Props/CardReader"
TARGET_MESH_NAME = "SM_OMNYCardReader"
TARGET_MESH_PATH = f"{DEST_DIR}/{TARGET_MESH_NAME}"

EAL = unreal.EditorAssetLibrary


def log(msg: str) -> None:
    unreal.log(f"[M20_CardReader] {msg}")


def get_mesh_triangle_count(mesh: unreal.StaticMesh) -> int:
    try:
        sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if sm_sub and hasattr(sm_sub, "get_number_triangles"):
            return int(sm_sub.get_number_triangles(mesh, 0))
    except Exception:
        pass
    try:
        if hasattr(mesh, "get_num_triangles"):
            return int(mesh.get_num_triangles(0))
    except Exception:
        pass
    return -1


def import_combined_glb(src_glb: str, dest_dir: str) -> bool:
    """Import GLB via UE 5.9 InterchangeManager with CombineStaticMeshesBehavior = combine all."""
    try:
        im = unreal.InterchangeManager.get_interchange_manager_scripted()
        source_data = im.create_source_data(src_glb)
        pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
        mesh_pipe = pipeline.get_editor_property("mesh_pipeline")

        # UE 5.9 uses combine_static_meshes_behavior enum instead of deprecated combine_static_meshes bool
        cur_behavior = mesh_pipe.get_editor_property("combine_static_meshes_behavior")
        enum_cls = type(cur_behavior)
        enum_members = [m for m in dir(enum_cls) if m.isupper()]
        log(f"combine_static_meshes_behavior default={cur_behavior}, options={enum_members}")
        chosen = None
        for pref in ("COMBINE_ALL", "ALL_STATIC_MESHES", "COMBINE", "ALL", "SINGLE"):
            for m in enum_members:
                if pref in m and "NONE" not in m and "NO_" not in m and "DONT" not in m and "DO_NOT" not in m:
                    chosen = getattr(enum_cls, m)
                    break
            if chosen is not None:
                break
        if chosen is not None:
            mesh_pipe.set_editor_property("combine_static_meshes_behavior", chosen)
            log(f"Set combine_static_meshes_behavior = {chosen}")
        else:
            log(f"Warning: could not auto-select combine enum from {enum_members}")

        try:
            mesh_pipe.set_editor_property("import_static_meshes", True)
        except Exception:
            pass
        try:
            pipeline.set_editor_property("reimport_strategy", unreal.ReimportStrategyFlags.APPLY_NO_PROPERTIES)
        except Exception:
            pass

        params = unreal.ImportAssetParameters()
        params.is_automated = True
        params.replace_existing = True
        try:
            params.override_pipelines = [pipeline]
        except Exception:
            params.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

        ok = im.import_asset(dest_dir, source_data, params)
        log(f"InterchangeManager.import_asset(combine_static_meshes_behavior={chosen}) returned: {ok}")
        return bool(ok)
    except Exception as e:
        log(f"InterchangeManager custom pipeline exception ({e}); falling back to AssetImportTask.")
        return False


def merge_meshes_fallback(static_meshes, target_path: str):
    """Fallback: spawn all sub-meshes at origin and merge into a single StaticMesh."""
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    spawned = []
    try:
        for pkg_path, mesh in static_meshes:
            act = actor_sub.spawn_actor_from_class(
                unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)
            )
            smc = act.get_component_by_class(unreal.StaticMeshComponent)
            smc.set_static_mesh(mesh)
            spawned.append(act)

        opts = unreal.MergeStaticMeshActorsOptions()
        opts.base_package_name = target_path
        opts.destroy_source_actors = False
        opts.spawn_merged_actor = False
        try:
            opts.mesh_merging_settings.pivot_point_at_zero = True
            opts.mesh_merging_settings.merge_materials = False
            opts.mesh_merging_settings.bake_vertex_data_to_mesh = False
        except Exception:
            pass

        merged = sm_sub.merge_static_mesh_actors(spawned, opts)
        log(f"merge_static_mesh_actors({len(spawned)} parts) -> {merged}")
        return EAL.load_asset(target_path)
    finally:
        for a in spawned:
            if unreal.SystemLibrary.is_valid(a):
                actor_sub.destroy_actor(a)


def main() -> None:
    if not os.path.exists(SRC_GLB):
        raise FileNotFoundError(f"Missing source GLB: {SRC_GLB}")

    # Clean destination directory so no stale uncombined sub-meshes remain
    if EAL.does_directory_exist(DEST_DIR):
        old_assets = EAL.list_assets(DEST_DIR, recursive=True, include_folder=False)
        for ap in old_assets:
            EAL.delete_asset(ap.split(".")[0])
    else:
        EAL.make_directory(DEST_DIR)

    log(f"Importing '{SRC_GLB}' -> '{DEST_DIR}'...")
    ok = import_combined_glb(SRC_GLB, DEST_DIR)

    assets = EAL.list_assets(DEST_DIR, recursive=True, include_folder=False)
    if not ok or not assets:
        log("Running AssetImportTask fallback...")
        task = unreal.AssetImportTask()
        task.filename = SRC_GLB
        task.destination_path = DEST_DIR
        task.destination_name = TARGET_MESH_NAME
        task.replace_existing = True
        task.replace_existing_settings = True
        task.automated = True
        task.save = True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        assets = EAL.list_assets(DEST_DIR, recursive=True, include_folder=False)

    log(f"Imported assets in {DEST_DIR} ({len(assets)}):")
    static_meshes = []
    for ap in assets:
        pkg_path = ap.split(".")[0]
        obj = EAL.load_asset(pkg_path)
        cls_name = obj.get_class().get_name() if obj else "None"
        log(f"  - {pkg_path} ({cls_name})")
        if isinstance(obj, unreal.StaticMesh):
            static_meshes.append((pkg_path, obj))

    if not static_meshes:
        raise RuntimeError(f"No StaticMesh found in {DEST_DIR} after importing {SRC_GLB}")

    target_mesh = None
    if len(static_meshes) == 1:
        src_path, src_obj = static_meshes[0]
        if src_path != TARGET_MESH_PATH:
            log(f"Renaming combined StaticMesh {src_path} -> {TARGET_MESH_PATH}")
            if not EAL.rename_asset(src_path, TARGET_MESH_PATH):
                EAL.duplicate_asset(src_path, TARGET_MESH_PATH)
        target_mesh = EAL.load_asset(TARGET_MESH_PATH)
    else:
        log(f"Multiple StaticMeshes imported ({len(static_meshes)}); merging all into {TARGET_MESH_PATH}...")
        target_mesh = merge_meshes_fallback(static_meshes, TARGET_MESH_PATH)

    if not isinstance(target_mesh, unreal.StaticMesh):
        raise RuntimeError(f"Failed to obtain combined StaticMesh at {TARGET_MESH_PATH}")

    # Save all assets in /Game/Props/CardReader/
    final_assets = EAL.list_assets(DEST_DIR, recursive=True, include_folder=False)
    saved_count = 0
    for ap in final_assets:
        pkg_path = ap.split(".")[0]
        if EAL.save_asset(pkg_path, only_if_is_dirty=False):
            saved_count += 1
    log(f"Final asset list in {DEST_DIR} ({len(final_assets)}, saved={saved_count}): {final_assets}")

    # Inspect and log exact metrics for SM_OMNYCardReader
    bb = target_mesh.get_bounding_box()
    size = bb.max - bb.min
    center = (bb.min + bb.max) * 0.5
    tri_count = get_mesh_triangle_count(target_mesh)
    static_mats = target_mesh.get_editor_property("static_materials")
    mat_slots = []
    for idx, sm in enumerate(static_mats):
        slot_name = str(sm.get_editor_property("material_slot_name"))
        mat_if = sm.get_editor_property("material_interface")
        mat_path = mat_if.get_path_name() if mat_if else "None"
        mat_slots.append(f"[{idx}] {slot_name} -> {mat_path}")

    log(f"VERIFIED_ASSET_PATH: {TARGET_MESH_PATH}")
    log(f"TRIANGLE_COUNT_LOD0: {tri_count}")
    log(f"MATERIAL_SLOTS ({len(mat_slots)}): {mat_slots}")
    log(
        f"LOCAL_BBOX_CM: Min=({bb.min.x:.2f}, {bb.min.y:.2f}, {bb.min.z:.2f}) "
        f"Max=({bb.max.x:.2f}, {bb.max.y:.2f}, {bb.max.z:.2f}) "
        f"Size=({size.x:.2f}, {size.y:.2f}, {size.z:.2f})"
    )
    log(
        f"PIVOT_OFFSET_CM: CenterRelPivot=({center.x:.2f}, {center.y:.2f}, {center.z:.2f}) "
        f"BottomZ={bb.min.z:.2f} TopZ={bb.max.z:.2f}"
    )
    log("=== import_card_reader_m20.py Complete ===")


if __name__ == "__main__":
    main()
