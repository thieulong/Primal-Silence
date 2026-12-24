"""
Bake real 2K tangent-space Normal and Roughness/Micro-AO PBR maps from
Models/indoraptor-jwe/textures/gltf_embedded_0.png combined with crisp
multi-scale Voronoi reptilian scale-cell relief, pebbly skin grain, and
skin-fold wrinkles. Import them into /Game/Characters/Indoraptor, build
/Game/Characters/Indoraptor/M_Indoraptor_Body_PBR, assign to Object_178
(keeping M_Indoraptor_Eyes on Object_180), save all assets, and clean up
/tmp/ps_indoraptor_tex/.

Run via:
  /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_indoraptor.py" \
    -unattended -nop4 -nosplash
"""

import os
import shutil
import struct
import subprocess
import zlib
import unreal


PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE_GLB = os.path.normpath(os.path.join(PROJECT_DIR, "Models", "indoraptor-jwe", "source", "indoraptor_jwe.glb"))
SOURCE_ALBEDO_PNG = os.path.normpath(
    os.path.join(PROJECT_DIR, "Models", "indoraptor-jwe", "textures", "gltf_embedded_0.png")
)
TMP_TEX_DIR = "/tmp/ps_indoraptor_tex"

DEST_PATH = "/Game/Characters/Indoraptor"
ALBEDO_TEX_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/Textures/indoraptor_jwe_texture_0"
NORMAL_TEX_NAME = "T_Indoraptor_Normal"
ROUGHNESS_TEX_NAME = "T_Indoraptor_Roughness"
NORMAL_TEX_PATH = f"{DEST_PATH}/{NORMAL_TEX_NAME}"
ROUGHNESS_TEX_PATH = f"{DEST_PATH}/{ROUGHNESS_TEX_NAME}"

BODY_MESH_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_178"
EYES_MESH_PATH = "/Game/Characters/Indoraptor/indoraptor_jwe/SkeletalMeshes/Object_180"
BODY_MAT_NAME = "M_Indoraptor_Body_Vivid"
EYES_MAT_NAME = "M_Indoraptor_Eyes"


def log(msg: str) -> None:
    unreal.log(f"[ImportIndoraptor] {msg}")


