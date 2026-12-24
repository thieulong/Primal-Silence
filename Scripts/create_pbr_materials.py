"""
Procedural PBR Horror Material Generator for Primal Silence (Milestone 5 - Track 3A).

Creates and saves 6 compiled PBR Material assets in /Game/Materials/:
  1. M_PS_WetConcrete      - Dark grimy slate-concrete with wet low-roughness puddles
  2. M_PS_DarkLabWall      - Stained industrial concrete wall panels with vertical grime
  3. M_PS_RustedMetal      - Oxidized dark steel & rust patches for doors/pipes/racks
  4. M_PS_ContainmentGlass - Neutral smoked reflective architectural glass with SSR & Fresnel
  5. M_PS_HazardStripe     - Procedural weathered diagonal warning stripes
  6. M_PS_EmissiveBeacon   - Clean emissive material (BaseTint * EmissiveStrength)

Every material exposes:
  - VectorParameter "BaseTint" (defaulting to its dark realistic base color)
  - ScalarParameter "EmissiveStrength" (wired on EmissiveBeacon & ContainmentGlass)

Usage:
  UnrealEditor-Cmd PrimalSilence.uproject -ExecutePythonScript=Scripts/create_pbr_materials.py
"""

import os
import unreal


PACKAGE_PATH = "/Game/Materials"
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def get_or_create_material(name):
    asset_path = f"{PACKAGE_PATH}/{name}"
    if EAL.does_asset_exist(asset_path):
        mat = EAL.load_asset(asset_path)
        if mat is not None:
            MEL.delete_all_material_expressions(mat)
            return mat, asset_path

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.MaterialFactoryNew()
    mat = asset_tools.create_asset(name, PACKAGE_PATH, unreal.Material, factory)
    if mat is None:
        raise RuntimeError(f"Failed to create material asset {asset_path}")
    return mat, asset_path


def make_expr(mat, expr_class, x=0, y=0):
    expr = MEL.create_material_expression(mat, expr_class, x, y)
    if expr is None:
        raise RuntimeError(f"Failed to create expression {expr_class} in {mat.get_name()}")
    return expr


def make_const(mat, value, x=0, y=0):
    c = make_expr(mat, unreal.MaterialExpressionConstant, x, y)
    c.set_editor_property("r", float(value))
    return c


def make_const3(mat, r, g, b, x=0, y=0):
    c = make_expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    c.set_editor_property("constant", unreal.LinearColor(float(r), float(g), float(b), 1.0))
    return c


def make_vec_param(mat, name, r, g, b, a=1.0, x=0, y=0):
    p = make_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(float(r), float(g), float(b), float(a)))
    return p


def make_scalar_param(mat, name, default_val, x=0, y=0):
    p = make_expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", float(default_val))
    return p


def make_noise(mat, pos_expr, scale=0.01, levels=4, x=0, y=0):
    n = make_expr(mat, unreal.MaterialExpressionNoise, x, y)
    n.set_editor_property("scale", float(scale))
    n.set_editor_property("levels", int(levels))
    n.set_editor_property("quality", 1)
    n.set_editor_property("output_min", 0.0)
    n.set_editor_property("output_max", 1.0)
    if pos_expr is not None:
        MEL.connect_material_expressions(pos_expr, "", n, "Position")
    return n


