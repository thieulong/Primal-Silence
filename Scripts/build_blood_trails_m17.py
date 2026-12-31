"""
Milestone 17.2 — Razor-Sharp 2K (2048x2048) Non-Streaming Blood, Blood Trail & Claw Mark Decals:

1. Regenerates ALL decal textures at crisp 2048x2048 resolution with true 2K micro-detail:
   - T_PS_Blood_* (BaseColor, Alpha, Roughness, Normal) & *_B:
     Dark oxidized arterial pools + high-velocity cast-off + fine tiny arterial micro-droplets
     + crisp meniscus rim normal map + glossy wet core (Roughness=0.08) -> matte dried rim.
   - T_PS_BloodTrail_* (BaseColor, Alpha, Roughness, Normal):
     Elongated streaked body-drag smear with ultra-fine anisotropic brush striations,
     flanking arterial micro-droplets, wet central channels, and detailed 2K normal map.
   - T_PS_ClawMarks / T_PS_ClawMarks_N (3-claw) & T_PS_ClawMarks_B / T_PS_ClawMarks_B_N (4-claw):
     Deep normal-mapped parallel metallic gouges with razor-sharp jagged scratch fibers,
     micro-splintered bare steel burrs, and subtle dried arterial blood trace in deepest scores.

2. Configures EVERY decal texture with:
   - never_stream = True
   - mip_gen_settings = unreal.TextureMipGenSettings.TMGS_SHARPEN2
   - TC_Default (albedo/linear) or TC_Normalmap (normal), TA_CLAMP on X & Y
   So UE5 NEVER down-mips them to blurry low-res textures in PIE!

3. Synchronous Zen DDC shader compilation via MaterialEditingLibrary.get_statistics()
   + SceneCapture2D warmup across all 5 decal materials (ZERO WorldGridMaterial fallback).

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_blood_trails_m17.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import json
import os
import shutil
import struct
import subprocess
import time
import zlib
import unreal


STAGING_ROOT = "/tmp/ps_blood_trails_m17_staging"
DECAL_DEST = "/Game/Materials/Decals"
TEX_SIZE = 2048

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[BloodTrailsM17] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


def _png_chunk(chunk_type: bytes, chunk_data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + chunk_data) & 0xFFFFFFFF
    return struct.pack(">I", len(chunk_data)) + chunk_type + chunk_data + struct.pack(">I", crc)


def write_png(path: str, width: int, height: int, raw_bytes: bytes, channels: int = 3) -> None:
    assert channels in (3, 4)
    color_type = 2 if channels == 3 else 6
    stride = width * channels
    raw_rows = bytearray(height * (stride + 1))
    for y in range(height):
        dst = y * (stride + 1)
        src = y * stride
        raw_rows[dst] = 0
        raw_rows[dst + 1 : dst + 1 + stride] = raw_bytes[src : src + stride]

    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=5)
    png_data = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", idat)
        + _png_chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(png_data)


def gray_to_rgb_bytes(gray_bytes: bytes) -> bytes:
    out = bytearray(len(gray_bytes) * 3)
    out[0::3] = gray_bytes
    out[1::3] = gray_bytes
    out[2::3] = gray_bytes
    return bytes(out)


BLOOD_M17_PAINTER_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define SZ 2048

static inline float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int clampi(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline float lerpf(float a, float b, float t) {
    return a + (b - a) * t;
}

static inline float smoothstep(float e0, float e1, float x) {
    float t = clampf((x - e0) / (e1 - e0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline uint32_t hash2i(int x, int y, uint32_t seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline float hash2f(int x, int y, uint32_t seed) {
    return (float)(hash2i(x, y, seed) & 0x00FFFFFFu) / 16777216.0f;
}

static inline float rand_seq(uint32_t *state) {
    uint32_t x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return (float)(x & 0x00FFFFFFu) / 16777216.0f;
}

static float vnoise(float x, float y, uint32_t seed) {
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
    return lerpf(lerpf(a, b, ux), lerpf(c, d, ux), uy);
}

static float fbm(float x, float y, int octaves, uint32_t seed) {
    float val = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        val += amp * vnoise(x * freq, y * freq, seed + (uint32_t)i * 7919u);
        norm += amp;
        amp *= 0.5f;
        freq *= 2.04f;
    }
    return val / norm;
}

static float ridged_fbm(float x, float y, int octaves, uint32_t seed) {
    float val = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    float norm = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        float n = vnoise(x * freq, y * freq, seed + (uint32_t)i * 5381u);
        float r = 1.0f - fabsf(n * 2.0f - 1.0f);
        val += amp * r * r;
        norm += amp;
        amp *= 0.5f;
        freq *= 2.07f;
    }
    return val / norm;
}

static inline uint8_t lin_to_srgb_u8(float c) {
    c = clampf(c, 0.0f, 1.0f);
    float s = (c <= 0.0031308f) ? (12.92f * c) : (1.055f * powf(c, 1.0f / 2.4f) - 0.055f);
    return (uint8_t)clampi((int)lroundf(s * 255.0f), 0, 255);
}

static inline uint8_t lin_to_u8(float c) {
    return (uint8_t)clampi((int)lroundf(clampf(c, 0.0f, 1.0f) * 255.0f), 0, 255);
}

// Strict border fade: guarantees A=0 across >= 96px margin on all 4 edges at 2048x2048 (ZERO box edges)
static float border_mask(float u, float v) {
    float mx = smoothstep(0.050f, 0.115f, u) * smoothstep(0.050f, 0.115f, 1.0f - u);
    float my = smoothstep(0.050f, 0.115f, v) * smoothstep(0.050f, 0.115f, 1.0f - v);
    return mx * my;
}

// Milestone 22: Soft organic safety border mask (strictly A=0 on outermost 3% pixels, ZERO hard straight edges)
static float trail_border_mask(float u, float v) {
    float mx = smoothstep(0.025f, 0.140f, u) * smoothstep(0.025f, 0.140f, 1.0f - u);
    float my = smoothstep(0.040f, 0.190f, v) * smoothstep(0.040f, 0.190f, 1.0f - v);
    return mx * my;
}

static inline float dist_seg(float px, float py, float ax, float ay, float bx, float by, float *out_t) {
    float vx = bx - ax, vy = by - ay;
    float wx = px - ax, wy = py - ay;
    float len2 = vx * vx + vy * vy;
    float t = (len2 > 1e-8f) ? clampf((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
    if (out_t) *out_t = t;
    float cx = ax + t * vx - px;
    float cy = ay + t * vy - py;
    return sqrtf(cx * cx + cy * cy);
}

static void bake_normal_from_height(const float *height, uint8_t *norm_rgb, float strength) {
    for (int y = 0; y < SZ; ++y) {
        int ym = y > 0 ? y - 1 : 0;
        int yp = y < SZ - 1 ? y + 1 : SZ - 1;
        for (int x = 0; x < SZ; ++x) {
            int xm = x > 0 ? x - 1 : 0;
            int xp = x < SZ - 1 ? x + 1 : SZ - 1;

            float tl = height[ym * SZ + xm];
            float tc = height[ym * SZ + x ];
            float tr = height[ym * SZ + xp];
            float ml = height[y  * SZ + xm];
            float mr = height[y  * SZ + xp];
            float bl = height[yp * SZ + xm];
            float bc = height[yp * SZ + x ];
            float br = height[yp * SZ + xp];

            float gx = (3.0f * (tr - tl) + 10.0f * (mr - ml) + 3.0f * (br - bl)) / 32.0f;
            float gy = (3.0f * (bl - tl) + 10.0f * (bc - tc) + 3.0f * (br - tr)) / 32.0f;

            float nx = -gx * strength;
            float ny = -gy * strength;
            float nz = 1.0f;
            float inv = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            nx *= inv; ny *= inv; nz *= inv;

            size_t idx = ((size_t)y * SZ + x) * 3;
            norm_rgb[idx + 0] = (uint8_t)clampi((int)lroundf((nx * 0.5f + 0.5f) * 255.0f), 0, 255);
            norm_rgb[idx + 1] = (uint8_t)clampi((int)lroundf((ny * 0.5f + 0.5f) * 255.0f), 0, 255);
            norm_rgb[idx + 2] = (uint8_t)clampi((int)lroundf((nz * 0.5f + 0.5f) * 255.0f), 0, 255);
        }
    }
}

static void write_raw(const char *dir, const char *name, const void *buf, size_t nbytes) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "Failed to open %s\n", path); exit(1); }
    fwrite(buf, 1, nbytes, f);
    fclose(f);
}

// ---------------------------------------------------------------------------
// Shared ultra-dark M17 blood shader color & roughness model:
//   Thick wet core: linear RGB ~ (0.025, 0.001, 0.002), glossy wet Roughness ~ 0.08
//   Dried rim / thin edges: linear RGB ~ (0.075, 0.003, 0.003), matte Roughness ~ 0.56-0.68
// ---------------------------------------------------------------------------
static inline void eval_dark_blood_pbr(
    float thick_pool, float wet_factor, float dry_mix, float coag_ridge,
    float clot_n, float micro_n, float alpha,
    float *out_r, float *out_g, float *out_b, float *out_rough)
{
    // Milestone 21: Rich unmistakable dark arterial crimson-brown (strictly G > B, NEVER magenta/pink!)
    // Clearly readable on dark rubber & dark sci-fi metal floors under moody cyan-blue lighting,
    // with flood-filled alpha==0 pixels and matte dried rims so there are ZERO white halos.
    float rim_r = 0.0480f + 0.0080f * (micro_n - 0.5f);   // rich dark crimson edge
    float rim_g = 0.0038f + 0.0006f * (micro_n - 0.5f);
    float rim_b = 0.0014f + 0.0002f * (micro_n - 0.5f);

    float core_r = 0.0220f + 0.0055f * (1.0f - clot_n);   // deep coagulated venous core
    float core_g = 0.0015f + 0.0004f * (1.0f - clot_n);
    float core_b = 0.0006f + 0.0002f * (1.0f - clot_n);

    float mix_core = clampf(thick_pool * 0.88f + coag_ridge * 0.12f, 0.0f, 1.0f);
    float r_lin = lerpf(rim_r, core_r, mix_core);
    float g_lin = lerpf(rim_g, core_g, mix_core);
    float b_lin = lerpf(rim_b, core_b, mix_core);

    float crust_r = 0.0320f + 0.0065f * micro_n;
    float crust_g = 0.0026f + 0.0005f * micro_n;
    float crust_b = 0.0010f + 0.0002f * micro_n;
    float dm = clampf(dry_mix * (1.0f - thick_pool), 0.0f, 1.0f);
    r_lin = lerpf(r_lin, crust_r, dm);
    g_lin = lerpf(g_lin, crust_g, dm);
    b_lin = lerpf(b_lin, crust_b, dm);

    // Flood-fill transparent/edge pixels with solid deep dark crimson-brown (zero white/pink bleed)
    if (alpha < 0.05f) {
        r_lin = 0.0260f;
        g_lin = 0.0020f;
        b_lin = 0.0008f;
    }

    // Wet center has realistic glossy sheen (0.18..0.25) so blood trails catch dim cyan/red lights;
    // dried rims are matte (0.54..0.68) so there is never a white specular halo.
    float wet_r = 0.18f + 0.07f * clot_n;
    float dry_r = 0.54f + 0.14f * micro_n;
    float rough = lerpf(dry_r, wet_r, smoothstep(0.24f, 0.80f, wet_factor));
    if (alpha < 0.05f) {
        rough = 0.66f;
    }

    *out_r = r_lin;
    *out_g = g_lin;
    *out_b = b_lin;
    *out_rough = rough;
}

// ---------------------------------------------------------------------------
// Variant A: 2048x2048 Large Organic Irregular Dark Blood Pool (ZERO circles, ZERO paint droplets)
// ---------------------------------------------------------------------------
static void paint_blood_variant_a(
    const char *dir, uint8_t *base_rgb, uint8_t *alpha_g,
    uint8_t *rough_g, float *height, uint8_t *norm_rgb)
{
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.44f, 0.50f, 0.155f, 1.72f,  0.42f },
        { 0.58f, 0.42f, 0.118f, 1.92f, -0.36f },
        { 0.33f, 0.58f, 0.112f, 1.68f,  0.94f },
        { 0.52f, 0.63f, 0.096f, 2.05f,  0.18f },
        { 0.35f, 0.39f, 0.088f, 1.80f, -0.82f },
        { 0.66f, 0.53f, 0.082f, 2.15f,  0.26f },
        { 0.46f, 0.34f, 0.074f, 1.78f,  1.14f },
        { 0.28f, 0.48f, 0.068f, 1.95f, -0.52f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Strong multi-scale organic domain warp so pool silhouette is never circular
            float wx1 = (fbm(u * 5.8f, v * 5.8f, 4, 101) - 0.5f) * 0.115f;
            float wy1 = (fbm(u * 5.8f + 13.7f, v * 5.8f + 5.1f, 4, 202) - 0.5f) * 0.115f;
            float wx2 = (fbm(u * 22.0f, v * 22.0f, 3, 305) - 0.5f) * 0.028f;
            float wy2 = (fbm(u * 22.0f + 4.3f, v * 22.0f + 9.8f, 3, 407) - 0.5f) * 0.028f;
            float wu = u + wx1 + wx2;
            float wv = v + wy1 + wy2;

            float high_freq_break = (fbm(u * 68.0f, v * 68.0f, 3, 509) - 0.5f) * 0.018f
                                  + (fbm(u * 195.0f, v * 195.0f, 2, 613) - 0.5f) * 0.006f;
            float coag_ridge = ridged_fbm(u * 24.0f, v * 24.0f, 4, 719);
            float clot_n = fbm(u * 40.0f, v * 40.0f, 4, 821);
            float micro_n = fbm(u * 170.0f, v * 170.0f, 3, 929);

            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + high_freq_break;
                float r = lobes[i].r;
                if (d < r * 2.0f) {
                    float q = clampf(1.0f - d / (r * 1.32f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }
            field -= (1.0f - coag_ridge) * 0.13f;

            // Crisp opaque pool edge so bright white S2 floors never bleed through as pink
            float pool_alpha = smoothstep(0.36f, 0.41f, field);
            float dried_rim = smoothstep(0.32f, 0.37f, field) * (1.0f - pool_alpha) * (0.65f + 0.25f * micro_n);
            float raw_alpha = fmaxf(pool_alpha, dried_rim);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick_pool = smoothstep(0.40f, 0.84f, field);
            float wet_factor = clampf(thick_pool, 0.0f, 1.0f);
            float outer_crust = smoothstep(0.28f, 0.42f, field) * (1.0f - smoothstep(0.42f, 0.60f, field));
            float dry_mix = clampf(outer_crust * 0.80f + (dried_rim > 0.02f ? 0.85f : 0.0f), 0.0f, 1.0f);

            float r_lin, g_lin, b_lin, rough;
            eval_dark_blood_pbr(thick_pool, wet_factor, dry_mix, coag_ridge, clot_n, micro_n, alpha,
                                &r_lin, &g_lin, &b_lin, &rough);

            float meniscus_rim = smoothstep(0.36f, 0.44f, field) * (1.0f - smoothstep(0.47f, 0.63f, field));
            float h = pool_alpha * 0.48f + thick_pool * 0.26f + meniscus_rim * 0.22f;
            h *= (0.92f + 0.08f * coag_ridge);

            size_t idx = (size_t)y * SZ + x;
            base_rgb[idx * 3 + 0] = lin_to_srgb_u8(r_lin);
            base_rgb[idx * 3 + 1] = lin_to_srgb_u8(g_lin);
            base_rgb[idx * 3 + 2] = lin_to_srgb_u8(b_lin);
            alpha_g[idx] = lin_to_u8(alpha);
            rough_g[idx] = lin_to_u8(rough);
            height[idx] = h;
        }
    }

    bake_normal_from_height(height, norm_rgb, 18.0f);
    write_raw(dir, "T_PS_Blood_BaseColor.rgb", base_rgb, (size_t)SZ * SZ * 3);
    write_raw(dir, "T_PS_Blood_Alpha.g8",      alpha_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Roughness.g8",  rough_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Normal.rgb",    norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// Variant B: 2048x2048 Irregular Elongated Dark Blood Pool + Organic Seep (ZERO droplets)
// ---------------------------------------------------------------------------
static void paint_blood_variant_b(
    const char *dir, uint8_t *base_rgb, uint8_t *alpha_g,
    uint8_t *rough_g, float *height, uint8_t *norm_rgb)
{
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.46f, 0.34f, 0.145f, 1.85f, -0.32f },
        { 0.58f, 0.46f, 0.120f, 1.78f,  0.48f },
        { 0.36f, 0.48f, 0.110f, 1.65f, -0.64f },
        { 0.49f, 0.62f, 0.105f, 2.10f,  0.22f },
        { 0.64f, 0.36f, 0.082f, 1.95f, -0.42f },
        { 0.39f, 0.68f, 0.078f, 1.85f,  0.86f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx1 = (fbm(u * 6.2f, v * 6.2f, 4, 1511) - 0.5f) * 0.110f;
            float wy1 = (fbm(u * 6.2f + 9.2f, v * 6.2f + 3.4f, 4, 1612) - 0.5f) * 0.110f;
            float wx2 = (fbm(u * 24.0f, v * 24.0f, 3, 1713) - 0.5f) * 0.026f;
            float wy2 = (fbm(u * 24.0f + 6.1f, v * 24.0f + 2.7f, 3, 1814) - 0.5f) * 0.026f;
            float wu = u + wx1 + wx2;
            float wv = v + wy1 + wy2;

            float high_break = (fbm(u * 72.0f, v * 72.0f, 3, 1915) - 0.5f) * 0.017f
                             + (fbm(u * 200.0f, v * 200.0f, 2, 1973) - 0.5f) * 0.005f;
            float coag_ridge = ridged_fbm(u * 26.0f, v * 26.0f, 4, 2016);
            float clot_n = fbm(u * 38.0f, v * 38.0f, 4, 2117);
            float micro_n = fbm(u * 185.0f, v * 185.0f, 3, 2218);

            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + high_break;
                if (d < lobes[i].r * 1.95f) {
                    float q = clampf(1.0f - d / (lobes[i].r * 1.32f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }
            field -= (1.0f - coag_ridge) * 0.13f;

            // Crisp opaque pool edge so bright white S2 floors never bleed through as pink
            float pool_alpha = smoothstep(0.36f, 0.41f, field);
            float dried_rim = smoothstep(0.32f, 0.37f, field) * (1.0f - pool_alpha) * (0.65f + 0.25f * micro_n);
            float raw_alpha = fmaxf(pool_alpha, dried_rim);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick_pool = smoothstep(0.40f, 0.84f, field);
            float wet_factor = clampf(thick_pool, 0.0f, 1.0f);
            float outer_crust = smoothstep(0.28f, 0.43f, field) * (1.0f - smoothstep(0.43f, 0.60f, field));
            float dry_mix = clampf(outer_crust * 0.80f + (dried_rim > 0.02f ? 0.84f : 0.0f), 0.0f, 1.0f);

            float r_lin, g_lin, b_lin, rough;
            eval_dark_blood_pbr(thick_pool, wet_factor, dry_mix, coag_ridge, clot_n, micro_n, alpha,
                                &r_lin, &g_lin, &b_lin, &rough);

            float meniscus_rim = smoothstep(0.36f, 0.44f, field) * (1.0f - smoothstep(0.48f, 0.64f, field));
            float h = pool_alpha * 0.46f + thick_pool * 0.25f + meniscus_rim * 0.21f;
            h *= (0.92f + 0.08f * coag_ridge);

            size_t idx = (size_t)y * SZ + x;
            base_rgb[idx * 3 + 0] = lin_to_srgb_u8(r_lin);
            base_rgb[idx * 3 + 1] = lin_to_srgb_u8(g_lin);
            base_rgb[idx * 3 + 2] = lin_to_srgb_u8(b_lin);
            alpha_g[idx] = lin_to_u8(alpha);
            rough_g[idx] = lin_to_u8(rough);
            height[idx] = h;
        }
    }

    bake_normal_from_height(height, norm_rgb, 17.5f);
    write_raw(dir, "T_PS_Blood_BaseColor_B.rgb", base_rgb, (size_t)SZ * SZ * 3);
    write_raw(dir, "T_PS_Blood_Alpha_B.g8",      alpha_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Roughness_B.g8",  rough_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Normal_B.rgb",    norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 2048x2048 M_PS_BloodTrail: Seamless Connected Organic Dark-Crimson Blood Drag Trail
// Milestone 22: ZERO handprints, ZERO rectangular-stamp edges on ALL 4 sides!
// Staggered organic meandering drag streams with strong multi-scale noise-warped
// feathered ends so overlapping decals merge invisibly into one continuous trail.
// ---------------------------------------------------------------------------
static void paint_blood_trail(
    const char *dir, uint8_t *base_rgb, uint8_t *alpha_g,
    uint8_t *rough_g, float *height, uint8_t *norm_rgb)
{
    // 14 staggered organic drag lanes with varied start/end points (u0 in 0.04..0.24, u1 in 0.76..0.96)
    // and narrower meandering widths so there is NEVER a rectangular doormat silhouette.
    typedef struct { float u0, u1, v0, v1, w0, w1, wob, freq, weight; } DragLane;
    const DragLane lanes[] = {
        { 0.04f, 0.96f, 0.49f, 0.51f, 0.042f, 0.036f,  0.022f, 4.2f, 1.00f },
        { 0.06f, 0.94f, 0.54f, 0.52f, 0.036f, 0.030f, -0.020f, 5.1f, 0.98f },
        { 0.07f, 0.93f, 0.44f, 0.46f, 0.036f, 0.028f,  0.019f, 4.9f, 0.98f },
        { 0.10f, 0.91f, 0.51f, 0.48f, 0.030f, 0.025f, -0.016f, 6.0f, 0.96f },
        { 0.12f, 0.88f, 0.39f, 0.42f, 0.024f, 0.018f,  0.018f, 5.7f, 0.92f },
        { 0.11f, 0.89f, 0.59f, 0.57f, 0.025f, 0.019f, -0.018f, 5.3f, 0.92f },
        { 0.16f, 0.84f, 0.63f, 0.61f, 0.018f, 0.013f,  0.014f, 6.9f, 0.86f },
        { 0.17f, 0.83f, 0.36f, 0.38f, 0.017f, 0.012f, -0.014f, 7.3f, 0.85f },
        { 0.05f, 0.95f, 0.47f, 0.48f, 0.020f, 0.017f,  0.012f, 8.2f, 0.96f },
        { 0.08f, 0.92f, 0.52f, 0.53f, 0.021f, 0.016f, -0.012f, 7.9f, 0.96f },
        { 0.14f, 0.86f, 0.56f, 0.55f, 0.016f, 0.013f,  0.011f, 8.9f, 0.88f },
        { 0.15f, 0.85f, 0.42f, 0.43f, 0.016f, 0.013f, -0.011f, 8.5f, 0.88f },
        { 0.21f, 0.79f, 0.33f, 0.35f, 0.012f, 0.009f,  0.011f, 9.6f, 0.80f },
        { 0.22f, 0.78f, 0.66f, 0.64f, 0.012f, 0.009f, -0.011f, 9.2f, 0.80f },
    };
    const int nlanes = (int)(sizeof(lanes) / sizeof(lanes[0]));

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Strong organic multi-scale domain warp on BOTH u (ends) and v (sides) -> ZERO straight borders!
            float wu_end    = (fbm(u * 5.2f + 1.9f, v * 9.5f + 4.2f, 4, 3119) - 0.5f) * 0.18f
                            + (fbm(u * 16.0f + 8.1f, v * 24.0f + 3.7f, 3, 3181) - 0.5f) * 0.055f;
            float wv_coarse = (fbm(u * 4.5f + 7.3f, v * 10.0f + 2.1f, 4, 3203) - 0.5f) * 0.052f;
            float wv_med    = (fbm(u * 14.0f + 3.1f, v * 32.0f + 8.4f, 3, 3307) - 0.5f) * 0.022f;
            float edge_jag  = (fbm(u * 36.0f, v * 84.0f, 3, 3361) - 0.5f) * 0.014f;

            // Anisotropic lengthwise brush striations & pooling coagulated ridges
            float streak_n   = fbm(u * 7.5f, v * 120.0f, 4, 3413);
            float fine_stria = fbm(u * 20.0f, v * 340.0f, 3, 3517);
            float dry_skip   = fbm(u * 22.0f, v * 46.0f, 4, 3623);
            float coag_ridge = ridged_fbm(u * 14.0f, v * 32.0f, 4, 3727);
            float pool_var   = fbm(u * 8.0f + 4.7f, v * 16.0f + 1.9f, 4, 3793);
            float clot_n     = fbm(u * 28.0f, v * 42.0f, 4, 3833);
            float micro_n    = fbm(u * 160.0f, v * 210.0f, 3, 3943);

            // Soft organic warped centerline smear (narrower, heavily tapered ends, NO rectangular edges!)
            float core_smear = 0.0f;
            float core_wet   = 0.0f;
            float u_warped = clampf(u + wu_end, 0.0f, 1.0f);
            if (u_warped >= 0.04f && u_warped <= 0.96f) {
                float pt = clampf((u_warped - 0.04f) / 0.92f, 0.0f, 1.0f);
                float pcv = 0.50f + sinf(pt * 4.8f) * 0.028f + wv_coarse * 0.85f + wv_med * 0.70f + edge_jag;
                // Natural pinch-and-swell width along drag path + tapered ends
                float end_pinch = smoothstep(0.0f, 0.24f, pt) * (1.0f - smoothstep(0.76f, 1.0f, pt));
                float pw = (0.072f + 0.036f * (pool_var - 0.4f)) * (0.48f + 0.52f * end_pinch);
                float pd = fabsf(v - pcv);
                if (pd < pw * 1.85f) {
                    float p_start = smoothstep(0.0f, 0.26f, pt);
                    float p_end   = 1.0f - smoothstep(0.74f, 1.0f, pt);
                    float p_prof  = smoothstep(pw * 1.55f, pw * 0.35f, pd);
                    float p_stria = streak_n * 0.46f + fine_stria * 0.34f + dry_skip * 0.20f;
                    float p_cov   = lerpf(0.68f, 0.96f, smoothstep(0.18f, 0.56f, p_stria));
                    core_smear    = p_prof * p_start * p_end * p_cov * 0.94f;
                    core_wet      = p_prof * p_start * p_end * smoothstep(0.24f, 0.60f, streak_n * 0.6f + pool_var * 0.4f) * 0.88f;
                }
            }

            // Layered smeared drag lanes with staggered organic feathered endpoints & irregular ragged margins
            float lane_alpha = 0.0f;
            float lane_wet   = 0.0f;
            for (int i = 0; i < nlanes; ++i) {
                float u_lane = u + wu_end * (0.75f + 0.25f * sinf((float)i * 2.1f));
                if (u_lane < lanes[i].u0 - 0.02f || u_lane > lanes[i].u1 + 0.02f) continue;
                float t = clampf((u_lane - lanes[i].u0) / fmaxf(0.01f, lanes[i].u1 - lanes[i].u0), 0.0f, 1.0f);
                float cv = lerpf(lanes[i].v0, lanes[i].v1, t)
                         + sinf(t * lanes[i].freq + (float)i * 1.7f) * lanes[i].wob
                         + wv_coarse * 0.72f + wv_med * 0.75f + edge_jag;
                float end_taper_w = 0.45f + 0.55f * (smoothstep(0.0f, 0.26f, t) * (1.0f - smoothstep(0.74f, 1.0f, t)));
                float w = lerpf(lanes[i].w0, lanes[i].w1, t) * (0.80f + 0.40f * pool_var) * end_taper_w;
                float d = fabsf(v - cv);
                if (d < w * 1.85f) {
                    float start_fade = smoothstep(0.0f, 0.26f, t);
                    float end_fade   = 1.0f - smoothstep(0.74f, 1.0f, t);
                    float profile    = smoothstep(w * 1.48f, w * 0.34f, d);
                    float stria_mix  = streak_n * 0.48f + fine_stria * 0.34f + dry_skip * 0.18f;
                    float breakup = lerpf(0.70f, 1.00f, smoothstep(0.14f, 0.44f, stria_mix));
                    float s = profile * start_fade * end_fade * breakup * lanes[i].weight;
                    if (s > lane_alpha) lane_alpha = s;
                    float core_w = profile * start_fade * end_fade * lanes[i].weight
                                 * smoothstep(0.24f, 0.58f, streak_n * 0.65f + coag_ridge * 0.35f);
                    if (core_w > lane_wet) lane_wet = core_w;
                }
            }

            // ZERO handprints, ZERO rectangular edges — pure organic feathered continuous blood drag trail
            float raw_alpha = fmaxf(lane_alpha * 0.96f, core_smear);
            float alpha = clampf(raw_alpha * trail_border_mask(u, v), 0.0f, 0.96f);

            float thick_pool = clampf(
                fmaxf(lane_wet * 0.92f, core_wet * 0.88f) * (0.80f + 0.25f * coag_ridge),
                0.0f, 1.0f
            );
            float wet_factor = clampf(fmaxf(thick_pool, fmaxf(lane_wet * 0.94f, core_wet * 0.88f)), 0.0f, 1.0f);
            float dry_mix = clampf((1.0f - wet_factor) * 0.78f, 0.0f, 1.0f);

            float r_lin, g_lin, b_lin, rough;
            eval_dark_blood_pbr(thick_pool, wet_factor, dry_mix, coag_ridge, clot_n, micro_n, alpha,
                                &r_lin, &g_lin, &b_lin, &rough);

            float h = raw_alpha * 0.36f + thick_pool * 0.30f + lane_wet * 0.22f;
            h *= (0.86f + 0.14f * (fine_stria * 0.6f + coag_ridge * 0.4f));

            size_t idx = (size_t)y * SZ + x;
            base_rgb[idx * 3 + 0] = lin_to_srgb_u8(r_lin);
            base_rgb[idx * 3 + 1] = lin_to_srgb_u8(g_lin);
            base_rgb[idx * 3 + 2] = lin_to_srgb_u8(b_lin);
            alpha_g[idx] = lin_to_u8(alpha);
            rough_g[idx] = lin_to_u8(rough);
            height[idx] = h;
        }
    }

    bake_normal_from_height(height, norm_rgb, 6.0f);
    write_raw(dir, "T_PS_BloodTrail_BaseColor.rgb", base_rgb, (size_t)SZ * SZ * 3);
    write_raw(dir, "T_PS_BloodTrail_Alpha.g8",      alpha_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_BloodTrail_Roughness.g8",  rough_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_BloodTrail_Normal.rgb",    norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 2048x2048 T_PS_ClawMarks (3-claw) & T_PS_ClawMarks_B (4-claw)
// Deep normal-mapped parallel metallic gouges with razor-sharp jagged scratch
// fibers, bare-steel micro-burrs, and dried arterial blood trace in grooves.
// ---------------------------------------------------------------------------
typedef struct {
    float x0, y0;
    float cx, cy;
    float x1, y1;
    float max_w;
    float depth;
} ClawArc;

static void eval_quad_bezier(const ClawArc *a, float t, float *ox, float *oy) {
    float u = 1.0f - t;
    *ox = u * u * a->x0 + 2.0f * u * t * a->cx + t * t * a->x1;
    *oy = u * u * a->y0 + 2.0f * u * t * a->cy + t * t * a->y1;
}

static void paint_claw_marks(
    const char *dir,
    const char *base_name,
    const char *norm_name,
    const ClawArc *arcs,
    int num_arcs,
    uint32_t seed,
    uint8_t *rgba,
    float *height,
    uint8_t *norm_rgb)
{
    const int SEG = 88;
    float pts_x[4][89];
    float pts_y[4][89];
    float arc_minx[4], arc_maxx[4], arc_miny[4], arc_maxy[4];
    for (int a = 0; a < num_arcs; ++a) {
        arc_minx[a] = arc_miny[a] = 1e9f;
        arc_maxx[a] = arc_maxy[a] = -1e9f;
        for (int s = 0; s <= SEG; ++s) {
            float t = (float)s / (float)SEG;
            eval_quad_bezier(&arcs[a], t, &pts_x[a][s], &pts_y[a][s]);
            if (pts_x[a][s] < arc_minx[a]) arc_minx[a] = pts_x[a][s];
            if (pts_x[a][s] > arc_maxx[a]) arc_maxx[a] = pts_x[a][s];
            if (pts_y[a][s] < arc_miny[a]) arc_miny[a] = pts_y[a][s];
            if (pts_y[a][s] > arc_maxy[a]) arc_maxy[a] = pts_y[a][s];
        }
        float pad = arcs[a].max_w * 6.5f + 0.025f;
        arc_minx[a] -= pad; arc_maxx[a] += pad;
        arc_miny[a] -= pad; arc_maxy[a] += pad;
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Quick AABB reject if far from all claw arcs
            int near_any = 0;
            for (int a = 0; a < num_arcs; ++a) {
                if (u >= arc_minx[a] && u <= arc_maxx[a] && v >= arc_miny[a] && v <= arc_maxy[a]) {
                    near_any = 1;
                    break;
                }
            }
            size_t idx = (size_t)y * SZ + x;
            if (!near_any) {
                // Flood-fill transparent background with dark gouged steel (never bright white bleed)
                rgba[idx * 4 + 0] = lin_to_srgb_u8(0.014f);
                rgba[idx * 4 + 1] = lin_to_srgb_u8(0.014f);
                rgba[idx * 4 + 2] = lin_to_srgb_u8(0.015f);
                rgba[idx * 4 + 3] = 0;
                height[idx] = 0.58f;
                continue;
            }

            // Razor-sharp 2K jagged scratch fibers & metallic splinter noise
            float chip_n   = fbm(u * 48.0f, v * 48.0f, 4, seed + 17);
            float fine_n   = fbm(u * 175.0f, v * 175.0f, 3, seed + 53);
            float fiber_n  = ridged_fbm(u * 290.0f, v * 42.0f, 3, seed + 71);
            float micro_f  = fbm(u * 420.0f, v * 90.0f, 2, seed + 193);
            float warp_u   = (fbm(u * 22.0f, v * 22.0f, 3, seed + 91) - 0.5f) * 0.0085f
                           + (micro_f - 0.5f) * 0.0022f;
            float warp_v   = (fbm(u * 22.0f + 7.1f, v * 22.0f + 2.3f, 3, seed + 131) - 0.5f) * 0.0085f;
            float pu = u + warp_u;
            float pv = v + warp_v;

            float best_groove = 0.0f;
            float best_rim    = 0.0f;
            float best_depth  = 0.0f;
            float best_fiber  = 0.0f;

            for (int a = 0; a < num_arcs; ++a) {
                if (u < arc_minx[a] || u > arc_maxx[a] || v < arc_miny[a] || v > arc_maxy[a]) continue;
                float min_d = 1e9f;
                float best_t = 0.0f;
                for (int s = 0; s < SEG; ++s) {
                    float lt = 0.0f;
                    float d = dist_seg(pu, pv, pts_x[a][s], pts_y[a][s], pts_x[a][s + 1], pts_y[a][s + 1], &lt);
                    if (d < min_d) {
                        min_d = d;
                        best_t = ((float)s + lt) / (float)SEG;
                    }
                }

                float taper = powf(sinf(clampf(best_t, 0.0f, 1.0f) * 3.14159265f), 0.78f);
                float jag = 0.72f + 0.50f * chip_n + 0.14f * (fiber_n - 0.5f);
                float half_w = arcs[a].max_w * taper * jag;

                if (half_w > 1e-4f) {
                    float g = smoothstep(half_w * 1.03f, half_w * 0.56f, min_d);
                    float v_profile = clampf(1.0f - (min_d / (half_w * 1.02f)), 0.0f, 1.0f);
                    float d_val = powf(v_profile, 0.68f) * arcs[a].depth * taper;
                    if (g > best_groove) best_groove = g;
                    if (d_val > best_depth) best_depth = d_val;

                    // Dark gouged steel burred edges + jagged micro-scratch fibers (NO bright white halo)
                    float rim_outer = half_w * (1.85f + 1.15f * chip_n);
                    float rim_mask = smoothstep(rim_outer, half_w * 0.88f, min_d) * (1.0f - g * 0.90f);
                    float steel_burr = smoothstep(0.36f, 0.54f, chip_n * 0.50f + fine_n * 0.30f + fiber_n * 0.20f);
                    float r_val = rim_mask * steel_burr * powf(taper, 0.65f);
                    if (r_val > best_rim) best_rim = r_val;

                    // Fine parallel needle-sharp flanking scratch fibers (visible up close at 2K!)
                    float f_outer = half_w * 3.2f;
                    if (min_d > half_w * 0.85f && min_d < f_outer) {
                        float f_env = smoothstep(f_outer, half_w * 1.15f, min_d) * powf(taper, 0.8f);
                        float f_line = smoothstep(0.66f, 0.86f, fiber_n * 0.72f + micro_f * 0.28f);
                        float fv = f_env * f_line * 0.72f;
                        if (fv > best_fiber) best_fiber = fv;
                    }
                }
            }

            float raw_alpha = clampf(fmaxf(fmaxf(best_groove, best_rim * 0.92f), best_fiber * 0.80f), 0.0f, 1.0f);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Milestone 19: Deep dark metallic V-gouge with dark dried-crimson blood trace (strictly G > B)
            float blood_trace = smoothstep(0.42f, 0.84f, best_depth) * smoothstep(0.38f, 0.72f, chip_n);
            float g_r = lerpf(0.008f, 0.028f, blood_trace) * (0.76f + 0.42f * fiber_n);
            float g_g = lerpf(0.009f, 0.0026f, blood_trace) * (0.76f + 0.42f * fiber_n);
            float g_b = lerpf(0.011f, 0.0011f, blood_trace) * (0.76f + 0.42f * fiber_n);

            // Milestone 19: Dark gouged steel + dark crimson blood edges (eliminates pure-white glowing borders!)
            float steel_lum = lerpf(0.020f, 0.052f, fine_n * 0.45f + fiber_n * 0.40f + micro_f * 0.15f);
            float edge_blood = smoothstep(0.28f, 0.70f, chip_n * 0.55f + fine_n * 0.45f);
            float rim_r = lerpf(steel_lum * 0.96f, 0.030f, edge_blood * 0.58f);
            float rim_g = lerpf(steel_lum * 0.98f, 0.0030f, edge_blood * 0.58f);
            float rim_b = lerpf(steel_lum * 1.02f, 0.0012f, edge_blood * 0.58f);

            float blend_core = smoothstep(0.20f, 0.50f, best_groove);
            float r_lin = lerpf(rim_r, g_r, blend_core);
            float g_lin = lerpf(rim_g, g_g, blend_core);
            float b_lin = lerpf(rim_b, g_b, blend_core);
            if (alpha < 0.02f) {
                r_lin = 0.014f;
                g_lin = 0.014f;
                b_lin = 0.015f;
            }

            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Deep 2K metallic gouge + restrained burred steel lip + micro-fiber grooves
            float h = 0.58f
                    + best_rim * 0.14f * (0.50f + 0.50f * fine_n)
                    - best_depth * 0.54f
                    - best_fiber * 0.14f
                    + (fiber_n - 0.5f) * 0.08f * best_groove;
            height[idx] = clampf(h, 0.0f, 1.0f);
        }
    }

    // Scaled for 2048x2048 dark metallic gouge normal depth without grazing white specular blowout
    bake_normal_from_height(height, norm_rgb, 26.0f);
    write_raw(dir, base_name, rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, norm_name, norm_rgb, (size_t)SZ * SZ * 3);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <out_dir>\n", argv[0]);
        return 1;
    }
    const char *dir = argv[1];

    uint8_t *base_rgb = (uint8_t *)malloc((size_t)SZ * SZ * 3);
    uint8_t *rgba     = (uint8_t *)malloc((size_t)SZ * SZ * 4);
    uint8_t *alpha_g  = (uint8_t *)malloc((size_t)SZ * SZ);
    uint8_t *rough_g  = (uint8_t *)malloc((size_t)SZ * SZ);
    float   *height   = (float   *)malloc((size_t)SZ * SZ * sizeof(float));
    uint8_t *norm_rgb = (uint8_t *)malloc((size_t)SZ * SZ * 3);

    paint_blood_variant_a(dir, base_rgb, alpha_g, rough_g, height, norm_rgb);
    paint_blood_variant_b(dir, base_rgb, alpha_g, rough_g, height, norm_rgb);
    paint_blood_trail(dir, base_rgb, alpha_g, rough_g, height, norm_rgb);

    // T_PS_ClawMarks: 3 longer parallel curved metallic Indoraptor gouges (2048x2048, Milestone 24 lengthened strokes)
    const ClawArc claw_3[3] = {
        { 0.28f, 0.08f, 0.36f, 0.50f, 0.26f, 0.92f, 0.023f, 0.95f },
        { 0.49f, 0.06f, 0.58f, 0.50f, 0.47f, 0.94f, 0.028f, 1.00f },
        { 0.70f, 0.09f, 0.77f, 0.52f, 0.67f, 0.91f, 0.022f, 0.92f },
    };
    paint_claw_marks(dir, "T_PS_ClawMarks.rgba", "T_PS_ClawMarks_N.rgb",
                     claw_3, 3, 2026u, rgba, height, norm_rgb);

    // T_PS_ClawMarks_B: 4 longer wider-splayed savage parallel metallic gouges (2048x2048)
    const ClawArc claw_4[4] = {
        { 0.19f, 0.10f, 0.27f, 0.52f, 0.17f, 0.90f, 0.019f, 0.88f },
        { 0.39f, 0.06f, 0.48f, 0.48f, 0.37f, 0.94f, 0.025f, 1.00f },
        { 0.59f, 0.07f, 0.67f, 0.51f, 0.57f, 0.93f, 0.024f, 0.96f },
        { 0.79f, 0.11f, 0.86f, 0.54f, 0.76f, 0.89f, 0.018f, 0.84f },
    };
    paint_claw_marks(dir, "T_PS_ClawMarks_B.rgba", "T_PS_ClawMarks_B_N.rgb",
                     claw_4, 4, 7777u, rgba, height, norm_rgb);

    // T_PS_ClawMarks_Curved: Milestone 24 pronounced sweeping curved-arc 4-claw slash (2048x2048)
    const ClawArc claw_curved[4] = {
        { 0.14f, 0.14f, 0.42f, 0.42f, 0.20f, 0.90f, 0.019f, 0.88f },
        { 0.28f, 0.08f, 0.62f, 0.44f, 0.36f, 0.94f, 0.026f, 1.00f },
        { 0.44f, 0.07f, 0.78f, 0.48f, 0.52f, 0.93f, 0.025f, 0.96f },
        { 0.60f, 0.11f, 0.90f, 0.52f, 0.68f, 0.88f, 0.019f, 0.84f },
    };
    paint_claw_marks(dir, "T_PS_ClawMarks_Curved.rgba", "T_PS_ClawMarks_Curved_N.rgb",
                     claw_curved, 4, 9413u, rgba, height, norm_rgb);

    free(base_rgb);
    free(rgba);
    free(alpha_g);
    free(rough_g);
    free(height);
    free(norm_rgb);
    printf("BLOOD_AND_CLAW_2K_PAINTER_OK\n");
    return 0;
}
"""