# ---------------------------------------------------------------------------
# Minimal pure-Python PNG reader/writer (8-bit RGB, non-interlaced)
# ---------------------------------------------------------------------------
def _paeth_predictor(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa = abs(p - a)
    pb = abs(p - b)
    pc = abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    elif pb <= pc:
        return b
    return c


def read_png_rgb(path: str):
    """Decode an 8-bit non-interlaced RGB/RGBA PNG into (width, height, rgb_bytes)."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"Not a PNG file: {path}")

    pos = 8
    width = height = bit_depth = color_type = 0
    idat_chunks = []

    while pos < len(data):
        length = struct.unpack(">I", data[pos : pos + 4])[0]
        chunk_type = data[pos + 4 : pos + 8]
        chunk_data = data[pos + 8 : pos + 8 + length]
        pos += 12 + length

        if chunk_type == b"IHDR":
            width, height, bit_depth, color_type, comp, filt, interlace = struct.unpack(">IIBBBBB", chunk_data)
            if bit_depth != 8 or color_type not in (2, 6) or interlace != 0:
                raise ValueError(
                    f"Unsupported PNG format: {width}x{height} depth={bit_depth} color={color_type} interlace={interlace}"
                )
        elif chunk_type == b"IDAT":
            idat_chunks.append(chunk_data)
        elif chunk_type == b"IEND":
            break

    bpp = 3 if color_type == 2 else 4
    stride = width * bpp
    raw = zlib.decompress(b"".join(idat_chunks))

    recon = bytearray(height * stride)
    in_pos = 0
    for y in range(height):
        filt_type = raw[in_pos]
        in_pos += 1
        row_start = y * stride
        prev_start = (y - 1) * stride

        if filt_type == 0:
            recon[row_start : row_start + stride] = raw[in_pos : in_pos + stride]
        elif filt_type == 1:
            for i in range(stride):
                left = recon[row_start + i - bpp] if i >= bpp else 0
                recon[row_start + i] = (raw[in_pos + i] + left) & 0xFF
        elif filt_type == 2:
            for i in range(stride):
                up = recon[prev_start + i] if y > 0 else 0
                recon[row_start + i] = (raw[in_pos + i] + up) & 0xFF
        elif filt_type == 3:
            for i in range(stride):
                left = recon[row_start + i - bpp] if i >= bpp else 0
                up = recon[prev_start + i] if y > 0 else 0
                recon[row_start + i] = (raw[in_pos + i] + ((left + up) >> 1)) & 0xFF
        elif filt_type == 4:
            for i in range(stride):
                left = recon[row_start + i - bpp] if i >= bpp else 0
                up = recon[prev_start + i] if y > 0 else 0
                up_left = recon[prev_start + i - bpp] if (y > 0 and i >= bpp) else 0
                recon[row_start + i] = (raw[in_pos + i] + _paeth_predictor(left, up, up_left)) & 0xFF
        else:
            raise ValueError(f"Unknown PNG filter type {filt_type} at row {y}")
        in_pos += stride

    if bpp == 4:
        rgb = bytearray(width * height * 3)
        rgb[0::3] = recon[0::4]
        rgb[1::3] = recon[1::4]
        rgb[2::3] = recon[2::4]
        return width, height, bytes(rgb)

    return width, height, bytes(recon)


def _png_chunk(chunk_type: bytes, chunk_data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + chunk_data) & 0xFFFFFFFF
    return struct.pack(">I", len(chunk_data)) + chunk_type + chunk_data + struct.pack(">I", crc)


def write_png_rgb(path: str, width: int, height: int, rgb_bytes: bytes) -> None:
    """Write an 8-bit RGB PNG file."""
    stride = width * 3
    raw_rows = bytearray(height * (stride + 1))
    for y in range(height):
        dst = y * (stride + 1)
        src = y * stride
        raw_rows[dst] = 0
        raw_rows[dst + 1 : dst + 1 + stride] = rgb_bytes[src : src + stride]

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)
    png_bytes = b"\x89PNG\r\n\x1a\n" + _png_chunk(b"IHDR", ihdr) + _png_chunk(b"IDAT", idat) + _png_chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png_bytes)


# ---------------------------------------------------------------------------
# Fast C kernel: 2K bicubic diffuse relief + multi-scale Voronoi reptilian
# scales + pebbly leather grain + Scharr normal + crevice roughness & micro-AO
# ---------------------------------------------------------------------------
BAKE_C_SOURCE = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>

static inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float smoothstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float catmull_rom(float p0, float p1, float p2, float p3, float t) {
    float t2 = t * t;
    float t3 = t2 * t;
    return 0.5f * ((2.0f * p1) +
                   (-p0 + p2) * t +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3);
}

// Deterministic integer hash -> [0, 1)
static inline uint32_t hash2i(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float hash2f(int x, int y, uint32_t seed) {
    return (float)(hash2i(x, y, seed) & 0x00FFFFFFu) / 16777216.0f;
}

// Smooth value noise for organic scale domain warp and skin wrinkles
static float value_noise(float x, float y, uint32_t seed) {
    int ix = (int)floorf(x);
    int iy = (int)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);

    float a = hash2f(ix,     iy,     seed);
    float b = hash2f(ix + 1, iy,     seed);
    float c = hash2f(ix,     iy + 1, seed);
    float d = hash2f(ix + 1, iy + 1, seed);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

// Tileable Voronoi F2-F1 cellular distance for plump 3D reptilian scales
// Returns edge distance (0 at crevice between scales, ~0.7 at scale crown) and cell random height
static void voronoi_scales(float u, float v, int freq_x, int freq_y, uint32_t seed,
                           float *out_edge, float *out_cell_rand) {
    float px = u * (float)freq_x;
    float py = v * (float)freq_y;
    int ix = (int)floorf(px);
    int iy = (int)floorf(py);
    float fx = px - (float)ix;
    float fy = py - (float)iy;

    float d1 = 1e9f, d2 = 1e9f;
    float best_rand = 0.5f;

    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ((ix + dx) % freq_x + freq_x) % freq_x;
            int cy = ((iy + dy) % freq_y + freq_y) % freq_y;

            // Jittered feature point inside cell (0.15..0.85 for even, organic reptile scales)
            float jx = 0.15f + 0.70f * hash2f(cx, cy, seed);
            float jy = 0.15f + 0.70f * hash2f(cx, cy, seed + 17u);

            float rx = (float)dx + jx - fx;
            float ry = (float)dy + jy - fy;
            float dist = sqrtf(rx * rx + ry * ry);

            if (dist < d1) {
                d2 = d1;
                d1 = dist;
                best_rand = hash2f(cx, cy, seed + 53u);
            } else if (dist < d2) {
                d2 = dist;
            }
        }
    }

    *out_edge = clampf(d2 - d1, 0.0f, 1.0f);
    *out_cell_rand = best_rand;
}

static void gaussian_blur(const float *src, float *dst, float *tmp, int w, int h, float sigma) {
    int radius = (int)ceilf(sigma * 3.0f);
    if (radius < 1) radius = 1;
    int ksize = radius * 2 + 1;
    float *k = (float *)malloc(sizeof(float) * ksize);
    float sum = 0.0f;
    float inv2s2 = 1.0f / (2.0f * sigma * sigma);
    for (int i = -radius; i <= radius; ++i) {
        float val = expf(-(float)(i * i) * inv2s2);
        k[i + radius] = val;
        sum += val;
    }
    for (int i = 0; i < ksize; ++i) k[i] /= sum;

    for (int y = 0; y < h; ++y) {
        const float *row = src + y * w;
        float *out = tmp + y * w;
        for (int x = 0; x < w; ++x) {
            float acc = 0.0f;
            for (int i = -radius; i <= radius; ++i) {
                int sx = clampi(x + i, 0, w - 1);
                acc += row[sx] * k[i + radius];
            }
            out[x] = acc;
        }
    }

    for (int y = 0; y < h; ++y) {
        float *out = dst + y * w;
        for (int x = 0; x < w; ++x) {
            float acc = 0.0f;
            for (int i = -radius; i <= radius; ++i) {
                int sy = clampi(y + i, 0, h - 1);
                acc += tmp[sy * w + x] * k[i + radius];
            }
            out[x] = acc;
        }
    }
    free(k);
}

static inline void scharr_grad(const float *img, int w, int h, int x, int y, float *gx, float *gy) {
    int xm = clampi(x - 1, 0, w - 1);
    int xp = clampi(x + 1, 0, w - 1);
    int ym = clampi(y - 1, 0, h - 1);
    int yp = clampi(y + 1, 0, h - 1);

    float tl = img[ym * w + xm], tc = img[ym * w + x], tr = img[ym * w + xp];
    float ml = img[y  * w + xm],                       mr = img[y  * w + xp];
    float bl = img[yp * w + xm], bc = img[yp * w + x], br = img[yp * w + xp];

    *gx = (-3.0f * tl + 3.0f * tr - 10.0f * ml + 10.0f * mr - 3.0f * bl + 3.0f * br) / 32.0f;
    *gy = (-3.0f * tl - 10.0f * tc - 3.0f * tr + 3.0f * bl + 10.0f * bc + 3.0f * br) / 32.0f;
}

int main(int argc, char **argv) {
    if (argc != 7) {
        fprintf(stderr, "Usage: bake_maps <in_rgb> <sw> <sh> <dw> <dh> <out_dir>\n");
        return 1;
    }
    const char *in_path = argv[1];
    int sw = atoi(argv[2]);
    int sh = atoi(argv[3]);
    int dw = atoi(argv[4]);
    int dh = atoi(argv[5]);
    const char *out_dir = argv[6];

    size_t src_bytes = (size_t)sw * sh * 3;
    uint8_t *rgb = (uint8_t *)malloc(src_bytes);
    FILE *fi = fopen(in_path, "rb");
    if (!fi || fread(rgb, 1, src_bytes, fi) != src_bytes) {
        fprintf(stderr, "Failed to read %s\n", in_path);
        return 2;
    }
    fclose(fi);

    // 1. Extract diffuse luminance height at native 1024x1024
    float *h_src = (float *)malloc(sizeof(float) * sw * sh);
    for (int i = 0; i < sw * sh; ++i) {
        float r = rgb[i * 3 + 0] / 255.0f;
        float g = rgb[i * 3 + 1] / 255.0f;
        float b = rgb[i * 3 + 2] / 255.0f;
        float lum = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        h_src[i] = powf(clampf(lum, 0.0f, 1.0f), 0.72f);
    }
    free(rgb);

    // 2. Bicubic upscale diffuse height to 2048x2048
    size_t dst_px = (size_t)dw * dh;
    float *h_diff = (float *)malloc(sizeof(float) * dst_px);
    for (int y = 0; y < dh; ++y) {
        float fy = ((float)y + 0.5f) * ((float)sh / (float)dh) - 0.5f;
        int iy = (int)floorf(fy);
        float ty = fy - (float)iy;
        int y0 = clampi(iy - 1, 0, sh - 1);
        int y1 = clampi(iy,     0, sh - 1);
        int y2 = clampi(iy + 1, 0, sh - 1);
        int y3 = clampi(iy + 2, 0, sh - 1);

        for (int x = 0; x < dw; ++x) {
            float fx = ((float)x + 0.5f) * ((float)sw / (float)dw) - 0.5f;
            int ix = (int)floorf(fx);
            float tx = fx - (float)ix;
            int x0 = clampi(ix - 1, 0, sw - 1);
            int x1 = clampi(ix,     0, sw - 1);
            int x2 = clampi(ix + 1, 0, sw - 1);
            int x3 = clampi(ix + 2, 0, sw - 1);

            float r0 = catmull_rom(h_src[y0*sw+x0], h_src[y0*sw+x1], h_src[y0*sw+x2], h_src[y0*sw+x3], tx);
            float r1 = catmull_rom(h_src[y1*sw+x0], h_src[y1*sw+x1], h_src[y1*sw+x2], h_src[y1*sw+x3], tx);
            float r2 = catmull_rom(h_src[y2*sw+x0], h_src[y2*sw+x1], h_src[y2*sw+x2], h_src[y2*sw+x3], tx);
            float r3 = catmull_rom(h_src[y3*sw+x0], h_src[y3*sw+x1], h_src[y3*sw+x2], h_src[y3*sw+x3], tx);
            h_diff[y * dw + x] = clampf(catmull_rom(r0, r1, r2, r3, ty), 0.0f, 1.0f);
        }
    }
    free(h_src);

    // 3. Multi-scale Gaussian pyramid of diffuse height (macro ridges + dorsal spine + osteoderms)
    float *tmp     = (float *)malloc(sizeof(float) * dst_px);
    float *d_fine  = (float *)malloc(sizeof(float) * dst_px);
    float *d_med   = (float *)malloc(sizeof(float) * dst_px);
    float *d_macro = (float *)malloc(sizeof(float) * dst_px);

    gaussian_blur(h_diff, d_fine,  tmp, dw, dh, 1.0f);
    gaussian_blur(h_diff, d_med,   tmp, dw, dh, 3.2f);
    gaussian_blur(h_diff, d_macro, tmp, dw, dh, 10.0f);

    // 4. Synthesize crisp 2K multi-scale procedural reptilian scale-cell height field
    //    - Primary plump diamond/Voronoi reptile scales (~150x180 cells -> ~13px per scale at 2K)
    //    - Secondary fine pebbly micro-scales (~340x360 cells -> ~6px per pebble)
    //    - Organic domain warp + subtle leathery skin-fold creases
    float *h_scales = (float *)malloc(sizeof(float) * dst_px);
    float *scale_crown_mask = (float *)malloc(sizeof(float) * dst_px);

    for (int y = 0; y < dh; ++y) {
        float v = (float)y / (float)dh;
        for (int x = 0; x < dw; ++x) {
            float u = (float)x / (float)dw;
            size_t idx = (size_t)y * dw + x;

            // Gentle organic domain warp so scale rows follow natural contours instead of straight lines
            float wx = (value_noise(u * 26.0f, v * 26.0f, 101u) - 0.5f) * 0.0085f;
            float wy = (value_noise(u * 26.0f, v * 26.0f, 202u) - 0.5f) * 0.0085f;
            float uw = u + wx;
            float vw = v + wy;

            // Primary reptile scales (slightly elongated along body flow)
            float edge1, rand1;
            voronoi_scales(uw, vw, 150, 180, 701u, &edge1, &rand1);
            // Plump domed scale profile with crisp narrow crevice between scales
            float dome1 = powf(smoothstep(0.015f, 0.32f, edge1), 0.52f);
            float scale1 = dome1 * (0.78f + 0.22f * rand1);

            // Secondary fine pebbly micro-scales / skin grain
            float edge2, rand2;
            voronoi_scales(uw * 1.0f + 0.13f, vw * 1.0f + 0.29f, 340, 360, 919u, &edge2, &rand2);
            float dome2 = powf(smoothstep(0.02f, 0.34f, edge2), 0.60f);
            float scale2 = dome2 * (0.80f + 0.20f * rand2);

            // Subtle anatomical skin-fold creases (broad leathery wrinkles across neck/limbs)
            float w_phase = (v * 52.0f) + value_noise(u * 16.0f, v * 16.0f, 303u) * 3.8f;
            float wrinkle = 0.5f + 0.5f * sinf(w_phase * 6.2831853f);
            wrinkle = powf(wrinkle, 1.8f);

            // Combine scale layers into a unified micro-relief height field [0, 1]
            float h_micro = scale1 * 0.64f + scale2 * 0.24f + wrinkle * 0.12f;
            h_scales[idx] = h_micro;

            // Crown mask (0 in deep scale crevices, 1 on raised scale crowns)
            float crown = clampf(dome1 * 0.72f + dome2 * 0.28f, 0.0f, 1.0f);
            scale_crown_mask[idx] = crown;
        }
    }

    // Light anti-aliasing pass (sigma=0.65px) on procedural scale height so Scharr normals have zero pixel stair-stepping
    float *h_scales_aa = (float *)malloc(sizeof(float) * dst_px);
    gaussian_blur(h_scales, h_scales_aa, tmp, dw, dh, 0.65f);
    free(tmp);
    free(h_scales);

    // 5. Bake Tangent-Space Normal Map + Roughness/Micro-AO Map
    //    Roughness PNG channels:
    //      R = Roughness (0.42 on raised scale crowns -> 0.82 in deep scale crevices)
    //      G = Micro-AO  (0.66 in deep scale crevices -> 1.00 on raised scale crowns)
    //      B = Roughness (copy of R for clean visual preview)
    uint8_t *norm_rgb  = (uint8_t *)malloc(dst_px * 3);
    uint8_t *rough_rgb = (uint8_t *)malloc(dst_px * 3);

    double rough_sum = 0.0, ao_sum = 0.0;
    float rough_min = 1.0f, rough_max = 0.0f;

    for (int y = 0; y < dh; ++y) {
        for (int x = 0; x < dw; ++x) {
            size_t idx = (size_t)y * dw + x;

            // Macro/osteoderm gradients from diffuse
            float gxf, gyf, gxm, gym, gxb, gyb;
            scharr_grad(d_fine,  dw, dh, x, y, &gxf, &gyf);
            scharr_grad(d_med,   dw, dh, x, y, &gxm, &gym);
            scharr_grad(d_macro, dw, dh, x, y, &gxb, &gyb);

            // Crisp 3D procedural reptile scale gradients
            float gxs, gys;
            scharr_grad(h_scales_aa, dw, dh, x, y, &gxs, &gys);

            float dx = gxf * 5.0f + gxm * 4.0f + gxb * 2.8f + gxs * 5.2f;
            float dy = gyf * 5.0f + gym * 4.0f + gyb * 2.8f + gys * 5.2f;

            // OpenGL / UE tangent-space normal: R=dX, G=dY, B=Z
            float nx = -dx;
            float ny = -dy;
            float nz = 1.0f;
            float inv_len = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            nx *= inv_len;
            ny *= inv_len;
            nz *= inv_len;

            norm_rgb[idx * 3 + 0] = (uint8_t)clampi((int)lroundf((nx * 0.5f + 0.5f) * 255.0f), 0, 255);
            norm_rgb[idx * 3 + 1] = (uint8_t)clampi((int)lroundf((ny * 0.5f + 0.5f) * 255.0f), 0, 255);
            norm_rgb[idx * 3 + 2] = (uint8_t)clampi((int)lroundf((nz * 0.5f + 0.5f) * 255.0f), 0, 255);

            // Combine procedural scale crown + diffuse local crestness
            float diff_crest = clampf(0.5f + (d_fine[idx] - d_macro[idx]) * 4.5f, 0.0f, 1.0f);
            float crown = clampf(scale_crown_mask[idx] * 0.78f + diff_crest * 0.22f, 0.0f, 1.0f);

            // Roughness: 0.42 on individual raised scale crowns, 0.84 in scale crevices
            // Breaks up broad plastic specular into sharp individual reptilian scale glints!
            float roughness = 0.84f - crown * (0.84f - 0.42f);
            roughness = clampf(roughness, 0.40f, 0.86f);

            // Micro-AO: gentle crevice darkening (0.80 in deep scale grooves -> 1.00 on crowns)
            float micro_ao = 0.80f + crown * (1.00f - 0.80f);
            micro_ao = clampf(micro_ao, 0.80f, 1.00f);

            if (roughness < rough_min) rough_min = roughness;
            if (roughness > rough_max) rough_max = roughness;
            rough_sum += roughness;
            ao_sum += micro_ao;

            uint8_t rv = (uint8_t)clampi((int)lroundf(roughness * 255.0f), 0, 255);
            uint8_t av = (uint8_t)clampi((int)lroundf(micro_ao  * 255.0f), 0, 255);
            rough_rgb[idx * 3 + 0] = rv;
            rough_rgb[idx * 3 + 1] = av;
            rough_rgb[idx * 3 + 2] = rv;
        }
    }

    char out_norm[512], out_rough[512];
    snprintf(out_norm,  sizeof(out_norm),  "%s/normal_2k.rgb",    out_dir);
    snprintf(out_rough, sizeof(out_rough), "%s/roughness_2k.rgb", out_dir);

    FILE *fn = fopen(out_norm, "wb");
    fwrite(norm_rgb, 1, dst_px * 3, fn);
    fclose(fn);

    FILE *fr = fopen(out_rough, "wb");
    fwrite(rough_rgb, 1, dst_px * 3, fr);
    fclose(fr);

    printf("BAKED_OK rough_min=%.3f rough_mean=%.3f rough_max=%.3f ao_mean=%.3f\n",
           rough_min, rough_sum / (double)dst_px, rough_max, ao_sum / (double)dst_px);

    free(h_diff); free(d_fine); free(d_med); free(d_macro);
    free(h_scales_aa); free(scale_crown_mask);
    free(norm_rgb); free(rough_rgb);
    return 0;
}
"""


def bake_pbr_maps(albedo_png: str, out_dir: str):
    """Bake 2048x2048 Normal and Roughness/Micro-AO PNGs into out_dir from albedo_png."""
    os.makedirs(out_dir, exist_ok=True)
    log(f"Reading source albedo PNG: {albedo_png}")
    sw, sh, rgb_bytes = read_png_rgb(albedo_png)
    log(f"Decoded albedo PNG: {sw}x{sh} RGB ({len(rgb_bytes)} bytes)")

    raw_in_path = os.path.join(out_dir, "albedo_src.rgb")
    with open(raw_in_path, "wb") as f:
        f.write(rgb_bytes)

    c_src_path = os.path.join(out_dir, "bake_maps.c")
    bin_path = os.path.join(out_dir, "bake_maps")
    with open(c_src_path, "w") as f:
        f.write(BAKE_C_SOURCE)

    log("Compiling 2K multi-scale Voronoi reptilian scale Normal/Roughness baker...")
    subprocess.check_call(["/usr/bin/clang", "-O3", c_src_path, "-lm", "-o", bin_path])

    dw, dh = 2048, 2048
    out_text = subprocess.check_output(
        [bin_path, raw_in_path, str(sw), str(sh), str(dw), str(dh), out_dir],
        text=True,
    ).strip()
    log(f"Baker output: {out_text}")

    norm_raw = os.path.join(out_dir, "normal_2k.rgb")
    rough_raw = os.path.join(out_dir, "roughness_2k.rgb")
    norm_png = os.path.join(out_dir, f"{NORMAL_TEX_NAME}.png")
    rough_png = os.path.join(out_dir, f"{ROUGHNESS_TEX_NAME}.png")

    with open(norm_raw, "rb") as f:
        write_png_rgb(norm_png, dw, dh, f.read())
    with open(rough_raw, "rb") as f:
        write_png_rgb(rough_png, dw, dh, f.read())

    log(f"Wrote {norm_png} ({os.path.getsize(norm_png)} bytes)")
    log(f"Wrote {rough_png} ({os.path.getsize(rough_png)} bytes)")
    return norm_png, rough_png


def import_baked_texture(png_path: str, asset_name: str, is_normal: bool) -> unreal.Texture2D:
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = DEST_PATH
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    asset_tools.import_asset_tasks([task])

    asset_path = f"{DEST_PATH}/{asset_name}"
    tex = unreal.EditorAssetLibrary.load_asset(asset_path)
    if not tex:
        unreal.log_error(f"[ImportIndoraptor] Failed to import texture {asset_path}")
        return None

    if is_normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", False)

    unreal.EditorAssetLibrary.save_asset(asset_path, only_if_is_dirty=False)
    log(
        f"Imported & configured {tex.get_path_name()} "
        f"(compression={tex.get_editor_property('compression_settings')}, srgb={tex.get_editor_property('srgb')})"
    )
    return tex


def create_body_pbr_material(
    mat_name: str,
    albedo_tex: unreal.Texture2D,
    normal_tex: unreal.Texture2D,
    roughness_tex: unreal.Texture2D,
) -> unreal.Material:
    mat_path = f"{DEST_PATH}/{mat_name}"
    mel = unreal.MaterialEditingLibrary

    # Never call delete_all_material_expressions on an existing material in UE 5.9 (!IsRooted() hazard).
    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        mat = unreal.EditorAssetLibrary.load_asset(mat_path)
        if mat:
            log(f"Loaded existing PBR material: {mat.get_path_name()}")
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, DEST_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        unreal.log_error(f"[ImportIndoraptor] Failed to create material {mat_path}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", True)

    # Shared Roughness / Micro-AO texture sample (R = Roughness 0.42..0.84, G = Scale Crevice Micro-AO 0.80..1.00)
    rough_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -680, 40)
    rough_node.set_editor_property("texture", roughness_tex)
    rough_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    # 1. BaseColor: True vivid Indoraptor albedo (deep dark-brown/charcoal hide, vivid golden-yellow/amber flank & tail
    #    stripes, pale inner mouth). Boost chroma by 1.35x (Desaturation fraction = -0.35), scale brightness by 1.15,
    #    and multiply by gentle scale-crevice micro-AO (rough_node.G in 0.80..1.00).
    albedo_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -740, -260)
    albedo_node.set_editor_property("texture", albedo_tex)
    albedo_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    desat_frac = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -560, -120)
    desat_frac.set_editor_property("r", -0.35)

    albedo_desat = mel.create_material_expression(mat, unreal.MaterialExpressionDesaturation, -420, -240)
    ok_desat_in = mel.connect_material_expressions(albedo_node, "RGB", albedo_desat, "")
    ok_desat_fr = mel.connect_material_expressions(desat_frac, "", albedo_desat, "Fraction")
    log(f"Desaturation pins connected: Input={ok_desat_in}, Fraction={ok_desat_fr}")

    albedo_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, -100)
    albedo_scale.set_editor_property("r", 1.15)

    albedo_scaled = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, -200)
    mel.connect_material_expressions(albedo_desat, "", albedo_scaled, "A")
    mel.connect_material_expressions(albedo_scale, "", albedo_scaled, "B")

    albedo_ao = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -80, -180)
    mel.connect_material_expressions(albedo_scaled, "", albedo_ao, "A")
    mel.connect_material_expressions(rough_node, "G", albedo_ao, "B")
    ok_bc = mel.connect_material_property(albedo_ao, "", unreal.MaterialProperty.MP_BASE_COLOR)

    # 2. Normal Map: Real baked 2K Voronoi-scale + macro Scharr Normal Map boosted by (1.9, 1.9, 1.0) -> Normalize
    normal_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -680, 280)
    normal_node.set_editor_property("texture", normal_tex)
    normal_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    normal_boost = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -680, 500)
    normal_boost.set_editor_property("constant", unreal.LinearColor(1.9, 1.9, 1.0, 1.0))

    normal_mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -380, 340)
    mel.connect_material_expressions(normal_node, "RGB", normal_mul, "A")
    mel.connect_material_expressions(normal_boost, "", normal_mul, "B")

    normal_norm = mel.create_material_expression(mat, unreal.MaterialExpressionNormalize, -160, 340)
    mel.connect_material_expressions(normal_mul, "", normal_norm, "VectorInput")
    ok_norm = mel.connect_material_property(normal_norm, "", unreal.MaterialProperty.MP_NORMAL)

    # 3. Roughness Map: R channel (0.42 raised scale crowns -> 0.84 matte crevices)
    ok_rough = mel.connect_material_property(rough_node, "R", unreal.MaterialProperty.MP_ROUGHNESS)

    # 4. Matte-Leathery Specular (0.28) & Metallic (0.02)
    spec_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -220, -20)
    spec_node.set_editor_property("r", 0.28)
    ok_spec = mel.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

    metal_node = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -220, -90)
    metal_node.set_editor_property("r", 0.02)
    ok_metal = mel.connect_material_property(metal_node, "", unreal.MaterialProperty.MP_METALLIC)
    log(f"Material properties connected: BC={ok_bc}, Norm={ok_norm}, Rough={ok_rough}, Spec={ok_spec}, Metal={ok_metal}")

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Created & compiled PBR material: {mat.get_path_name()} (used_with_skeletal_mesh=True, two_sided=True)")
    return mat