def make_lerp(mat, a_expr, b_expr, alpha_expr, x=0, y=0):
    lerp = make_expr(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    MEL.connect_material_expressions(a_expr, "", lerp, "A")
    MEL.connect_material_expressions(b_expr, "", lerp, "B")
    MEL.connect_material_expressions(alpha_expr, "", lerp, "Alpha")
    return lerp


def make_mul(mat, a_expr, b_expr, x=0, y=0):
    mul = make_expr(mat, unreal.MaterialExpressionMultiply, x, y)
    MEL.connect_material_expressions(a_expr, "", mul, "A")
    MEL.connect_material_expressions(b_expr, "", mul, "B")
    return mul


def make_add(mat, a_expr, b_expr, x=0, y=0):
    add = make_expr(mat, unreal.MaterialExpressionAdd, x, y)
    MEL.connect_material_expressions(a_expr, "", add, "A")
    MEL.connect_material_expressions(b_expr, "", add, "B")
    return add


def make_sub(mat, a_expr, b_expr, x=0, y=0):
    sub = make_expr(mat, unreal.MaterialExpressionSubtract, x, y)
    MEL.connect_material_expressions(a_expr, "", sub, "A")
    MEL.connect_material_expressions(b_expr, "", sub, "B")
    return sub


def make_div(mat, a_expr, b_expr, x=0, y=0):
    div = make_expr(mat, unreal.MaterialExpressionDivide, x, y)
    MEL.connect_material_expressions(a_expr, "", div, "A")
    MEL.connect_material_expressions(b_expr, "", div, "B")
    return div


def make_pow(mat, base_expr, exp_val, x=0, y=0):
    pw = make_expr(mat, unreal.MaterialExpressionPower, x, y)
    exp_c = make_const(mat, exp_val, x - 140, y + 60)
    MEL.connect_material_expressions(base_expr, "", pw, "Base")
    MEL.connect_material_expressions(exp_c, "", pw, "Exp")
    return pw


def make_saturate(mat, in_expr, x=0, y=0):
    sat = make_expr(mat, unreal.MaterialExpressionSaturate, x, y)
    MEL.connect_material_expressions(in_expr, "", sat, "")
    return sat


def make_mask(mat, in_expr, r=False, g=False, b=False, a=False, x=0, y=0):
    m = make_expr(mat, unreal.MaterialExpressionComponentMask, x, y)
    m.set_editor_property("r", r)
    m.set_editor_property("g", g)
    m.set_editor_property("b", b)
    m.set_editor_property("a", a)
    MEL.connect_material_expressions(in_expr, "", m, "")
    return m


def finalize_material(mat, asset_path):
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    saved = EAL.save_asset(asset_path, only_if_is_dirty=False)
    if not saved:
        raise RuntimeError(f"Failed to save material asset {asset_path}")
    unreal.log(f"[PSMaterials] Compiled & saved {asset_path} (UsedWithInstancedStaticMeshes=True)")


# ---------------------------------------------------------------------------
# 1. M_PS_WetConcrete
# ---------------------------------------------------------------------------
def build_wet_concrete():
    mat, path = get_or_create_material("M_PS_WetConcrete")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    base_tint = make_vec_param(mat, "BaseTint", 0.055, 0.058, 0.062, 1.0, -700, -320)

    # Large puddle noise & fine concrete grime noise
    puddle_noise = make_noise(mat, wpos, scale=0.004, levels=4, x=-860, y=40)
    grime_noise = make_noise(mat, wpos, scale=0.025, levels=3, x=-860, y=-140)

    # Sharpen puddle patches: saturate(pow(puddle_noise, 2.2) * 2.8)
    puddle_pow = make_pow(mat, puddle_noise, 2.2, -620, 40)
    puddle_boost = make_mul(mat, puddle_pow, make_const(mat, 2.8, -620, 140), -460, 40)
    puddle_mask = make_saturate(mat, puddle_boost, -320, 40)

    # BaseColor: BaseTint * lerp(0.75, 1.25, grime) * lerp(1.0, 0.65, puddle_mask)
    grime_mod = make_lerp(mat, make_const(mat, 0.75, -620, -200), make_const(mat, 1.25, -620, -120), grime_noise, -440, -160)
    wet_darken = make_lerp(mat, make_const(mat, 1.0, -320, -80), make_const(mat, 0.65, -320, -20), puddle_mask, -180, -60)
    tinted = make_mul(mat, base_tint, grime_mod, -260, -260)
    base_color = make_mul(mat, tinted, wet_darken, -80, -200)

    # Roughness: dry 0.85 vs wet puddle 0.12
    roughness = make_lerp(mat, make_const(mat, 0.85, -300, 160), make_const(mat, 0.12, -300, 220), puddle_mask, -120, 180)
    specular = make_lerp(mat, make_const(mat, 0.35, -300, 300), make_const(mat, 0.65, -300, 360), puddle_mask, -120, 320)
    metallic = make_const(mat, 0.0, -120, 40)

    MEL.connect_material_property(base_color, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(specular, "", MP.MP_SPECULAR)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)

    finalize_material(mat, path)


# ---------------------------------------------------------------------------
# 2. M_PS_DarkLabWall
# ---------------------------------------------------------------------------
def build_dark_lab_wall():
    mat, path = get_or_create_material("M_PS_DarkLabWall")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    base_tint = make_vec_param(mat, "BaseTint", 0.068, 0.074, 0.078, 1.0, -700, -300)

    # Stretch Z down so noise forms vertical grime/water streaks
    streak_scale = make_const3(mat, 0.018, 0.018, 0.0025, -1080, 120)
    streak_pos = make_mul(mat, wpos, streak_scale, -920, 40)
    streak_noise = make_noise(mat, streak_pos, scale=1.0, levels=4, x=-740, y=40)

    # Fine surface grain
    grain_noise = make_noise(mat, wpos, scale=0.03, levels=3, x=-740, y=-140)

    streak_mod = make_lerp(mat, make_const(mat, 0.68, -560, 0), make_const(mat, 1.22, -560, 70), streak_noise, -380, 20)
    grain_mod = make_lerp(mat, make_const(mat, 0.88, -560, -180), make_const(mat, 1.12, -560, -110), grain_noise, -380, -140)

    c1 = make_mul(mat, base_tint, streak_mod, -200, -220)
    base_color = make_mul(mat, c1, grain_mod, -60, -180)

    # Roughness: 0.65 - 0.92
    roughness = make_lerp(mat, make_const(mat, 0.92, -380, 180), make_const(mat, 0.65, -380, 250), streak_noise, -160, 200)
    metallic = make_const(mat, 0.05, -160, 60)

    MEL.connect_material_property(base_color, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)

    finalize_material(mat, path)


# ---------------------------------------------------------------------------
# 3. M_PS_RustedMetal
# ---------------------------------------------------------------------------
def build_rusted_metal():
    mat, path = get_or_create_material("M_PS_RustedMetal")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1100, 0)
    base_tint = make_vec_param(mat, "BaseTint", 0.085, 0.075, 0.068, 1.0, -720, -320)
    rust_col = make_const3(mat, 0.16, 0.055, 0.022, -720, -180)

    rust_noise = make_noise(mat, wpos, scale=0.012, levels=4, x=-880, y=60)
    rust_pow = make_pow(mat, rust_noise, 1.5, -660, 60)
    rust_mask = make_saturate(mat, rust_pow, -500, 60)

    pit_noise = make_noise(mat, wpos, scale=0.045, levels=3, x=-880, y=-120)
    pit_mod = make_lerp(mat, make_const(mat, 0.78, -680, -140), make_const(mat, 1.22, -680, -70), pit_noise, -500, -120)

    blended_metal = make_lerp(mat, base_tint, rust_col, rust_mask, -320, -240)
    base_color = make_mul(mat, blended_metal, pit_mod, -140, -200)

    # Metallic: 0.72 baseline (0.82 clean oxidized steel -> 0.45 rusted patches)
    metallic = make_lerp(mat, make_const(mat, 0.82, -320, 20), make_const(mat, 0.45, -320, 90), rust_mask, -140, 40)

    # Roughness: 0.38 worn steel -> 0.78 rough rust
    roughness = make_lerp(mat, make_const(mat, 0.38, -320, 180), make_const(mat, 0.78, -320, 250), rust_mask, -140, 200)

    MEL.connect_material_property(base_color, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)

    finalize_material(mat, path)


