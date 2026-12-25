"""
Track 1: Unpack, optimize (>2048px -> 2048px via macOS sips), import, wire PBR materials,
and measure exact bounding boxes & pivot offsets for all valid packs in Models/lab-assets/.

Imports into:
  /Game/Environment/LabAssets/<AssetName>/

Run via:
  /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_lab_assets.py" \
    -unattended -nop4 -nosplash
"""

import json
import math
import os
import shutil
import subprocess
import xml.etree.ElementTree as ET
import zipfile
import unreal


PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MODELS_ROOT = os.path.normpath(os.path.join(PROJECT_DIR, "Models", "lab-assets"))
STAGING_ROOT = "/tmp/ps_lab_assets_staging"
DEST_ROOT = "/Game/Environment/LabAssets"
MAX_TEX_DIM = 2048

IMG_EXTS = (".png", ".jpg", ".jpeg", ".tga", ".bmp", ".tif", ".tiff")


def log(msg: str) -> None:
    unreal.log(f"[ImportLabAssets] {msg}")


def log_warn(msg: str) -> None:
    unreal.log_warning(f"[ImportLabAssets] {msg}")


def log_err(msg: str) -> None:
    unreal.log_error(f"[ImportLabAssets] {msg}")


# ---------------------------------------------------------------------------
# Staging & Texture Optimization (macOS sips)
# ---------------------------------------------------------------------------
def get_image_dims(path: str):
    try:
        out = subprocess.check_output(
            ["sips", "-g", "pixelWidth", "-g", "pixelHeight", path],
            text=True,
            stderr=subprocess.DEVNULL,
        )
        w = h = 0
        for line in out.splitlines():
            if "pixelWidth:" in line:
                w = int(line.split(":")[1].strip())
            elif "pixelHeight:" in line:
                h = int(line.split(":")[1].strip())
        return w, h
    except Exception:
        return 0, 0


