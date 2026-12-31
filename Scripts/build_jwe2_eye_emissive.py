"""
Milestone 23 — Lane 1: Bake exact JWE2 Eye UV Emissive Mask (preserving dark vertical slit pupil)
and build M_Indoraptor_JWE2_PBR_V2 with piercing golden-yellow glowing predator eyes.

Extracts the exact 242 eye vertices (weighted to def_eye_joint.L_079 / def_eye_joint.R_086)
and embedded Albedo PNG directly from Models/indoraptor-jurassic-world-fallen-kingdom/source/jwe2__indoraptor (1).glb,
rasterizes the exact eye UV triangles multiplied by the iris luminance mask (keeping the
vertical slit pupil jet-black and the rest of the body strictly 0.0), imports
/Game/Characters/Raptor/JWE2/T_Indoraptor_JWE2_EyeEmissive, creates
/Game/Characters/Raptor/JWE2/M_Indoraptor_JWE2_PBR_V2 with MP_EMISSIVE_COLOR wired to
T_Indoraptor_JWE2_EyeEmissive * EyeGlowColor(1.0, 0.78, 0.04) * EyeEmissiveStrength(26.0),
and assigns it to the JWE2 Indoraptor SkeletalMesh.

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_jwe2_eye_emissive.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import struct
import zlib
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
SKEL_PATH = f"{DEST_DIR}/jwe2__indoraptor__1_/SkeletalMeshes/jwe2__indoraptor__1_"
ALBEDO_PATH = f"{DEST_DIR}/jwe2__indoraptor__1_/Textures/jwe2__indoraptor__1__texture_0"
ORM_PATH = f"{DEST_DIR}/jwe2__indoraptor__1_/Textures/jwe2__indoraptor__1__texture_1"
NORMAL_PATH = f"{DEST_DIR}/jwe2__indoraptor__1_/Textures/jwe2__indoraptor__1__texture_2"

EYE_MASK_NAME = "T_Indoraptor_JWE2_EyeEmissive"
EYE_MASK_PATH = f"{DEST_DIR}/{EYE_MASK_NAME}"
BODY_MAT_NAME = "M_Indoraptor_JWE2_PBR_V2"
BODY_MAT_PATH = f"{DEST_DIR}/{BODY_MAT_NAME}"

TMP_PNG = "/tmp/T_Indoraptor_JWE2_EyeEmissive.png"

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary


def log(msg: str) -> None:
    unreal.log(f"[M23_JWE2_EyeEmissive] {msg}")


# ---------------------------------------------------------------------------
# Pure-Python PNG decode/encode (8-bit RGB/RGBA, non-interlaced)
# ---------------------------------------------------------------------------
def _paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    if pb <= pc:
        return b
    return c


def decode_png_rgb(data: bytes):
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("Not a valid PNG")
    pos = 8
    w = h = depth = ctype = 0
    idat = []
    while pos < len(data):
        ln = struct.unpack(">I", data[pos : pos + 4])[0]
        ct = data[pos + 4 : pos + 8]
        cd = data[pos + 8 : pos + 8 + ln]
        pos += 12 + ln
        if ct == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", cd)
            if depth != 8 or ctype not in (2, 6) or interlace != 0:
                raise ValueError(f"Unsupported PNG: {w}x{h} depth={depth} ctype={ctype}")
        elif ct == b"IDAT":
            idat.append(cd)
        elif ct == b"IEND":
            break
    bpp = 3 if ctype == 2 else 4
    stride = w * bpp
    raw = zlib.decompress(b"".join(idat))
    recon = bytearray(h * stride)
    in_pos = 0
    for y in range(h):
        ft = raw[in_pos]
        in_pos += 1
        rs = y * stride
        ps = (y - 1) * stride
        if ft == 0:
            recon[rs : rs + stride] = raw[in_pos : in_pos + stride]
        elif ft == 1:
            for i in range(stride):
                left = recon[rs + i - bpp] if i >= bpp else 0
                recon[rs + i] = (raw[in_pos + i] + left) & 0xFF
        elif ft == 2:
            for i in range(stride):
                up = recon[ps + i] if y > 0 else 0
                recon[rs + i] = (raw[in_pos + i] + up) & 0xFF
        elif ft == 3:
            for i in range(stride):
                left = recon[rs + i - bpp] if i >= bpp else 0
                up = recon[ps + i] if y > 0 else 0
                recon[rs + i] = (raw[in_pos + i] + ((left + up) >> 1)) & 0xFF
        elif ft == 4:
            for i in range(stride):
                left = recon[rs + i - bpp] if i >= bpp else 0
                up = recon[ps + i] if y > 0 else 0
                ul = recon[ps + i - bpp] if (y > 0 and i >= bpp) else 0
                recon[rs + i] = (raw[in_pos + i] + _paeth(left, up, ul)) & 0xFF
        else:
            raise ValueError(f"Unknown PNG filter {ft}")
        in_pos += stride
    if bpp == 4:
        rgb = bytearray(w * h * 3)
        rgb[0::3] = recon[0::4]
        rgb[1::3] = recon[1::4]
        rgb[2::3] = recon[2::4]
        return w, h, bytes(rgb)
    return w, h, bytes(recon)


def _chunk(ct: bytes, cd: bytes) -> bytes:
    return struct.pack(">I", len(cd)) + ct + cd + struct.pack(">I", zlib.crc32(ct + cd) & 0xFFFFFFFF)


def write_png_rgb(path: str, w: int, h: int, rgb: bytes) -> None:
    stride = w * 3
    rows = bytearray(h * (stride + 1))
    for y in range(h):
        dst = y * (stride + 1)
        src = y * stride
        rows[dst] = 0
        rows[dst + 1 : dst + 1 + stride] = rgb[src : src + stride]
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(rows), level=6)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", ihdr) + _chunk(b"IDAT", idat) + _chunk(b"IEND", b""))


def smoothstep(e0: float, e1: float, x: float) -> float:
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def bake_eye_emissive_mask(glb_path: str, out_png: str) -> None:
    with open(glb_path, "rb") as f:
        f.read(12)
        clen, _ = struct.unpack("<I4s", f.read(8))
        gltf = json.loads(f.read(clen))
        blen, _ = struct.unpack("<I4s", f.read(8))
        bin_data = f.read(blen)

    # Extract embedded Albedo PNG (image 0)
    img0 = gltf["images"][0]
    bv_img = gltf["bufferViews"][img0["bufferView"]]
    img_off = bv_img.get("byteOffset", 0)
    img_bytes = bin_data[img_off : img_off + bv_img["byteLength"]]
    w, h, albedo_rgb = decode_png_rgb(img_bytes)
    log(f"Decoded embedded JWE2 Albedo PNG: {w}x{h}")

    joints = gltf["skins"][0]["joints"]
    nodes = gltf["nodes"]
    eye_j = {i for i, j in enumerate(joints) if "eye_joint" in nodes[j].get("name", "")}

    def read_acc(acc_idx: int):
        acc = gltf["accessors"][acc_idx]
        bv = gltf["bufferViews"][acc["bufferView"]]
        off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        cnt = acc["count"]
        fmt_map = {5121: "B", 5123: "H", 5125: "I", 5126: "f"}
        n_map = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}
        n = n_map[acc["type"]]
        stride = bv.get("byteStride", struct.calcsize(fmt_map[acc["componentType"]]) * n)
        return [struct.unpack_from(f"<{n}{fmt_map[acc['componentType']]}", bin_data, off + k * stride) for k in range(cnt)]

    prim = gltf["meshes"][0]["primitives"][0]
    j0 = read_acc(prim["attributes"]["JOINTS_0"])
    w0 = read_acc(prim["attributes"]["WEIGHTS_0"])
    uv0 = read_acc(prim["attributes"]["TEXCOORD_0"])
    indices = [x[0] for x in read_acc(prim["indices"])]

    is_eye_v = [False] * len(j0)
    for v in range(len(j0)):
        for s in range(4):
            if j0[v][s] in eye_j and w0[v][s] > 0.25:
                is_eye_v[v] = True
                break

    # Rasterize exact eye UV triangles onto a w x h boolean mask
    tri_mask = bytearray(w * h)
    eye_tri_count = 0
    for t in range(0, len(indices), 3):
        i0, i1, i2 = indices[t], indices[t + 1], indices[t + 2]
        if not (is_eye_v[i0] and is_eye_v[i1] and is_eye_v[i2]):
            continue
        eye_tri_count += 1
        x0, y0 = uv0[i0][0] * w, uv0[i0][1] * h
        x1, y1 = uv0[i1][0] * w, uv0[i1][1] * h
        x2, y2 = uv0[i2][0] * w, uv0[i2][1] * h

        min_x = max(0, int(min(x0, x1, x2)) - 1)
        max_x = min(w - 1, int(max(x0, x1, x2)) + 1)
        min_y = max(0, int(min(y0, y1, y2)) - 1)
        max_y = min(h - 1, int(max(y0, y1, y2)) + 1)

        denom = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(denom) < 1e-8:
            continue
        inv_d = 1.0 / denom
        for py in range(min_y, max_y + 1):
            cy = py + 0.5
            for px in range(min_x, max_x + 1):
                cx = px + 0.5
                a = ((y1 - y2) * (cx - x2) + (x2 - x1) * (cy - y2)) * inv_d
                b = ((y2 - y0) * (cx - x2) + (x0 - x2) * (cy - y2)) * inv_d
                c = 1.0 - a - b
                if a >= -0.02 and b >= -0.02 and c >= -0.02:
                    tri_mask[py * w + px] = 255

    # Combine eye UV mask with Albedo iris luminance (dark vertical slit pupil stays 0.0 jet-black!)
    out_rgb = bytearray(w * h * 3)
    lit_pixels = 0
    pupil_pixels = 0
    for idx in range(w * h):
        if tri_mask[idx] == 0:
            continue
        r = albedo_rgb[idx * 3 + 0] / 255.0
        g = albedo_rgb[idx * 3 + 1] / 255.0
        b = albedo_rgb[idx * 3 + 2] / 255.0
        lum = 0.2126 * r + 0.7152 * g + 0.0722 * b
        # Warm iris boost: real JWE2 iris is warm amber/gold (r > b), while slit pupil is near-black (lum < 0.08)
        warmth = max(0.0, r - b * 0.85)
        iris_signal = lum * 0.75 + warmth * 0.65
        mask_val = smoothstep(0.08, 0.26, iris_signal)
        if mask_val > 0.05:
            lit_pixels += 1
        else:
            pupil_pixels += 1
        v8 = max(0, min(255, int(round(mask_val * 255.0))))
        out_rgb[idx * 3 + 0] = v8
        out_rgb[idx * 3 + 1] = v8
        out_rgb[idx * 3 + 2] = v8

    write_png_rgb(out_png, w, h, bytes(out_rgb))
    log(f"Baked eye emissive mask: eye_tris={eye_tri_count}, lit_iris_px={lit_pixels}, dark_pupil_px={pupil_pixels} -> {out_png}")


def import_eye_mask(png_path: str):
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = DEST_DIR
    task.destination_name = EYE_MASK_NAME
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    tex = EAL.load_asset(EYE_MASK_PATH)
    if not tex:
        unreal.log_error(f"[M23_JWE2_EyeEmissive] Failed to import {EYE_MASK_PATH}")
        return None
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    tex.set_editor_property("never_stream", True)
    EAL.save_asset(EYE_MASK_PATH, only_if_is_dirty=False)
    log(f"Imported & saved {tex.get_path_name()}")
    return tex


def build_pbr_v2_material(albedo_tex, orm_tex, normal_tex, eye_mask_tex):
    if EAL.does_asset_exist(BODY_MAT_PATH):
        EAL.delete_asset(BODY_MAT_PATH)

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(BODY_MAT_NAME, DEST_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        unreal.log_error(f"[M23_JWE2_EyeEmissive] Failed to create {BODY_MAT_PATH}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", True)

    # 1. Albedo (sRGB) * 1.12
    albedo_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, -320)
    albedo_node.set_editor_property("texture", albedo_tex)
    albedo_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    albedo_gain = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, -180)
    albedo_gain.set_editor_property("r", 1.12)

    albedo_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, -280)
    MEL.connect_material_expressions(albedo_node, "RGB", albedo_mul, "A")
    MEL.connect_material_expressions(albedo_gain, "", albedo_mul, "B")
    ok_bc = MEL.connect_material_property(albedo_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 2. ORM (R=AO, G=Roughness, B=Metallic)
    orm_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 0)
    orm_node.set_editor_property("texture", orm_tex)
    orm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)

    rough_scale = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 80)
    rough_scale.set_editor_property("r", 0.92)
    rough_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 40)
    MEL.connect_material_expressions(orm_node, "G", rough_mul, "A")
    MEL.connect_material_expressions(rough_scale, "", rough_mul, "B")

    rough_clamp = MEL.create_material_expression(mat, unreal.MaterialExpressionClamp, -180, 40)
    rough_clamp.set_editor_property("min_default", 0.22)
    rough_clamp.set_editor_property("max_default", 0.85)
    MEL.connect_material_expressions(rough_mul, "", rough_clamp, "")
    ok_rough = MEL.connect_material_property(rough_clamp, "", unreal.MaterialProperty.MP_ROUGHNESS)

    metal_scale = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -500, 180)
    metal_scale.set_editor_property("r", 0.35)
    metal_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -340, 160)
    MEL.connect_material_expressions(orm_node, "B", metal_mul, "A")
    MEL.connect_material_expressions(metal_scale, "", metal_mul, "B")
    ok_metal = MEL.connect_material_property(metal_mul, "", unreal.MaterialProperty.MP_METALLIC)

    ok_ao = MEL.connect_material_property(orm_node, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

    spec_node = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -260, -80)
    spec_node.set_editor_property("r", 0.58)
    ok_spec = MEL.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

    # 3. Normal Map (1.35x -> Normalize)
    norm_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 320)
    norm_node.set_editor_property("texture", normal_tex)
    norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    norm_boost = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -720, 520)
    norm_boost.set_editor_property("constant", unreal.LinearColor(1.35, 1.35, 1.0, 1.0))

    norm_mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -420, 360)
    MEL.connect_material_expressions(norm_node, "RGB", norm_mul, "A")
    MEL.connect_material_expressions(norm_boost, "", norm_mul, "B")

    norm_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionNormalize, -200, 360)
    MEL.connect_material_expressions(norm_mul, "", norm_norm, "VectorInput")
    ok_norm = MEL.connect_material_property(norm_norm, "", unreal.MaterialProperty.MP_NORMAL)

    # 4. Natural Glowing Yellow Predator Eyes Emissive (exact eye UV iris mask, jet-black vertical slit pupil preserved!)
    eye_mask_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 680)
    eye_mask_node.set_editor_property("texture", eye_mask_tex)
    eye_mask_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    eye_color_param = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -720, 900)
    eye_color_param.set_editor_property("parameter_name", "EyeGlowColor")
    eye_color_param.set_editor_property("default_value", unreal.LinearColor(1.0, 0.78, 0.04, 1.0))

    eye_strength_param = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -520, 900)
    eye_strength_param.set_editor_property("parameter_name", "EyeEmissiveStrength")
    eye_strength_param.set_editor_property("default_value", 1.90)

    color_x_strength = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 840)
    MEL.connect_material_expressions(eye_color_param, "", color_x_strength, "A")
    MEL.connect_material_expressions(eye_strength_param, "", color_x_strength, "B")

    eye_emissive = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 740)
    MEL.connect_material_expressions(eye_mask_node, "R", eye_emissive, "A")
    MEL.connect_material_expressions(color_x_strength, "", eye_emissive, "B")
    ok_emissive = MEL.connect_material_property(eye_emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    log(
        f"M_Indoraptor_JWE2_PBR_V2 pins: BC={ok_bc}, Norm={ok_norm}, Rough={ok_rough}, "
        f"Metal={ok_metal}, AO={ok_ao}, Spec={ok_spec}, Emissive={ok_emissive}"
    )
    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    EAL.save_asset(BODY_MAT_PATH, only_if_is_dirty=False)
    return mat


def run() -> None:
    if os.path.isfile(SRC_GLB):
        bake_eye_emissive_mask(SRC_GLB, TMP_PNG)
        eye_mask_tex = import_eye_mask(TMP_PNG)
    else:
        log(f"Source GLB not present ({SRC_GLB}); reusing existing {EYE_MASK_PATH}")
        eye_mask_tex = EAL.load_asset(EYE_MASK_PATH)
    albedo_tex = EAL.load_asset(ALBEDO_PATH)
    orm_tex = EAL.load_asset(ORM_PATH)
    normal_tex = EAL.load_asset(NORMAL_PATH)
    skel_mesh = EAL.load_asset(SKEL_PATH)

    if not (eye_mask_tex and albedo_tex and orm_tex and normal_tex and skel_mesh):
        unreal.log_error("[M23_JWE2_EyeEmissive] Missing required JWE2 assets!")
        return

    mat = build_pbr_v2_material(albedo_tex, orm_tex, normal_tex, eye_mask_tex)
    if not mat:
        return

    mats = list(skel_mesh.get_editor_property("materials"))
    for sm in mats:
        sm.set_editor_property("material_interface", mat)
    skel_mesh.set_editor_property("materials", mats)
    EAL.save_asset(SKEL_PATH, only_if_is_dirty=False)
    EAL.save_directory(DEST_DIR, only_if_is_dirty=False, recursive=True)
    log(f"Assigned {mat.get_path_name()} to {skel_mesh.get_path_name()} and saved all JWE2 assets.")

    if os.path.isfile(TMP_PNG):
        os.remove(TMP_PNG)


if __name__ == "__main__":
    run()