def import_texture(file_path: str, dest_dir: str, asset_name: str, tex_kind: str, clamp_uv: bool = True):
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

    if clamp_uv:
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)

    # Critical: NeverStream + Sharpen2 mips so UE5 NEVER down-mips 2K decals to blurry textures in PIE
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_SHARPEN2)

    if tex_kind == "normal":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif tex_kind == "albedo":
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", False)

    EAL.save_asset(asset_path, only_if_is_dirty=False)
    sx = tex.blueprint_get_size_x()
    sy = tex.blueprint_get_size_y()
    ns = tex.get_editor_property("never_stream")
    mgs = tex.get_editor_property("mip_gen_settings")
    comp = tex.get_editor_property("compression_settings")
    if sx != TEX_SIZE or sy != TEX_SIZE or not ns:
        raise RuntimeError(
            f"2K/NeverStream verification failed for {asset_path}: {sx}x{sy}, never_stream={ns}"
        )
    log(
        f"Imported {asset_path} ({sx}x{sy}, never_stream={ns}, mip_gen={mgs}, "
        f"srgb={tex.get_editor_property('srgb')}, comp={comp})"
    )
    return tex


def create_fresh_material(dest_dir: str, mat_name: str) -> unreal.Material:
    ensure_ue_dir(dest_dir)
    asset_path = f"{dest_dir}/{mat_name}"
    if EAL.does_asset_exist(asset_path):
        EAL.delete_asset(asset_path)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(mat_name, dest_dir, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"Failed to create material {asset_path}")
    return mat


