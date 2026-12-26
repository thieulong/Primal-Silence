"""
Import real 3D models & PBR materials for Primal Silence player tools:
  1. Flare:        /Game/Assets/Tools/Flare/SM_PS_Flare (+ M_PS_Flare, M_PS_FlareTip, M_PS_FlareFlame, M_PS_FlareSmoke)
  2. Sci-Fi Tablet:/Game/Assets/Tools/SciFiTablet/SM_PS_SciFiTablet (+ PBR casing/button/screw materials + M_PS_TabletScreen)

Run via:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_tool_models.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import os
import re
import shutil
import struct
import subprocess
import zipfile
import unreal


PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
MODELS_ROOT = os.path.normpath(os.path.join(PROJECT_DIR, "Models", "lab-assets"))
STAGING_ROOT = "/tmp/ps_tools_staging"

FLARE_DEST = "/Game/Assets/Tools/Flare"
TABLET_DEST = "/Game/Assets/Tools/SciFiTablet"
MAX_TEX_DIM = 2048


def log(msg: str) -> None:
    unreal.log(f"[ImportToolModels] {msg}")


def log_warn(msg: str) -> None:
    unreal.log_warning(f"[ImportToolModels] {msg}")


def log_err(msg: str) -> None:
    unreal.log_error(f"[ImportToolModels] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not unreal.EditorAssetLibrary.does_directory_exist(ue_path):
        unreal.EditorAssetLibrary.make_directory(ue_path)


# ---------------------------------------------------------------------------
# Texture Staging (resize > 2048px via macOS sips)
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
    os.makedirs(dst_dir, exist_ok=True)
    dst_path = os.path.join(dst_dir, os.path.basename(src_path))
    shutil.copy2(src_path, dst_path)
    w, h = get_image_dims(dst_path)
    if w > max_dim or h > max_dim:
        subprocess.check_call(
            ["sips", "-Z", str(max_dim), dst_path],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        nw, nh = get_image_dims(dst_path)
        log(f"Resized {os.path.basename(dst_path)}: {w}x{h} -> {nw}x{nh}")
    return dst_path


def import_texture(file_path: str, dest_dir: str, asset_name: str, tex_kind: str):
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


# ---------------------------------------------------------------------------
# Pure-Python Blender 2.90 SDNA Mesh -> OBJ Extractor (for Flare.blend)
# ---------------------------------------------------------------------------
def convert_flare_blend_to_obj(blend_path: str, out_obj_path: str, out_mtl_path: str) -> None:
    with open(blend_path, "rb") as f:
        data = f.read()

    if not data.startswith(b"BLENDER"):
        raise RuntimeError(f"Not a valid uncompressed .blend file: {blend_path}")

    ptr_size = 8 if data[7:8] == b"-" else 4
    endian = "<" if data[8:9] == b"v" else ">"
    ptr_fmt = "Q" if ptr_size == 8 else "I"
    hdr_fmt = endian + "I" + ptr_fmt + "II"
    hdr_size = 4 + struct.calcsize(hdr_fmt)

    pos = 12
    blocks = []
    ptr_map = {}
    while pos < len(data):
        code = data[pos:pos + 4]
        size, old_ptr, sdna_idx, count = struct.unpack(hdr_fmt, data[pos + 4:pos + hdr_size])
        pstart = pos + hdr_size
        b = (code, size, old_ptr, sdna_idx, count, pstart)
        blocks.append(b)
        ptr_map[old_ptr] = b
        pos = pstart + size
        if code == b"ENDB":
            break

    dna = [b for b in blocks if b[0] == b"DNA1"][0]
    d = data[dna[5]:dna[5] + dna[1]]

    def align4(x):
        return (x + 3) & ~3

    p = 8  # skip SDNA NAME
    n_names = struct.unpack(endian + "I", d[p:p + 4])[0]
    p += 4
    names = []
    for _ in range(n_names):
        e = d.index(b"\x00", p)
        names.append(d[p:e].decode("latin1"))
        p = e + 1
    p = align4(p) + 4  # skip TYPE
    n_types = struct.unpack(endian + "I", d[p:p + 4])[0]
    p += 4
    types = []
    for _ in range(n_types):
        e = d.index(b"\x00", p)
        types.append(d[p:e].decode("latin1"))
        p = e + 1
    p = align4(p) + 4  # skip TLEN
    tlens = struct.unpack(endian + f"{n_types}H", d[p:p + 2 * n_types])
    p = align4(p + 2 * n_types) + 4  # skip STRC
    n_strc = struct.unpack(endian + "I", d[p:p + 4])[0]
    p += 4

    type_to_len = dict(zip(types, tlens))
    structs = []
    for _ in range(n_strc):
        t_idx, n_fields = struct.unpack(endian + "HH", d[p:p + 4])
        p += 4
        fields = []
        off = 0
        for _ in range(n_fields):
            ft, fn = struct.unpack(endian + "HH", d[p:p + 4])
            p += 4
            tname, fname = types[ft], names[fn]
            fsize = ptr_size if (fname.startswith("*") or fname.startswith("(*")) else type_to_len[tname]
            for m in re.findall(r"\[(\d+)\]", fname):
                fsize *= int(m)
            fields.append((tname, fname, off, fsize))
            off += fsize
        structs.append((types[t_idx], fields))

    struct_by_name = {s[0]: s[1] for s in structs}

    def field_off(sname: str, fname_exact: str) -> int:
        for _, fname, off, _ in struct_by_name[sname]:
            if fname == fname_exact:
                return off
        raise KeyError(f"Field {fname_exact} not found in struct {sname}")

    # Collect Mesh blocks
    mesh_blocks = [b for b in blocks if structs[b[3]][0] == "Mesh"]

    v_lines = []
    vt_lines = []
    vn_lines = []
    f_groups = []  # list of (mat_name, [face_lines])

    v_offset = 0
    vt_offset = 0
    vn_offset = 0

    for mb in mesh_blocks:
        pstart = mb[5]
        me_name = data[pstart + 32:pstart + 96].split(b"\x00")[0].decode("latin1", errors="ignore")

        mvert_ptr = struct.unpack(endian + ptr_fmt, data[pstart + field_off("Mesh", "*mvert"):pstart + field_off("Mesh", "*mvert") + ptr_size])[0]
        mpoly_ptr = struct.unpack(endian + ptr_fmt, data[pstart + field_off("Mesh", "*mpoly"):pstart + field_off("Mesh", "*mpoly") + ptr_size])[0]
        mloop_ptr = struct.unpack(endian + ptr_fmt, data[pstart + field_off("Mesh", "*mloop"):pstart + field_off("Mesh", "*mloop") + ptr_size])[0]
        mloopuv_ptr = struct.unpack(endian + ptr_fmt, data[pstart + field_off("Mesh", "*mloopuv"):pstart + field_off("Mesh", "*mloopuv") + ptr_size])[0]

        totvert = struct.unpack(endian + "i", data[pstart + field_off("Mesh", "totvert"):pstart + field_off("Mesh", "totvert") + 4])[0]
        totpoly = struct.unpack(endian + "i", data[pstart + field_off("Mesh", "totpoly"):pstart + field_off("Mesh", "totpoly") + 4])[0]
        totloop = struct.unpack(endian + "i", data[pstart + field_off("Mesh", "totloop"):pstart + field_off("Mesh", "totloop") + 4])[0]

        # Fallback: find MLoopUV block immediately following this Mesh if *mloopuv is null
        uv_block = ptr_map.get(mloopuv_ptr)
        if uv_block is None:
            mb_idx = blocks.index(mb)
            for nb in blocks[mb_idx + 1:]:
                sname = structs[nb[3]][0]
                if sname == "Mesh":
                    break
                if sname == "MLoopUV" and nb[4] == totloop:
                    uv_block = nb
                    break

        vb = ptr_map[mvert_ptr]
        pb = ptr_map[mpoly_ptr]
        lb = ptr_map[mloop_ptr]

        # MVert: float co[3], short no[3], char flag, char bweight (20 bytes)
        mvert_stride = vb[1] // totvert
        for i in range(totvert):
            base = vb[5] + i * mvert_stride
            x, y, z = struct.unpack(endian + "3f", data[base:base + 12])
            nx, ny, nz = struct.unpack(endian + "3h", data[base + 12:base + 18])
            # Convert Blender Z-up -> OBJ Y-up so UE's OBJ importer lands upright along +Z
            v_lines.append(f"v {x:.6f} {z:.6f} {-y:.6f}")
            vn_lines.append(f"vn {nx / 32767.0:.6f} {nz / 32767.0:.6f} {-ny / 32767.0:.6f}")

        # MLoopUV: float uv[2], int flag (12 bytes)
        has_uv = uv_block is not None
        if has_uv:
            uv_stride = uv_block[1] // totloop
            for i in range(totloop):
                base = uv_block[5] + i * uv_stride
                u, v = struct.unpack(endian + "2f", data[base:base + 8])
                vt_lines.append(f"vt {u:.6f} {v:.6f}")

        # MLoop: unsigned int v, unsigned int e (8 bytes)
        mloop_stride = lb[1] // totloop
        loop_verts = []
        for i in range(totloop):
            base = lb[5] + i * mloop_stride
            v_idx = struct.unpack(endian + "I", data[base:base + 4])[0]
            loop_verts.append(v_idx)

        # MPoly: int loopstart, int totloop, short mat_nr, char flag, char pad (12 bytes)
        mpoly_stride = pb[1] // totpoly
        faces = []
        for i in range(totpoly):
            base = pb[5] + i * mpoly_stride
            loopstart, lcount = struct.unpack(endian + "2i", data[base:base + 8])
            # Fan-triangulate polygon
            if lcount < 3:
                continue
            for k in range(1, lcount - 1):
                l0, l1, l2 = loopstart, loopstart + k, loopstart + k + 1
                v0, v1, v2 = loop_verts[l0] + 1 + v_offset, loop_verts[l1] + 1 + v_offset, loop_verts[l2] + 1 + v_offset
                if has_uv:
                    t0, t1, t2 = l0 + 1 + vt_offset, l1 + 1 + vt_offset, l2 + 1 + vt_offset
                    faces.append(f"f {v0}/{t0}/{v0} {v1}/{t1}/{v1} {v2}/{t2}/{v2}")
                else:
                    faces.append(f"f {v0}//{v0} {v1}//{v1} {v2}//{v2}")

        mat_slot_name = "FlareTip" if "001" in me_name else "FlareBody"
        f_groups.append((mat_slot_name, faces))

        v_offset += totvert
        vn_offset += totvert
        if has_uv:
            vt_offset += totloop

    with open(out_mtl_path, "w") as mf:
        mf.write("newmtl FlareBody\nKd 0.8 0.15 0.12\n\n")
        mf.write("newmtl FlareTip\nKd 0.25 0.25 0.25\n\n")

    with open(out_obj_path, "w") as of:
        of.write(f"mtllib {os.path.basename(out_mtl_path)}\n")
        of.write("\n".join(v_lines) + "\n")
        of.write("\n".join(vt_lines) + "\n")
        of.write("\n".join(vn_lines) + "\n")
        for mat_slot_name, faces in f_groups:
            of.write(f"g {mat_slot_name}\n")
            of.write(f"usemtl {mat_slot_name}\n")
            of.write("\n".join(faces) + "\n")

    log(f"Converted Flare.blend -> {out_obj_path} ({len(v_lines)} verts, {sum(len(g[1]) for g in f_groups)} tris)")


# ---------------------------------------------------------------------------
# Normalize Screen UVs in Staged tablet.obj so CanvasRenderTarget2D fills screen cleanly
# ---------------------------------------------------------------------------
def normalize_tablet_screen_uvs(obj_path: str) -> None:
    with open(obj_path, "r", encoding="latin1") as f:
        lines = f.readlines()

    vs = []
    vt_count = 0
    for line in lines:
        if line.startswith("v "):
            parts = line.split()
            vs.append((float(parts[1]), float(parts[2]), float(parts[3])))
        elif line.startswith("vt "):
            vt_count += 1

    # Find exact X and Z bounds of 'screen' material vertices
    cur_mat = None
    screen_v_indices = set()
    for line in lines:
        if line.startswith("usemtl "):
            cur_mat = line.split()[1].strip()
        elif line.startswith("f ") and cur_mat == "screen":
            for tok in line.split()[1:]:
                vi = int(tok.split("/")[0]) - 1
                screen_v_indices.add(vi)

    if not screen_v_indices:
        log_warn("No 'screen' faces found in tablet.obj; skipping UV normalization.")
        return

    xs = [vs[i][0] for i in screen_v_indices]
    zs = [vs[i][2] for i in screen_v_indices]
    min_x, max_x = min(xs), max(xs)
    min_z, max_z = min(zs), max(zs)
    span_x = max(1e-5, max_x - min_x)
    span_z = max(1e-5, max_z - min_z)

    # Append clean planar UVs for each unique screen vertex
    new_vt_lines = []
    screen_v_to_vt = {}
    next_vt = vt_count + 1
    for vi in sorted(screen_v_indices):
        vx, _, vz = vs[vi]
        u = 1.0 - ((vx - min_x) / span_x)
        v = 1.0 - ((vz - min_z) / span_z)
        new_vt_lines.append(f"vt {u:.6f} {v:.6f}\n")
        screen_v_to_vt[vi] = next_vt
        next_vt += 1

    out_lines = []
    inserted_vts = False
    cur_mat = None
    for line in lines:
        if not inserted_vts and (line.startswith("usemtl ") or line.startswith("f ")):
            out_lines.extend(new_vt_lines)
            inserted_vts = True
        if line.startswith("usemtl "):
            cur_mat = line.split()[1].strip()
            out_lines.append(line)
        elif line.startswith("f ") and cur_mat == "screen":
            new_toks = ["f"]
            for tok in line.split()[1:]:
                parts = tok.split("/")
                vi = int(parts[0]) - 1
                new_vt = screen_v_to_vt[vi]
                if len(parts) >= 3:
                    new_toks.append(f"{parts[0]}/{new_vt}/{parts[2]}")
                else:
                    new_toks.append(f"{parts[0]}/{new_vt}")
            out_lines.append(" ".join(new_toks) + "\n")
        else:
            out_lines.append(line)

    with open(obj_path, "w", encoding="latin1") as f:
        f.writelines(out_lines)

    log(f"Normalized tablet screen UVs across {len(screen_v_indices)} vertices (X=[{min_x:.3f},{max_x:.3f}], Z=[{min_z:.3f},{max_z:.3f}])")


# ---------------------------------------------------------------------------
# Static Mesh Importer
# ---------------------------------------------------------------------------
def import_static_mesh(file_path: str, dest_dir: str, asset_name: str):
    ensure_ue_dir(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = file_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sm_data = opts.static_mesh_import_data
    sm_data.combine_meshes = True
    sm_data.auto_generate_collision = True
    sm_data.convert_scene = True
    sm_data.convert_scene_unit = True
    task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    asset_path = f"{dest_dir}/{asset_name}"
    mesh = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not mesh:
        for p in list(task.imported_object_paths):
            obj = unreal.EditorAssetLibrary.load_asset(p)
            if isinstance(obj, unreal.StaticMesh):
                mesh = obj
                break
    return mesh


# ---------------------------------------------------------------------------
# Material Builders (UE 5.9 safe: delete before recreate)
# ---------------------------------------------------------------------------
def create_fresh_material(dest_dir: str, mat_name: str) -> unreal.Material:
    ensure_ue_dir(dest_dir)
    mat_path = f"{dest_dir}/{mat_name}"
    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        unreal.EditorAssetLibrary.delete_asset(mat_path)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, dest_dir, unreal.Material, unreal.MaterialFactoryNew())
    if mat:
        mat.set_editor_property("used_with_instanced_static_meshes", True)
    return mat


def build_pbr_material(
    dest_dir: str,
    mat_name: str,
    albedo=None,
    normal=None,
    roughness=None,
    metallic=None,
    ao=None,
    default_roughness: float = 0.55,
    default_metallic: float = 0.15,
    emissive_tip_param: bool = False,
) -> unreal.Material:
    mat = create_fresh_material(dest_dir, mat_name)
    mat.set_editor_property("two_sided", True)
    mel = unreal.MaterialEditingLibrary

    if albedo:
        alb_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, -260)
        alb_node.set_editor_property("texture", albedo)
        alb_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        if ao:
            ao_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, -480)
            ao_node.set_editor_property("texture", ao)
            ao_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
            ao_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -300, -260)
            mel.connect_material_expressions(alb_node, "RGB", ao_mul, "A")
            mel.connect_material_expressions(ao_node, "R", ao_mul, "B")
            mel.connect_material_property(ao_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
            mel.connect_material_property(ao_node, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
        else:
            mel.connect_material_property(alb_node, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    else:
        col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -300, -260)
        col.set_editor_property("constant", unreal.LinearColor(0.14, 0.15, 0.17, 1.0))
        mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)

    if normal:
        norm_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 320)
        norm_node.set_editor_property("texture", normal)
        norm_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        mel.connect_material_property(norm_node, "RGB", unreal.MaterialProperty.MP_NORMAL)

    if roughness:
        r_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, 80)
        r_node.set_editor_property("texture", roughness)
        r_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        mel.connect_material_property(r_node, "R", unreal.MaterialProperty.MP_ROUGHNESS)
    else:
        r_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 80)
        r_const.set_editor_property("r", default_roughness)
        mel.connect_material_property(r_const, "", unreal.MaterialProperty.MP_ROUGHNESS)

    if metallic:
        m_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -700, -80)
        m_node.set_editor_property("texture", metallic)
        m_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        mel.connect_material_property(m_node, "R", unreal.MaterialProperty.MP_METALLIC)
    else:
        m_const = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, -80)
        m_const.set_editor_property("r", default_metallic)
        mel.connect_material_property(m_const, "", unreal.MaterialProperty.MP_METALLIC)

    if emissive_tip_param:
        em_col = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -560, 520)
        em_col.set_editor_property("parameter_name", "TipGlowColor")
        em_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.16, 0.04, 1.0))
        em_str = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -560, 720)
        em_str.set_editor_property("parameter_name", "TipGlowIntensity")
        em_str.set_editor_property("default_value", 0.0)
        em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -260, 560)
        mel.connect_material_expressions(em_col, "", em_mul, "A")
        mel.connect_material_expressions(em_str, "", em_mul, "B")
        mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(f"{dest_dir}/{mat_name}", only_if_is_dirty=False)
    stats = mel.get_statistics(mat)
    log(f"Compiled & cached {mat_name} (ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})")
    return mat


def build_tablet_screen_material(dest_dir: str, mat_name: str, fallback_tex=None) -> unreal.Material:
    """Dynamic emissive screen material with TextureParameter 'ScreenTexture' for live CanvasRenderTarget2D."""
    mat = create_fresh_material(dest_dir, mat_name)
    mat.set_editor_property("two_sided", True)
    mel = unreal.MaterialEditingLibrary

    # Dark anti-glare glass base
    base_col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -360, -240)
    base_col.set_editor_property("constant", unreal.LinearColor(0.015, 0.025, 0.03, 1.0))
    mel.connect_material_property(base_col, "", unreal.MaterialProperty.MP_BASE_COLOR)

    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, -80)
    rough.set_editor_property("r", 0.14)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)

    metal = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 20)
    metal.set_editor_property("r", 0.05)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)

    # Dynamic TextureParameter2D named ScreenTexture -> EmissiveColor
    tex_param = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -720, 220)
    tex_param.set_editor_property("parameter_name", "ScreenTexture")
    if fallback_tex:
        tex_param.set_editor_property("texture", fallback_tex)
    tex_param.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    boost = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -600, 440)
    boost.set_editor_property("parameter_name", "EmissiveBoost")
    boost.set_editor_property("default_value", 1.35)

    em_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, 260)
    mel.connect_material_expressions(tex_param, "RGB", em_mul, "A")
    mel.connect_material_expressions(boost, "", em_mul, "B")
    mel.connect_material_property(em_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(f"{dest_dir}/{mat_name}", only_if_is_dirty=False)
    stats = mel.get_statistics(mat)
    log(f"Compiled & cached {mat_name} (ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})")
    return mat


def build_flare_vfx_materials(dest_dir: str):
    """Build Metal-safe horror flare flame and rising smoke materials using proven Translucent+Fresnel Lerp."""
    mel = unreal.MaterialEditingLibrary
    mp = unreal.MaterialProperty

    # 1. M_PS_FlareFlame: Translucent, Unlit, TwoSided, bright glowing crimson-white core with soft Fresnel edge
    flame_mat = create_fresh_material(dest_dir, "M_PS_FlareFlame")
    flame_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    flame_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    flame_mat.set_editor_property("two_sided", True)

    f_col = mel.create_material_expression(flame_mat, unreal.MaterialExpressionVectorParameter, -620, -140)
    f_col.set_editor_property("parameter_name", "FlameColor")
    f_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.16, 0.04, 1.0))

    f_int = mel.create_material_expression(flame_mat, unreal.MaterialExpressionScalarParameter, -620, 40)
    f_int.set_editor_property("parameter_name", "Intensity")
    f_int.set_editor_property("default_value", 8.0)

    f_mul = mel.create_material_expression(flame_mat, unreal.MaterialExpressionMultiply, -320, -60)
    assert mel.connect_material_expressions(f_col, "", f_mul, "A")
    assert mel.connect_material_expressions(f_int, "", f_mul, "B")
    assert mel.connect_material_property(f_mul, "", mp.MP_EMISSIVE_COLOR)

    # Soft radial falloff via Lerp(0.95, 0.08, Fresnel)
    f_fres = mel.create_material_expression(flame_mat, unreal.MaterialExpressionFresnel, -620, 220)
    f_fres.set_editor_property("exponent", 1.5)
    f_fres.set_editor_property("base_reflect_fraction", 0.0)
    f_c_in = mel.create_material_expression(flame_mat, unreal.MaterialExpressionConstant, -520, 140)
    f_c_in.set_editor_property("r", 0.95)
    f_c_out = mel.create_material_expression(flame_mat, unreal.MaterialExpressionConstant, -520, 300)
    f_c_out.set_editor_property("r", 0.08)
    f_lerp = mel.create_material_expression(flame_mat, unreal.MaterialExpressionLinearInterpolate, -260, 200)
    assert mel.connect_material_expressions(f_c_in, "", f_lerp, "A")
    assert mel.connect_material_expressions(f_c_out, "", f_lerp, "B")
    assert mel.connect_material_expressions(f_fres, "", f_lerp, "Alpha")
    assert mel.connect_material_property(f_lerp, "", mp.MP_OPACITY)

    mel.layout_material_expressions(flame_mat)
    mel.recompile_material(flame_mat)
    unreal.EditorAssetLibrary.save_asset(f"{dest_dir}/M_PS_FlareFlame", only_if_is_dirty=False)
    f_stats = mel.get_statistics(flame_mat)
    log(f"Compiled & cached M_PS_FlareFlame (ps_inst={f_stats.num_pixel_shader_instructions})")

    # 2. M_PS_FlareSmoke: Translucent, Unlit, TwoSided, Fresnel-feathered volumetric smoke puffs catching crimson glow
    smoke_mat = create_fresh_material(dest_dir, "M_PS_FlareSmoke")
    smoke_mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    smoke_mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    smoke_mat.set_editor_property("two_sided", True)

    s_col = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionVectorParameter, -620, -140)
    s_col.set_editor_property("parameter_name", "SmokeColor")
    s_col.set_editor_property("default_value", unreal.LinearColor(0.75, 0.14, 0.09, 1.0))
    assert mel.connect_material_property(s_col, "", mp.MP_EMISSIVE_COLOR)

    s_fres = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionFresnel, -680, 140)
    s_fres.set_editor_property("exponent", 1.4)
    s_fres.set_editor_property("base_reflect_fraction", 0.0)
    s_c_in = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionConstant, -580, 60)
    s_c_in.set_editor_property("r", 1.0)
    s_c_out = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionConstant, -580, 220)
    s_c_out.set_editor_property("r", 0.04)
    s_lerp = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionLinearInterpolate, -380, 140)
    assert mel.connect_material_expressions(s_c_in, "", s_lerp, "A")
    assert mel.connect_material_expressions(s_c_out, "", s_lerp, "B")
    assert mel.connect_material_expressions(s_fres, "", s_lerp, "Alpha")

    s_op = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionScalarParameter, -380, 320)
    s_op.set_editor_property("parameter_name", "Opacity")
    s_op.set_editor_property("default_value", 0.48)

    s_mul = mel.create_material_expression(smoke_mat, unreal.MaterialExpressionMultiply, -180, 200)
    assert mel.connect_material_expressions(s_lerp, "", s_mul, "A")
    assert mel.connect_material_expressions(s_op, "", s_mul, "B")
    assert mel.connect_material_property(s_mul, "", mp.MP_OPACITY)

    mel.layout_material_expressions(smoke_mat)
    mel.recompile_material(smoke_mat)
    unreal.EditorAssetLibrary.save_asset(f"{dest_dir}/M_PS_FlareSmoke", only_if_is_dirty=False)
    s_stats = mel.get_statistics(smoke_mat)
    log(f"Compiled & cached M_PS_FlareSmoke (ps_inst={s_stats.num_pixel_shader_instructions})")


# ---------------------------------------------------------------------------
# Bounds Measurement Helper
# ---------------------------------------------------------------------------
def log_mesh_bounds(label: str, mesh: unreal.StaticMesh):
    bounds = mesh.get_bounding_box()
    mn = bounds.min
    mx = bounds.max
    sz = mx - mn
    slots = [str(m.material_slot_name) for m in mesh.static_materials]
    log(
        f"BOUNDS [{label}] ({mesh.get_path_name()}): "
        f"Min=({mn.x:.2f}, {mn.y:.2f}, {mn.z:.2f}) "
        f"Max=({mx.x:.2f}, {mx.y:.2f}, {mx.z:.2f}) "
        f"Size=({sz.x:.2f}, {sz.y:.2f}, {sz.z:.2f}) "
        f"Slots={slots}"
    )


# ---------------------------------------------------------------------------
# Main Import Pipeline
# ---------------------------------------------------------------------------
def import_flare():
    log("=== 1. Importing Flare ===")
    flare_stage = os.path.join(STAGING_ROOT, "flare")
    os.makedirs(flare_stage, exist_ok=True)

    flare_zip = os.path.join(MODELS_ROOT, "flare", "source", "Flare.zip")
    with zipfile.ZipFile(flare_zip, "r") as zf:
        zf.extractall(flare_stage)

    blend_path = os.path.join(flare_stage, "Flare.blend")
    obj_path = os.path.join(flare_stage, "Flare.obj")
    mtl_path = os.path.join(flare_stage, "Flare.mtl")
    convert_flare_blend_to_obj(blend_path, obj_path, mtl_path)

    tex_stage = os.path.join(flare_stage, "tex_staged")
    body_tex_file = stage_texture(os.path.join(flare_stage, "FlareTexture.png"), tex_stage)
    tip_tex_file = stage_texture(os.path.join(flare_stage, "FlareTip.png"), tex_stage)

    t_body = import_texture(body_tex_file, FLARE_DEST, "T_PS_FlareBody_D", "albedo")
    t_tip = import_texture(tip_tex_file, FLARE_DEST, "T_PS_FlareTip_D", "albedo")

    m_body = build_pbr_material(FLARE_DEST, "M_PS_Flare", albedo=t_body, default_roughness=0.62, default_metallic=0.05)
    m_tip = build_pbr_material(
        FLARE_DEST, "M_PS_FlareTip", albedo=t_tip, default_roughness=0.72, default_metallic=0.08, emissive_tip_param=True
    )
    build_flare_vfx_materials(FLARE_DEST)

    mesh = import_static_mesh(obj_path, FLARE_DEST, "SM_PS_Flare")
    if not mesh:
        raise RuntimeError("Failed to import SM_PS_Flare")

    for idx, sm_mat in enumerate(mesh.static_materials):
        slot_name = str(sm_mat.material_slot_name).lower()
        if "tip" in slot_name:
            mesh.set_material(idx, m_tip)
        else:
            mesh.set_material(idx, m_body)

    unreal.EditorAssetLibrary.save_asset(f"{FLARE_DEST}/SM_PS_Flare", only_if_is_dirty=False)
    log_mesh_bounds("SM_PS_Flare", mesh)


def import_scifi_tablet():
    log("=== 2. Importing Sci-Fi Tablet ===")
    tablet_stage = os.path.join(STAGING_ROOT, "tablet")
    os.makedirs(tablet_stage, exist_ok=True)

    tablet_zip = os.path.join(MODELS_ROOT, "scifi-tablet", "source", "tablet.zip")
    with zipfile.ZipFile(tablet_zip, "r") as zf:
        zf.extractall(tablet_stage)

    obj_path = os.path.join(tablet_stage, "tablet", "tablet.obj")
    normalize_tablet_screen_uvs(obj_path)

    tex_src_dir = os.path.join(MODELS_ROOT, "scifi-tablet", "textures")
    zip_tex_dir = os.path.join(tablet_stage, "tablet")
    tex_stage = os.path.join(tablet_stage, "tex_staged")

    def find_tex(prefix_list, suffix):
        # Search project textures/ first, then extracted tablet.zip fallback
        for search_dir in (tex_src_dir, zip_tex_dir):
            if not os.path.isdir(search_dir):
                continue
            for pref in prefix_list:
                for ext in (".png", ".jpeg", ".jpg"):
                    candidate = os.path.join(search_dir, f"{pref}_{suffix}{ext}")
                    if os.path.isfile(candidate):
                        return candidate
        return None

    slot_specs = {
        "bigbutton":    (["bigbutton", "biggutton"], 0.45, 0.15),
        "bottom":       (["bottom"],                 0.45, 0.55),
        "screws":       (["screws"],                 0.35, 0.85),
        "smallbuttons": (["buttons"],                0.45, 0.15),
        "top":          (["top"],                    0.42, 0.65),
        "top2":         (["top2"],                   0.42, 0.65),
        "top3":         (["top3"],                   0.42, 0.65),
    }

    slot_materials = {}
    for slot_name, (prefixes, def_rough, def_metal) in slot_specs.items():
        c_file = find_tex(prefixes, "color")
        n_file = find_tex(prefixes, "normal")
        r_file = find_tex(prefixes, "roughness")
        m_file = find_tex(prefixes, "metal")
        ao_file = find_tex(prefixes, "ao")

        t_c = import_texture(stage_texture(c_file, tex_stage), TABLET_DEST, f"T_PS_Tablet_{slot_name}_D", "albedo") if c_file else None
        t_n = import_texture(stage_texture(n_file, tex_stage), TABLET_DEST, f"T_PS_Tablet_{slot_name}_N", "normal_opengl") if n_file else None
        t_r = import_texture(stage_texture(r_file, tex_stage), TABLET_DEST, f"T_PS_Tablet_{slot_name}_R", "roughness") if r_file else None
        t_m = import_texture(stage_texture(m_file, tex_stage), TABLET_DEST, f"T_PS_Tablet_{slot_name}_M", "metallic") if m_file else None
        t_ao = import_texture(stage_texture(ao_file, tex_stage), TABLET_DEST, f"T_PS_Tablet_{slot_name}_AO", "ao") if ao_file else None

        mat = build_pbr_material(
            TABLET_DEST,
            f"M_PS_Tablet_{slot_name}",
            albedo=t_c,
            normal=t_n,
            roughness=t_r,
            metallic=t_m,
            ao=t_ao,
            default_roughness=def_rough,
            default_metallic=def_metal,
        )
        slot_materials[slot_name] = mat

    # Fallback screen texture (replaced at runtime by UCanvasRenderTarget2D via 'ScreenTexture')
    scr_c_file = find_tex(["screen"], "color")
    t_scr = import_texture(stage_texture(scr_c_file, tex_stage), TABLET_DEST, "T_PS_Tablet_screen_D", "albedo") if scr_c_file else None
    m_screen = build_tablet_screen_material(TABLET_DEST, "M_PS_TabletScreen", fallback_tex=t_scr)
    slot_materials["screen"] = m_screen

    mesh = import_static_mesh(obj_path, TABLET_DEST, "SM_PS_SciFiTablet")
    if not mesh:
        raise RuntimeError("Failed to import SM_PS_SciFiTablet")

    for idx, sm_mat in enumerate(mesh.static_materials):
        slot_key = str(sm_mat.material_slot_name).strip().lower()
        assigned = slot_materials.get(slot_key)
        if not assigned:
            # Fuzzy fallback
            for k, m in slot_materials.items():
                if k in slot_key:
                    assigned = m
                    break
        if assigned:
            mesh.set_material(idx, assigned)
            log(f"Assigned {assigned.get_name()} -> slot[{idx}] '{slot_key}'")
        else:
            log_warn(f"No material matched slot[{idx}] '{slot_key}'")

    unreal.EditorAssetLibrary.save_asset(f"{TABLET_DEST}/SM_PS_SciFiTablet", only_if_is_dirty=False)
    log_mesh_bounds("SM_PS_SciFiTablet", mesh)


def warmup_tool_shaders_into_ddc():
    """Pump Slate/Editor tick loop via ScopedSlowTask while capturing all 12 tool materials so Zen DDC finishes compiling."""
    import time

    mat_paths = [
        f"{FLARE_DEST}/M_PS_Flare",
        f"{FLARE_DEST}/M_PS_FlareTip",
        f"{FLARE_DEST}/M_PS_FlareFlame",
        f"{FLARE_DEST}/M_PS_FlareSmoke",
        f"{TABLET_DEST}/M_PS_TabletScreen",
        f"{TABLET_DEST}/M_PS_Tablet_top",
        f"{TABLET_DEST}/M_PS_Tablet_top2",
        f"{TABLET_DEST}/M_PS_Tablet_top3",
        f"{TABLET_DEST}/M_PS_Tablet_bottom",
        f"{TABLET_DEST}/M_PS_Tablet_screws",
        f"{TABLET_DEST}/M_PS_Tablet_bigbutton",
        f"{TABLET_DEST}/M_PS_Tablet_smallbuttons",
    ]
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    sphere = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Sphere")
    if not world or not actor_sub or not sphere:
        return

    spawned = []
    for i, p in enumerate(mat_paths):
        m = unreal.EditorAssetLibrary.load_asset(p)
        if not m:
            continue
        a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(400, (i - 5.5) * 90, 100), unreal.Rotator(0, 0, 0))
        c = a.get_component_by_class(unreal.StaticMeshComponent)
        c.set_static_mesh(sphere)
        c.set_material(0, m)
        spawned.append(a)

    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    cc = cap.capture_component2d
    cc.capture_every_frame = False
    cc.capture_on_movement = False
    cc.fov_angle = 90.0
    rt = unreal.RenderingLibrary.create_render_target2d(world, 256, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cc.texture_target = rt
    cc.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR

    # ScopedSlowTask pumps FSlateApplication/FShaderCompilingManager::ProcessAsyncResults on each frame
    steps = 40
    with unreal.ScopedSlowTask(steps, "Compiling tool material shaders into Zen DDC...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.35)

    for a in spawned + [cap]:
        if unreal.SystemLibrary.is_valid(a):
            actor_sub.destroy_actor(a)
    log("Completed Zen DDC shader warmup for all 12 tool materials.")


def main():
    if os.path.exists(STAGING_ROOT):
        shutil.rmtree(STAGING_ROOT, ignore_errors=True)
    os.makedirs(STAGING_ROOT, exist_ok=True)

    try:
        import_flare()
        import_scifi_tablet()
        warmup_tool_shaders_into_ddc()
    finally:
        if os.path.exists(STAGING_ROOT):
            shutil.rmtree(STAGING_ROOT, ignore_errors=True)
            log(f"Cleaned up staging dir {STAGING_ROOT}")

    log("=== Tool Model Import Complete ===")


if __name__ == "__main__":
    main()
