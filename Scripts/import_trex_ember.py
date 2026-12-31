"""
Milestone 27 — Lane 3: Ember 2025 T-Rex FBX Importer, Realistic Leathery PBR + Photoreal Eye Materials,
UE 5.9 IK Rig / IK Retargeter Batch Retargeting (from SK_TRex_Turok -> SK_TRex_Ember),
and Foot-Stride Ground Speed Calibration.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_trex_ember.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import math
import os
import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SRC_DIR = os.path.join(REPO_ROOT, "Models", "jurassic-world-rebirth-ember-2025")
SRC_FBX = os.path.join(SRC_DIR, "source", "Ember_2025.fbx")
TEX_DIR = os.path.join(SRC_DIR, "textures")

DEST_DIR = "/Game/Characters/TRexEmber"
ANIM_DEST_DIR = f"{DEST_DIR}/Animations"
TARGET_SK_PATH = f"{DEST_DIR}/SK_TRex_Ember"
TUROK_SK_PATH = "/Game/Characters/TRex/SK_TRex_Turok"
TUROK_ANIM_PREFIX = "/Game/Characters/TRex/t-rex_2/SkeletalMeshes/t-rex_2"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary

KEY_ANIM_NAMES = [
    "walk_loop",
    "walk_slow_loop",
    "walk_head_low",
    "sprint_loop",
    "sprint_head_left",
    "sprint_head_right",
    "idle_investigate",
    "idle_investigate_loop",
    "look_forward",
    "look_left",
    "look_right",
    "ROAR",
    "Big_roar_step",
    "chase_bite",
    "walk_bite",
    "human_bite",
    "human_shake",
    "human_kill",
    "run_head_butt_right",
    "head_butt_left",
    "stunned",
    "hit_head_1",
    "turn_90_left",
    "turn_90_right",
    "step_back",
]


def log(msg: str) -> None:
    unreal.log(f"[M27_TRexEmber] {msg}")


def ensure_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


def import_fbx_skeletal_mesh():
    ensure_dir(DEST_DIR)
    ensure_dir(ANIM_DEST_DIR)

    task = unreal.AssetImportTask()
    task.filename = SRC_FBX
    task.destination_path = DEST_DIR
    task.destination_name = "SK_TRex_Ember"
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    log(f"Imported FBX: {SRC_FBX} -> {DEST_DIR}")

    # Locate the imported SkeletalMesh (rename to SK_TRex_Ember if Interchange placed it in a subfolder)
    if EAL.does_asset_exist(TARGET_SK_PATH):
        sk = EAL.load_asset(TARGET_SK_PATH)
        if isinstance(sk, unreal.SkeletalMesh):
            return TARGET_SK_PATH, sk

    for p in sorted(EAL.list_assets(DEST_DIR, recursive=True, include_folder=False)):
        obj = EAL.load_asset(p)
        if isinstance(obj, unreal.SkeletalMesh):
            clean_p = p.split(".")[0]
            if clean_p != TARGET_SK_PATH:
                if EAL.does_asset_exist(TARGET_SK_PATH):
                    EAL.delete_asset(TARGET_SK_PATH)
                if EAL.rename_asset(clean_p, TARGET_SK_PATH):
                    return TARGET_SK_PATH, EAL.load_asset(TARGET_SK_PATH)
            return clean_p, obj

    raise RuntimeError("No SkeletalMesh found after importing Ember_2025.fbx!")


def import_texture(filename: str, asset_name: str, kind: str):
    full_path = os.path.join(TEX_DIR, filename)
    if not os.path.isfile(full_path):
        unreal.log_warning(f"[M27_TRexEmber] Missing texture file: {full_path}")
        return None

    task = unreal.AssetImportTask()
    task.filename = full_path
    task.destination_path = DEST_DIR
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    ue_path = f"{DEST_DIR}/{asset_name}"
    tex = EAL.load_asset(ue_path)
    if not tex:
        unreal.log_warning(f"[M27_TRexEmber] Failed to load imported texture {ue_path}")
        return None

    if kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif kind == "linear":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)

    EAL.save_asset(ue_path, only_if_is_dirty=False)
    log(f"Imported texture {ue_path} ({tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()}, kind={kind})")
    return tex


def create_or_reset_material(mat_name: str):
    mat_path = f"{DEST_DIR}/{mat_name}"
    mat = EAL.load_asset(mat_path) if EAL.does_asset_exist(mat_path) else None
    if mat is not None:
        try:
            MEL.delete_all_material_expressions(mat)
        except Exception:
            pass
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            mat_name, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew()
        )
    return mat_path, mat


def build_ember_materials(tex_diff, tex_rg, tex_rough, tex_eye):
    # 1. M_TRex_Ember_Skin — Realistic non-plastic leathery hide (Roughness 0.42..0.78, Specular 0.35, RG normal)
    skin_path, skin_mat = create_or_reset_material("M_TRex_Ember_Skin")
    skin_mat.set_editor_property("used_with_skeletal_mesh", True)
    skin_mat.set_editor_property("two_sided", True)

    n_diff = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionTextureSample, -760, -260)
    if tex_diff:
        n_diff.set_editor_property("texture", tex_diff)
    n_diff.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    MEL.connect_material_property(n_diff, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)

    # Roughness: remap Ember_2025_Roughness (R) into realistic leathery [0.42, 0.78] (ZERO plastic gloss!)
    n_rough_tex = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionTextureSample, -760, 20)
    if tex_rough:
        n_rough_tex.set_editor_property("texture", tex_rough)
    n_rough_tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    r_min = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionConstant, -520, -40)
    r_min.set_editor_property("r", 0.42)
    r_max = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionConstant, -520, 40)
    r_max.set_editor_property("r", 0.78)
    r_lerp = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionLinearInterpolate, -320, 20)
    MEL.connect_material_expressions(r_min, "", r_lerp, "A")
    MEL.connect_material_expressions(r_max, "", r_lerp, "B")
    MEL.connect_material_expressions(n_rough_tex, "R", r_lerp, "Alpha")

    r_clamp = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionClamp, -140, 20)
    r_clamp.set_editor_property("min_default", 0.42)
    r_clamp.set_editor_property("max_default", 0.78)
    MEL.connect_material_expressions(r_lerp, "", r_clamp, "")
    MEL.connect_material_property(r_clamp, "", unreal.MaterialProperty.MP_ROUGHNESS)

    n_spec = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionConstant, -220, -140)
    n_spec.set_editor_property("r", 0.35)
    MEL.connect_material_property(n_spec, "", unreal.MaterialProperty.MP_SPECULAR)

    n_metal = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionConstant, -220, -70)
    n_metal.set_editor_property("r", 0.02)
    MEL.connect_material_property(n_metal, "", unreal.MaterialProperty.MP_METALLIC)

    if tex_rg:
        n_norm = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionTextureSample, -760, 300)
        n_norm.set_editor_property("texture", tex_rg)
        n_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

        n_boost = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionConstant3Vector, -760, 480)
        n_boost.set_editor_property("constant", unreal.LinearColor(1.25, 1.25, 1.0, 1.0))
        n_mul = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionMultiply, -460, 340)
        MEL.connect_material_expressions(n_norm, "RGB", n_mul, "A")
        MEL.connect_material_expressions(n_boost, "", n_mul, "B")
        n_unit = MEL.create_material_expression(skin_mat, unreal.MaterialExpressionNormalize, -220, 340)
        MEL.connect_material_expressions(n_mul, "", n_unit, "VectorInput")
        MEL.connect_material_property(n_unit, "", unreal.MaterialProperty.MP_NORMAL)

    MEL.layout_material_expressions(skin_mat)
    MEL.recompile_material(skin_mat)
    try:
        MEL.get_statistics(skin_mat)
    except Exception:
        pass
    EAL.save_asset(skin_path, only_if_is_dirty=False)
    log(f"Compiled & saved {skin_path}")

    # 2. M_TRex_Ember_Eye — Photoreal amber eyes with glossy cornea (0.08) + subtle amber tapetum glow (1.0)
    eye_path, eye_mat = create_or_reset_material("M_TRex_Ember_Eye")
    eye_mat.set_editor_property("used_with_skeletal_mesh", True)
    eye_mat.set_editor_property("two_sided", False)

    n_eye = MEL.create_material_expression(eye_mat, unreal.MaterialExpressionTextureSample, -620, -140)
    if tex_eye:
        n_eye.set_editor_property("texture", tex_eye)
    n_eye.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    MEL.connect_material_property(n_eye, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)

    n_em_str = MEL.create_material_expression(eye_mat, unreal.MaterialExpressionScalarParameter, -620, 80)
    n_em_str.set_editor_property("parameter_name", "EyeGlowStrength")
    n_em_str.set_editor_property("default_value", 1.0)
    n_em_mul = MEL.create_material_expression(eye_mat, unreal.MaterialExpressionMultiply, -320, -20)
    MEL.connect_material_expressions(n_eye, "RGB", n_em_mul, "A")
    MEL.connect_material_expressions(n_em_str, "", n_em_mul, "B")
    MEL.connect_material_property(n_em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    n_eye_r = MEL.create_material_expression(eye_mat, unreal.MaterialExpressionConstant, -320, 140)
    n_eye_r.set_editor_property("r", 0.08)
    MEL.connect_material_property(n_eye_r, "", unreal.MaterialProperty.MP_ROUGHNESS)

    n_eye_s = MEL.create_material_expression(eye_mat, unreal.MaterialExpressionConstant, -320, 210)
    n_eye_s.set_editor_property("r", 0.85)
    MEL.connect_material_property(n_eye_s, "", unreal.MaterialProperty.MP_SPECULAR)

    MEL.layout_material_expressions(eye_mat)
    MEL.recompile_material(eye_mat)
    try:
        MEL.get_statistics(eye_mat)
    except Exception:
        pass
    EAL.save_asset(eye_path, only_if_is_dirty=False)
    log(f"Compiled & saved {eye_path}")

    return skin_mat, eye_mat


def inspect_and_assign_materials(skel_path, skel_mesh, skin_mat, eye_mat):
    mats = list(skel_mesh.get_editor_property("materials"))
    log(f"SK_TRex_Ember has {len(mats)} material slot(s):")
    for idx, sm in enumerate(mats):
        slot_name = str(sm.get_editor_property("material_slot_name"))
        is_eye = any(k in slot_name.lower() for k in ("eye", "cornea", "iris", "lens", "pupil"))
        chosen = eye_mat if is_eye else skin_mat
        sm.set_editor_property("material_interface", chosen)
        log(f"  Slot[{idx}] '{slot_name}' -> {chosen.get_name()}")
    skel_mesh.set_editor_property("materials", mats)
    EAL.save_asset(skel_path, only_if_is_dirty=False)

    bounds = skel_mesh.get_bounds()
    origin = bounds.origin
    ext = bounds.box_extent
    bmin = unreal.Vector(origin.x - ext.x, origin.y - ext.y, origin.z - ext.z)
    bmax = unreal.Vector(origin.x + ext.x, origin.y + ext.y, origin.z + ext.z)
    log(f"=== SK_TRex_Ember BOUNDS ===")
    log(f"  Min:  ({bmin.x:.2f}, {bmin.y:.2f}, {bmin.z:.2f})")
    log(f"  Max:  ({bmax.x:.2f}, {bmax.y:.2f}, {bmax.z:.2f})")
    log(f"  Size: X={ext.x*2:.2f} cm, Y={ext.y*2:.2f} cm, Z={ext.z*2:.2f} cm")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tmp = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    bones = []
    try:
        smc = tmp.skeletal_mesh_component
        smc.set_skeletal_mesh_asset(skel_mesh)
        nb = smc.get_num_bones()
        log(f"  Bone count: {nb}")
        for i in range(nb):
            bname = str(smc.get_bone_name(i))
            parent = str(smc.get_parent_bone(bname))
            loc = smc.get_socket_location(bname)
            bones.append((i, bname, parent, loc))
            bl = bname.lower()
            if any(k in bl for k in (
                "hip", "pelvis", "root", "spine", "chest", "neck", "head", "jaw",
                "tail", "leg", "knee", "foot", "ankle", "horse", "arm", "hand", "eye", "breath",
            )):
                if "twist" not in bl and "scale" not in bl and "muscle" not in bl and "flesh" not in bl:
                    log(f"  BONE[{i:3d}] {bname:36s} parent={parent:30s} cs=({loc.x:7.2f}, {loc.y:7.2f}, {loc.z:7.2f})")
    finally:
        actor_sub.destroy_actor(tmp)

    return bones, (ext.x * 2, ext.y * 2, ext.z * 2), bmin, bmax


def find_bone_by_tokens(bone_names, include_tokens, exclude_tokens=("twist", "muscle", "flesh", "scale", "roll", "helper")):
    for bn in bone_names:
        bl = bn.lower()
        if any(ex in bl for ex in exclude_tokens):
            continue
        if all(tok in bl for tok in include_tokens):
            return bn
    return None


def get_skeleton_bone_names(skel_mesh):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tmp = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    names = []
    try:
        smc = tmp.skeletal_mesh_component
        smc.set_skeletal_mesh_asset(skel_mesh)
        for i in range(smc.get_num_bones()):
            names.append(str(smc.get_bone_name(i)))
    finally:
        actor_sub.destroy_actor(tmp)
    return names


def build_ik_rig_and_retarget(turok_sk, ember_sk, ember_bones_info):
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    turok_names = get_skeleton_bone_names(turok_sk)
    ember_names = [b[1] for b in ember_bones_info]

    # Delete RTG first so IKRig assets have zero referencers if re-running!
    rtg_path = f"{DEST_DIR}/RTG_TRex_TurokToEmber"
    if EAL.does_asset_exist(rtg_path):
        EAL.delete_asset(rtg_path)

    def _create_ik_rig(rig_name, skel_mesh):
        rig_path = f"{DEST_DIR}/{rig_name}"
        if EAL.does_asset_exist(rig_path):
            EAL.delete_asset(rig_path)
        rig = EAL.load_asset(rig_path) if EAL.does_asset_exist(rig_path) else None
        if rig is None:
            rig = asset_tools.create_asset(rig_name, DEST_DIR, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
        ctrl = unreal.IKRigController.get_controller(rig)
        ctrl.set_skeletal_mesh(skel_mesh)
        for ch in list(ctrl.get_retarget_chains()):
            try:
                ctrl.remove_retarget_chain(ch.chain_name)
            except Exception:
                pass
        return rig_path, rig, ctrl

    # --- Source IK Rig: IKR_TRex_Turok (63 bones) ---
    src_rig_path, src_rig, src_ctrl = _create_ik_rig("IKR_TRex_Turok", turok_sk)
    src_root = find_bone_by_tokens(turok_names, ["jt_hips_c"]) or find_bone_by_tokens(turok_names, ["hips"])
    if src_root:
        src_ctrl.set_retarget_root(src_root)
        log(f"IKR_TRex_Turok root: {src_root}")

    src_chains = [
        ("Spine",    find_bone_by_tokens(turok_names, ["jt_spine1"]), find_bone_by_tokens(turok_names, ["jt_spine2"])),
        ("Neck",     find_bone_by_tokens(turok_names, ["jt_neck1"]),  find_bone_by_tokens(turok_names, ["jt_neck3"])),
        ("Head",     find_bone_by_tokens(turok_names, ["jt_head"]),   find_bone_by_tokens(turok_names, ["jt_head"])),
        ("Jaw",      find_bone_by_tokens(turok_names, ["jt_jaw"]),    find_bone_by_tokens(turok_names, ["jt_jaw"])),
        ("Tail",     find_bone_by_tokens(turok_names, ["jt_tail1"]),  find_bone_by_tokens(turok_names, ["jt_tail6"])),
        ("LeftLeg",  find_bone_by_tokens(turok_names, ["jt_hip_l"]),  find_bone_by_tokens(turok_names, ["jt_foot_l"])),
        ("RightLeg", find_bone_by_tokens(turok_names, ["jt_hip_r"]),  find_bone_by_tokens(turok_names, ["jt_foot_r"])),
        ("LeftArm",  find_bone_by_tokens(turok_names, ["arm", "_l_"]), find_bone_by_tokens(turok_names, ["hand", "_l_"])),
        ("RightArm", find_bone_by_tokens(turok_names, ["arm", "_r_"]), find_bone_by_tokens(turok_names, ["hand", "_r_"])),
    ]
    for cname, b_start, b_end in src_chains:
        if b_start and b_end:
            src_ctrl.add_retarget_chain(cname, b_start, b_end, "")
            log(f"  Src chain {cname:10s}: {b_start} -> {b_end}")
    EAL.save_asset(src_rig_path, only_if_is_dirty=False)

    # --- Target IK Rig: IKR_TRex_Ember (JWE2 armature) ---
    dst_rig_path, dst_rig, dst_ctrl = _create_ik_rig("IKR_TRex_Ember", ember_sk)
    dst_root = (
        find_bone_by_tokens(ember_names, ["def_c_hips"])
        or find_bone_by_tokens(ember_names, ["hips"])
        or find_bone_by_tokens(ember_names, ["pelvis"])
    )
    if dst_root:
        dst_ctrl.set_retarget_root(dst_root)
        log(f"IKR_TRex_Ember root: {dst_root}")

    # Exact Ember_2025 JWE2 bone chains (verified from FBX bone dump)
    dst_chains = [
        ("Spine",    "def_c_spine1_joint", "def_c_chest_joint"),
        ("Neck",     "def_c_neck1_joint",  "def_c_neck4_joint"),
        ("Head",     "def_c_head_joint",   "def_c_head_joint"),
        ("Jaw",      "def_c_jaw_joint",    "def_c_jaw_joint"),
        ("Tail",     "def_c_tail1_joint",  "def_c_tail9_joint"),
        ("LeftLeg",  "bip_hip_l",          "def_foot_joint_L"),
        ("RightLeg", "bip_hip_r",          "def_foot_joint_R"),
        ("LeftArm",  "bip_upperarm_l",     "def_hand_joint_L"),
        ("RightArm", "bip_upperarm_r",     "def_hand_joint_R"),
    ]
    for cname, b_start, b_end in dst_chains:
        if b_start in ember_names and b_end in ember_names:
            dst_ctrl.add_retarget_chain(cname, b_start, b_end, "")
            log(f"  Dst chain {cname:10s}: {b_start} -> {b_end}")
    EAL.save_asset(dst_rig_path, only_if_is_dirty=False)

    # --- IK Retargeter: RTG_TRex_TurokToEmber ---
    rtg_path = f"{DEST_DIR}/RTG_TRex_TurokToEmber"
    if EAL.does_asset_exist(rtg_path):
        EAL.delete_asset(rtg_path)
    rtg = asset_tools.create_asset("RTG_TRex_TurokToEmber", DEST_DIR, unreal.IKRetargeter, unreal.IKRetargetFactory())
    rtg_ctrl = unreal.IKRetargeterController.get_controller(rtg)
    rtg_ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    rtg_ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    try:
        rtg_ctrl.add_default_ops()
        log("Added default IKRetargeter ops")
    except Exception as exc:
        log(f"add_default_ops note: {exc}")
    try:
        rtg_ctrl.auto_map_chains(unreal.AutoMapChainType.EXACT, True)
        log("Auto-mapped EXACT chains successfully")
    except Exception as exc:
        log(f"auto_map_chains note: {exc}")
    EAL.save_asset(rtg_path, only_if_is_dirty=False)
    log(f"Saved IK Retargeter: {rtg_path}")

    # --- Batch-retarget all 25 showcase animations ---
    asset_registry = unreal.AssetRegistryHelpers.get_asset_registry()
    assets_to_retarget = []
    for aname in KEY_ANIM_NAMES:
        ap = f"{TUROK_ANIM_PREFIX}{aname}.t-rex_2{aname}"
        adata = asset_registry.get_asset_by_object_path(ap)
        if adata and adata.is_valid():
            assets_to_retarget.append(adata)
        else:
            unreal.log_warning(f"[M27_TRexEmber] Missing source anim: {ap}")

    log(f"Batch-retargeting {len(assets_to_retarget)} animations -> {ANIM_DEST_DIR}...")
    retargeted_paths = []
    try:
        retargeted_assets = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
            assets_to_retarget,
            turok_sk,
            ember_sk,
            rtg,
            search="t-rex_2",
            replace="Anim_TRexEmber_",
            prefix="",
            suffix="",
            target_path=ANIM_DEST_DIR,
        )
        for ra in retargeted_assets:
            src_pkg = str(ra.package_name)
            aname = os.path.basename(src_pkg)
            dst_pkg = f"{ANIM_DEST_DIR}/{aname}"
            if src_pkg != dst_pkg:
                if EAL.does_asset_exist(dst_pkg):
                    EAL.delete_asset(dst_pkg)
                if EAL.rename_asset(src_pkg, dst_pkg):
                    retargeted_paths.append(dst_pkg)
                else:
                    retargeted_paths.append(src_pkg)
            else:
                retargeted_paths.append(src_pkg)
        log(f"Successfully retargeted {len(retargeted_paths)} animations!")
        for rp in sorted(retargeted_paths):
            log(f"  RETARGETED: {rp}")
    except Exception as exc:
        unreal.log_error(f"[M27_TRexEmber] IKRetargetBatchOperation failed: {exc}")

    # Measure foot-stride ground speed on retargeted walk_loop, walk_head_low, sprint_loop at 1.05x scale (5.20m)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    tmp = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        smc = tmp.skeletal_mesh_component
        smc.set_skeletal_mesh_asset(ember_sk)
        for clip_key in ("walk_loop", "walk_head_low", "sprint_loop"):
            clip_path = f"{ANIM_DEST_DIR}/Anim_TRexEmber_{clip_key}"
            seq = EAL.load_asset(clip_path)
            if not seq:
                continue
            dur = float(seq.get_play_length())
            # Sample left foot Y along the clip to measure planted backward sweep per cycle
            smc.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
            smc.play_animation(seq, False)
            min_y, max_y = 1e9, -1e9
            samples = 24
            for si in range(samples):
                t = dur * (float(si) / float(samples))
                smc.set_position(t, False)
                smc.tick_animation(0.0, False)
                smc.refresh_bone_transforms()
                floc = smc.get_socket_location("def_foot_joint_L")
                if floc.y < min_y:
                    min_y = floc.y
                if floc.y > max_y:
                    max_y = floc.y
            stride_one_foot = max(0.0, max_y - min_y) * 1.05
            # Full cycle has 2 steps (left + right foot) -> total distance per cycle ~ 2 * single-foot sweep
            est_speed = (stride_one_foot * 2.0) / max(0.1, dur)
            log(f"  STRIDE_MEASURE {clip_key:16s}: dur={dur:.2f}s, foot_sweep={stride_one_foot:.1f}cm, ref_speed={est_speed:.1f} cm/s")
    except Exception as exc:
        log(f"Stride measurement note: {exc}")
    finally:
        actor_sub.destroy_actor(tmp)

    return retargeted_paths


def run() -> None:
    if not os.path.isfile(SRC_FBX):
        unreal.log_error(f"[M27_TRexEmber] Missing FBX: {SRC_FBX}")
        return

    ember_sk_path, ember_sk = import_fbx_skeletal_mesh()
    tex_diff = import_texture("Ember_2025_Diffuse.png", "T_TRex_Ember_Diffuse", "albedo")
    tex_rg = import_texture("Ember_2025_RG.png", "T_TRex_Ember_RG", "normal")
    tex_rough = import_texture("Ember_2025_Roughness.png", "T_TRex_Ember_Roughness", "linear")
    tex_eye = import_texture("Ember_2025_eye.png", "T_TRex_Ember_Eye", "albedo")

    skin_mat, eye_mat = build_ember_materials(tex_diff, tex_rg, tex_rough, tex_eye)
    ember_bones, size_cm, bmin, bmax = inspect_and_assign_materials(ember_sk_path, ember_sk, skin_mat, eye_mat)

    turok_sk = EAL.load_asset(TUROK_SK_PATH)
    retargeted = []
    if turok_sk:
        retargeted = build_ik_rig_and_retarget(turok_sk, ember_sk, ember_bones)
    else:
        unreal.log_warning(f"[M27_TRexEmber] Missing source Turok mesh {TUROK_SK_PATH}")

    EAL.save_directory(DEST_DIR, only_if_is_dirty=False, recursive=True)
    log("EMBER_SUMMARY=" + json.dumps({
        "skeletal_mesh": ember_sk_path,
        "bounds_size_cm": [round(x, 2) for x in size_cm],
        "bounds_min_cm": [round(bmin.x, 2), round(bmin.y, 2), round(bmin.z, 2)],
        "bounds_max_cm": [round(bmax.x, 2), round(bmax.y, 2), round(bmax.z, 2)],
        "retargeted_count": len(retargeted),
    }))
    log("DONE.")


if __name__ == "__main__":
    run()