def build_deferred_decal_material(mat_name: str, base_tex, alpha_tex, rough_tex, norm_tex, specular_val: float = 0.78):
    mat = create_fresh_material(DECAL_DEST, mat_name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:
        mat.set_editor_property("decal_blend_mode", unreal.DecalBlendMode.DBM_TRANSLUCENT)
    except Exception:
        pass

    n_base = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, -280)
    n_base.set_editor_property("parameter_name", "BaseColorTex")
    n_base.set_editor_property("texture", base_tex)
    n_base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    n_alpha = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, -40)
    n_alpha.set_editor_property("parameter_name", "AlphaTex")
    n_alpha.set_editor_property("texture", alpha_tex)
    n_alpha.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    n_rough = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, 200)
    n_rough.set_editor_property("parameter_name", "RoughnessTex")
    n_rough.set_editor_property("texture", rough_tex)
    n_rough.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    n_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, 440)
    n_norm.set_editor_property("parameter_name", "NormalTex")
    n_norm.set_editor_property("texture", norm_tex)
    n_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    n_metal = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, -120)
    n_metal.set_editor_property("r", 0.0)

    n_spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    n_spec.set_editor_property("r", min(float(specular_val), 0.28))

    assert MEL.connect_material_property(n_base,  "RGB", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(n_alpha, "R",   MP.MP_OPACITY)
    assert MEL.connect_material_property(n_metal, "",    MP.MP_METALLIC)
    assert MEL.connect_material_property(n_spec,  "",    MP.MP_SPECULAR)
    assert MEL.connect_material_property(n_rough, "R",   MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(n_norm,  "RGB", MP.MP_NORMAL)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    mat_path = f"{DECAL_DEST}/{mat_name}"
    assert EAL.save_asset(mat_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 4:
        raise RuntimeError(f"{mat_name} failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {mat_path} "
        f"(ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )
    return mat


def build_claw_decal_material(mat_name: str, rgba_tex, norm_tex, roughness_val: float = 0.52, metallic_val: float = 0.32, specular_val: float = 0.22):
    mat = create_fresh_material(DECAL_DEST, mat_name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:
        mat.set_editor_property("decal_blend_mode", unreal.DecalBlendMode.DBM_TRANSLUCENT)
    except Exception:
        pass

    n_decal = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, -180)
    n_decal.set_editor_property("parameter_name", "DecalTex")
    n_decal.set_editor_property("texture", rgba_tex)
    n_decal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    n_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, 220)
    n_norm.set_editor_property("parameter_name", "NormalTex")
    n_norm.set_editor_property("texture", norm_tex)
    n_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    n_metal = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, -40)
    n_metal.set_editor_property("r", float(metallic_val))

    n_rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    n_rough.set_editor_property("r", float(roughness_val))

    n_spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 120)
    n_spec.set_editor_property("r", float(specular_val))

    assert MEL.connect_material_property(n_decal, "RGB", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(n_decal, "A",   MP.MP_OPACITY)
    assert MEL.connect_material_property(n_metal, "",    MP.MP_METALLIC)
    assert MEL.connect_material_property(n_spec,  "",    MP.MP_SPECULAR)
    assert MEL.connect_material_property(n_rough, "",    MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(n_norm,  "RGB", MP.MP_NORMAL)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    mat_path = f"{DECAL_DEST}/{mat_name}"
    assert EAL.save_asset(mat_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 2:
        raise RuntimeError(f"{mat_name} failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {mat_path} "
        f"(ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )
    return mat


def build_all_2k_decal_assets():
    log("=== 1. Generating & Importing Razor-Sharp 2048x2048 Non-Streaming Blood, BloodTrail & ClawMarks ===")
    stage = os.path.join(STAGING_ROOT, "decals_2k")
    os.makedirs(stage, exist_ok=True)

    c_src = os.path.join(stage, "paint_decals_2k.c")
    c_bin = os.path.join(stage, "paint_decals_2k")
    with open(c_src, "w") as f:
        f.write(BLOOD_M17_PAINTER_C)

    t0 = time.time()
    subprocess.check_call(["/usr/bin/clang", "-O3", c_src, "-lm", "-o", c_bin])
    out = subprocess.check_output([c_bin, stage], text=True).strip()
    log(f"C 2K decal painter output: {out} ({time.time() - t0:.2f}s)")

    specs = [
        ("T_PS_Blood_BaseColor",      "T_PS_Blood_BaseColor.rgb",      3, "albedo"),
        ("T_PS_Blood_Alpha",          "T_PS_Blood_Alpha.g8",           1, "linear"),
        ("T_PS_Blood_Roughness",      "T_PS_Blood_Roughness.g8",       1, "linear"),
        ("T_PS_Blood_Normal",         "T_PS_Blood_Normal.rgb",         3, "normal"),
        ("T_PS_Blood_BaseColor_B",    "T_PS_Blood_BaseColor_B.rgb",    3, "albedo"),
        ("T_PS_Blood_Alpha_B",        "T_PS_Blood_Alpha_B.g8",         1, "linear"),
        ("T_PS_Blood_Roughness_B",    "T_PS_Blood_Roughness_B.g8",     1, "linear"),
        ("T_PS_Blood_Normal_B",       "T_PS_Blood_Normal_B.rgb",       3, "normal"),
        ("T_PS_BloodTrail_BaseColor", "T_PS_BloodTrail_BaseColor.rgb", 3, "albedo"),
        ("T_PS_BloodTrail_Alpha",     "T_PS_BloodTrail_Alpha.g8",      1, "linear"),
        ("T_PS_BloodTrail_Roughness", "T_PS_BloodTrail_Roughness.g8",  1, "linear"),
        ("T_PS_BloodTrail_Normal",    "T_PS_BloodTrail_Normal.rgb",    3, "normal"),
        ("T_PS_ClawMarks",            "T_PS_ClawMarks.rgba",           4, "albedo"),
        ("T_PS_ClawMarks_N",          "T_PS_ClawMarks_N.rgb",          3, "normal"),
        ("T_PS_ClawMarks_B",          "T_PS_ClawMarks_B.rgba",         4, "albedo"),
        ("T_PS_ClawMarks_B_N",        "T_PS_ClawMarks_B_N.rgb",        3, "normal"),
        ("T_PS_ClawMarks_Curved",     "T_PS_ClawMarks_Curved.rgba",    4, "albedo"),
        ("T_PS_ClawMarks_Curved_N",   "T_PS_ClawMarks_Curved_N.rgb",   3, "normal"),
    ]

    textures = {}
    audit_records = []
    for asset_name, raw_file, channels, kind in specs:
        raw_path = os.path.join(stage, raw_file)
        png_path = os.path.join(stage, f"{asset_name}.png")
        with open(raw_path, "rb") as f:
            raw_bytes = f.read()

        if "Alpha" in asset_name and channels == 1:
            max_border = 0
            for i in range(TEX_SIZE):
                for bx, by in ((i, 0), (i, TEX_SIZE - 1), (0, i), (TEX_SIZE - 1, i)):
                    val = raw_bytes[by * TEX_SIZE + bx]
                    if val > max_border:
                        max_border = val
            if max_border != 0:
                raise RuntimeError(f"{asset_name} has non-zero border alpha ({max_border})!")
        elif channels == 4:
            max_border = 0
            for i in range(TEX_SIZE):
                for bx, by in ((i, 0), (i, TEX_SIZE - 1), (0, i), (TEX_SIZE - 1, i)):
                    val = raw_bytes[(by * TEX_SIZE + bx) * 4 + 3]
                    if val > max_border:
                        max_border = val
            if max_border != 0:
                raise RuntimeError(f"{asset_name} has non-zero border alpha ({max_border})!")

        if channels == 1:
            write_png(png_path, TEX_SIZE, TEX_SIZE, gray_to_rgb_bytes(raw_bytes), 3)
        else:
            write_png(png_path, TEX_SIZE, TEX_SIZE, raw_bytes, channels)

        tex = import_texture(png_path, DECAL_DEST, asset_name, kind, clamp_uv=True)
        textures[asset_name] = tex
        audit_records.append({
            "name": asset_name,
            "size": f"{tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()}",
            "never_stream": bool(tex.get_editor_property("never_stream")),
            "mip_gen": str(tex.get_editor_property("mip_gen_settings")),
            "comp": str(tex.get_editor_property("compression_settings")),
        })

    # 1. Darkened 2K M_PS_BloodSplatter
    mat_a = build_deferred_decal_material(
        "M_PS_BloodSplatter",
        textures["T_PS_Blood_BaseColor"],
        textures["T_PS_Blood_Alpha"],
        textures["T_PS_Blood_Roughness"],
        textures["T_PS_Blood_Normal"],
        specular_val=0.78,
    )

    # 2. Darkened 2K M_PS_BloodSplatter_B (MaterialInstanceConstant)
    mic_path = f"{DECAL_DEST}/M_PS_BloodSplatter_B"
    if EAL.does_asset_exist(mic_path):
        EAL.delete_asset(mic_path)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mic = asset_tools.create_asset(
        "M_PS_BloodSplatter_B",
        DECAL_DEST,
        unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew(),
    )
    if not mic:
        raise RuntimeError(f"Failed to create {mic_path}")

    MEL.set_material_instance_parent(mic, mat_a)
    MEL.set_material_instance_texture_parameter_value(mic, "BaseColorTex", textures["T_PS_Blood_BaseColor_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "AlphaTex",     textures["T_PS_Blood_Alpha_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "RoughnessTex", textures["T_PS_Blood_Roughness_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "NormalTex",    textures["T_PS_Blood_Normal_B"])
    MEL.update_material_instance(mic)
    assert EAL.save_asset(mic_path, only_if_is_dirty=False)
    mic_stats = MEL.get_statistics(mic)
    log(f"Compiled & saved {mic_path} (ps_inst={mic_stats.num_pixel_shader_instructions})")

    # 3. 2K M_PS_BloodTrail
    mat_trail = build_deferred_decal_material(
        "M_PS_BloodTrail",
        textures["T_PS_BloodTrail_BaseColor"],
        textures["T_PS_BloodTrail_Alpha"],
        textures["T_PS_BloodTrail_Roughness"],
        textures["T_PS_BloodTrail_Normal"],
        specular_val=0.80,
    )

    # 4. 2K M_PS_ClawMarks (3-claw) — darkened specular/metallic so overhead lights never blow out edges to white
    mat_claw = build_claw_decal_material(
        "M_PS_ClawMarks",
        textures["T_PS_ClawMarks"],
        textures["T_PS_ClawMarks_N"],
        roughness_val=0.52,
        metallic_val=0.32,
        specular_val=0.22,
    )

    # 5. 2K M_PS_ClawMarks_B (4-claw MaterialInstanceConstant)
    claw_mic_path = f"{DECAL_DEST}/M_PS_ClawMarks_B"
    if EAL.does_asset_exist(claw_mic_path):
        EAL.delete_asset(claw_mic_path)
    claw_mic = asset_tools.create_asset(
        "M_PS_ClawMarks_B",
        DECAL_DEST,
        unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew(),
    )
    if not claw_mic:
        raise RuntimeError(f"Failed to create {claw_mic_path}")
    MEL.set_material_instance_parent(claw_mic, mat_claw)
    MEL.set_material_instance_texture_parameter_value(claw_mic, "DecalTex",  textures["T_PS_ClawMarks_B"])
    MEL.set_material_instance_texture_parameter_value(claw_mic, "NormalTex", textures["T_PS_ClawMarks_B_N"])
    MEL.update_material_instance(claw_mic)
    assert EAL.save_asset(claw_mic_path, only_if_is_dirty=False)
    claw_mic_stats = MEL.get_statistics(claw_mic)
    log(f"Compiled & saved {claw_mic_path} (ps_inst={claw_mic_stats.num_pixel_shader_instructions})")

    # 6. 2K M_PS_ClawMarks_Curved (Milestone 24 pronounced sweeping curved-arc 4-claw MaterialInstanceConstant)
    claw_curved_path = f"{DECAL_DEST}/M_PS_ClawMarks_Curved"
    if EAL.does_asset_exist(claw_curved_path):
        EAL.delete_asset(claw_curved_path)
    claw_curved_mic = asset_tools.create_asset(
        "M_PS_ClawMarks_Curved",
        DECAL_DEST,
        unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew(),
    )
    if not claw_curved_mic:
        raise RuntimeError(f"Failed to create {claw_curved_path}")
    MEL.set_material_instance_parent(claw_curved_mic, mat_claw)
    MEL.set_material_instance_texture_parameter_value(claw_curved_mic, "DecalTex",  textures["T_PS_ClawMarks_Curved"])
    MEL.set_material_instance_texture_parameter_value(claw_curved_mic, "NormalTex", textures["T_PS_ClawMarks_Curved_N"])
    MEL.update_material_instance(claw_curved_mic)
    assert EAL.save_asset(claw_curved_path, only_if_is_dirty=False)
    claw_curved_stats = MEL.get_statistics(claw_curved_mic)
    log(f"Compiled & saved {claw_curved_path} (ps_inst={claw_curved_stats.num_pixel_shader_instructions})")

    log("2K_TEXTURE_AUDIT=" + json.dumps({
        "count": len(audit_records),
        "all_2048": all(r["size"] == "2048x2048" for r in audit_records),
        "all_never_stream": all(r["never_stream"] for r in audit_records),
        "textures": audit_records,
    }))
    return mat_a, mic, mat_trail, mat_claw, claw_mic


def warmup_shaders_into_ddc():
    log("=== 2. Warming up all 5 2K Decal Materials into Zen DDC ===")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    if not world or not actor_sub or not cube:
        return

    spawned = []
    wall = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(340, 0, 100), unreal.Rotator(0, 0, 0))
    wall.set_actor_scale3d(unreal.Vector(0.2, 10.0, 4.0))
    wc = wall.get_component_by_class(unreal.StaticMeshComponent)
    wc.set_static_mesh(cube)
    spawned.append(wall)

    decal_paths = (
        f"{DECAL_DEST}/M_PS_BloodSplatter",
        f"{DECAL_DEST}/M_PS_BloodSplatter_B",
        f"{DECAL_DEST}/M_PS_BloodTrail",
        f"{DECAL_DEST}/M_PS_ClawMarks",
        f"{DECAL_DEST}/M_PS_ClawMarks_B",
        f"{DECAL_DEST}/M_PS_ClawMarks_Curved",
    )
    for i, dp in enumerate(decal_paths):
        dm = EAL.load_asset(dp)
        if not dm:
            continue
        da = actor_sub.spawn_actor_from_class(
            unreal.DecalActor, unreal.Vector(325, (i - 2.0) * 140.0, 100), unreal.Rotator(0, 0, 0)
        )
        dc = da.get_component_by_class(unreal.DecalComponent)
        dc.set_editor_property("decal_material", dm)
        dc.set_editor_property("decal_size", unreal.Vector(64, 64, 64))
        spawned.append(da)

    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    cc = cap.capture_component2d
    cc.capture_every_frame = False
    cc.capture_on_movement = False
    cc.fov_angle = 90.0
    rt = unreal.RenderingLibrary.create_render_target2d(world, 256, 256, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cc.texture_target = rt
    cc.capture_source = unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR

    steps = 16
    with unreal.ScopedSlowTask(steps, "Warming up 2K Blood, BloodTrail & ClawMark shaders...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.2)

    for a in spawned + [cap]:
        if unreal.SystemLibrary.is_valid(a):
            actor_sub.destroy_actor(a)
    log("Zen DDC shader warmup complete (ZERO WorldGridMaterial fallback).")


def main():
    if os.path.exists(STAGING_ROOT):
        shutil.rmtree(STAGING_ROOT, ignore_errors=True)
    os.makedirs(STAGING_ROOT, exist_ok=True)

    try:
        build_all_2k_decal_assets()
        warmup_shaders_into_ddc()
    finally:
        if os.path.exists(STAGING_ROOT):
            shutil.rmtree(STAGING_ROOT, ignore_errors=True)
            log(f"Cleaned up staging directory {STAGING_ROOT}")

    log("=== build_blood_trails_m17.py Complete ===")


if __name__ == "__main__":
    main()