# ---------------------------------------------------------------------------
# 4. M_PS_ContainmentGlass
# ---------------------------------------------------------------------------
def build_containment_glass():
    mat, asset_path = get_or_create_material("M_PS_ContainmentGlass")

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
    mat.set_editor_property("screen_space_reflections", True)
    mat.set_editor_property("two_sided", True)

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1000, -60)
    # Neutral dark smoked architectural glass (no green/cyan tint)
    base_tint = make_vec_param(mat, "BaseTint", 0.08, 0.09, 0.10, 1.0, -720, -280)
    emissive_strength = make_scalar_param(mat, "EmissiveStrength", 0.0, -720, 140)

    # Subtle micro-variation across large panes
    glass_noise = make_noise(mat, wpos, scale=0.03, levels=3, x=-780, y=-60)
    noise_mod = make_lerp(mat, make_const(mat, 0.90, -560, -100), make_const(mat, 1.10, -560, -30), glass_noise, -380, -80)
    base_color = make_mul(mat, base_tint, noise_mod, -180, -220)

    # Fresnel for grazing opacity boost (0.22 -> 0.42) and eerie reflections
    fresnel = make_expr(mat, unreal.MaterialExpressionFresnel, -720, 260)
    fresnel.set_editor_property("exponent", 3.0)
    fresnel.set_editor_property("base_reflect_fraction", 0.04)

    emissive_tint = make_mul(mat, base_tint, fresnel, -240, 120)
    emissive_color = make_mul(mat, emissive_tint, emissive_strength, -60, 120)

    metallic = make_const(mat, 0.0, -160, -80)
    specular = make_const(mat, 0.95, -160, -10)
    roughness = make_const(mat, 0.05, -160, 60)
    opacity = make_lerp(mat, make_const(mat, 0.22, -380, 400), make_const(mat, 0.42, -380, 460), fresnel, -160, 400)

    MEL.connect_material_property(base_color, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(specular, "", MP.MP_SPECULAR)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(emissive_color, "", MP.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity, "", MP.MP_OPACITY)

    finalize_material(mat, asset_path)


# ---------------------------------------------------------------------------
# 5. M_PS_HazardStripe
# ---------------------------------------------------------------------------
def build_hazard_stripe():
    mat, path = get_or_create_material("M_PS_HazardStripe")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1200, 0)
    base_tint = make_vec_param(mat, "BaseTint", 0.55, 0.38, 0.03, 1.0, -700, -320)
    dark_stripe = make_const3(mat, 0.025, 0.025, 0.028, -700, -180)

    # Diagonal coordinate: (X + Y + Z) / 40.0
    mx = make_mask(mat, wpos, r=True, x=-1020, y=-80)
    my = make_mask(mat, wpos, g=True, x=-1020, y=0)
    mz = make_mask(mat, wpos, b=True, x=-1020, y=80)
    xy = make_add(mat, mx, my, -880, -40)
    xyz = make_add(mat, xy, mz, -760, 0)
    coord = make_div(mat, xyz, make_const(mat, 40.0, -760, 100), -640, 0)

    frac_node = make_expr(mat, unreal.MaterialExpressionFrac, -520, 0)
    MEL.connect_material_expressions(coord, "", frac_node, "")

    # Crisp antialiased step around 0.5: saturate((frac - 0.5) * 30.0 + 0.5)
    centered = make_sub(mat, frac_node, make_const(mat, 0.5, -520, 100), -400, 0)
    sharpened = make_mul(mat, centered, make_const(mat, 30.0, -400, 100), -280, 0)
    shifted = make_add(mat, sharpened, make_const(mat, 0.5, -280, 100), -180, 0)
    stripe_mask = make_saturate(mat, shifted, -80, 0)

    # Weathering grime
    grime_noise = make_noise(mat, wpos, scale=0.02, levels=4, x=-880, y=240)
    grime_mod = make_lerp(mat, make_const(mat, 0.65, -620, 220), make_const(mat, 1.15, -620, 290), grime_noise, -420, 240)

    stripe_col = make_lerp(mat, dark_stripe, base_tint, stripe_mask, -240, -240)
    base_color = make_mul(mat, stripe_col, grime_mod, -60, -200)

    roughness = make_lerp(mat, make_const(mat, 0.55, -420, 380), make_const(mat, 0.85, -420, 450), grime_noise, -160, 400)
    metallic = make_const(mat, 0.15, -160, 140)

    MEL.connect_material_property(base_color, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)

    finalize_material(mat, path)


