"""
Import the Indoraptor GLB model into /Game/Characters/Indoraptor using UE 5.9 Interchange / AssetImportTask,
build clean skeletal-mesh PBR materials (M_Indoraptor_Body & M_Indoraptor_Eyes) sampling indoraptor_jwe_texture_0,
assign them to Object_178 and Object_180, and save all assets.

Run via:
  /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_indoraptor.py" \
    -unattended -nop4 -nosplash
"""

import os
import unreal


PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE_GLB = os.path.normpath(os.path.join(PROJECT_DIR, "Models", "indoraptor-jwe", "source", "indoraptor_jwe.glb"))
DEST_PATH = "/Game/Characters/Indoraptor"
TEXTURE_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/Textures/indoraptor_jwe_texture_0"
BODY_MESH_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178"
EYES_MESH_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_180"
BODY_MAT_NAME = "M_Indoraptor_Body_Scales"
EYES_MAT_NAME = "M_Indoraptor_Eyes"


def log(msg: str) -> None:
    unreal.log(f"[ImportIndoraptor] {msg}")


def create_or_update_material(mat_name: str, texture: unreal.Texture2D, is_eyes: bool) -> unreal.Material:
    mat_path = f"{DEST_PATH}/{mat_name}"
    mel = unreal.MaterialEditingLibrary

    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        mat = unreal.EditorAssetLibrary.load_asset(mat_path)
        if mat:
            log(f"Loaded existing material: {mat.get_path_name()}")
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, DEST_PATH, unreal.Material, unreal.MaterialFactoryNew())

    if not mat:
        unreal.log_error(f"[ImportIndoraptor] Failed to create/load material {mat_path}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", not is_eyes)

    # Sample the obsidian-black & gold scale texture directly
    tex_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -620, -120)
    tex_node.set_editor_property("texture", texture)
    tex_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    if is_eyes:
        mel.connect_material_property(tex_node, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)

        rough_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 240)
        rough_node.set_editor_property("r", 0.14)
        mel.connect_material_property(rough_node, "", unreal.MaterialProperty.MP_ROUGHNESS)

        spec_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 340)
        spec_node.set_editor_property("r", 0.85)
        mel.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

        metal_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 140)
        metal_node.set_editor_property("r", 0.0)
        mel.connect_material_property(metal_node, "", unreal.MaterialProperty.MP_METALLIC)

        # Subtle fiery amber glow on the slit eyes in dark corridors
        emissive_mult = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, -140)
        emissive_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, -180)
        emissive_scale.set_editor_property("r", 2.4)
        mel.connect_material_expressions(tex_node, "RGB", emissive_mult, "A")
        mel.connect_material_expressions(emissive_scale, "", emissive_mult, "B")
        mel.connect_material_property(emissive_mult, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    else:
        # 1. Smooth UV-locked Reptilian Scale Height (NOISEFUNCTION_SIMPLEX_ALU + UV finite differences -> 0 DDX/DDY glitter!)
        uv_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1300, 260)
        uv_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -1300, 360)
        uv_scale.set_editor_property("r", 22.0)
        uv_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1140, 280)
        mel.connect_material_expressions(uv_node, "", uv_mul, "A")
        mel.connect_material_expressions(uv_scale, "", uv_mul, "B")

        def make_pos3(uv_expr, x_pos, y_pos):
            z0 = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x_pos - 120, y_pos + 60)
            z0.set_editor_property("r", 0.0)
            p3 = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, x_pos, y_pos)
            mel.connect_material_expressions(uv_expr, "", p3, "A")
            mel.connect_material_expressions(z0, "", p3, "B")
            return p3

        def make_scale_noise(pos_expr, x_pos, y_pos):
            n = mel.create_material_expression(mat, unreal.MaterialExpressionNoise, x_pos, y_pos)
            n.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)
            n.set_editor_property("scale", 1.5)
            n.set_editor_property("levels", 2)
            n.set_editor_property("quality", 1)
            n.set_editor_property("output_min", 0.0)
            n.set_editor_property("output_max", 1.0)
            mel.connect_material_expressions(pos_expr, "", n, "Position")
            return n

        # UV offsets for smooth analytic-style tangent normal (eps = 0.05 in scaled UV space -> anti-aliased scales)
        eps_x = mel.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -1140, 420)
        eps_x.set_editor_property("r", 0.05)
        eps_x.set_editor_property("g", 0.0)
        uv_dx = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -980, 400)
        mel.connect_material_expressions(uv_mul, "", uv_dx, "A")
        mel.connect_material_expressions(eps_x, "", uv_dx, "B")

        eps_y = mel.create_material_expression(mat, unreal.MaterialExpressionConstant2Vector, -1140, 540)
        eps_y.set_editor_property("r", 0.0)
        eps_y.set_editor_property("g", 0.05)
        uv_dy = mel.create_material_expression(mat, unreal.MaterialExpressionAdd, -980, 520)
        mel.connect_material_expressions(uv_mul, "", uv_dy, "A")
        mel.connect_material_expressions(eps_y, "", uv_dy, "B")

        pos_0 = make_pos3(uv_mul, -820, 260)
        pos_x = make_pos3(uv_dx, -820, 400)
        pos_y = make_pos3(uv_dy, -820, 540)

        h0 = make_scale_noise(pos_0, -640, 260)
        hx = make_scale_noise(pos_x, -640, 400)
        hy = make_scale_noise(pos_y, -640, 540)

        # Gentle Voronoi scale plate modulation for roughness & subtle crevice darkening (NOT fed to DDX/DDY!)
        voronoi_rough = mel.create_material_expression(mat, unreal.MaterialExpressionNoise, -640, 120)
        voronoi_rough.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_VORONOI_ALU)
        voronoi_rough.set_editor_property("scale", 1.35)
        voronoi_rough.set_editor_property("levels", 1)
        voronoi_rough.set_editor_property("quality", 1)
        voronoi_rough.set_editor_property("output_min", 0.0)
        voronoi_rough.set_editor_property("output_max", 1.0)
        mel.connect_material_expressions(pos_0, "", voronoi_rough, "Position")

        # 2. BaseColor: sleek obsidian-black hide with subtle scale crevice AO so gold stripe pops cleanly
        tint_mult = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -120)
        tint_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -540, -20)
        tint_const.set_editor_property("constant", unreal.LinearColor(0.22, 0.22, 0.25, 1.0))
        mel.connect_material_expressions(tex_node, "RGB", tint_mult, "A")
        mel.connect_material_expressions(tint_const, "", tint_mult, "B")

        ao_min = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -460, 40)
        ao_min.set_editor_property("r", 0.86)
        ao_max = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -460, 100)
        ao_max.set_editor_property("r", 1.0)
        scale_ao = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -300, 40)
        mel.connect_material_expressions(ao_min, "", scale_ao, "A")
        mel.connect_material_expressions(ao_max, "", scale_ao, "B")
        mel.connect_material_expressions(h0, "", scale_ao, "Alpha")

        base_final = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -80)
        mel.connect_material_expressions(tint_mult, "", base_final, "A")
        mel.connect_material_expressions(scale_ao, "", base_final, "B")
        mel.connect_material_property(base_final, "", unreal.MaterialProperty.MP_BASE_COLOR)

        # 3. Clean Anti-Aliased Tangent-Space Normal (gentle strength 0.55, zero screen-space DDX/DDY spikes)
        sub_x = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -420, 400)
        mel.connect_material_expressions(h0, "", sub_x, "A")
        mel.connect_material_expressions(hx, "", sub_x, "B")

        sub_y = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -420, 520)
        mel.connect_material_expressions(h0, "", sub_y, "A")
        mel.connect_material_expressions(hy, "", sub_y, "B")

        bump_strength = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 640)
        bump_strength.set_editor_property("r", 0.55)

        dx_scaled = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 400)
        mel.connect_material_expressions(sub_x, "", dx_scaled, "A")
        mel.connect_material_expressions(bump_strength, "", dx_scaled, "B")

        dy_scaled = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 520)
        mel.connect_material_expressions(sub_y, "", dy_scaled, "A")
        mel.connect_material_expressions(bump_strength, "", dy_scaled, "B")

        n_xy = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -80, 440)
        mel.connect_material_expressions(dx_scaled, "", n_xy, "A")
        mel.connect_material_expressions(dy_scaled, "", n_xy, "B")

        n_z = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -80, 560)
        n_z.set_editor_property("r", 1.0)

        n_xyz = mel.create_material_expression(mat, unreal.MaterialExpressionAppendVector, 60, 460)
        mel.connect_material_expressions(n_xy, "", n_xyz, "A")
        mel.connect_material_expressions(n_z, "", n_xyz, "B")

        n_norm = mel.create_material_expression(mat, unreal.MaterialExpressionNormalize, 200, 460)
        mel.connect_material_expressions(n_xyz, "", n_norm, "VectorInput")
        mel.connect_material_property(n_norm, "", unreal.MaterialProperty.MP_NORMAL)

        # 4. Smooth Wet-Organic Roughness (0.36 scale crests -> 0.52 matte crevices)
        rough_min = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 140)
        rough_min.set_editor_property("r", 0.36)
        rough_max = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 220)
        rough_max.set_editor_property("r", 0.52)
        rough_lerp = mel.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, -80, 180)
        mel.connect_material_expressions(rough_min, "", rough_lerp, "A")
        mel.connect_material_expressions(rough_max, "", rough_lerp, "B")
        mel.connect_material_expressions(voronoi_rough, "", rough_lerp, "Alpha")
        mel.connect_material_property(rough_lerp, "", unreal.MaterialProperty.MP_ROUGHNESS)

        # 5. Organic Specular (0.45) & Metallic (0.02)
        spec_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 300)
        spec_node.set_editor_property("r", 0.45)
        mel.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

        metal_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, 60)
        metal_node.set_editor_property("r", 0.02)
        mel.connect_material_property(metal_node, "", unreal.MaterialProperty.MP_METALLIC)

        # 6. Subtle Dark Rim Sheen: Fresnel (Exponent 4.5) * obsidian tint (0.015, 0.018, 0.022)
        fresnel = mel.create_material_expression(mat, unreal.MaterialExpressionFresnel, -260, -280)
        fresnel.set_editor_property("exponent", 4.5)
        fresnel.set_editor_property("base_reflect_fraction", 0.03)

        rim_tint = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -260, -180)
        rim_tint.set_editor_property("constant", unreal.LinearColor(0.015, 0.018, 0.022, 1.0))

        rim_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -60, -240)
        mel.connect_material_expressions(fresnel, "", rim_mul, "A")
        mel.connect_material_expressions(rim_tint, "", rim_mul, "B")
        mel.connect_material_property(rim_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Created & compiled material: {mat.get_path_name()} (used_with_skeletal_mesh=True, two_sided={not is_eyes})")
    return mat


def assign_material_to_skeletal_mesh(mesh_path: str, mat: unreal.Material) -> None:
    skel_mesh = unreal.EditorAssetLibrary.load_asset(mesh_path)
    if not skel_mesh or not mat:
        unreal.log_error(f"[ImportIndoraptor] Could not assign {mat} to {mesh_path}")
        return

    mats = list(skel_mesh.get_editor_property("materials"))
    if len(mats) == 0:
        mats.append(unreal.SkeletalMaterial(material_interface=mat, material_slot_name="Indoraptor"))
    else:
        for sm in mats:
            sm.set_editor_property("material_interface", mat)
    skel_mesh.set_editor_property("materials", mats)
    unreal.EditorAssetLibrary.save_asset(mesh_path, only_if_is_dirty=False)
    log(f"Assigned {mat.get_path_name()} to {skel_mesh.get_path_name()} ({len(mats)} slot(s))")


def run_import() -> None:
    log(f"Project dir: {PROJECT_DIR}")
    log(f"Source GLB:  {SOURCE_GLB}")
    log(f"Dest path:   {DEST_PATH}")

    if not os.path.isfile(SOURCE_GLB):
        unreal.log_error(f"[ImportIndoraptor] Source GLB not found: {SOURCE_GLB}")
        return

    if not unreal.EditorAssetLibrary.does_directory_exist(DEST_PATH):
        unreal.EditorAssetLibrary.make_directory(DEST_PATH)

    # Import GLB if assets do not exist yet
    if not unreal.EditorAssetLibrary.does_asset_exist(BODY_MESH_PATH) or not unreal.EditorAssetLibrary.does_asset_exist(TEXTURE_PATH):
        task = unreal.AssetImportTask()
        task.filename = SOURCE_GLB
        task.destination_path = DEST_PATH
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = True
        task.save = True

        asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
        asset_tools.import_asset_tasks([task])

    texture = unreal.EditorAssetLibrary.load_asset(TEXTURE_PATH)
    if not texture:
        unreal.log_error(f"[ImportIndoraptor] Texture not found at {TEXTURE_PATH}")
        return

    # Ensure sRGB is enabled on the albedo scale texture
    texture.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_asset(TEXTURE_PATH, only_if_is_dirty=False)

    body_mat = create_or_update_material(BODY_MAT_NAME, texture, is_eyes=False)
    eyes_mat = create_or_update_material(EYES_MAT_NAME, texture, is_eyes=True)

    assign_material_to_skeletal_mesh(BODY_MESH_PATH, body_mat)
    assign_material_to_skeletal_mesh(EYES_MESH_PATH, eyes_mat)

    saved = unreal.EditorAssetLibrary.save_directory(DEST_PATH, only_if_is_dirty=False, recursive=True)
    log(f"save_directory({DEST_PATH}) -> {saved}")

    # Measure actual world bounds of APSRaptorCharacter in L_SectorB_Greybox (read-only)
    report_lines = [
        f"BodyMat: {body_mat.get_path_name() if body_mat else 'None'}",
        f"EyesMat: {eyes_mat.get_path_name() if eyes_mat else 'None'}",
    ]
    if unreal.EditorAssetLibrary.does_asset_exist("/Game/Maps/L_SectorB_Greybox"):
        unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/L_SectorB_Greybox")
        actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        for actor in actor_sub.get_all_level_actors():
            if actor.get_class().get_name() == "PSRaptorCharacter":
                loc = actor.get_actor_location()
                mesh_comp = actor.get_component_by_class(unreal.SkeletalMeshComponent)
                origin, extent = actor.get_actor_bounds(only_colliding_components=False)
                report_lines.append(f"Raptor ActorLoc=({loc.x:.1f}, {loc.y:.1f}, {loc.z:.1f})")
                report_lines.append(
                    f"Raptor ActorBounds MinZ={origin.z - extent.z:.1f} MaxZ={origin.z + extent.z:.1f} "
                    f"TotalHeight={extent.z * 2.0:.1f} cm"
                )
                if mesh_comp:
                    mo, me, _radius = unreal.SystemLibrary.get_component_bounds(mesh_comp)
                    report_lines.append(
                        f"BodyMesh WorldBounds Min=({mo.x-me.x:.1f},{mo.y-me.y:.1f},{mo.z-me.z:.1f}) "
                        f"Max=({mo.x+me.x:.1f},{mo.y+me.y:.1f},{mo.z+me.z:.1f}) "
                        f"Height={me.z*2.0:.1f} cm"
                    )
                    report_lines.append(f"BodyMesh Mat0={mesh_comp.get_material(0).get_path_name() if mesh_comp.get_material(0) else 'None'}")

    report_path = "/Users/thieulong/.gemini/antigravity/brain/e320d6fb-8751-4430-99d6-adcc7b173bc2/scratch/indoraptor_fix_report.txt"
    os.makedirs(os.path.dirname(report_path), exist_ok=True)
    with open(report_path, "w") as f:
        f.write("\n".join(report_lines) + "\n")
    for rl in report_lines:
        log(rl)


if __name__ == "__main__":
    run_import()
