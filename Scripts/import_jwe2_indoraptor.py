"""
Milestone 21 — Lane 1: JWE2 Indoraptor GLB Importer & PBR Material Builder.

Imports Models/indoraptor-jurassic-world-fallen-kingdom/source/jwe2__indoraptor (1).glb
into /Game/Characters/Raptor/JWE2/ as a SkeletalMesh, verifies all 3 embedded PBR maps
(Albedo, ORM [R=AO, G=Roughness, B=Metallic], Normal), builds and assigns a dedicated
obsidian-black reptilian PBR material (M_Indoraptor_JWE2_PBR) plus subtle glowing eye
lens material (M_Indoraptor_JWE2_EyeGlow), saves all assets, and prints the exact
SkeletalMesh asset path, local bounds, and complete 143-bone skeleton hierarchy with
component-space bind-pose locations for 1-to-1 procedural bone remapping.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_jwe2_indoraptor.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import os
import unreal

REPO_ROOT = "/Volumes/SSD-250GB/Primal-Silence"
SRC_GLB = os.path.join(
    REPO_ROOT,
    "Models",
    "indoraptor-jurassic-world-fallen-kingdom",
    "source",
    "jwe2__indoraptor (1).glb",
)
DEST_DIR = "/Game/Characters/Raptor/JWE2"
BODY_MAT_NAME = "M_Indoraptor_JWE2_PBR"
EYE_MAT_NAME = "M_Indoraptor_JWE2_EyeGlow"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


def log(msg: str) -> None:
    unreal.log(f"[M21_JWE2_Raptor] {msg}")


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
        log(f"  Asset: {p}  [{cls}]")
        if obj:
            loaded.append((p, obj, cls))
    return loaded


def identify_textures(assets):
    """Identify Albedo (0), ORM (1), Normal (2) textures imported from the GLB."""
    textures = [(p, obj) for (p, obj, cls) in assets if isinstance(obj, unreal.Texture2D)]
    log(f"Found {len(textures)} Texture2D asset(s)")

    albedo = None
    orm = None
    normal = None

    # First pass: classify by compression/name heuristics
    unassigned = []
    for p, tex in textures:
        name_l = os.path.basename(p).lower()
        comp = tex.get_editor_property("compression_settings")
        srgb = tex.get_editor_property("srgb")
        sz_x = tex.blueprint_get_size_x() if hasattr(tex, "blueprint_get_size_x") else -1
        sz_y = tex.blueprint_get_size_y() if hasattr(tex, "blueprint_get_size_y") else -1
        log(f"  Tex: {p} size={sz_x}x{sz_y} comp={comp} srgb={srgb}")

        if comp == unreal.TextureCompressionSettings.TC_NORMALMAP or "normal" in name_l or name_l.endswith("_2"):
            normal = (p, tex)
        elif "orm" in name_l or "rough" in name_l or "metal" in name_l or "occlusion" in name_l or name_l.endswith("_1"):
            orm = (p, tex)
        elif "basecolor" in name_l or "albedo" in name_l or "diffuse" in name_l or name_l.endswith("_0"):
            albedo = (p, tex)
        else:
            unassigned.append((p, tex))

    # Fallback by sorted order (GLB image 0=Albedo, 1=ORM, 2=Normal)
    for item in unassigned:
        if albedo is None:
            albedo = item
        elif orm is None:
            orm = item
        elif normal is None:
            normal = item

    # Ensure proper texture settings
    if albedo:
        albedo[1].set_editor_property("srgb", True)
        albedo[1].set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        EAL.save_asset(albedo[0], only_if_is_dirty=False)
        log(f"  -> Albedo: {albedo[0]}")
    if orm:
        orm[1].set_editor_property("srgb", False)
        orm[1].set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        EAL.save_asset(orm[0], only_if_is_dirty=False)
        log(f"  -> ORM:    {orm[0]}")
    if normal:
        normal[1].set_editor_property("srgb", False)
        normal[1].set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        EAL.save_asset(normal[0], only_if_is_dirty=False)
        log(f"  -> Normal: {normal[0]}")

    return (
        albedo[1] if albedo else None,
        orm[1] if orm else None,
        normal[1] if normal else None,
    )


def create_body_pbr_material(albedo_tex, orm_tex, normal_tex):
    mat_path = f"{DEST_DIR}/{BODY_MAT_NAME}"
    if EAL.does_asset_exist(mat_path):
        mat = EAL.load_asset(mat_path)
        if mat:
            log(f"Loaded existing body PBR material: {mat.get_path_name()}")
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(BODY_MAT_NAME, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        unreal.log_error(f"[M21_JWE2_Raptor] Failed to create material {mat_path}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", True)

    # 1. Albedo (sRGB) -> slight subtle brightness lift (1.12x) so obsidian-black scales & gold stripe read clearly in dark horror light
    albedo_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, -280)
    albedo_node.set_editor_property("texture", albedo_tex)
    albedo_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    albedo_gain = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, -140)
    albedo_gain.set_editor_property("r", 1.12)

    albedo_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, -240)
    MEL.connect_material_expressions(albedo_node, "RGB", albedo_mul, "A")
    MEL.connect_material_expressions(albedo_gain, "", albedo_mul, "B")
    ok_bc = MEL.connect_material_property(albedo_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 2. ORM (Linear: R=AO, G=Roughness, B=Metallic)
    ok_rough = False
    ok_metal = False
    ok_ao = False
    if orm_tex:
        orm_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 40)
        orm_node.set_editor_property("texture", orm_tex)
        orm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)

        # Roughness: G channel scaled slightly (0.92x) and clamped to [0.22, 0.85] for crisp obsidian reptilian scale highlights
        rough_scale = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 120)
        rough_scale.set_editor_property("r", 0.92)
        rough_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 80)
        MEL.connect_material_expressions(orm_node, "G", rough_mul, "A")
        MEL.connect_material_expressions(rough_scale, "", rough_mul, "B")

        rough_clamp = MEL.create_material_expression(mat, unreal.MaterialExpressionClamp, -180, 80)
        rough_clamp.set_editor_property("min_default", 0.22)
        rough_clamp.set_editor_property("max_default", 0.85)
        MEL.connect_material_expressions(rough_mul, "", rough_clamp, "")
        ok_rough = MEL.connect_material_property(rough_clamp, "", unreal.MaterialProperty.MP_ROUGHNESS)

        # Metallic: B channel * 0.35 (GLB metallicFactor=0.5, slightly tempered for organic dark reptile sheen)
        metal_scale = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 220)
        metal_scale.set_editor_property("r", 0.35)
        metal_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 200)
        MEL.connect_material_expressions(orm_node, "B", metal_mul, "A")
        MEL.connect_material_expressions(metal_scale, "", metal_mul, "B")
        ok_metal = MEL.connect_material_property(metal_mul, "", unreal.MaterialProperty.MP_METALLIC)

        # Ambient Occlusion: R channel
        ok_ao = MEL.connect_material_property(orm_node, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    # Specular: 0.58 so scales and jaws catch dark blue/red horror rim lights cleanly
    spec_node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, -40)
    spec_node.set_editor_property("r", 0.58)
    ok_spec = MEL.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

    # 3. Normal Map: boost tangent XY by 1.35x -> Normalize
    ok_norm = False
    if normal_tex:
        norm_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 360)
        norm_node.set_editor_property("texture", normal_tex)
        norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

        norm_boost = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -720, 560)
        norm_boost.set_editor_property("constant", unreal.LinearColor(1.35, 1.35, 1.0, 1.0))

        norm_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -420, 400)
        MEL.connect_material_expressions(norm_node, "RGB", norm_mul, "A")
        MEL.connect_material_expressions(norm_boost, "", norm_mul, "B")

        norm_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionNormalize, -200, 400)
        MEL.connect_material_expressions(norm_mul, "", norm_norm, "VectorInput")
        ok_norm = MEL.connect_material_property(norm_norm, "", unreal.MaterialProperty.MP_NORMAL)

    log(f"Body PBR pins: BC={ok_bc}, Norm={ok_norm}, Rough={ok_rough}, Metal={ok_metal}, AO={ok_ao}, Spec={ok_spec}")
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    EAL.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Saved body PBR material: {mat.get_path_name()}")
    return mat


def create_eye_glow_material():
    mat_path = f"{DEST_DIR}/{EYE_MAT_NAME}"
    if EAL.does_asset_exist(mat_path):
        mat = EAL.load_asset(mat_path)
        if mat:
            log(f"Loaded existing eye glow material: {mat.get_path_name()}")
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(EYE_MAT_NAME, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        unreal.log_error(f"[M21_JWE2_Raptor] Failed to create eye glow material {mat_path}")
        return None

    mat.set_editor_property("two_sided", False)

    # Parameterized BaseColor + Emissive so C++ MID can tint amber (patrol/curious) -> crimson-amber (chase)
    color_param = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -560, -140)
    color_param.set_editor_property("parameter_name", "EyeColor")
    color_param.set_editor_property("default_value", unreal.LinearColor(1.0, 0.58, 0.04, 1.0))

    emissive_strength = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -560, 60)
    emissive_strength.set_editor_property("parameter_name", "EmissiveStrength")
    emissive_strength.set_editor_property("default_value", 3.2)

    emissive_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -280, -40)
    MEL.connect_material_expressions(color_param, "", emissive_mul, "A")
    MEL.connect_material_expressions(emissive_strength, "", emissive_mul, "B")

    MEL.connect_material_property(color_param, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(emissive_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -280, 140)
    rough.set_editor_property("r", 0.08)
    MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -280, 220)
    spec.set_editor_property("r", 0.9)
    MEL.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    EAL.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Saved eye glow material: {mat.get_path_name()}")
    return mat


def inspect_skeletal_mesh(skel_path: str, skel_mesh: unreal.SkeletalMesh) -> None:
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

    # Spawn a temporary SkeletalMeshActor to read exact bone names, parents, and component-space locations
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
            parent_name = smc.get_parent_bone(bname)
            loc = smc.get_socket_location(bname)
            log(f"  BONE[{i:3d}] {str(bname):36s} parent={str(parent_name):32s} cs=({loc.x:7.2f}, {loc.y:7.2f}, {loc.z:7.2f})")
    finally:
        actor_sub.destroy_actor(tmp_actor)


def run() -> None:
    log(f"Source GLB: {SRC_GLB}")
    if not os.path.isfile(SRC_GLB):
        unreal.log_error(f"[M21_JWE2_Raptor] Source GLB not found: {SRC_GLB}")
        return

    import_glb(SRC_GLB, DEST_DIR)
    assets = list_all_assets(DEST_DIR)

    skel_meshes = [(p, obj) for (p, obj, cls) in assets if isinstance(obj, unreal.SkeletalMesh)]
    if not skel_meshes:
        unreal.log_error("[M21_JWE2_Raptor] No SkeletalMesh was imported!")
        return

    skel_path, skel_mesh = skel_meshes[0]
    log(f"Primary SkeletalMesh: {skel_path}")

    albedo_tex, orm_tex, normal_tex = identify_textures(assets)
    if albedo_tex:
        body_mat = create_body_pbr_material(albedo_tex, orm_tex, normal_tex)
        if body_mat:
            mats = list(skel_mesh.get_editor_property("materials"))
            if not mats:
                mats.append(unreal.SkeletalMaterial(material_interface=body_mat, material_slot_name="Indoraptor"))
            else:
                for sm in mats:
                    sm.set_editor_property("material_interface", body_mat)
            skel_mesh.set_editor_property("materials", mats)
            EAL.save_asset(skel_path, only_if_is_dirty=False)
            log(f"Assigned {body_mat.get_path_name()} to {skel_path} ({len(mats)} slot(s))")

    create_eye_glow_material()
    inspect_skeletal_mesh(skel_path, skel_mesh)
    EAL.save_directory(DEST_DIR, only_if_is_dirty=False, recursive=True)
    log("DONE.")


if __name__ == "__main__":
    run()
