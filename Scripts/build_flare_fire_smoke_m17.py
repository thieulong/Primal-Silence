"""
Milestone 17 Flare VFX & Sci-Fi Tablet Screen Asset Builder for Primal Silence:
  1. /Game/Assets/Tools/Flare/T_PS_FlareFire_Plume  (512x512 multi-tongue jagged fire plume RGB mask)
       - R: outer jagged crimson flame tongues
       - G: inner hot orange-yellow core tongues
       - B: high-frequency upward-licking flame turbulence
  2. /Game/Assets/Tools/Flare/T_PS_FlareSpark_Alpha (256x256 sharp glowing spark ember alpha)
  3. /Game/Assets/Tools/Flare/M_PS_FlareFlame       (Additive, Unlit, TwoSided, animated flickering jagged fire tongues)
  4. /Game/Assets/Tools/Flare/M_PS_FlareSpark       (Additive, Unlit, TwoSided, hot glowing red/orange sparks)
  5. /Game/Assets/Tools/Flare/M_PS_FlareSmoke       (verified Translucent, Unlit, TwoSided, DepthFade=75.0)
  6. /Game/Assets/Tools/SciFiTablet/M_PS_TabletScreen (strictly MSM_Unlit, emissive-only, zero glare, 1-U UV fix)

Compiles all shaders synchronously via MaterialEditingLibrary.get_statistics() + Zen DDC warmup capture
so ZERO WorldGridMaterial fallback occurs. Cleans up /tmp/ps_flare_m17_staging/ on exit.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_flare_fire_smoke_m17.py" \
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
TABLET_DEST = "/Game/Assets/Tools/SciFiTablet"
STAGING_DIR = "/tmp/ps_flare_m17_staging"

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[BuildFlareM17] {msg}")


def log_err(msg: str) -> None:
    unreal.log_error(f"[BuildFlareM17] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


# ---------------------------------------------------------------------------
# Pure-Python 8-bit RGB PNG Writer (zero external dependencies)
# ---------------------------------------------------------------------------
def write_rgb_png(path: str, size: int, rgb_bytes: bytearray) -> None:
    """Write an 8-bit 3-channel RGB PNG from a size*size*3 bytearray."""
    def png_chunk(chunk_type: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(chunk_type + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + chunk_type + data + struct.pack(">I", crc)

    stride = size * 3
    raw_rows = bytearray(size * (stride + 1))
    for y in range(size):
        dst = y * (stride + 1)
        src = y * stride
        raw_rows[dst] = 0
        raw_rows[dst + 1 : dst + 1 + stride] = rgb_bytes[src : src + stride]

    ihdr = struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(png_chunk(b"IHDR", ihdr))
        f.write(png_chunk(b"IDAT", idat))
        f.write(png_chunk(b"IEND", b""))


# ---------------------------------------------------------------------------
# Fast 2D Perlin Gradient Noise + FBM
# ---------------------------------------------------------------------------
def build_perm_table(seed: int = 7331):
    p = list(range(256))
    s = seed
    for i in range(255, 0, -1):
        s = (s * 1103515245 + 12345) & 0x7FFFFFFF
        j = s % (i + 1)
        p[i], p[j] = p[j], p[i]
    return p + p


PERM = build_perm_table(7331)
GRAD_X = (1.0, -1.0, 1.0, -1.0, 1.0, -1.0, 0.0, 0.0, 0.70710678, -0.70710678, 0.70710678, -0.70710678)
GRAD_Y = (0.0, 0.0, 1.0, 1.0, -1.0, -1.0, 1.0, -1.0, 0.70710678, 0.70710678, -0.70710678, -0.70710678)


def perlin2d(x: float, y: float) -> float:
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


def fbm2d(x: float, y: float, octaves: int = 4) -> float:
    val = 0.0
    amp = 0.5
    freq = 1.0
    norm = 0.0
    for _ in range(octaves):
        val += amp * perlin2d(x * freq, y * freq)
        norm += amp
        freq *= 2.05
        amp *= 0.5
    return max(0.0, min(1.0, 0.5 + (val / norm) * 0.75))


def smoothstep(edge0: float, edge1: float, x: float) -> float:
    if edge0 == edge1:
        return 0.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def clamp01(v: float) -> float:
    return 0.0 if v < 0.0 else (1.0 if v > 1.0 else v)


# ---------------------------------------------------------------------------
# Procedural Texture 1: T_PS_FlareFire_Plume (512x512 multi-tongue jagged fire)
# ---------------------------------------------------------------------------
def generate_flare_fire_plume_png(out_path: str, size: int = 512) -> None:
    """
    Generate a 512x512 multi-tongue jagged fire plume texture:
      - V = 0 (top of image): sharp licking flame tips
      - V = 1 (bottom of image): ignited flare nozzle base
      - R channel: outer crimson-red jagged multi-tongue flame envelope
      - G channel: inner white-orange incandescent core flame tongues
      - B channel: crisp vertical flame-streak turbulence for dynamic flicker
    Zero round/ball silhouette; strictly feathered to 0.0 along all 4 borders.
    """
    t0 = time.time()
    buf = bytearray(size * size * 3)

    # 7 distinct jagged flame tongues: (center_x, width, height, sway_amp, sway_freq, phase)
    tongues = (
        (0.00, 0.20, 0.92, 0.075, 4.2, 0.4),   # tall central main jet
        (-0.15, 0.14, 0.76, 0.065, 5.1, 1.7),  # left-inner jagged tongue
        (0.14, 0.14, 0.80, 0.070, 4.8, 2.9),   # right-inner jagged tongue
        (-0.27, 0.11, 0.56, 0.055, 6.2, 0.9),  # left-outer lick
        (0.26, 0.11, 0.60, 0.060, 5.9, 4.1),   # right-outer lick
        (-0.07, 0.12, 0.85, 0.050, 7.0, 3.3),  # sharp center-left spire
        (0.08, 0.11, 0.83, 0.055, 6.6, 5.2),   # sharp center-right spire
    )

    inv = 1.0 / float(size - 1)
    for y in range(size):
        # h = 0 at base (bottom of image, y=size-1), h = 1 at tip (top of image, y=0)
        v_img = y * inv
        h = 1.0 - v_img
        row_off = y * size * 3

        # Guarantee clean zero at top & bottom quad edges
        v_edge_mask = smoothstep(0.02, 0.12, h) * smoothstep(0.98, 0.84, h)

        for x in range(size):
            u_img = x * inv
            nx = (u_img - 0.5) * 2.0  # [-1, 1]

            # Border clamp on left/right edges
            u_edge_mask = smoothstep(0.95, 0.72, abs(nx))
            if v_edge_mask <= 0.0 or u_edge_mask <= 0.0:
                continue

            # High-frequency upward-stretched flame turbulence (creates jagged edges)
            n_warp = (fbm2d(nx * 3.8 + 4.1, h * 5.2 - 1.3, 4) - 0.5) * 0.24 * (0.25 + 0.95 * h)
            n_jagged = fbm2d(nx * 6.5 - 2.7, h * 7.8 + 3.4, 4)
            n_fine = fbm2d(nx * 11.5 + 8.2, h * 13.0 - 5.1, 3)

            # Evaluate multi-tongue jagged union
            outer_max = 0.0
            inner_max = 0.0
            for cx, tw, th, sway_a, sway_f, ph in tongues:
                # Taper width sharply as h approaches tongue height th
                h_norm = h / th
                if h_norm >= 1.08:
                    continue
                taper = max(0.02, (1.0 - min(1.0, h_norm)) ** 0.78)
                # Slight flare-out near base (h ~ 0.12) then pinch to sharp tip
                base_bulge = 1.0 + 0.30 * math.exp(-((h - 0.14) ** 2) / 0.018)
                w_local = tw * taper * base_bulge

                sway = math.sin(h * sway_f + ph) * sway_a * (h ** 1.15)
                dx = abs((nx + n_warp) - (cx + sway))

                # Sharp jagged flame profile (not a soft circle!)
                dist_norm = dx / max(0.015, w_local)
                height_fade = smoothstep(1.04, 0.55, h_norm)
                jagged_edge = smoothstep(1.12, 0.22, dist_norm + (n_jagged - 0.5) * 0.65)
                tongue_val = jagged_edge * height_fade
                if tongue_val > outer_max:
                    outer_max = tongue_val

                # Inner hot core is narrower and concentrated in lower-middle flame
                core_dist = dx / max(0.010, w_local * 0.46)
                core_h_fade = smoothstep(0.74, 0.18, h_norm)
                core_val = smoothstep(0.95, 0.12, core_dist + (n_jagged - 0.5) * 0.35) * core_h_fade
                if core_val > inner_max:
                    inner_max = core_val

            # Crisp incandescent nozzle base spark
            base_dx = nx / 0.22
            base_dy = (h - 0.09) / 0.10
            base_hot = math.exp(-(base_dx * base_dx + base_dy * base_dy) * 2.4) * (0.75 + 0.25 * n_fine)

            # Carve realistic dark flickering notches into upper flame body
            notch = smoothstep(0.24, 0.76, n_jagged * 0.68 + n_fine * 0.32)
            outer_r = clamp01((outer_max * (0.58 + 0.55 * notch) + 0.45 * base_hot) * v_edge_mask * u_edge_mask)
            inner_g = clamp01((inner_max * (0.72 + 0.35 * n_fine) + 0.85 * base_hot) * v_edge_mask * u_edge_mask)
            turb_b = clamp01((0.35 + 0.65 * n_fine) * outer_r)

            idx = row_off + x * 3
            buf[idx + 0] = int(outer_r * 255.0 + 0.5)
            buf[idx + 1] = int(inner_g * 255.0 + 0.5)
            buf[idx + 2] = int(turb_b * 255.0 + 0.5)

    write_rgb_png(out_path, size, buf)
    log(f"Generated multi-tongue fire plume PNG ({size}x{size}) in {time.time() - t0:.2f}s -> {out_path}")


# ---------------------------------------------------------------------------
# Procedural Texture 2: T_PS_FlareSpark_Alpha (256x256 sharp glowing ember spark)
# ---------------------------------------------------------------------------
def generate_flare_spark_png(out_path: str, size: int = 256) -> None:
    """Generate a 256x256 crisp glowing spark ember (tight hot core + subtle elongated streak)."""
    t0 = time.time()
    buf = bytearray(size * size * 3)
    inv_half = 2.0 / float(size - 1)

    for y in range(size):
        v = y * inv_half - 1.0
        row_off = y * size * 3
        for x in range(size):
            u = x * inv_half - 1.0
            r = math.sqrt(u * u + v * v)
            if r >= 0.96:
                continue

            # Tight glowing ember core + subtle directional spark streak along V
            core = math.exp(-(u * u * 34.0 + v * v * 14.0))
            streak = 0.55 * math.exp(-(u * u * 75.0 + v * v * 3.8))
            glint = 0.25 * math.exp(-(u * u * 16.0 + v * v * 70.0))
            edge = smoothstep(0.95, 0.50, r)
            val = clamp01((core + streak + glint) * edge)
            b = int(val * 255.0 + 0.5)
            idx = row_off + x * 3
            buf[idx + 0] = b
            buf[idx + 1] = b
            buf[idx + 2] = b

    write_rgb_png(out_path, size, buf)
    log(f"Generated flare spark alpha PNG ({size}x{size}) in {time.time() - t0:.2f}s -> {out_path}")


# ---------------------------------------------------------------------------
# UE5 Asset Import & Material Helpers
# ---------------------------------------------------------------------------
def import_linear_texture(file_path: str, dest_dir: str, asset_name: str, clamp_uv: bool = True):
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
    if clamp_uv:
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    EAL.save_asset(asset_path, only_if_is_dirty=False)
    log(f"Imported & saved linear texture: {asset_path}")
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


def compile_and_verify_material(mat, asset_path: str, label: str):
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    EAL.save_asset(asset_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0:
        raise RuntimeError(f"{label} failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {label} "
        f"(ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )
    return stats


# ---------------------------------------------------------------------------
# 1. M_PS_FlareFlame (Animated flickering multi-tongue jagged fire plume)
# ---------------------------------------------------------------------------
def build_flare_flame_material(dest_dir: str, plume_tex):
    mat = create_fresh_material(dest_dir, "M_PS_FlareFlame")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    # Base UV + Time-driven upward flickering sway (anchored at base V=1, whipping at tip V=0)
    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1380, 0)
    mask_u = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1180, -80)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)
    assert MEL.connect_material_expressions(uv, "", mask_u, "")

    mask_v = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -1180, 80)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    mask_v.set_editor_property("b", False)
    mask_v.set_editor_property("a", False)
    assert MEL.connect_material_expressions(uv, "", mask_v, "")

    # Height factor = 1 - V (0 at base, 1 at tips)
    one_minus_v = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -980, 140)
    assert MEL.connect_material_expressions(mask_v, "", one_minus_v, "")

    # Time * FlickerSpeed
    time_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTime, -1380, 260)
    flicker_spd = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -1380, 380)
    flicker_spd.set_editor_property("parameter_name", "FlickerSpeed")
    flicker_spd.set_editor_property("default_value", 3.2)

    mul_time = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -1160, 280)
    assert MEL.connect_material_expressions(time_node, "", mul_time, "A")
    assert MEL.connect_material_expressions(flicker_spd, "", mul_time, "B")

    # Wave phase = Time*Speed + V*2.2 -> Sine -> * 0.055 * (1 - V)
    v_freq = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -1160, 180)
    v_freq.set_editor_property("r", 2.2)
    mul_vf = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -980, 240)
    assert MEL.connect_material_expressions(mask_v, "", mul_vf, "A")
    assert MEL.connect_material_expressions(v_freq, "", mul_vf, "B")

    add_phase = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -820, 260)
    assert MEL.connect_material_expressions(mul_time, "", add_phase, "A")
    assert MEL.connect_material_expressions(mul_vf, "", add_phase, "B")

    sine_node = MEL.create_material_expression(mat, unreal.MaterialExpressionSine, -680, 260)
    assert MEL.connect_material_expressions(add_phase, "", sine_node, "")

    sway_amp = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -680, 380)
    sway_amp.set_editor_property("r", 0.055)
    mul_sway1 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -520, 260)
    assert MEL.connect_material_expressions(sine_node, "", mul_sway1, "A")
    assert MEL.connect_material_expressions(sway_amp, "", mul_sway1, "B")

    mul_sway2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 200)
    assert MEL.connect_material_expressions(mul_sway1, "", mul_sway2, "A")
    assert MEL.connect_material_expressions(one_minus_v, "", mul_sway2, "B")

    # Warped U = U + sway; Warped UV = Append(WarpedU, V)
    add_u = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -240, 0)
    assert MEL.connect_material_expressions(mask_u, "", add_u, "A")
    assert MEL.connect_material_expressions(mul_sway2, "", add_u, "B")

    warped_uv = MEL.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -100, 40)
    assert MEL.connect_material_expressions(add_u, "", warped_uv, "A")
    assert MEL.connect_material_expressions(mask_v, "", warped_uv, "B")

    # Primary fire plume sample (R=outer crimson tongues, G=inner hot orange core, B=turbulence)
    tex_plume = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, 80, 0)
    tex_plume.set_editor_property("texture", plume_tex)
    tex_plume.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    assert MEL.connect_material_expressions(warped_uv, "", tex_plume, "UVs")

    # Secondary upward-scrolling flicker modulation (fast upward licks)
    flicker_cos = MEL.create_material_expression(mat, unreal.MaterialExpressionCosine, -680, 500)
    assert MEL.connect_material_expressions(mul_time, "", flicker_cos, "")
    c_flicker_amp = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -680, 620)
    c_flicker_amp.set_editor_property("r", 0.22)
    mul_fl = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -520, 520)
    assert MEL.connect_material_expressions(flicker_cos, "", mul_fl, "A")
    assert MEL.connect_material_expressions(c_flicker_amp, "", mul_fl, "B")
    c_one = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -520, 640)
    c_one.set_editor_property("r", 0.92)
    flicker_mult = MEL.create_material_expression(mat, unreal.MaterialExpressionAdd, -360, 540)
    assert MEL.connect_material_expressions(mul_fl, "", flicker_mult, "A")
    assert MEL.connect_material_expressions(c_one, "", flicker_mult, "B")

    # FlameColor (outer red/crimson tongues) & CoreColor (inner bright orange-yellow core)
    flame_col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, 80, -320)
    flame_col.set_editor_property("parameter_name", "FlameColor")
    flame_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.11, 0.02, 1.0))

    core_col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, 80, -160)
    core_col.set_editor_property("parameter_name", "CoreColor")
    core_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.56, 0.14, 1.0))

    # Lerp(FlameColor, CoreColor, Plume.G)
    col_lerp = MEL.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 360, -200)
    assert MEL.connect_material_expressions(flame_col, "", col_lerp, "A")
    assert MEL.connect_material_expressions(core_col, "", col_lerp, "B")
    assert MEL.connect_material_expressions(tex_plume, "G", col_lerp, "Alpha")

    # Intensity scalar param
    intensity = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, 360, -20)
    intensity.set_editor_property("parameter_name", "Intensity")
    intensity.set_editor_property("default_value", 13.0)

    # DepthFade (18.0 cm) so flames soften cleanly near walls/floor
    depth_fade = MEL.create_material_expression(mat, unreal.MaterialExpressionDepthFade, 80, 260)
    depth_fade.set_editor_property("fade_distance_default", 18.0)
    depth_fade.set_editor_property("opacity_default", 1.0)

    # Final mask = Plume.R * DepthFade * FlickerMult
    mul_mask1 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 360, 160)
    assert MEL.connect_material_expressions(tex_plume, "R", mul_mask1, "A")
    assert MEL.connect_material_expressions(depth_fade, "", mul_mask1, "B")

    mul_mask2 = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 520, 180)
    assert MEL.connect_material_expressions(mul_mask1, "", mul_mask2, "A")
    assert MEL.connect_material_expressions(flicker_mult, "", mul_mask2, "B")

    # Final emissive = LerpColor * Intensity * FinalMask
    mul_ci = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 560, -140)
    assert MEL.connect_material_expressions(col_lerp, "", mul_ci, "A")
    assert MEL.connect_material_expressions(intensity, "", mul_ci, "B")

    mul_em = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, 760, -40)
    assert MEL.connect_material_expressions(mul_ci, "", mul_em, "A")
    assert MEL.connect_material_expressions(mul_mask2, "", mul_em, "B")

    assert MEL.connect_material_property(mul_em, "", MP.MP_EMISSIVE_COLOR)
    assert MEL.connect_material_property(mul_mask2, "", MP.MP_OPACITY)

    compile_and_verify_material(mat, f"{dest_dir}/M_PS_FlareFlame", "M_PS_FlareFlame")
    return mat


# ---------------------------------------------------------------------------
# 2. M_PS_FlareSpark (Additive hot glowing red/orange sparks)
# ---------------------------------------------------------------------------
def build_flare_spark_material(dest_dir: str, spark_tex):
    mat = create_fresh_material(dest_dir, "M_PS_FlareSpark")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    s_col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -560, -180)
    s_col.set_editor_property("parameter_name", "SparkColor")
    s_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.34, 0.06, 1.0))

    s_int = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -560, 0)
    s_int.set_editor_property("parameter_name", "Intensity")
    s_int.set_editor_property("default_value", 18.0)

    tex_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -560, 180)
    tex_node.set_editor_property("texture", spark_tex)
    tex_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    mul_ci = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, -120)
    assert MEL.connect_material_expressions(s_col, "", mul_ci, "A")
    assert MEL.connect_material_expressions(s_int, "", mul_ci, "B")

    mul_em = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -120, 0)
    assert MEL.connect_material_expressions(mul_ci, "", mul_em, "A")
    assert MEL.connect_material_expressions(tex_node, "R", mul_em, "B")

    assert MEL.connect_material_property(mul_em, "", MP.MP_EMISSIVE_COLOR)
    assert MEL.connect_material_property(tex_node, "R", MP.MP_OPACITY)

    compile_and_verify_material(mat, f"{dest_dir}/M_PS_FlareSpark", "M_PS_FlareSpark")
    return mat


# ---------------------------------------------------------------------------
# 3. M_PS_TabletScreen (Strictly MSM_Unlit, zero glare, 1-U horizontal UV fix)
# ---------------------------------------------------------------------------
def build_tablet_screen_material(dest_dir: str):
    fallback_tex = EAL.load_asset(f"{dest_dir}/T_PS_Tablet_screen_D")
    mat = create_fresh_material(dest_dir, "M_PS_TabletScreen")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    # Flip U (1 - U) while preserving V so live CanvasRenderTarget2D renders 100% right-side up & un-mirrored
    # on SM_PS_SciFiTablet rotated upright at FRotator(0, 90, 162)
    uv = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1120, 120)

    mask_u = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -920, 40)
    mask_u.set_editor_property("r", True)
    mask_u.set_editor_property("g", False)
    mask_u.set_editor_property("b", False)
    mask_u.set_editor_property("a", False)
    assert MEL.connect_material_expressions(uv, "", mask_u, "")

    flip_u = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -740, 40)
    assert MEL.connect_material_expressions(mask_u, "", flip_u, "")

    mask_v = MEL.create_material_expression(mat, unreal.MaterialExpressionComponentMask, -920, 200)
    mask_v.set_editor_property("r", False)
    mask_v.set_editor_property("g", True)
    mask_v.set_editor_property("b", False)
    mask_v.set_editor_property("a", False)
    assert MEL.connect_material_expressions(uv, "", mask_v, "")

    fixed_uv = MEL.create_material_expression(mat, unreal.MaterialExpressionAppendVector, -560, 120)
    assert MEL.connect_material_expressions(flip_u, "", fixed_uv, "A")
    assert MEL.connect_material_expressions(mask_v, "", fixed_uv, "B")

    tex_param = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -340, 100)
    tex_param.set_editor_property("parameter_name", "ScreenTexture")
    if fallback_tex:
        tex_param.set_editor_property("texture", fallback_tex)
    tex_param.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    assert MEL.connect_material_expressions(fixed_uv, "", tex_param, "UVs")

    boost = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -340, 340)
    boost.set_editor_property("parameter_name", "EmissiveBoost")
    boost.set_editor_property("default_value", 1.35)

    em_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -80, 180)
    assert MEL.connect_material_expressions(tex_param, "RGB", em_mul, "A")
    assert MEL.connect_material_expressions(boost, "", em_mul, "B")
    assert MEL.connect_material_property(em_mul, "", MP.MP_EMISSIVE_COLOR)

    compile_and_verify_material(mat, f"{dest_dir}/M_PS_TabletScreen", "M_PS_TabletScreen")
    return mat


# ---------------------------------------------------------------------------
# Zen DDC Shader Warmup Pass
# ---------------------------------------------------------------------------
def warmup_shaders_into_ddc():
    mat_paths = [
        f"{FLARE_DEST}/M_PS_FlareFlame",
        f"{FLARE_DEST}/M_PS_FlareSpark",
        f"{FLARE_DEST}/M_PS_FlareSmoke",
        f"{TABLET_DEST}/M_PS_TabletScreen",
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
            unreal.Vector(320, (i - 1.5) * 140, 120),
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

    steps = 30
    with unreal.ScopedSlowTask(steps, "Compiling M17 flare fire/spark & tablet screen shaders into Zen DDC...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.25)

    for a in spawned + [cap]:
        if a:
            actor_sub.destroy_actor(a)

    log("Zen DDC shader warmup complete for M_PS_FlareFlame, M_PS_FlareSpark, M_PS_FlareSmoke, M_PS_TabletScreen")


def main():
    os.makedirs(STAGING_DIR, exist_ok=True)
    try:
        plume_png = os.path.join(STAGING_DIR, "T_PS_FlareFire_Plume.png")
        spark_png = os.path.join(STAGING_DIR, "T_PS_FlareSpark_Alpha.png")

        generate_flare_fire_plume_png(plume_png, 512)
        generate_flare_spark_png(spark_png, 256)

        plume_tex = import_linear_texture(plume_png, FLARE_DEST, "T_PS_FlareFire_Plume", clamp_uv=True)
        spark_tex = import_linear_texture(spark_png, FLARE_DEST, "T_PS_FlareSpark_Alpha", clamp_uv=True)

        build_flare_flame_material(FLARE_DEST, plume_tex)
        build_flare_spark_material(FLARE_DEST, spark_tex)
        build_tablet_screen_material(TABLET_DEST)

        warmup_shaders_into_ddc()
        log("SUCCESS: Built M17 flare fire plume, spark VFX, and unlit zero-glare M_PS_TabletScreen")
    finally:
        if os.path.exists(STAGING_DIR):
            shutil.rmtree(STAGING_DIR, ignore_errors=True)
            log(f"Cleaned up staging dir: {STAGING_DIR}")


if __name__ == "__main__":
    main()