def stage_texture(src_path: str, dst_dir: str, max_dim: int = MAX_TEX_DIM) -> str:
    """Copy texture into staging and downscale to max_dim via sips if > max_dim."""
    os.makedirs(dst_dir, exist_ok=True)
    dst_path = os.path.join(dst_dir, os.path.basename(src_path))
    shutil.copy2(src_path, dst_path)
    w, h = get_image_dims(dst_path)
    if w > max_dim or h > max_dim:
        before_kb = os.path.getsize(dst_path) / 1024.0
        subprocess.check_call(
            ["sips", "-Z", str(max_dim), dst_path],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        after_kb = os.path.getsize(dst_path) / 1024.0
        nw, nh = get_image_dims(dst_path)
        log(f"Resized {os.path.basename(dst_path)}: {w}x{h} ({before_kb:.0f}KB) -> {nw}x{nh} ({after_kb:.0f}KB)")
    return dst_path


def stage_all_textures_in_dir(src_dir: str, dst_dir: str, skip_substrings=()):
    staged = {}
    if not os.path.isdir(src_dir):
        return staged
    for fn in sorted(os.listdir(src_dir)):
        if fn.startswith("."):
            continue
        low = fn.lower()
        if not low.endswith(IMG_EXTS):
            continue
        if any(s in low for s in skip_substrings):
            continue
        fp = os.path.join(src_dir, fn)
        if os.path.isfile(fp):
            staged[fn] = stage_texture(fp, dst_dir)
    return staged


def prepare_staging():
    if os.path.exists(STAGING_ROOT):
        shutil.rmtree(STAGING_ROOT, ignore_errors=True)
    os.makedirs(STAGING_ROOT, exist_ok=True)

    # Extract the 4 zip archives
    zips = {
        "lab-shelf-utility-cart": os.path.join(
            MODELS_ROOT,
            "lab-shelf-utility-cart-virus-laboratory",
            "source",
            "SF_LafShelf_and_utilityCart_NakedSingularity.zip",
        ),
        "industrial-switch": os.path.join(
            MODELS_ROOT, "simple-industrial-onoff-switch", "source", "Switch.zip"
        ),
        "cwm": os.path.join(MODELS_ROOT, "cwm", "source", "model.zip"),
        "laboratory-door": os.path.join(MODELS_ROOT, "laboratory-door", "source", "model.zip"),
    }
    for name, zpath in zips.items():
        if not os.path.isfile(zpath):
            log_warn(f"Missing zip: {zpath}")
            continue
        dest = os.path.join(STAGING_ROOT, name)
        os.makedirs(dest, exist_ok=True)
        with zipfile.ZipFile(zpath, "r") as zf:
            zf.extractall(dest)
        log(f"Extracted {os.path.basename(zpath)} -> {dest}")

    # Extract nested Lab shelf + utility cart.zip for separate clean FBXs
    nested_zip = os.path.join(STAGING_ROOT, "lab-shelf-utility-cart", "Lab shelf + utility cart.zip")
    if os.path.isfile(nested_zip):
        nested_dest = os.path.join(STAGING_ROOT, "lab-shelf-utility-cart-split")
        os.makedirs(nested_dest, exist_ok=True)
        with zipfile.ZipFile(nested_zip, "r") as zf:
            zf.extractall(nested_dest)
        log(f"Extracted nested {os.path.basename(nested_zip)} -> {nested_dest}")


# ---------------------------------------------------------------------------
# Unreal Import Helpers
# ---------------------------------------------------------------------------
def sanitize_asset_name(name: str) -> str:
    base = os.path.splitext(name)[0]
    cleaned = "".join(c if (c.isalnum() or c == "_") else "_" for c in base)
    while "__" in cleaned:
        cleaned = cleaned.replace("__", "_")
    return cleaned.strip("_")


def ensure_ue_dir(ue_path: str) -> None:
    if not unreal.EditorAssetLibrary.does_directory_exist(ue_path):
        unreal.EditorAssetLibrary.make_directory(ue_path)


def import_texture(file_path: str, dest_dir: str, asset_name: str, tex_kind: str) -> unreal.Texture2D:
    """
    tex_kind in: 'albedo', 'emissive', 'normal', 'normal_opengl', 'roughness', 'metallic', 'ao', 'orm', 'spec', 'opacity'
    """
    ensure_ue_dir(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = file_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset_path = f"{dest_dir}/{asset_name}"
    tex = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not tex:
        log_err(f"Failed to import texture: {file_path} -> {asset_path}")
        return None

    if tex_kind in ("normal", "normal_opengl"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        if tex_kind == "normal_opengl":
            try:
                tex.set_editor_property("flip_green_channel", True)
            except Exception:
                pass
    elif tex_kind in ("albedo", "emissive"):
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", False)

    unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
    return tex


def import_static_mesh_fbx_or_obj(
    file_path: str,
    dest_dir: str,
    asset_name: str,
    combine_meshes: bool = True,
    import_materials: bool = False,
):
    ensure_ue_dir(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = file_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    ext = os.path.splitext(file_path)[1].lower()
    if ext in (".fbx", ".obj"):
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = False
        opts.import_materials = import_materials
        opts.import_textures = False
        opts.import_animations = False
        opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        sm_data = opts.static_mesh_import_data
        sm_data.combine_meshes = combine_meshes
        sm_data.auto_generate_collision = True
        sm_data.convert_scene = True
        sm_data.convert_scene_unit = True
        task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    imported_meshes = []
    for p in list(task.imported_object_paths):
        obj = unreal.EditorAssetLibrary.load_asset(p)
        if isinstance(obj, unreal.StaticMesh):
            imported_meshes.append(obj)

    if not imported_meshes:
        # Fallback: scan destination directory for StaticMeshes
        for p in unreal.EditorAssetLibrary.list_assets(dest_dir, recursive=True, include_folder=False):
            obj = unreal.EditorAssetLibrary.load_asset(p)
            if isinstance(obj, unreal.StaticMesh):
                imported_meshes.append(obj)

    return imported_meshes


def import_generic_scene(file_path: str, dest_dir: str):
    """Import GLB or DAE using UE 5.9 Interchange default pipeline."""
    ensure_ue_dir(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = file_path
    task.destination_path = dest_dir
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    except Exception as e:
        log_warn(f"Import exception for {file_path}: {e}")
        return []

    imported_meshes = []
    seen = set()
    for p in list(task.imported_object_paths):
        obj = unreal.EditorAssetLibrary.load_asset(p)
        if isinstance(obj, unreal.StaticMesh) and obj.get_path_name() not in seen:
            imported_meshes.append(obj)
            seen.add(obj.get_path_name())

    if not imported_meshes:
        for p in unreal.EditorAssetLibrary.list_assets(dest_dir, recursive=True, include_folder=False):
            obj = unreal.EditorAssetLibrary.load_asset(p)
            if isinstance(obj, unreal.StaticMesh) and obj.get_path_name() not in seen:
                imported_meshes.append(obj)
                seen.add(obj.get_path_name())

    return imported_meshes


# ---------------------------------------------------------------------------
# PBR Material Builder (UE 5.9 safe: delete before recreate, never delete_all_material_expressions)
# ---------------------------------------------------------------------------
def build_pbr_material(
    dest_dir: str,
    mat_name: str,
    albedo: unreal.Texture2D = None,
    normal: unreal.Texture2D = None,
    roughness: unreal.Texture2D = None,
    metallic: unreal.Texture2D = None,
    ao: unreal.Texture2D = None,
    orm: unreal.Texture2D = None,
    orm_channels: tuple = ("R", "G", "B"),  # (AO, Roughness, Metallic)
    spec: unreal.Texture2D = None,
    emissive: unreal.Texture2D = None,
    albedo_tint: float = 0.80,
    desaturation: float = 0.12,
    emissive_boost: float = 1.0,
    default_roughness: float = 0.55,
    default_metallic: float = 0.15,
    two_sided: bool = False,
) -> unreal.Material:
    ensure_ue_dir(dest_dir)
    mat_path = f"{dest_dir}/{mat_name}"
    mel = unreal.MaterialEditingLibrary

    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        unreal.EditorAssetLibrary.delete_asset(mat_path)

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, dest_dir, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        log_err(f"Failed to create material {mat_path}")
        return None

    mat.set_editor_property("two_sided", two_sided)

    # ORM sampler if provided
    orm_node = None
    if orm:
        orm_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 120)
        orm_node.set_editor_property("texture", orm)
        orm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    # 1. BaseColor: Albedo -> Desaturation -> Tint -> * AO
    if albedo:
        alb_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -860, -280)
        alb_node.set_editor_property("texture", albedo)
        alb_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

        desat_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -680, -140)
        desat_const.set_editor_property("r", desaturation)
        desat_node = mel.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -520, -260)
        mel.connect_material_expressions(alb_node, "RGB", desat_node, "")
        mel.connect_material_expressions(desat_const, "", desat_node, "Fraction")

        tint_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -520, -120)
        tint_const.set_editor_property("r", albedo_tint)
        tinted_node = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -240)
        mel.connect_material_expressions(desat_node, "", tinted_node, "A")
        mel.connect_material_expressions(tint_const, "", tinted_node, "B")

        bc_out = tinted_node
        if ao:
            ao_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, -480)
            ao_node.set_editor_property("texture", ao)
            ao_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            ao_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -240)
            mel.connect_material_expressions(tinted_node, "", ao_mul, "A")
            mel.connect_material_expressions(ao_node, "R", ao_mul, "B")
            bc_out = ao_mul
            mel.connect_material_property(ao_node, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
        elif orm_node:
            ao_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -240)
            mel.connect_material_expressions(tinted_node, "", ao_mul, "A")
            mel.connect_material_expressions(orm_node, orm_channels[0], ao_mul, "B")
            bc_out = ao_mul
            mel.connect_material_property(orm_node, orm_channels[0], unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

        mel.connect_material_property(bc_out, "", unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        fallback_col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -300, -240)
        fallback_col.set_editor_property("constant", unreal.LinearColor(0.18, 0.19, 0.20, 1.0))
        mel.connect_material_property(fallback_col, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 2. Normal
    if normal:
        norm_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 360)
        norm_node.set_editor_property("texture", normal)
        norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        mel.connect_material_property(norm_node, "RGB", unreal.MaterialProperty.MP_NORMAL)

    # 3. Roughness
    if roughness:
        rough_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 60)
        rough_node.set_editor_property("texture", roughness)
        rough_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        mel.connect_material_property(rough_node, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    elif orm_node:
        mel.connect_material_property(orm_node, orm_channels[1], unreal.MaterialProperty.MP_ROUGHNESS)
    elif spec:
        # Convert Specular map to Roughness: 1.0 - (Spec * 0.70)
        spec_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 60)
        spec_node.set_editor_property("texture", spec)
        spec_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        spec_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 140)
        spec_scale.set_editor_property("r", 0.70)
        spec_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 80)
        mel.connect_material_expressions(spec_node, "R", spec_mul, "A")
        mel.connect_material_expressions(spec_scale, "", spec_mul, "B")
        one_minus = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -160, 80)
        mel.connect_material_expressions(spec_mul, "", one_minus, "")
        mel.connect_material_property(one_minus, "", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        r_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 80)
        r_const.set_editor_property("r", default_roughness)
        mel.connect_material_property(r_const, "", unreal.MaterialProperty.MP_ROUGHNESS)

    # 4. Metallic
    if metallic:
        met_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, -80)
        met_node.set_editor_property("texture", metallic)
        met_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        mel.connect_material_property(met_node, "R", unreal.MaterialProperty.MP_METALLIC)
    elif orm_node:
        mel.connect_material_property(orm_node, orm_channels[2], unreal.MaterialProperty.MP_METALLIC)
    else:
        m_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, -40)
        m_const.set_editor_property("r", default_metallic)
        mel.connect_material_property(m_const, "", unreal.MaterialProperty.MP_METALLIC)

    # 5. Emissive
    if emissive:
        em_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 560)
        em_node.set_editor_property("texture", emissive)
        em_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        em_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -480, 620)
        em_scale.set_editor_property("r", emissive_boost)
        em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -280, 560)
        mel.connect_material_expressions(em_node, "RGB", em_mul, "A")
        mel.connect_material_expressions(em_scale, "", em_mul, "B")
        mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    return mat


