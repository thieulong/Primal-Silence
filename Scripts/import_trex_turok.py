"""
Milestone 26 — Lane 3: T-Rex (Turok) GLB Importer, Animation Inventory & Wet-Skin PBR Material Builder.

Imports Models/t-rex-turok/source/t-rex 2.glb into /Game/Characters/TRex/:
  - Ensures clean SkeletalMesh at /Game/Characters/TRex/SK_TRex_Turok
  - Keeps Skeleton, embedded Albedo & Normal textures, and all imported UAnimSequence clips
  - Builds & assigns /Game/Characters/TRex/M_TRex_Turok_Wet (wet rain-ready PBR: Albedo + Normal 1.35x +
    albedo-luminance-modulated wet roughness 0.24..0.36 + Specular 0.68, UsedWithSkeletalMesh=True)
  - Logs exact SkeletalMesh bounds, bone orientation (forward/up axes), and every UAnimSequence path!

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_trex_turok.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SRC_GLB = os.path.join(REPO_ROOT, "Models", "t-rex-turok", "source", "t-rex 2.glb")
DEST_DIR = "/Game/Characters/TRex"
TARGET_SK_PATH = f"{DEST_DIR}/SK_TRex_Turok"
WET_MAT_NAME = "M_TRex_Turok_Wet"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


def log(msg: str) -> None:
    unreal.log(f"[M26_TRex] {msg}")


def import_glb(src_glb: str, dest_dir: str) -> None:
    if not EAL.does_directory_exist(dest_dir):
        EAL.make_directory(dest_dir)

    task = unreal.AssetImportTask()
    task.filename = src_glb
    task.destination_path = dest_dir
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset_tools.import_asset_tasks([task])
    log(f"AssetImportTask completed for {src_glb} -> {dest_dir}")


def list_all_assets(dest_dir: str):
    paths = EAL.list_assets(dest_dir, recursive=True, include_folder=False)
    loaded = []
    for p in sorted(paths):
        obj = EAL.load_asset(p)
        cls = obj.get_class().get_name() if obj else "None"
        if obj:
            loaded.append((p, obj, cls))
    log(f"Found {len(loaded)} total assets under {dest_dir}")
    return loaded


def identify_textures(assets):
    textures = [(p, obj) for (p, obj, cls) in assets if isinstance(obj, unreal.Texture2D)]
    log(f"Found {len(textures)} Texture2D asset(s)")

    albedo = None
    normal = None
    unassigned = []

    for p, tex in textures:
        name_l = os.path.basename(p).lower()
        comp = tex.get_editor_property("compression_settings")
        srgb = tex.get_editor_property("srgb")
        sx = tex.blueprint_get_size_x() if hasattr(tex, "blueprint_get_size_x") else -1
        sy = tex.blueprint_get_size_y() if hasattr(tex, "blueprint_get_size_y") else -1
        log(f"  Tex: {p} size={sx}x{sy} comp={comp} srgb={srgb}")

        if comp == unreal.TextureCompressionSettings.TC_NORMALMAP or "normal" in name_l or "_n" in name_l or name_l.endswith("_1"):
            normal = (p, tex)
        elif "basecolor" in name_l or "albedo" in name_l or "diffuse" in name_l or "_d" in name_l or name_l.endswith("_0"):
            albedo = (p, tex)
        else:
            unassigned.append((p, tex))

    for item in unassigned:
        if albedo is None:
            albedo = item
        elif normal is None:
            normal = item

    if albedo:
        albedo[1].set_editor_property("srgb", True)
        albedo[1].set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        EAL.save_asset(albedo[0], only_if_is_dirty=False)
        log(f"  -> Albedo: {albedo[0]}")
    if normal:
        normal[1].set_editor_property("srgb", False)
        normal[1].set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        EAL.save_asset(normal[0], only_if_is_dirty=False)
        log(f"  -> Normal: {normal[0]}")

    return (albedo[1] if albedo else None, normal[1] if normal else None)


def create_wet_pbr_material(albedo_tex, normal_tex):
    mat_path = f"{DEST_DIR}/{WET_MAT_NAME}"
    mat = EAL.load_asset(mat_path) if EAL.does_asset_exist(mat_path) else None
    if mat is not None:
        try:
            MEL.delete_all_material_expressions(mat)
        except Exception:
            pass
    else:
        asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        mat = asset_tools.create_asset(WET_MAT_NAME, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew())

    if not mat:
        unreal.log_error(f"[M26_TRex] Failed to create material {mat_path}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", True)

    # 1. Albedo (sRGB) -> subtle contrast & deep rain-wet darkening (0.94x)
    albedo_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -760, -260)
    if albedo_tex:
        albedo_node.set_editor_property("texture", albedo_tex)
    albedo_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    albedo_gain = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -520, -140)
    albedo_gain.set_editor_property("r", 0.96)
    albedo_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -240)
    MEL.connect_material_expressions(albedo_node, "RGB", albedo_mul, "A")
    MEL.connect_material_expressions(albedo_gain, "", albedo_mul, "B")
    ok_bc = MEL.connect_material_property(albedo_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 2. Procedural Wet Skin Roughness (0.24..0.36) modulated by Albedo luminance:
    #    brighter scale crests -> 0.24 (glistening wet), darker crevices -> 0.36 (slightly rougher)
    luma_weights = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -760, -20)
    luma_weights.set_editor_property("constant", unreal.LinearColor(0.299, 0.587, 0.114, 1.0))
    luma_dot = MEL.create_material_expression(mat, unreal.MaterialExpressionDotProduct, -520, -20)
    MEL.connect_material_expressions(albedo_node, "RGB", luma_dot, "A")
    MEL.connect_material_expressions(luma_weights, "", luma_dot, "B")

    luma_clamp = MEL.create_material_expression(mat, unreal.MaterialExpressionClamp, -360, -20)
    luma_clamp.set_editor_property("min_default", 0.0)
    luma_clamp.set_editor_property("max_default", 1.0)
    MEL.connect_material_expressions(luma_dot, "", luma_clamp, "")

    r_crevice = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 100)
    r_crevice.set_editor_property("r", 0.36)
    r_crest = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 170)
    r_crest.set_editor_property("r", 0.24)
    r_lerp = MEL.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -180, 60)
    MEL.connect_material_expressions(r_crevice, "", r_lerp, "A")
    MEL.connect_material_expressions(r_crest, "", r_lerp, "B")
    MEL.connect_material_expressions(luma_clamp, "", r_lerp, "Alpha")
    ok_rough = MEL.connect_material_property(r_lerp, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # Metallic = 0.04, Specular = 0.68 for glossy wet reptilian highlights
    metal_node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, -80)
    metal_node.set_editor_property("r", 0.04)
    MEL.connect_material_property(metal_node, "", unreal.MaterialProperty.MP_METALLIC)

    spec_node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -180, -10)
    spec_node.set_editor_property("r", 0.68)
    ok_spec = MEL.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

    # 3. Normal Map boosted 1.35x -> Normalize
    ok_norm = False
    if normal_tex:
        norm_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -760, 320)
        norm_node.set_editor_property("texture", normal_tex)
        norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

        norm_boost = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -760, 500)
        norm_boost.set_editor_property("constant", unreal.LinearColor(1.35, 1.35, 1.0, 1.0))

        norm_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -440, 360)
        MEL.connect_material_expressions(norm_node, "RGB", norm_mul, "A")
        MEL.connect_material_expressions(norm_boost, "", norm_mul, "B")

        norm_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionNormalize, -220, 360)
        MEL.connect_material_expressions(norm_mul, "", norm_norm, "VectorInput")
        ok_norm = MEL.connect_material_property(norm_norm, "", unreal.MaterialProperty.MP_NORMAL)

    log(f"Wet PBR pins: BC={ok_bc}, Norm={ok_norm}, Rough={ok_rough}, Spec={ok_spec}")
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    try:
        MEL.get_statistics(mat)
    except Exception:
        pass
    EAL.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Saved wet PBR material: {mat.get_path_name()}")
    return mat


def inspect_mesh_and_anims(skel_path: str, skel_mesh: unreal.SkeletalMesh, assets):
    log(f"=== SKELETAL MESH REPORT: {skel_path} ===")
    bounds = skel_mesh.get_bounds()
    origin = bounds.origin
    ext = bounds.box_extent
    bmin = unreal.Vector(origin.x - ext.x, origin.y - ext.y, origin.z - ext.z)
    bmax = unreal.Vector(origin.x + ext.x, origin.y + ext.y, origin.z + ext.z)
    log(f"  Bounds origin: ({origin.x:.2f}, {origin.y:.2f}, {origin.z:.2f})")
    log(f"  Bounds extent: ({ext.x:.2f}, {ext.y:.2f}, {ext.z:.2f})")
    log(f"  Bounds min:    ({bmin.x:.2f}, {bmin.y:.2f}, {bmin.z:.2f})")
    log(f"  Bounds max:    ({bmax.x:.2f}, {bmax.y:.2f}, {bmax.z:.2f})")
    log(f"  Bounds size:   X={ext.x*2:.2f} cm, Y={ext.y*2:.2f} cm, Z={ext.z*2:.2f} cm")

    # Inspect bone positions to determine exact forward/up axes (head vs tail vs feet)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tmp_actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)
    )
    try:
        smc = tmp_actor.skeletal_mesh_component
        smc.set_skeletal_mesh_asset(skel_mesh)
        num_bones = smc.get_num_bones()
        log(f"  Bone count: {num_bones}")
        for i in range(num_bones):
            bname = smc.get_bone_name(i)
            bl = str(bname).lower()
            if any(k in bl for k in ("head", "jaw", "neck", "pelvis", "hip", "root", "tail", "foot", "toe", "spine")):
                loc = smc.get_socket_location(bname)
                log(f"  KEY_BONE[{i:3d}] {str(bname):32s} cs=({loc.x:7.2f}, {loc.y:7.2f}, {loc.z:7.2f})")
    finally:
        actor_sub.destroy_actor(tmp_actor)

    anims = [(p, obj) for (p, obj, cls) in assets if isinstance(obj, unreal.AnimSequence)]
    log(f"=== ANIMATION SEQUENCES ({len(anims)}) ===")
    anim_list = []
    for p, a in anims:
        dur = a.get_play_length() if hasattr(a, "get_play_length") else -1.0
        log(f"  ANIM: {p}  (len={dur:.2f}s)")
        anim_list.append({"path": p, "name": a.get_name(), "len": round(float(dur), 3)})

    summary = {
        "skeletal_mesh": skel_path,
        "bounds_size_cm": [round(ext.x * 2, 2), round(ext.y * 2, 2), round(ext.z * 2, 2)],
        "bounds_min_cm": [round(bmin.x, 2), round(bmin.y, 2), round(bmin.z, 2)],
        "bounds_max_cm": [round(bmax.x, 2), round(bmax.y, 2), round(bmax.z, 2)],
        "anim_count": len(anim_list),
    }
    log("TREX_IMPORT_SUMMARY=" + json.dumps(summary))


def run() -> None:
    log(f"Source GLB: {SRC_GLB}")
    if not os.path.isfile(SRC_GLB):
        unreal.log_error(f"[M26_TRex] Source GLB not found: {SRC_GLB}")
        return

    import_glb(SRC_GLB, DEST_DIR)
    assets = list_all_assets(DEST_DIR)

    skel_meshes = [(p, obj) for (p, obj, cls) in assets if isinstance(obj, unreal.SkeletalMesh)]
    if not skel_meshes:
        unreal.log_error("[M26_TRex] No SkeletalMesh was imported!")
        return

    skel_path, skel_mesh = skel_meshes[0]
    log(f"Imported SkeletalMesh: {skel_path}")

    # Ensure clean canonical path /Game/Characters/TRex/SK_TRex_Turok
    clean_skel_path = skel_path.split(".")[0]
    if clean_skel_path != TARGET_SK_PATH:
        if EAL.does_asset_exist(TARGET_SK_PATH):
            EAL.delete_asset(TARGET_SK_PATH)
        if EAL.rename_asset(clean_skel_path, TARGET_SK_PATH):
            skel_path = TARGET_SK_PATH
            skel_mesh = EAL.load_asset(TARGET_SK_PATH)
            log(f"Renamed SkeletalMesh -> {TARGET_SK_PATH}")
        else:
            log(f"Keeping original SkeletalMesh path: {skel_path}")

    albedo_tex, normal_tex = identify_textures(assets)
    wet_mat = create_wet_pbr_material(albedo_tex, normal_tex)
    if wet_mat and skel_mesh:
        mats = list(skel_mesh.get_editor_property("materials"))
        if not mats:
            mats.append(unreal.SkeletalMaterial(material_interface=wet_mat, material_slot_name="TRex"))
        else:
            for sm in mats:
                sm.set_editor_property("material_interface", wet_mat)
        skel_mesh.set_editor_property("materials", mats)
        EAL.save_asset(skel_path, only_if_is_dirty=False)
        log(f"Assigned {wet_mat.get_path_name()} to {skel_path} ({len(mats)} slot(s))")

    # Re-list after rename to get final asset paths
    final_assets = list_all_assets(DEST_DIR)
    inspect_mesh_and_anims(skel_path, skel_mesh, final_assets)
    EAL.save_directory(DEST_DIR, only_if_is_dirty=False, recursive=True)
    log("DONE.")


if __name__ == "__main__":
    run()