# ---------------------------------------------------------------------------
# 6. M_PS_EmissiveBeacon
# ---------------------------------------------------------------------------
def build_emissive_beacon():
    mat, path = get_or_create_material("M_PS_EmissiveBeacon")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", False)

    base_tint = make_vec_param(mat, "BaseTint", 0.95, 0.12, 0.06, 1.0, -500, 40)
    emissive_strength = make_scalar_param(mat, "EmissiveStrength", 4.0, -500, 180)

    dark_base = make_const3(mat, 0.02, 0.02, 0.025, -300, -140)
    emissive_color = make_mul(mat, base_tint, emissive_strength, -220, 100)
    roughness = make_const(mat, 0.25, -220, -20)
    metallic = make_const(mat, 0.1, -220, -80)

    MEL.connect_material_property(dark_base, "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(metallic, "", MP.MP_METALLIC)
    MEL.connect_material_property(roughness, "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(emissive_color, "", MP.MP_EMISSIVE_COLOR)

    finalize_material(mat, path)


def main():
    unreal.log("[PSMaterials] Starting Track 3A procedural PBR material generation...")
    build_wet_concrete()
    build_dark_lab_wall()
    build_rusted_metal()
    build_containment_glass()
    build_hazard_stripe()
    build_emissive_beacon()
    unreal.log("[PSMaterials] All 6 PBR horror materials created, compiled, and saved.")


if __name__ == "__main__":
    main()