def assign_materials_to_static_mesh(mesh: unreal.StaticMesh, slot_map: dict, default_mat: unreal.Material):
    """
    Assign materials to every slot on a StaticMesh.
    slot_map: dict of lowercase_substring -> UMaterial
    """
    mats = list(mesh.get_editor_property("static_materials"))
    if not mats:
        mats = [unreal.StaticMaterial(material_interface=default_mat, material_slot_name="Material_0")]
    else:
        for i, sm in enumerate(mats):
            sname = str(sm.material_slot_name).lower()
            chosen = None
            for key, mat in slot_map.items():
                if key.lower() in sname:
                    chosen = mat
                    break
            if chosen is None:
                chosen = default_mat
            sm.material_interface = chosen
            mats[i] = sm
    mesh.set_editor_property("static_materials", mats)
    unreal.EditorAssetLibrary.save_asset(mesh.get_path_name().split(".")[0], only_if_is_dirty=False)


def measure_static_mesh(mesh: unreal.StaticMesh) -> dict:
    bbox = mesh.get_bounding_box()
    mn = bbox.min
    mx = bbox.max
    sx = mx.x - mn.x
    sy = mx.y - mn.y
    sz = mx.z - mn.z

    slots = []
    has_grid = False
    for sm in list(mesh.get_editor_property("static_materials")):
        mi = sm.material_interface
        mpath = mi.get_path_name() if mi else "NONE"
        if mi is None or "WorldGridMaterial" in mpath:
            has_grid = True
        slots.append({"slot": str(sm.material_slot_name), "material": mpath})

    # Basic orientation heuristic from extents
    dims = [("X", sx), ("Y", sy), ("Z", sz)]
    dims_sorted = sorted(dims, key=lambda d: d[1], reverse=True)
    orientation_note = (
        f"Longest={dims_sorted[0][0]}({dims_sorted[0][1]:.1f}cm), "
        f"Mid={dims_sorted[1][0]}({dims_sorted[1][1]:.1f}cm), "
        f"Thin={dims_sorted[2][0]}({dims_sorted[2][1]:.1f}cm); "
        f"Z-up height={sz:.1f}cm, MinZ={mn.z:.2f}cm"
    )

    info = {
        "asset_path": mesh.get_path_name().split(".")[0],
        "min": [round(mn.x, 2), round(mn.y, 2), round(mn.z, 2)],
        "max": [round(mx.x, 2), round(mx.y, 2), round(mx.z, 2)],
        "size": [round(sx, 2), round(sy, 2), round(sz, 2)],
        "min_z": round(mn.z, 2),
        "slots": slots,
        "has_world_grid": has_grid,
        "orientation": orientation_note,
    }
    log(
        f"MEASURED {info['asset_path']} | "
        f"Min=({mn.x:.2f},{mn.y:.2f},{mn.z:.2f}) Max=({mx.x:.2f},{mx.y:.2f},{mx.z:.2f}) | "
        f"Size=({sx:.2f}, {sy:.2f}, {sz:.2f}) cm | MinZ={mn.z:.2f} | "
        f"Slots={len(slots)} WorldGrid={has_grid}"
    )
    return info