def create_or_load_eyes_material(mat_name: str, texture: unreal.Texture2D) -> unreal.Material:
    mat_path = f"{DEST_PATH}/{mat_name}"
    mel = unreal.MaterialEditingLibrary

    if unreal.EditorAssetLibrary.does_asset_exist(mat_path):
        mat = unreal.EditorAssetLibrary.load_asset(mat_path)
        if mat:
            log(f"Loaded existing eyes material: {mat.get_path_name()}")
            return mat

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, DEST_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        unreal.log_error(f"[ImportIndoraptor] Failed to create eyes material {mat_path}")
        return None

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("two_sided", False)

    tex_node = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -620, -120)
    tex_node.set_editor_property("texture", texture)
    tex_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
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

    emissive_mult = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, -140)
    emissive_scale = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, -180)
    emissive_scale.set_editor_property("r", 2.4)
    mel.connect_material_expressions(tex_node, "RGB", emissive_mult, "A")
    mel.connect_material_expressions(emissive_scale, "", emissive_mult, "B")
    mel.connect_material_property(emissive_mult, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mel.layout_material_expressions(mat)
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_asset(mat_path, only_if_is_dirty=False)
    log(f"Created & compiled eyes material: {mat.get_path_name()}")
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
    log(f"Project dir:   {PROJECT_DIR}")
    log(f"Source GLB:    {SOURCE_GLB}")
    log(f"Source Albedo: {SOURCE_ALBEDO_PNG}")
    log(f"Dest path:     {DEST_PATH}")

    if not os.path.isfile(SOURCE_ALBEDO_PNG):
        unreal.log_error(f"[ImportIndoraptor] Source albedo PNG not found: {SOURCE_ALBEDO_PNG}")
        return

    if not unreal.EditorAssetLibrary.does_directory_exist(DEST_PATH):
        unreal.EditorAssetLibrary.make_directory(DEST_PATH)

    # 1. Import GLB if skeletal meshes or albedo texture do not exist yet
    if not unreal.EditorAssetLibrary.does_asset_exist(BODY_MESH_PATH) or not unreal.EditorAssetLibrary.does_asset_exist(ALBEDO_TEX_PATH):
        if not os.path.isfile(SOURCE_GLB):
            unreal.log_error(f"[ImportIndoraptor] Source GLB not found: {SOURCE_GLB}")
            return
        task = unreal.AssetImportTask()
        task.filename = SOURCE_GLB
        task.destination_path = DEST_PATH
        task.automated = True
        task.replace_existing = True
        task.replace_existing_settings = True
        task.save = True
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    albedo_tex = unreal.EditorAssetLibrary.load_asset(ALBEDO_TEX_PATH)
    if not albedo_tex:
        unreal.log_error(f"[ImportIndoraptor] Albedo texture not found at {ALBEDO_TEX_PATH}")
        return

    albedo_tex.set_editor_property("srgb", True)
    unreal.EditorAssetLibrary.save_asset(ALBEDO_TEX_PATH, only_if_is_dirty=False)

    # 2. Bake 2K Voronoi-scale Normal & Roughness/Micro-AO maps in /tmp/ps_indoraptor_tex/ and import into UE
    try:
        norm_png, rough_png = bake_pbr_maps(SOURCE_ALBEDO_PNG, TMP_TEX_DIR)
        normal_tex = import_baked_texture(norm_png, NORMAL_TEX_NAME, is_normal=True)
        roughness_tex = import_baked_texture(rough_png, ROUGHNESS_TEX_NAME, is_normal=False)
    finally:
        if os.path.isdir(TMP_TEX_DIR):
            shutil.rmtree(TMP_TEX_DIR, ignore_errors=True)
            log(f"Cleaned up temporary directory: {TMP_TEX_DIR}")

    if not normal_tex or not roughness_tex:
        unreal.log_error("[ImportIndoraptor] Failed to import baked Normal/Roughness textures")
        return

    # 3. Create brand-new M_Indoraptor_Body_PBR & ensure M_Indoraptor_Eyes exists
    body_mat = create_body_pbr_material(BODY_MAT_NAME, albedo_tex, normal_tex, roughness_tex)
    eyes_mat = create_or_load_eyes_material(EYES_MAT_NAME, albedo_tex)

    # 4. Assign directly to Object_178 and Object_180
    assign_material_to_skeletal_mesh(BODY_MESH_PATH, body_mat)
    assign_material_to_skeletal_mesh(EYES_MESH_PATH, eyes_mat)

    saved = unreal.EditorAssetLibrary.save_directory(DEST_PATH, only_if_is_dirty=False, recursive=True)
    log(f"save_directory({DEST_PATH}) -> {saved}")


if __name__ == "__main__":
    run_import()
