"""
Build realistic soft wispy flare smoke & radial flame glow assets for Primal Silence:
  - /Game/Assets/Tools/Flare/T_PS_SmokePuff_Alpha  (512x512 multi-octave fractal Perlin wispy cloud alpha)
  - /Game/Assets/Tools/Flare/T_PS_FlareGlow_Alpha  (512x512 soft radial additive flame glow alpha)
  - /Game/Assets/Tools/Flare/M_PS_FlareSmoke       (Translucent, Unlit, TwoSided, DepthFade=75.0, SmokeColor, SmokeOpacity)
  - /Game/Assets/Tools/Flare/M_PS_FlareFlame       (Additive, Unlit, TwoSided, DepthFade=24.0, FlameColor, Intensity)

Compiles shaders synchronously via MaterialEditingLibrary.get_statistics() + Zen DDC warmup capture
so ZERO WorldGridMaterial fallback occurs. Cleans up /tmp/ps_flare_smoke_staging/ on exit.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_flare_smoke_assets.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import math
import os
import shutil
import struct
import time
import zlib
import unreal


FLARE_DEST = "/Game/Assets/Tools/Flare"
STAGING_DIR = "/tmp/ps_flare_smoke_staging"
TEX_SIZE = 512

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[BuildFlareSmoke] {msg}")


def log_err(msg: str) -> None:
    unreal.log_error(f"[BuildFlareSmoke] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


# ---------------------------------------------------------------------------
# Pure-Python 8-bit RGB PNG Writer (zero external dependencies)
# ---------------------------------------------------------------------------
def write_grayscale_rgb_png(path: str, size: int, gray_bytes: bytearray) -> None:
    """Write a 3-channel RGB PNG from a size*size grayscale bytearray (0..255)."""
    def png_chunk(chunk_type: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)

    raw_rows = bytearray()
    for y in range(size):
        raw_rows.append(0)  # filter type 0 (None)
        row_start = y * size
        for x in range(size):
            v = gray_bytes[row_start + x]
            raw_rows.append(v)
            raw_rows.append(v)
            raw_rows.append(v)

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)  # 8-bit RGB
    idat = zlib.compress(bytes(raw_rows), level=6)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(png_chunk(b"IHDR", ihdr))
        f.write(png_chunk(b"IDAT", idat))
        f.write(png_chunk(b"IEND", b""))


# ---------------------------------------------------------------------------
# Fast 2D Perlin Gradient Noise + Multi-Octave Domain-Warped FBM
# ---------------------------------------------------------------------------
def build_perm_table(seed: int = 1337):
    p = list(range(256))
    s = seed
    for i in range(255, 0, -1):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        j = s % (i + 1)
        p[i], p[j] = p[j], p[i]
    return p + p


PERM = build_perm_table(4219)
GRAD_X = (1.0, -1.0, 1.0, -1.0, 1.0, -1.0, 0.0, 0.0, 0.70710678, -0.70710678, 0.70710678, -0.70710678)
GRAD_Y = (0.0, 0.0, 1.0, 1.0, -1.0, -1.0, 1.0, -1.0, 0.70710678, 0.70710678, -0.70710678, -0.70710678)


def perlin2d(x: float, y: float) -> float:
    """2D Perlin gradient noise returning approximately [-0.7, 0.7]."""
    xi = int(math.floor(x))
    yi = int(math.floor(y))
    xf = x - xi
    yf = y - yi
    xi &= 255
    yi &= 255

    u = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    v = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)

    aa = PERM[PERM[xi] + yi] % 12
    ab = PERM[PERM[xi] + yi + 1] % 12
    ba = PERM[PERM[xi + 1] + yi] % 12
    bb = PERM[PERM[xi + 1] + yi + 1] % 12

    x1 = GRAD_X[aa] * xf + GRAD_Y[aa] * yf
    x2 = GRAD_X[ba] * (xf - 1.0) + GRAD_Y[ba] * yf
    y1 = x1 + u * (x2 - x1)

    x3 = GRAD_X[ab] * xf + GRAD_Y[ab] * (yf - 1.0)
    x4 = GRAD_X[bb] * (xf - 1.0) + GRAD_Y[bb] * (yf - 1.0)
    y2 = x3 + u * (x4 - x3)

    return y1 + v * (y2 - y1)


def fbm2d(x: float, y: float, octaves: int = 5) -> float:
    """Multi-octave fractal Brownian motion mapped to [0, 1]."""
    val = 0.0
    amp = 0.5
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        val += amp * perlin2d(x * freq, y * freq)
        norm += amp
        freq *= 2.03
        amp *= 0.5
    return max(0.0, min(1.0, 0.5 + (val / norm) * 0.72))


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    if edge0 == edge1:
        return 0.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def generate_smoke_puff_png(out_path: str, size: int = TEX_SIZE) -> None:
    """Generate a 512x512 wispy multi-octave domain-warped Perlin cloud smoke alpha."""
    t0 = time.time()
    buf = bytearray(size * size)
    inv_half = 2.0 / float(size - 1)

    for y in range(size):
        v = y * inv_half - 1.0
        row = y * size
        for x in range(size):
            u = x * inv_half - 1.0
            r = math.sqrt(u * u + v * v)
            if r >= 0.985:
                buf[row + x] = 0
                continue

            # Domain warp for organic curling smoke tendrils (breaks any circular symmetry)
            wx = fbm2d(u * 2.1 + 3.17, v * 2.1 + 1.73, 3) - 0.5
            wy = fbm2d(u * 2.1 - 2.41, v * 2.1 + 5.29, 3) - 0.5
            qu = u + 0.42 * wx
            qv = v + 0.42 * wy

            # Primary 5-octave billowy cloud + fine wispy tendril detail
            cloud = fbm2d(qu * 2.75 + 11.2, qv * 2.75 + 7.4, 5)
            wisp = fbm2d(qu * 5.8 - 4.1, qv * 5.8 + 2.9, 3)
            density = 0.66 * cloud + 0.34 * wisp

            # Irregular radial envelope: feathered lobes, guaranteed zero at quad border
            lobe_noise = fbm2d(u * 1.85 + 1.31, v * 1.85 - 2.67, 3) - 0.5
            r_warped = r + 0.28 * lobe_noise
            radial_mask = smoothstep(0.92, 0.08, r_warped) * smoothstep(0.98, 0.74, r)

            # Soft wispy alpha shaping
            cloud_shaped = smoothstep(0.22, 0.78, density)
            core_soft = 0.26 * smoothstep(0.62, 0.0, r_warped) * cloud
            alpha = (radial_mask ** 1.30) * (cloud_shaped * 1.18 + core_soft)
            alpha = max(0.0, min(1.0, alpha))
            buf[row + x] = int(alpha * 255.0 + 0.5)

    write_grayscale_rgb_png(out_path, size, buf)
    log(f"Generated wispy smoke alpha PNG ({size}x{size}) in {time.time() - t0:.2f}s -> {out_path}")


def generate_flare_glow_png(out_path: str, size: int = TEX_SIZE) -> None:
    """Generate a 512x512 soft radial additive flame glow alpha with zero hard edges."""
    t0 = time.time()
    buf = bytearray(size * size)
    inv_half = 2.0 / float(size - 1)

    for y in range(size):
        v = y * inv_half - 1.0
        row = y * size
        for x in range(size):
            u = x * inv_half - 1.0
            r2 = u * u + v * v
            r = math.sqrt(r2)
            if r >= 0.98:
                buf[row + x] = 0
                continue

            # Intense hot core + smooth wide Gaussian bloom + subtle organic shimmer
            hot_core = math.exp(-r2 * 18.0)
            mid_glow = 0.58 * math.exp(-r2 * 5.2)
            outer_bloom = 0.22 * math.exp(-r2 * 2.1)
            shimmer = 0.94 + 0.12 * fbm2d(u * 3.5 + 2.1, v * 3.5 - 1.7, 2)
            edge_fade = smoothstep(0.98, 0.62, r)

            val = (hot_core + mid_glow + outer_bloom) * shimmer * edge_fade
            val = max(0.0, min(1.0, val))
            buf[row + x] = int(val * 255.0 + 0.5)

    write_grayscale_rgb_png(out_path, size, buf)
    log(f"Generated radial flare glow PNG ({size}x{size}) in {time.time() - t0:.2f}s -> {out_path}")


# ---------------------------------------------------------------------------
# UE5 Asset Import & Material Builders
# ---------------------------------------------------------------------------
def import_alpha_texture(file_path: str, dest_dir: str, asset_name: str):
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
    tex = EAL.load_asset(asset_path)
    if not tex:
        raise RuntimeError(f"Failed to import texture: {file_path} -> {asset_path}")

    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    EAL.save_asset(asset_path, only_if_is_dirty=False)
    log(f"Imported & saved alpha texture: {asset_path}")
    return tex


def create_fresh_material(dest_dir: str, mat_name: str):
    ensure_ue_dir(dest_dir)
    asset_path = f"{dest_dir}/{mat_name}"
    if EAL.does_asset_exist(asset_path):
        mat = EAL.load_asset(asset_path)
        if mat:
            MEL.delete_all_material_expressions(mat)
            return mat
    factory = unreal.MaterialFactoryNew()
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(mat_name, dest_dir, unreal.Material, factory)
    if not mat:
        raise RuntimeError(f"Failed to create material: {asset_path}")
    return mat


def build_flare_smoke_material(dest_dir: str, smoke_tex):
    """M_PS_FlareSmoke: Translucent, Unlit, TwoSided, T_PS_SmokePuff_Alpha * DepthFade(75) * SmokeOpacity."""
    mat = create_fresh_material(dest_dir, "M_PS_FlareSmoke")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    # SmokeColor -> EmissiveColor
    s_col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -460, -180)
    s_col.set_editor_property("parameter_name", "SmokeColor")
    s_col.set_editor_property("default_value", unreal.LinearColor(0.85, 0.14, 0.08, 1.0))
    assert MEL.connect_material_property(s_col, "", MP.MP_EMISSIVE_COLOR)

    # T_PS_SmokePuff_Alpha (linear grayscale)
    tex_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -680, 40)
    tex_node.set_editor_property("texture", smoke_tex)
    tex_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    # DepthFade (FadeDistance = 75.0)
    depth_fade = MEL.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -680, 280)
    depth_fade.set_editor_property("fade_distance_default", 75.0)
    depth_fade.set_editor_property("opacity_default", 1.0)

    # Multiply tex.R * DepthFade
    mul_tex_df = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 120)
    assert MEL.connect_material_expressions(tex_node, "R", mul_tex_df, "A")
    assert MEL.connect_material_expressions(depth_fade, "", mul_tex_df, "B")

    # SmokeOpacity scalar param
    s_op = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 300)
    s_op.set_editor_property("parameter_name", "SmokeOpacity")
    s_op.set_editor_property("default_value", 0.34)

    # Multiply (tex * DepthFade) * SmokeOpacity -> Opacity
    mul_final = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 160)
    assert MEL.connect_material_expressions(mul_tex_df, "", mul_final, "A")
    assert MEL.connect_material_expressions(s_op, "", mul_final, "B")
    assert MEL.connect_material_property(mul_final, "", MP.MP_OPACITY)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    asset_path = f"{dest_dir}/M_PS_FlareSmoke"
    EAL.save_asset(asset_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    log(f"Compiled & saved M_PS_FlareSmoke (ps_inst={stats.num_pixel_shader_instructions}, samplers={stats.num_pixel_texture_samples})")
    return mat


def build_flare_flame_material(dest_dir: str, glow_tex):
    """M_PS_FlareFlame: Additive, Unlit, TwoSided, T_PS_FlareGlow_Alpha * DepthFade(24) + FlameColor * Intensity."""
    mat = create_fresh_material(dest_dir, "M_PS_FlareFlame")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    # FlameColor * Intensity -> EmissiveColor
    f_col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -640, -200)
    f_col.set_editor_property("parameter_name", "FlameColor")
    f_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.55, 0.25, 1.0))

    f_int = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -640, -20)
    f_int.set_editor_property("parameter_name", "Intensity")
    f_int.set_editor_property("default_value", 14.0)

    mul_emissive = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, -140)
    assert MEL.connect_material_expressions(f_col, "", mul_emissive, "A")
    assert MEL.connect_material_expressions(f_int, "", mul_emissive, "B")

    # T_PS_FlareGlow_Alpha * DepthFade(24.0)
    tex_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -640, 120)
    tex_node.set_editor_property("texture", glow_tex)
    tex_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    depth_fade = MEL.create_material_expression(mat, unreal.MaterialExpressionDepthFade, -640, 340)
    depth_fade.set_editor_property("fade_distance_default", 24.0)
    depth_fade.set_editor_property("opacity_default", 1.0)

    mul_mask = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 200)
    assert MEL.connect_material_expressions(tex_node, "R", mul_mask, "A")
    assert MEL.connect_material_expressions(depth_fade, "", mul_mask, "B")

    # Multiply emissive by mask directly AND connect mask to Opacity (guaranteed clean additive falloff)
    mul_final_emissive = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -140, -40)
    assert MEL.connect_material_expressions(mul_emissive, "", mul_final_emissive, "A")
    assert MEL.connect_material_expressions(mul_mask, "", mul_final_emissive, "B")
    assert MEL.connect_material_property(mul_final_emissive, "", MP.MP_EMISSIVE_COLOR)
    assert MEL.connect_material_property(mul_mask, "", MP.MP_OPACITY)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    asset_path = f"{dest_dir}/M_PS_FlareFlame"
    EAL.save_asset(asset_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    log(f"Compiled & saved M_PS_FlareFlame (ps_inst={stats.num_pixel_shader_instructions}, samplers={stats.num_pixel_texture_samples})")
    return mat


def warmup_shaders_into_ddc():
    """Pump Slate/Editor tick loop while capturing M_PS_FlareSmoke & M_PS_FlareFlame so Zen DDC finishes compiling."""
    mat_paths = [
        f"{FLARE_DEST}/M_PS_FlareSmoke",
        f"{FLARE_DEST}/M_PS_FlareFlame",
    ]
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    plane = EAL.load_asset("/Engine/BasicShapes/Plane")
    if not world or not actor_sub or not plane:
        return

    spawned = []
    for i, p in enumerate(mat_paths):
        m = EAL.load_asset(p)
        if not m:
            continue
        a = actor_sub.spawn_actor_from_class(
            unreal.StaticMeshActor,
            unreal.Vector(300, (i - 0.5) * 160, 120),
            unreal.Rotator(90, 0, 0),
        )
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_static_mesh(plane)
        c.set_material(0, m)
        spawned.append(a)

    cap = actor_sub.spawn_actor_from_class(
        unreal.SceneCapture2D,
        unreal.Vector(0, 0, 120),
        unreal.Rotator(0, 0, 0),
    )
    cc = cap.capture_component2d
    cc.capture_every_frame = False
    cc.capture_on_movement = False
    cc.fov_angle = 90.0
    rt = unreal.RenderingLibrary.create_render_target2d(
        world, 256, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cc.texture_target = rt
    cc.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR

    steps = 25
    with unreal.ScopedSlowTask(steps, "Compiling flare smoke & flame shaders into Zen DDC...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.25)

    for a in spawned + [cap]:
        if a:
            actor_sub.destroy_actor(a)

    log("Zen DDC shader warmup complete for M_PS_FlareSmoke & M_PS_FlareFlame")


def main():
    os.makedirs(STAGING_DIR, exist_ok=True)
    try:
        smoke_png = os.path.join(STAGING_DIR, "T_PS_SmokePuff_Alpha.png")
        glow_png = os.path.join(STAGING_DIR, "T_PS_FlareGlow_Alpha.png")

        generate_smoke_puff_png(smoke_png, TEX_SIZE)
        generate_flare_glow_png(glow_png, TEX_SIZE)

        smoke_tex = import_alpha_texture(smoke_png, FLARE_DEST, "T_PS_SmokePuff_Alpha")
        glow_tex = import_alpha_texture(glow_png, FLARE_DEST, "T_PS_FlareGlow_Alpha")

        build_flare_smoke_material(FLARE_DEST, smoke_tex)
        build_flare_flame_material(FLARE_DEST, glow_tex)

        warmup_shaders_into_ddc()
        log("SUCCESS: Built T_PS_SmokePuff_Alpha, T_PS_FlareGlow_Alpha, M_PS_FlareSmoke, M_PS_FlareFlame")
    finally:
        if os.path.exists(STAGING_DIR):
            shutil.rmtree(STAGING_DIR, ignore_errors=True)
            log(f"Cleaned up staging dir: {STAGING_DIR}")


if __name__ == "__main__":
    main()