# ---------------------------------------------------------------------------
# Per-Pack Importers
# ---------------------------------------------------------------------------
def import_dna_lab_machine():
    dest = f"{DEST_ROOT}/DNALabMachine"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "dna-lab-machine", "source", "Mecha.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "dna-lab-machine", "textures"),
        os.path.join(STAGING_ROOT, "dna-lab-machine-tex"),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_DNALabMachine", combine_meshes=True)
    alb = import_texture(staged["Difuse_SeqUX500.jpeg"], tex_dest, "T_DNALabMachine_D", "albedo")
    nrm = import_texture(staged["Normal_SeqUX500.jpeg"], tex_dest, "T_DNALabMachine_N", "normal")
    spc = import_texture(staged["Spec_SeqUX500.jpeg"], tex_dest, "T_DNALabMachine_S", "spec")
    mat = build_pbr_material(
        dest, "M_DNALabMachine", albedo=alb, normal=nrm, spec=spc, albedo_tint=0.80, default_metallic=0.25
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_ft93_terminal():
    dest = f"{DEST_ROOT}/FT93Terminal"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "ft-93-military-field-terminal", "source", "PC_sf.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "ft-93-military-field-terminal", "textures"),
        os.path.join(STAGING_ROOT, "ft-93-textures"),
        skip_substrings=("_height",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_FT93Terminal", combine_meshes=True)

    prefixes = ["BodyOG", "KeyOG", "KeybiardOG", "OtherOG", "ScreenOG"]
    slot_map = {}
    primary_mat = None

    for pref in prefixes:
        def _imp(suffix, kind):
            fn = f"{pref}_{suffix}.png"
            if fn in staged:
                return import_texture(staged[fn], tex_dest, f"T_FT93_{pref}_{suffix}", kind)
            return None

        alb = _imp("Base_color", "albedo")
        nrm = _imp("Normal_OpenGL", "normal_opengl")
        rgh = _imp("Roughness", "roughness")
        met = _imp("Metallic", "metallic")
        ao = _imp("Mixed_AO", "ao")
        emi = _imp("Emissive", "emissive")

        mat = build_pbr_material(
            dest,
            f"M_FT93_{pref}",
            albedo=alb,
            normal=nrm,
            roughness=rgh,
            metallic=met,
            ao=ao,
            emissive=emi,
            albedo_tint=0.80,
            emissive_boost=1.2 if pref == "ScreenOG" else 0.8,
        )
        slot_map[pref.lower()] = mat
        if pref == "KeybiardOG":
            slot_map["keyboard"] = mat
        if pref == "BodyOG":
            primary_mat = mat

    for m in meshes:
        assign_materials_to_static_mesh(m, slot_map, primary_mat)
    return [measure_static_mesh(m) for m in meshes]


def import_generator():
    dest = f"{DEST_ROOT}/Generator"
    tex_dest = f"{dest}/Textures"
    src_obj = os.path.join(MODELS_ROOT, "generator", "source", "model.obj")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "generator", "textures"),
        os.path.join(STAGING_ROOT, "generator-tex"),
        skip_substrings=("internal_ground_ao", "opacity"),
    )

    meshes = import_static_mesh_fbx_or_obj(src_obj, dest, "SM_Generator", combine_meshes=True)
    alb = import_texture(staged["Generator_Base_color.png"], tex_dest, "T_Generator_D", "albedo")
    nrm = import_texture(staged["Generator_normal.png"], tex_dest, "T_Generator_N", "normal")
    rgh = import_texture(staged["Generator_roughness.jpeg"], tex_dest, "T_Generator_R", "roughness")
    met = import_texture(staged["Generator_metallic.jpeg"], tex_dest, "T_Generator_M", "metallic")
    ao = import_texture(staged["Generator_AO.jpeg"], tex_dest, "T_Generator_AO", "ao")
    emi = import_texture(staged["Generator_emissive.jpeg"], tex_dest, "T_Generator_E", "emissive")

    mat = build_pbr_material(
        dest,
        "M_Generator",
        albedo=alb,
        normal=nrm,
        roughness=rgh,
        metallic=met,
        ao=ao,
        emissive=emi,
        albedo_tint=0.80,
        emissive_boost=0.8,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_lab_apparatus():
    dest = f"{DEST_ROOT}/LabApparatus"
    src_glb = os.path.join(MODELS_ROOT, "lab-apparatus", "Untitled.glb")
    meshes = import_generic_scene(src_glb, dest)
    # Verify no WorldGridMaterial; if any slot is empty, build a fallback dark lab glass/metal mat
    fallback_mat = None
    for m in meshes:
        mats = list(m.get_editor_property("static_materials"))
        needs_fix = any(sm.material_interface is None or "WorldGridMaterial" in sm.material_interface.get_path_name() for sm in mats)
        if needs_fix:
            if fallback_mat is None:
                fallback_mat = build_pbr_material(
                    dest, "M_LabApparatus_Fallback", default_roughness=0.35, default_metallic=0.4
                )
            for i, sm in enumerate(mats):
                if sm.material_interface is None or "WorldGridMaterial" in sm.material_interface.get_path_name():
                    sm.material_interface = fallback_mat
                    mats[i] = sm
            m.set_editor_property("static_materials", mats)
            unreal.EditorAssetLibrary.save_asset(m.get_path_name().split(".")[0], only_if_is_dirty=False)
    return [measure_static_mesh(m) for m in meshes]


def import_lab_shelf_and_utility_cart():
    results = []
    split_root = os.path.join(STAGING_ROOT, "lab-shelf-utility-cart-split")

    # 1. Lab Shelf
    shelf_dest = f"{DEST_ROOT}/LabShelf"
    shelf_tex_dest = f"{shelf_dest}/Textures"
    shelf_dir = os.path.join(split_root, "Lab_shelf")
    shelf_fbx = os.path.join(shelf_dir, "SM_lab_shelf_01.fbx")
    shelf_meshes = import_static_mesh_fbx_or_obj(shelf_fbx, shelf_dest, "SM_LabShelf", combine_meshes=True)
    s_alb = import_texture(os.path.join(shelf_dir, "T_Lab_shelf_metal_D.jpg"), shelf_tex_dest, "T_LabShelf_D", "albedo")
    s_nrm = import_texture(os.path.join(shelf_dir, "T_Lab_shelf_metal_N.jpg"), shelf_tex_dest, "T_LabShelf_N", "normal")
    s_rgh = import_texture(os.path.join(shelf_dir, "T_Lab_shelf_metal_R.png"), shelf_tex_dest, "T_LabShelf_R", "roughness")
    s_met = import_texture(os.path.join(shelf_dir, "T_Lab_shelf_metal_M.png"), shelf_tex_dest, "T_LabShelf_M", "metallic")
    s_ao = import_texture(os.path.join(shelf_dir, "T_Lab_shelf_metal_o.png"), shelf_tex_dest, "T_LabShelf_AO", "ao")
    s_mat = build_pbr_material(
        shelf_dest, "M_LabShelf", albedo=s_alb, normal=s_nrm, roughness=s_rgh, metallic=s_met, ao=s_ao, albedo_tint=0.78
    )
    for m in shelf_meshes:
        assign_materials_to_static_mesh(m, {}, s_mat)
    results.extend([measure_static_mesh(m) for m in shelf_meshes])

    # 2. Utility Cart
    cart_dest = f"{DEST_ROOT}/UtilityCart"
    cart_tex_dest = f"{cart_dest}/Textures"
    cart_dir = os.path.join(split_root, "Utility_cart")
    cart_fbx = os.path.join(cart_dir, "SM_Utility_cart.fbx")
    cart_meshes = import_static_mesh_fbx_or_obj(cart_fbx, cart_dest, "SM_UtilityCart", combine_meshes=True)
    c_alb = import_texture(os.path.join(cart_dir, "T_Utility_cart_metal_D.jpg"), cart_tex_dest, "T_UtilityCart_D", "albedo")
    c_nrm = import_texture(os.path.join(cart_dir, "T_Utility_cart_metal_N.jpg"), cart_tex_dest, "T_UtilityCart_N", "normal")
    c_rgh = import_texture(os.path.join(cart_dir, "T_Utility_cart_metal_R.png"), cart_tex_dest, "T_UtilityCart_R", "roughness")
    c_met = import_texture(os.path.join(cart_dir, "T_Utility_cart_metal_M.png"), cart_tex_dest, "T_UtilityCart_M", "metallic")
    c_ao = import_texture(os.path.join(cart_dir, "T_Utility_cart_metal_O.png"), cart_tex_dest, "T_UtilityCart_AO", "ao")
    c_mat = build_pbr_material(
        cart_dest, "M_UtilityCart", albedo=c_alb, normal=c_nrm, roughness=c_rgh, metallic=c_met, ao=c_ao, albedo_tint=0.78
    )
    for m in cart_meshes:
        assign_materials_to_static_mesh(m, {}, c_mat)
    results.extend([measure_static_mesh(m) for m in cart_meshes])

    return results


def import_lab_tube():
    dest = f"{DEST_ROOT}/LabTube"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "lab-tube-for-pal", "source", "Creature_Tube.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "lab-tube-for-pal", "textures"),
        os.path.join(STAGING_ROOT, "lab-tube-tex"),
        skip_substrings=("height",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_LabTube", combine_meshes=True)
    alb = import_texture(staged["Creature_Tube_lambert1_BaseColor.png"], tex_dest, "T_LabTube_D", "albedo")
    nrm = import_texture(staged["Creature_Tube_lambert1_Normal.png"], tex_dest, "T_LabTube_N", "normal")
    rgh = import_texture(staged["Creature_Tube_lambert1_Roughness.png"], tex_dest, "T_LabTube_R", "roughness")
    met = import_texture(staged["Creature_Tube_lambert1_Metallic.png"], tex_dest, "T_LabTube_M", "metallic")
    emi = import_texture(staged["Creature_Tube_lambert1_Emissive.png"], tex_dest, "T_LabTube_E", "emissive")

    mat = build_pbr_material(
        dest,
        "M_LabTube",
        albedo=alb,
        normal=nrm,
        roughness=rgh,
        metallic=met,
        emissive=emi,
        albedo_tint=0.80,
        emissive_boost=1.0,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_plant_stereo():
    dest = f"{DEST_ROOT}/PlantStereo"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "plant-powered-stereo-prop-model", "source", "MobileHabitat.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "plant-powered-stereo-prop-model", "textures"),
        os.path.join(STAGING_ROOT, "plant-stereo-tex"),
        skip_substrings=("opacity",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_PlantStereo", combine_meshes=True)
    alb = import_texture(staged["lambert8_Base_color.png"], tex_dest, "T_PlantStereo_D", "albedo")
    nrm = import_texture(staged["lambert8_Normal_DirectX.png"], tex_dest, "T_PlantStereo_N", "normal")
    rgh = import_texture(staged["lambert8_Roughness.png"], tex_dest, "T_PlantStereo_R", "roughness")
    met = import_texture(staged["lambert8_Metallic.png"], tex_dest, "T_PlantStereo_M", "metallic")
    ao = import_texture(staged["lambert8_Mixed_AO.png"], tex_dest, "T_PlantStereo_AO", "ao")
    emi = import_texture(staged["lambert8_Emissive.png"], tex_dest, "T_PlantStereo_E", "emissive")

    mat = build_pbr_material(
        dest,
        "M_PlantStereo",
        albedo=alb,
        normal=nrm,
        roughness=rgh,
        metallic=met,
        ao=ao,
        emissive=emi,
        albedo_tint=0.75,
        desaturation=0.20,
        emissive_boost=0.6,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_portable_generator():
    dest = f"{DEST_ROOT}/PortableGenerator"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "portable-generator", "source", "portable_generator.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "portable-generator", "textures"),
        os.path.join(STAGING_ROOT, "portable-generator-tex"),
        skip_substrings=("alpha",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_PortableGenerator", combine_meshes=True)
    alb = import_texture(staged["base_color.jpg"], tex_dest, "T_PortableGenerator_D", "albedo")
    nrm = import_texture(staged["normal_map.jpg"], tex_dest, "T_PortableGenerator_N", "normal")
    orm = import_texture(staged["ao_metallic_roughness.jpg"], tex_dest, "T_PortableGenerator_ORM", "orm")

    # Standard glTF/Sketchfab packed ORM: R=AO, G=Roughness, B=Metallic
    mat = build_pbr_material(
        dest,
        "M_PortableGenerator",
        albedo=alb,
        normal=nrm,
        orm=orm,
        orm_channels=("R", "G", "B"),
        albedo_tint=0.80,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_industrial_switch():
    dest = f"{DEST_ROOT}/IndustrialSwitch"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(STAGING_ROOT, "industrial-switch", "Switch.fbx")
    tex_src = os.path.join(STAGING_ROOT, "industrial-switch", "Switch.fbm", "tex.png")
    if not os.path.isfile(tex_src):
        tex_src = os.path.join(MODELS_ROOT, "simple-industrial-onoff-switch", "textures", "tex.png")
    staged_tex = stage_texture(tex_src, os.path.join(STAGING_ROOT, "industrial-switch-tex"))

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_IndustrialSwitch", combine_meshes=True)
    alb = import_texture(staged_tex, tex_dest, "T_IndustrialSwitch_D", "albedo")
    mat = build_pbr_material(
        dest,
        "M_IndustrialSwitch",
        albedo=alb,
        albedo_tint=0.82,
        default_roughness=0.52,
        default_metallic=0.35,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def _dae_parse_matrix(text: str):
    vals = [float(x) for x in text.strip().split()]
    return [vals[i * 4 : (i + 1) * 4] for i in range(4)]


def _dae_mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def _dae_xform_point(m, p):
    x, y, z = p
    return (
        m[0][0] * x + m[0][1] * y + m[0][2] * z + m[0][3],
        m[1][0] * x + m[1][1] * y + m[1][2] * z + m[1][3],
        m[2][0] * x + m[2][1] * y + m[2][2] * z + m[2][3],
    )


def _dae_xform_normal(m, n):
    x, y, z = n
    nx = m[0][0] * x + m[0][1] * y + m[0][2] * z
    ny = m[1][0] * x + m[1][1] * y + m[1][2] * z
    nz = m[2][0] * x + m[2][1] * y + m[2][2] * z
    length = math.sqrt(nx * nx + ny * ny + nz * nz)
    if length > 1e-8:
        return (nx / length, ny / length, nz / length)
    return (0.0, 1.0, 0.0)


def convert_dae_to_obj(dae_path: str, obj_path: str, exclude_node_names=()) -> dict:
    """
    Pure-Python Collada (.dae) -> Wavefront (.obj) converter using xml.etree.ElementTree.
    Preserves full vertex positions, normals, UVs, and hierarchical node transforms,
    and centers the resulting mesh horizontally with its bottom at Y=0 (for Y_UP DAE).
    """
    tree = ET.parse(dae_path)
    root = tree.getroot()
    ns_uri = root.tag.split("}")[0].strip("{") if "}" in root.tag else ""
    ns = {"c": ns_uri} if ns_uri else {}

    def _find(el, tag):
        return el.find(f"c:{tag}", ns) if ns else el.find(tag)

    def _findall(el, path):
        if not ns:
            return el.findall(path)
        parts = path.split("/")
        prefixed = "/".join(f"c:{p}" if p and not p.startswith(".") else p for p in parts)
        return el.findall(prefixed, ns)

    # Parse all geometries
    geometries = {}
    for geom in _findall(root, ".//geometry"):
        gid = geom.attrib.get("id", "")
        mesh_el = _find(geom, "mesh")
        if mesh_el is None:
            continue

        sources = {}
        for src in _findall(mesh_el, "source"):
            sid = src.attrib.get("id", "")
            fa = _find(src, "float_array")
            if fa is None or not fa.text:
                continue
            acc = src.find(".//c:accessor", ns) if ns else src.find(".//accessor")
            stride = int(acc.attrib.get("stride", "3")) if acc is not None else 3
            floats = [float(v) for v in fa.text.split()]
            sources[sid] = [
                tuple(floats[i : i + stride]) for i in range(0, len(floats), stride)
            ]

        vertices_map = {}
        verts_el = _find(mesh_el, "vertices")
        if verts_el is not None:
            vid = verts_el.attrib.get("id", "")
            for inp in _findall(verts_el, "input"):
                if inp.attrib.get("semantic") == "POSITION":
                    vertices_map[vid] = inp.attrib.get("source", "").lstrip("#")

        primitives = []
        for prim_tag in ("polylist", "triangles"):
            for prim in _findall(mesh_el, prim_tag):
                inputs = {}
                max_offset = 0
                for inp in _findall(prim, "input"):
                    sem = inp.attrib.get("semantic", "")
                    off = int(inp.attrib.get("offset", "0"))
                    src_id = inp.attrib.get("source", "").lstrip("#")
                    if sem == "VERTEX" and src_id in vertices_map:
                        src_id = vertices_map[src_id]
                    if sem not in inputs:
                        inputs[sem] = (off, src_id)
                    if off > max_offset:
                        max_offset = off

                p_el = _find(prim, "p")
                if p_el is None or not p_el.text:
                    continue
                p_vals = [int(v) for v in p_el.text.split()]
                stride = max_offset + 1

                if prim_tag == "polylist":
                    vc_el = _find(prim, "vcount")
                    vcounts = [int(v) for v in vc_el.text.split()] if (vc_el is not None and vc_el.text) else []
                else:
                    num_tris = int(prim.attrib.get("count", str(len(p_vals) // (3 * stride))))
                    vcounts = [3] * num_tris

                primitives.append((inputs, stride, vcounts, p_vals))

        geometries[gid] = (sources, primitives)

    # Walk visual_scene to collect transformed vertices, normals, UVs, and faces
    all_v = []
    all_vn = []
    all_vt = []
    all_faces = []  # list of (v_idx, vt_idx, vn_idx) triples (1-based)

    identity = [[1.0, 0.0, 0.0, 0.0], [0.0, 1.0, 0.0, 0.0], [0.0, 0.0, 1.0, 0.0], [0.0, 0.0, 0.0, 1.0]]
    excluded = {n.lower() for n in exclude_node_names}

    def _walk(node, parent_m):
        nname = node.attrib.get("name", node.attrib.get("id", ""))
        if nname.lower() in excluded:
            return
        m = parent_m
        mat_el = _find(node, "matrix")
        if mat_el is not None and mat_el.text:
            m = _dae_mat_mul(m, _dae_parse_matrix(mat_el.text))

        for ig in _findall(node, "instance_geometry"):
            gid = ig.attrib.get("url", "").lstrip("#")
            if gid not in geometries:
                continue
            sources, primitives = geometries[gid]
            for inputs, stride, vcounts, p_vals in primitives:
                if "VERTEX" not in inputs:
                    continue
                v_off, v_src_id = inputs["VERTEX"]
                pos_list = sources.get(v_src_id, [])
                n_off, n_src_id = inputs.get("NORMAL", (None, None))
                nrm_list = sources.get(n_src_id, []) if n_src_id else []
                t_off, t_src_id = inputs.get("TEXCOORD", (None, None))
                uv_list = sources.get(t_src_id, []) if t_src_id else []

                v_base = len(all_v)
                vn_base = len(all_vn)
                vt_base = len(all_vt)

                for p in pos_list:
                    all_v.append(_dae_xform_point(m, p[:3]))
                for n in nrm_list:
                    all_vn.append(_dae_xform_normal(m, n[:3]))
                for uv in uv_list:
                    all_vt.append((uv[0], uv[1]))

                cursor = 0
                for vc in vcounts:
                    poly = []
                    for k in range(vc):
                        base_i = (cursor + k) * stride
                        vi = v_base + p_vals[base_i + v_off] + 1
                        vti = (vt_base + p_vals[base_i + t_off] + 1) if (t_off is not None and uv_list) else 0
                        vni = (vn_base + p_vals[base_i + n_off] + 1) if (n_off is not None and nrm_list) else 0
                        poly.append((vi, vti, vni))
                    cursor += vc
                    for k in range(1, vc - 1):
                        all_faces.append((poly[0], poly[k], poly[k + 1]))

        for child in _findall(node, "node"):
            _walk(child, m)

    vs = _find(root, "library_visual_scenes")
    if vs is not None:
        for scene in _findall(vs, "visual_scene"):
            for top_node in _findall(scene, "node"):
                _walk(top_node, identity)

    if not all_v or not all_faces:
        raise RuntimeError(f"DAE->OBJ produced empty geometry for {dae_path}")

    # Center horizontally (X, Z) and ground bottom at Y=0 (DAE is Y_UP)
    xs = [p[0] for p in all_v]
    ys = [p[1] for p in all_v]
    zs = [p[2] for p in all_v]
    cx = 0.5 * (min(xs) + max(xs))
    min_y = min(ys)
    cz = 0.5 * (min(zs) + max(zs))

    os.makedirs(os.path.dirname(obj_path), exist_ok=True)
    with open(obj_path, "w", encoding="utf-8") as f:
        f.write("# Converted from Collada DAE by import_lab_assets.py\n")
        f.write("o SM_LabDoor\n")
        f.write("usemtl lambert1\n")
        for x, y, z in all_v:
            f.write(f"v {x - cx:.6f} {y - min_y:.6f} {z - cz:.6f}\n")
        for u, v in all_vt:
            f.write(f"vt {u:.6f} {v:.6f}\n")
        for nx, ny, nz in all_vn:
            f.write(f"vn {nx:.6f} {ny:.6f} {nz:.6f}\n")
        for tri in all_faces:
            parts = []
            for vi, vti, vni in tri:
                if vti and vni:
                    parts.append(f"{vi}/{vti}/{vni}")
                elif vti:
                    parts.append(f"{vi}/{vti}")
                elif vni:
                    parts.append(f"{vi}//{vni}")
                else:
                    parts.append(f"{vi}")
            f.write(f"f {parts[0]} {parts[1]} {parts[2]}\n")

    info = {
        "verts": len(all_v),
        "uvs": len(all_vt),
        "normals": len(all_vn),
        "tris": len(all_faces),
        "size_dae_xyz": [round(max(xs) - min(xs), 2), round(max(ys) - min(ys), 2), round(max(zs) - min(zs), 2)],
    }
    log(f"Converted DAE -> OBJ: {obj_path} ({info})")
    return info


def import_double_doors_rusted():
    dest = f"{DEST_ROOT}/DoubleDoorsRusted"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "double-doors-rusted", "source", "Sketchfab_2022_11_04_14_00_31.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "double-doors-rusted", "textures"),
        os.path.join(STAGING_ROOT, "double-doors-rusted-tex"),
        skip_substrings=("internal_ground_ao",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_DoubleDoorsRusted", combine_meshes=True)
    alb_key = next((k for k in staged if "basecolor" in k.lower()), None)
    nrm_key = next((k for k in staged if "normal" in k.lower()), None)
    met_key = next((k for k in staged if "metallic" in k.lower()), None)

    alb = import_texture(staged[alb_key], tex_dest, "T_DoubleDoorsRusted_D", "albedo") if alb_key else None
    nrm = import_texture(staged[nrm_key], tex_dest, "T_DoubleDoorsRusted_N", "normal") if nrm_key else None
    met = import_texture(staged[met_key], tex_dest, "T_DoubleDoorsRusted_M", "metallic") if met_key else None

    mat = build_pbr_material(
        dest,
        "M_DoubleDoorsRusted",
        albedo=alb,
        normal=nrm,
        metallic=met,
        albedo_tint=0.78,
        desaturation=0.14,
        default_roughness=0.58,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_lab_stool():
    dest = f"{DEST_ROOT}/LabStool"
    tex_dest = f"{dest}/Textures"
    src_fbx = os.path.join(MODELS_ROOT, "laboratory-stool", "source", "LabStools.fbx")
    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "laboratory-stool", "textures"),
        os.path.join(STAGING_ROOT, "laboratory-stool-tex"),
        skip_substrings=("new_",),
    )

    meshes = import_static_mesh_fbx_or_obj(src_fbx, dest, "SM_LabStool", combine_meshes=True)
    alb = import_texture(staged["Old_albedo.jpg"], tex_dest, "T_LabStool_D", "albedo")
    nrm = import_texture(staged["Old_normal.png"], tex_dest, "T_LabStool_N", "normal")
    rgh = import_texture(staged["Old_roughness.jpg"], tex_dest, "T_LabStool_R", "roughness")
    met = import_texture(staged["Old_metallic.jpg"], tex_dest, "T_LabStool_M", "metallic")
    ao = import_texture(staged["Old_AO.jpg"], tex_dest, "T_LabStool_AO", "ao")

    mat = build_pbr_material(
        dest,
        "M_LabStool",
        albedo=alb,
        normal=nrm,
        roughness=rgh,
        metallic=met,
        ao=ao,
        albedo_tint=0.80,
        desaturation=0.10,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def import_lab_door():
    dest = f"{DEST_ROOT}/LabDoor"
    tex_dest = f"{dest}/Textures"
    dae_path = os.path.join(STAGING_ROOT, "laboratory-door", "model", "model.dae")
    obj_path = os.path.join(STAGING_ROOT, "laboratory-door", "SM_LabDoor.obj")

    # Exclude outer Frame_Low so SM_LabDoor is a clean swinging door leaf (with glass, handle & hinges)
    convert_dae_to_obj(dae_path, obj_path, exclude_node_names=("Frame_Low",))

    staged = stage_all_textures_in_dir(
        os.path.join(MODELS_ROOT, "laboratory-door", "textures"),
        os.path.join(STAGING_ROOT, "laboratory-door-tex"),
        skip_substrings=("opacity",),
    )

    meshes = import_static_mesh_fbx_or_obj(obj_path, dest, "SM_LabDoor", combine_meshes=True)
    alb = import_texture(staged["lambert1_albedo.jpeg"], tex_dest, "T_LabDoor_D", "albedo")
    nrm = import_texture(staged["lambert1_normal.png"], tex_dest, "T_LabDoor_N", "normal")
    rgh = import_texture(staged["lambert1_roughness.jpeg"], tex_dest, "T_LabDoor_R", "roughness")
    met = import_texture(staged["lambert1_metallic.jpeg"], tex_dest, "T_LabDoor_M", "metallic")
    ao = import_texture(staged["lambert1_AO.jpeg"], tex_dest, "T_LabDoor_AO", "ao")

    mat = build_pbr_material(
        dest,
        "M_LabDoor",
        albedo=alb,
        normal=nrm,
        roughness=rgh,
        metallic=met,
        ao=ao,
        albedo_tint=0.80,
        desaturation=0.12,
    )
    for m in meshes:
        assign_materials_to_static_mesh(m, {}, mat)
    return [measure_static_mesh(m) for m in meshes]


def try_import_dae_pack(pack_key: str, dest_subdir: str, dae_rel_path: str):
    """Test UE 5.9 Interchange import on a .dae file; return list of measured meshes or empty list."""
    dae_path = os.path.join(STAGING_ROOT, pack_key, dae_rel_path)
    if not os.path.isfile(dae_path):
        log_warn(f"DAE file not found: {dae_path}")
        return []
    dest = f"{DEST_ROOT}/{dest_subdir}"
    log(f"Testing UE 5.9 import on DAE: {dae_path} -> {dest}")
    meshes = import_generic_scene(dae_path, dest)
    if not meshes:
        log_warn(f"UE 5.9 rejected / produced 0 meshes for DAE: {dae_path}")
        return []
    return [measure_static_mesh(m) for m in meshes]


def run_all():
    log(f"MODELS_ROOT  = {MODELS_ROOT}")
    log(f"STAGING_ROOT = {STAGING_ROOT}")
    log(f"DEST_ROOT    = {DEST_ROOT}")

    ensure_ue_dir(DEST_ROOT)
    prepare_staging()

    manifest = {}

    try:
        only_new = os.environ.get("PS_ONLY_NEW_ASSETS", "0") == "1"

        if not only_new:
            # 1. black-honey-robotic-arm (.blend)
            manifest["black-honey-robotic-arm"] = {
                "status": "SKIPPED",
                "reason": "Source is .blend (present_11_BACKED.blend) and Blender CLI is not installed on host.",
                "meshes": [],
            }

            # 2. cwm (.dae)
            cwm_meshes = try_import_dae_pack("cwm", "CWM", os.path.join("model", "model.dae"))
            if cwm_meshes:
                manifest["cwm"] = {"status": "IMPORTED", "meshes": cwm_meshes}
            else:
                manifest["cwm"] = {
                    "status": "SKIPPED",
                    "reason": "Source is .dae (model.dae); UE 5.9 Interchange does not import Collada .dae, and neither blender nor assimp CLI is installed.",
                    "meshes": [],
                }

            # 3. dna-lab-machine (.fbx)
            manifest["dna-lab-machine"] = {
                "status": "IMPORTED",
                "meshes": import_dna_lab_machine(),
            }

            # 4. ft-93-military-field-terminal (.fbx + 272MB 4K textures -> 2K)
            manifest["ft-93-military-field-terminal"] = {
                "status": "IMPORTED",
                "meshes": import_ft93_terminal(),
            }

            # 5. generator (.obj + 4K textures -> 2K)
            manifest["generator"] = {
                "status": "IMPORTED",
                "meshes": import_generator(),
            }

            # 6. lab-apparatus (.glb)
            manifest["lab-apparatus"] = {
                "status": "IMPORTED",
                "meshes": import_lab_apparatus(),
            }

            # 7. lab-shelf-utility-cart-virus-laboratory (2 separate FBXs)
            manifest["lab-shelf-utility-cart-virus-laboratory"] = {
                "status": "IMPORTED",
                "meshes": import_lab_shelf_and_utility_cart(),
            }

            # 8. lab-tube-for-pal (.fbx)
            manifest["lab-tube-for-pal"] = {
                "status": "IMPORTED",
                "meshes": import_lab_tube(),
            }

            # 10. plant-powered-stereo-prop-model (.fbx + 4K -> 2K; style-flagged)
            manifest["plant-powered-stereo-prop-model"] = {
                "status": "IMPORTED (RECOMMEND: SKIP PLACING)",
                "reason": "Bright white plastic + neon lime-green stylized solarpunk stereo; clashes with gritty dark Jurassic horror lab.",
                "meshes": import_plant_stereo(),
            }

            # 11. portable-generator (.fbx)
            manifest["portable-generator"] = {
                "status": "IMPORTED",
                "meshes": import_portable_generator(),
            }

            # 12. simple-industrial-onoff-switch (.fbx)
            manifest["simple-industrial-onoff-switch"] = {
                "status": "IMPORTED",
                "meshes": import_industrial_switch(),
            }

        # 9. laboratory-door (.dae -> pure-Python OBJ converter -> SM_LabDoor)
        manifest["laboratory-door"] = {
            "status": "IMPORTED",
            "meshes": import_lab_door(),
        }

        # 13. double-doors-rusted (.fbx + 17.5MB BaseColor PNG -> 2048px -> SM_DoubleDoorsRusted)
        manifest["double-doors-rusted"] = {
            "status": "IMPORTED",
            "meshes": import_double_doors_rusted(),
        }

        # 14. laboratory-stool (.fbx + Old_* worn PBR -> SM_LabStool)
        manifest["laboratory-stool"] = {
            "status": "IMPORTED",
            "meshes": import_lab_stool(),
        }

        saved = unreal.EditorAssetLibrary.save_directory(DEST_ROOT, only_if_is_dirty=False, recursive=True)
        log(f"save_directory({DEST_ROOT}) -> {saved}")

        # Dump manifest JSON to stdout marker for clean parsing
        log("MANIFEST_JSON_BEGIN")
        print(json.dumps(manifest, indent=2))
        log("MANIFEST_JSON_END")
    finally:
        if os.path.isdir(STAGING_ROOT):
            shutil.rmtree(STAGING_ROOT, ignore_errors=True)
            log(f"Cleaned up staging directory: {STAGING_ROOT}")


if __name__ == "__main__":
    run_all()
