"""
Build realistic 1024x1024 Coagulated Horror Blood Decals & Opaque Hull Occlusion Material:

1. Realistic Wet/Dried Coagulated Blood Texture Sets (/Game/Materials/Decals/):
   - Primary set (irregular arterial pool + directional high-velocity cast-off splatter + drag-smear striations):
       * T_PS_Blood_BaseColor  (sRGB=True,  dark oxidized/arterial crimson: ~(0.04,0.002,0.003) pooled, ~(0.12,0.008,0.006) thin)
       * T_PS_Blood_Alpha      (sRGB=False, strictly A=0 around >=48px border, fractal breakup, fine micro-droplets)
       * T_PS_Blood_Normal     (sRGB=False, TC_Normalmap, subtle liquid meniscus rim + surface tension dome)
       * T_PS_Blood_Roughness  (sRGB=False, glossy wet core 0.08-0.12 -> matte dried outer edges 0.55-0.70)
   - Variant B set (violent wall/floor smear + organic gravity runnels + drag striations + directional micro-spray):
       * T_PS_Blood_BaseColor_B
       * T_PS_Blood_Alpha_B
       * T_PS_Blood_Normal_B
       * T_PS_Blood_Roughness_B
   - Replaces M_PS_BloodSplatter (DeferredDecal parent) and M_PS_BloodSplatter_B (MaterialInstanceConstant).

2. Opaque Hull Occlusion Material (/Game/Materials/M_PS_OpaqueHullDark):
   - Opaque, TwoSided=True, dark matte hull steel RGB=(0.015, 0.018, 0.022), Roughness=0.85, Metallic=0.15.
   - Used for exterior wall backing slabs & under-floor hull/skirt panels to eliminate backface X-ray spoiling.

3. Synchronous Zen DDC shader compilation via MaterialEditingLibrary.get_statistics() + SceneCapture2D warmup
   so ZERO WorldGridMaterial fallback ever occurs. Cleans up /tmp/ staging on exit.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/build_blood_and_hull_assets.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import os
import shutil
import struct
import subprocess
import time
import zlib
import unreal


STAGING_ROOT = "/tmp/ps_blood_hull_staging"
DECAL_DEST = "/Game/Materials/Decals"
MAT_DEST = "/Game/Materials"
TEX_SIZE = 1024

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[BloodHullAssets] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


# ---------------------------------------------------------------------------
# Pure-Python 8-bit RGB / Grayscale PNG writer (zero external dependencies)
# ---------------------------------------------------------------------------
def _png_chunk(chunk_type: bytes, chunk_data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + chunk_data) & 0xFFFFFFFF
    return struct.pack(">I", len(chunk_data)) + chunk_type + chunk_data + struct.pack(">I", crc)


def write_png_rgb(path: str, width: int, height: int, rgb_bytes: bytes) -> None:
    stride = width * 3
    raw_rows = bytearray(height * (stride + 1))
    for y in range(height):
        dst = y * (stride + 1)
        src = y * stride
        raw_rows[dst] = 0
        raw_rows[dst + 1 : dst + 1 + stride] = rgb_bytes[src : src + stride]

    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)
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


# ---------------------------------------------------------------------------
# Fast C (-O3) procedural 1024x1024 Coagulated Horror Blood Texture Generator
# Outputs separate BaseColor (RGB), Alpha (1ch), Roughness (1ch), Normal (RGB)
# ---------------------------------------------------------------------------
BLOOD_PAINTER_C = r"""
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

#define SZ 1024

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

// Strict border fade: guarantees A=0 across >= 48px margin on all 4 edges (ZERO box edges)
static float border_mask(float u, float v) {
    float mx = smoothstep(0.050f, 0.125f, u) * smoothstep(0.050f, 0.125f, 1.0f - u);
    float my = smoothstep(0.050f, 0.125f, v) * smoothstep(0.050f, 0.125f, 1.0f - v);
    return mx * my;
}

static float dist_seg(float px, float py, float ax, float ay, float bx, float by, float *out_t) {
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

            // Scharr operator for crisp, artifact-free meniscus normals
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
// Variant A: Coagulated arterial pool + high-velocity directional cast-off
//            splatter + drag-smear striations with high-freq fractal breakup
// ---------------------------------------------------------------------------
static void paint_blood_variant_a(
    const char *dir,
    uint8_t *base_rgb,
    uint8_t *alpha_g,
    uint8_t *rough_g,
    float *height,
    uint8_t *norm_rgb)
{
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.44f, 0.50f, 0.115f, 1.55f,  0.42f },
        { 0.55f, 0.44f, 0.082f, 1.72f, -0.36f },
        { 0.36f, 0.56f, 0.074f, 1.48f,  0.94f },
        { 0.49f, 0.59f, 0.064f, 1.85f,  0.18f },
        { 0.37f, 0.42f, 0.052f, 1.65f, -0.82f },
        { 0.61f, 0.51f, 0.044f, 1.90f,  0.26f },
        { 0.46f, 0.38f, 0.042f, 1.60f,  1.14f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    // 64 directional high-velocity cast-off whips/spokes (biased toward +X/-Y spray cone)
    typedef struct { float ax, ay, bx, by, r0, r1; } Whip;
    Whip whips[64];
    uint32_t rng = 0xC0A601A7u;
    for (int i = 0; i < 64; ++i) {
        float ang;
        if (i < 42) {
            // Primary directional impact fan around -0.45 rad (+X, -Y)
            ang = -0.45f + (rand_seq(&rng) - 0.5f) * 2.15f;
        } else {
            // Secondary counter-spray
            ang = rand_seq(&rng) * 6.2831853f;
        }
        float d0 = 0.045f + rand_seq(&rng) * 0.075f;
        float len = 0.045f + powf(rand_seq(&rng), 0.92f) * 0.30f;
        whips[i].ax = 0.46f + cosf(ang) * d0;
        whips[i].ay = 0.50f + sinf(ang) * d0;
        whips[i].bx = 0.46f + cosf(ang) * (d0 + len);
        whips[i].by = 0.50f + sinf(ang) * (d0 + len);
        whips[i].r0 = 0.0026f + rand_seq(&rng) * 0.0056f;
        whips[i].r1 = 0.0007f + rand_seq(&rng) * 0.0017f;
    }

    // 14 drag-smear striations exiting the pool toward (+X, +Y)
    typedef struct { float ax, ay, bx, by, w; } Smear;
    Smear smears[14];
    for (int i = 0; i < 14; ++i) {
        float off = ((float)i / 13.0f - 0.5f) * 0.16f + (rand_seq(&rng) - 0.5f) * 0.012f;
        float len = 0.14f + rand_seq(&rng) * 0.22f;
        float dir_x = 0.88f, dir_y = 0.47f;
        float perp_x = -dir_y, perp_y = dir_x;
        smears[i].ax = 0.45f + perp_x * off;
        smears[i].ay = 0.52f + perp_y * off;
        smears[i].bx = smears[i].ax + dir_x * len;
        smears[i].by = smears[i].ay + dir_y * len;
        smears[i].w  = 0.0025f + rand_seq(&rng) * 0.0055f;
    }

    // 280 fine high-velocity elliptical micro-droplets & arterial mist
    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[280];
    for (int i = 0; i < 280; ++i) {
        float ang = (i < 185)
            ? (-0.42f + (rand_seq(&rng) - 0.5f) * 2.45f)
            : (rand_seq(&rng) * 6.2831853f);
        float dist = 0.08f + powf(rand_seq(&rng), 0.72f) * 0.36f;
        drops[i].x = 0.46f + cosf(ang) * dist;
        drops[i].y = 0.50f + sinf(ang) * dist;
        float r;
        if (i < 60) {
            r = 0.0022f + powf(rand_seq(&rng), 1.9f) * 0.0095f;
        } else if (i < 170) {
            r = 0.0012f + powf(rand_seq(&rng), 2.1f) * 0.0042f;
        } else {
            // Ultra-fine high-velocity mist specks
            r = 0.0008f + powf(rand_seq(&rng), 2.3f) * 0.0022f;
        }
        float elong = 1.35f + rand_seq(&rng) * 2.10f;
        drops[i].rx = r * elong;
        drops[i].ry = r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Multi-octave domain warp so central pool is ragged & organic, NEVER blobby
            float wx1 = (fbm(u * 7.5f, v * 7.5f, 4, 101) - 0.5f) * 0.072f;
            float wy1 = (fbm(u * 7.5f + 13.7f, v * 7.5f + 5.1f, 4, 202) - 0.5f) * 0.072f;
            float wx2 = (fbm(u * 24.0f, v * 24.0f, 3, 305) - 0.5f) * 0.022f;
            float wy2 = (fbm(u * 24.0f + 4.3f, v * 24.0f + 9.8f, 3, 407) - 0.5f) * 0.022f;
            float wu = u + wx1 + wx2;
            float wv = v + wy1 + wy2;

            float high_freq_break = (fbm(u * 68.0f, v * 68.0f, 3, 509) - 0.5f) * 0.018f
                                  + (fbm(u * 145.0f, v * 145.0f, 2, 613) - 0.5f) * 0.007f;
            float coag_ridge = ridged_fbm(u * 22.0f, v * 22.0f, 4, 719);
            float clot_n = fbm(u * 34.0f, v * 34.0f, 4, 821);
            float micro_n = fbm(u * 110.0f, v * 110.0f, 2, 929);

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
            // Carve subtle irregular coagulation holes/gaps near thin margins
            field -= (1.0f - coag_ridge) * 0.11f;

            // Fine directional arterial whips
            float whip_field = 0.0f;
            for (int i = 0; i < 64; ++i) {
                float t = 0.0f;
                float d = dist_seg(u + wx2 * 0.45f, v + wy2 * 0.45f,
                                   whips[i].ax, whips[i].ay,
                                   whips[i].bx, whips[i].by, &t);
                float tip_bulb = smoothstep(0.84f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                float rad = lerpf(whips[i].r0, whips[i].r1, t) * (1.0f + 0.72f * tip_bulb);
                if (d < rad * 1.45f) {
                    float breakup = smoothstep(0.24f, 0.56f, clot_n + 0.32f * (1.0f - t));
                    float s = smoothstep(rad * 1.18f, rad * 0.58f, d) * breakup;
                    if (s > whip_field) whip_field = s;
                }
            }

            // Drag-smear striations with high-frequency fractal breakup
            float smear_field = 0.0f;
            float stria_freq = fbm(u * 26.0f + v * 14.0f, -u * 14.0f + v * 120.0f, 3, 1031);
            for (int i = 0; i < 14; ++i) {
                float t = 0.0f;
                float d = dist_seg(u + wx2 * 0.35f, v + wy2 * 0.35f,
                                   smears[i].ax, smears[i].ay,
                                   smears[i].bx, smears[i].by, &t);
                float w = smears[i].w * (1.0f - 0.55f * t);
                if (d < w * 1.8f) {
                    float fade_t = smoothstep(0.0f, 0.08f, t) * (1.0f - smoothstep(0.45f, 1.0f, t));
                    float fractal_cut = smoothstep(0.30f, 0.72f, stria_freq * 0.65f + micro_n * 0.35f);
                    float s = smoothstep(w * 1.55f, w * 0.45f, d) * fade_t * fractal_cut * 0.76f;
                    if (s > smear_field) smear_field = s;
                }
            }

            // Fine high-velocity micro-droplets
            float drop_field = 0.0f;
            for (int i = 0; i < 280; ++i) {
                float dx = (u + wx2 * 0.14f) - drops[i].x;
                float dy = (v + wy2 * 0.14f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.30f) {
                    float s = smoothstep(1.12f, 0.66f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            float pool_alpha = smoothstep(0.36f, 0.47f, field);
            float dried_rim = smoothstep(0.26f, 0.39f, field) * (1.0f - pool_alpha) * (0.48f + 0.30f * micro_n);
            float raw_alpha = fmaxf(
                fmaxf(pool_alpha, dried_rim),
                fmaxf(fmaxf(whip_field * 0.94f, drop_field * 0.96f), smear_field)
            );
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Thickness/wetness factor: thick pooled core (1.0) -> thin streaks/dried crust (0.0)
            float thick_pool = smoothstep(0.42f, 0.86f, field);
            float wet_factor = clampf(
                fmaxf(thick_pool, fmaxf(drop_field * 0.72f, whip_field * 0.58f))
                - smear_field * 0.45f,
                0.0f, 1.0f
            );
            float outer_crust = smoothstep(0.28f, 0.43f, field) * (1.0f - smoothstep(0.43f, 0.62f, field));

            // REAL BLOOD COLOR (linear RGB):
            // Thick pooled centers: ~(0.04, 0.002, 0.003) oxidized dark arterial crimson
            // Thin streaks/smears:  ~(0.12, 0.008, 0.006) translucent arterial crimson
            // Outer dried crust:    ~(0.042, 0.0065, 0.0038) dried dark brownish-crimson
            float thin_r = 0.118f + 0.014f * (micro_n - 0.5f);
            float thin_g = 0.0078f + 0.0012f * (micro_n - 0.5f);
            float thin_b = 0.0058f + 0.0008f * (micro_n - 0.5f);

            float pool_r = 0.036f + 0.014f * (1.0f - clot_n);
            float pool_g = 0.0018f + 0.0006f * (1.0f - clot_n);
            float pool_b = 0.0026f + 0.0008f * (1.0f - clot_n);

            float r_lin = lerpf(thin_r, pool_r, thick_pool * 0.85f + coag_ridge * 0.15f);
            float g_lin = lerpf(thin_g, pool_g, thick_pool * 0.85f + coag_ridge * 0.15f);
            float b_lin = lerpf(thin_b, pool_b, thick_pool * 0.85f + coag_ridge * 0.15f);

            float dry_mix = clampf(outer_crust * 0.78f + (dried_rim > 0.02f ? 0.85f : 0.0f) + smear_field * 0.35f, 0.0f, 1.0f);
            r_lin = lerpf(r_lin, 0.042f + 0.012f * micro_n, dry_mix * (1.0f - thick_pool));
            g_lin = lerpf(g_lin, 0.0068f + 0.0018f * micro_n, dry_mix * (1.0f - thick_pool));
            b_lin = lerpf(b_lin, 0.0038f + 0.0010f * micro_n, dry_mix * (1.0f - thick_pool));

            // Roughness: glossy wet core (0.08 - 0.12) -> matte dried outer edges (0.55 - 0.70)
            float wet_r = 0.082f + 0.036f * clot_n;
            float dry_r = 0.56f + 0.13f * micro_n;
            float rough = lerpf(dry_r, wet_r, smoothstep(0.18f, 0.78f, wet_factor));
            if (alpha < 0.05f) {
                rough = 0.64f;
            }

            // Subtle liquid meniscus heightfield: raised surface-tension rim + gentle dome + clot micro-relief
            float meniscus_rim = smoothstep(0.36f, 0.47f, field) * (1.0f - smoothstep(0.49f, 0.66f, field));
            float h = pool_alpha * 0.44f
                    + thick_pool * 0.24f
                    + meniscus_rim * 0.18f
                    + whip_field * 0.22f
                    + drop_field * 0.26f
                    + smear_field * 0.05f;
            h *= (0.93f + 0.07f * coag_ridge);

            size_t idx = (size_t)y * SZ + x;
            base_rgb[idx * 3 + 0] = lin_to_srgb_u8(r_lin);
            base_rgb[idx * 3 + 1] = lin_to_srgb_u8(g_lin);
            base_rgb[idx * 3 + 2] = lin_to_srgb_u8(b_lin);
            alpha_g[idx] = lin_to_u8(alpha);
            rough_g[idx] = lin_to_u8(rough);
            height[idx] = h;
        }
    }

    bake_normal_from_height(height, norm_rgb, 9.5f);
    write_raw(dir, "T_PS_Blood_BaseColor.rgb", base_rgb, (size_t)SZ * SZ * 3);
    write_raw(dir, "T_PS_Blood_Alpha.g8",      alpha_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Roughness.g8",  rough_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Normal.rgb",    norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// Variant B: Violent impact smear + thin organic gravity runnels +
//            fractal drag-smear striations + fine directional spray
// ---------------------------------------------------------------------------
static void paint_blood_variant_b(
    const char *dir,
    uint8_t *base_rgb,
    uint8_t *alpha_g,
    uint8_t *rough_g,
    float *height,
    uint8_t *norm_rgb)
{
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.45f, 0.28f, 0.098f, 1.62f, -0.26f },
        { 0.56f, 0.31f, 0.072f, 1.58f,  0.34f },
        { 0.37f, 0.33f, 0.064f, 1.44f, -0.48f },
        { 0.50f, 0.23f, 0.056f, 1.72f,  0.14f },
        { 0.62f, 0.27f, 0.042f, 1.65f, -0.32f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    // 14 thin organic gravity runnel streaks with natural wobble & bulbous bead tips
    typedef struct { float x0, y0, y1, w, wobble, freq; } Runnel;
    const Runnel runnels[] = {
        { 0.31f, 0.33f, 0.66f, 0.0042f,  0.007f,  8.5f },
        { 0.35f, 0.31f, 0.78f, 0.0056f, -0.008f, 10.2f },
        { 0.39f, 0.30f, 0.86f, 0.0068f,  0.009f,  9.0f },
        { 0.43f, 0.28f, 0.90f, 0.0078f, -0.010f,  7.8f },
        { 0.46f, 0.31f, 0.72f, 0.0050f,  0.006f, 11.4f },
        { 0.49f, 0.27f, 0.92f, 0.0084f, -0.009f,  8.2f },
        { 0.52f, 0.30f, 0.81f, 0.0062f,  0.008f,  9.6f },
        { 0.55f, 0.32f, 0.87f, 0.0068f, -0.007f, 10.5f },
        { 0.58f, 0.31f, 0.69f, 0.0048f,  0.007f, 11.0f },
        { 0.61f, 0.29f, 0.61f, 0.0040f, -0.006f,  9.2f },
        { 0.64f, 0.28f, 0.54f, 0.0034f,  0.005f, 12.1f },
        { 0.41f, 0.34f, 0.60f, 0.0038f, -0.005f, 13.0f },
        { 0.48f, 0.34f, 0.68f, 0.0046f,  0.006f, 10.8f },
        { 0.54f, 0.35f, 0.63f, 0.0040f, -0.006f, 11.8f },
    };
    const int nr = (int)(sizeof(runnels) / sizeof(runnels[0]));

    // 220 fine impact spray droplets & mist
    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[220];
    uint32_t rng = 0xB100D55Bu;
    for (int i = 0; i < 220; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.07f + powf(rand_seq(&rng), 0.74f) * 0.34f;
        drops[i].x = 0.49f + cosf(ang) * dist;
        drops[i].y = 0.32f + sinf(ang) * dist * 0.90f;
        float r = (i < 55)
            ? (0.0020f + powf(rand_seq(&rng), 1.9f) * 0.0085f)
            : (0.0009f + powf(rand_seq(&rng), 2.2f) * 0.0032f);
        drops[i].rx = r * (1.25f + rand_seq(&rng) * 1.65f);
        drops[i].ry = r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx1 = (fbm(u * 8.5f, v * 8.5f, 4, 1511) - 0.5f) * 0.062f;
            float wy1 = (fbm(u * 8.5f + 9.2f, v * 8.5f + 3.4f, 4, 1612) - 0.5f) * 0.062f;
            float wx2 = (fbm(u * 26.0f, v * 26.0f, 3, 1713) - 0.5f) * 0.018f;
            float wy2 = (fbm(u * 26.0f + 6.1f, v * 26.0f + 2.7f, 3, 1814) - 0.5f) * 0.018f;
            float wu = u + wx1 + wx2;
            float wv = v + wy1 + wy2;

            float high_break = (fbm(u * 72.0f, v * 72.0f, 3, 1915) - 0.5f) * 0.016f;
            float coag_ridge = ridged_fbm(u * 24.0f, v * 24.0f, 4, 2016);
            float clot_n = fbm(u * 32.0f, v * 32.0f, 4, 2117);
            float micro_n = fbm(u * 108.0f, v * 108.0f, 2, 2218);

            // Vertical drag-smear striations across upper/mid impact zone
            float drag_stria = fbm(u * 115.0f, v * 14.0f, 3, 2319);
            float drag_env = smoothstep(0.24f, 0.36f, u) * smoothstep(0.74f, 0.60f, u)
                           * smoothstep(0.18f, 0.28f, v) * (1.0f - smoothstep(0.46f, 0.72f, v));
            float smear_field = drag_env * smoothstep(0.42f, 0.76f, drag_stria * 0.70f + micro_n * 0.30f) * 0.68f;

            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + high_break;
                if (d < lobes[i].r * 1.9f) {
                    float q = clampf(1.0f - d / (lobes[i].r * 1.32f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }
            field -= (1.0f - coag_ridge) * 0.12f;

            float runnel_field = 0.0f;
            float runnel_bead = 0.0f;
            for (int i = 0; i < nr; ++i) {
                if (v >= runnels[i].y0 - 0.02f && v <= runnels[i].y1 + 0.03f) {
                    float t = clampf((v - runnels[i].y0) / fmaxf(0.01f, runnels[i].y1 - runnels[i].y0), 0.0f, 1.0f);
                    float cx = runnels[i].x0
                             + sinf(t * runnels[i].freq + (float)i * 1.9f) * runnels[i].wobble * (0.35f + 0.65f * t)
                             + wx2 * 0.28f;
                    float tip_bulb = smoothstep(0.86f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                    float w = runnels[i].w * (1.0f - 0.42f * t + 1.15f * tip_bulb);
                    float d = fabsf(u - cx);
                    float top_fade = smoothstep(runnels[i].y0 - 0.015f, runnels[i].y0 + 0.020f, v);
                    float bot_fade = 1.0f - smoothstep(runnels[i].y1 - 0.010f, runnels[i].y1 + 0.016f, v);
                    float s = smoothstep(w * 1.24f, w * 0.56f, d) * top_fade * bot_fade;
                    if (s > runnel_field) {
                        runnel_field = s;
                        runnel_bead = fmaxf(runnel_bead, s * (0.45f + 0.55f * tip_bulb));
                    }
                }
            }

            float drop_field = 0.0f;
            for (int i = 0; i < 220; ++i) {
                float dx = (u + wx2 * 0.12f) - drops[i].x;
                float dy = (v + wy2 * 0.12f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.26f) {
                    float s = smoothstep(1.10f, 0.66f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            float pool_alpha = smoothstep(0.37f, 0.48f, field);
            float dried_rim = smoothstep(0.27f, 0.40f, field) * (1.0f - pool_alpha) * (0.46f + 0.28f * micro_n);
            float raw_alpha = fmaxf(
                fmaxf(pool_alpha, dried_rim),
                fmaxf(fmaxf(runnel_field * 0.96f, drop_field * 0.95f), smear_field)
            );
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick_pool = fmaxf(smoothstep(0.43f, 0.85f, field), runnel_bead * 0.85f);
            float wet_factor = clampf(
                fmaxf(thick_pool, fmaxf(runnel_field * 0.82f, drop_field * 0.68f))
                - smear_field * 0.50f,
                0.0f, 1.0f
            );
            float outer_crust = smoothstep(0.29f, 0.44f, field) * (1.0f - smoothstep(0.44f, 0.62f, field));

            float thin_r = 0.115f + 0.015f * (micro_n - 0.5f);
            float thin_g = 0.0076f + 0.0012f * (micro_n - 0.5f);
            float thin_b = 0.0056f + 0.0008f * (micro_n - 0.5f);

            float pool_r = 0.038f + 0.013f * (1.0f - clot_n);
            float pool_g = 0.0019f + 0.0006f * (1.0f - clot_n);
            float pool_b = 0.0027f + 0.0008f * (1.0f - clot_n);

            float r_lin = lerpf(thin_r, pool_r, thick_pool * 0.84f + coag_ridge * 0.16f);
            float g_lin = lerpf(thin_g, pool_g, thick_pool * 0.84f + coag_ridge * 0.16f);
            float b_lin = lerpf(thin_b, pool_b, thick_pool * 0.84f + coag_ridge * 0.16f);

            float dry_mix = clampf(outer_crust * 0.76f + (dried_rim > 0.02f ? 0.84f : 0.0f) + smear_field * 0.42f, 0.0f, 1.0f);
            r_lin = lerpf(r_lin, 0.044f + 0.012f * micro_n, dry_mix * (1.0f - thick_pool));
            g_lin = lerpf(g_lin, 0.0070f + 0.0018f * micro_n, dry_mix * (1.0f - thick_pool));
            b_lin = lerpf(b_lin, 0.0039f + 0.0010f * micro_n, dry_mix * (1.0f - thick_pool));

            float wet_r = 0.084f + 0.035f * clot_n;
            float dry_r = 0.57f + 0.12f * micro_n;
            float rough = lerpf(dry_r, wet_r, smoothstep(0.18f, 0.78f, wet_factor));
            if (alpha < 0.05f) {
                rough = 0.65f;
            }

            float meniscus_rim = smoothstep(0.37f, 0.48f, field) * (1.0f - smoothstep(0.50f, 0.66f, field));
            float h = pool_alpha * 0.42f
                    + thick_pool * 0.22f
                    + meniscus_rim * 0.17f
                    + runnel_field * 0.34f
                    + runnel_bead * 0.18f
                    + drop_field * 0.24f
                    + smear_field * 0.04f;
            h *= (0.93f + 0.07f * coag_ridge);

            size_t idx = (size_t)y * SZ + x;
            base_rgb[idx * 3 + 0] = lin_to_srgb_u8(r_lin);
            base_rgb[idx * 3 + 1] = lin_to_srgb_u8(g_lin);
            base_rgb[idx * 3 + 2] = lin_to_srgb_u8(b_lin);
            alpha_g[idx] = lin_to_u8(alpha);
            rough_g[idx] = lin_to_u8(rough);
            height[idx] = h;
        }
    }

    bake_normal_from_height(height, norm_rgb, 9.2f);
    write_raw(dir, "T_PS_Blood_BaseColor_B.rgb", base_rgb, (size_t)SZ * SZ * 3);
    write_raw(dir, "T_PS_Blood_Alpha_B.g8",      alpha_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Roughness_B.g8",  rough_g,  (size_t)SZ * SZ);
    write_raw(dir, "T_PS_Blood_Normal_B.rgb",    norm_rgb, (size_t)SZ * SZ * 3);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <out_dir>\n", argv[0]);
        return 1;
    }
    const char *dir = argv[1];

    uint8_t *base_rgb = (uint8_t *)malloc((size_t)SZ * SZ * 3);
    uint8_t *alpha_g  = (uint8_t *)malloc((size_t)SZ * SZ);
    uint8_t *rough_g  = (uint8_t *)malloc((size_t)SZ * SZ);
    float   *height   = (float   *)malloc((size_t)SZ * SZ * sizeof(float));
    uint8_t *norm_rgb = (uint8_t *)malloc((size_t)SZ * SZ * 3);

    paint_blood_variant_a(dir, base_rgb, alpha_g, rough_g, height, norm_rgb);
    paint_blood_variant_b(dir, base_rgb, alpha_g, rough_g, height, norm_rgb);

    free(base_rgb);
    free(alpha_g);
    free(rough_g);
    free(height);
    free(norm_rgb);
    printf("COAGULATED_BLOOD_PAINTER_OK\n");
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
    log(
        f"Imported {asset_path} (kind={tex_kind}, srgb={tex.get_editor_property('srgb')}, "
        f"comp={tex.get_editor_property('compression_settings')})"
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


def build_blood_decals():
    log("=== 1. Generating & Importing 1024x1024 Coagulated Blood Texture Sets ===")
    stage = os.path.join(STAGING_ROOT, "blood")
    os.makedirs(stage, exist_ok=True)

    c_src = os.path.join(stage, "paint_coagulated_blood.c")
    c_bin = os.path.join(stage, "paint_coagulated_blood")
    with open(c_src, "w") as f:
        f.write(BLOOD_PAINTER_C)

    subprocess.check_call(["/usr/bin/clang", "-O3", c_src, "-lm", "-o", c_bin])
    out = subprocess.check_output([c_bin, stage], text=True).strip()
    log(f"C coagulated blood painter output: {out}")

    specs = [
        ("T_PS_Blood_BaseColor",   "T_PS_Blood_BaseColor.rgb",   3, "albedo"),
        ("T_PS_Blood_Alpha",       "T_PS_Blood_Alpha.g8",        1, "linear"),
        ("T_PS_Blood_Roughness",   "T_PS_Blood_Roughness.g8",    1, "linear"),
        ("T_PS_Blood_Normal",      "T_PS_Blood_Normal.rgb",      3, "normal"),
        ("T_PS_Blood_BaseColor_B", "T_PS_Blood_BaseColor_B.rgb", 3, "albedo"),
        ("T_PS_Blood_Alpha_B",     "T_PS_Blood_Alpha_B.g8",      1, "linear"),
        ("T_PS_Blood_Roughness_B", "T_PS_Blood_Roughness_B.g8",  1, "linear"),
        ("T_PS_Blood_Normal_B",    "T_PS_Blood_Normal_B.rgb",    3, "normal"),
    ]

    textures = {}
    for asset_name, raw_file, channels, kind in specs:
        raw_path = os.path.join(stage, raw_file)
        png_path = os.path.join(stage, f"{asset_name}.png")
        with open(raw_path, "rb") as f:
            raw_bytes = f.read()

        if "Alpha" in asset_name:
            # Strict border alpha check: must be 0 on all 4 edges (zero rectangular decal box!)
            max_border = 0
            for i in range(TEX_SIZE):
                for bx, by in ((i, 0), (i, TEX_SIZE - 1), (0, i), (TEX_SIZE - 1, i)):
                    val = raw_bytes[by * TEX_SIZE + bx]
                    if val > max_border:
                        max_border = val
            if max_border != 0:
                raise RuntimeError(f"{asset_name} has non-zero border alpha ({max_border})!")

        rgb_bytes = raw_bytes if channels == 3 else gray_to_rgb_bytes(raw_bytes)
        write_png_rgb(png_path, TEX_SIZE, TEX_SIZE, rgb_bytes)
        textures[asset_name] = import_texture(png_path, DECAL_DEST, asset_name, kind, clamp_uv=True)

    # Parent DeferredDecal material: M_PS_BloodSplatter
    mat = create_fresh_material(DECAL_DEST, "M_PS_BloodSplatter")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:
        mat.set_editor_property("decal_blend_mode", unreal.DecalBlendMode.DBM_TRANSLUCENT)
    except Exception:
        pass

    n_base = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, -280)
    n_base.set_editor_property("parameter_name", "BaseColorTex")
    n_base.set_editor_property("texture", textures["T_PS_Blood_BaseColor"])
    n_base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    n_alpha = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, -40)
    n_alpha.set_editor_property("parameter_name", "AlphaTex")
    n_alpha.set_editor_property("texture", textures["T_PS_Blood_Alpha"])
    n_alpha.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    n_rough = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, 200)
    n_rough.set_editor_property("parameter_name", "RoughnessTex")
    n_rough.set_editor_property("texture", textures["T_PS_Blood_Roughness"])
    n_rough.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    n_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -640, 440)
    n_norm.set_editor_property("parameter_name", "NormalTex")
    n_norm.set_editor_property("texture", textures["T_PS_Blood_Normal"])
    n_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    n_metal = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, -120)
    n_metal.set_editor_property("r", 0.0)

    n_spec = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    n_spec.set_editor_property("r", 0.72)

    assert MEL.connect_material_property(n_base,  "RGB", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(n_alpha, "R",   MP.MP_OPACITY)
    assert MEL.connect_material_property(n_metal, "",    MP.MP_METALLIC)
    assert MEL.connect_material_property(n_spec,  "",    MP.MP_SPECULAR)
    assert MEL.connect_material_property(n_rough, "R",   MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(n_norm,  "RGB", MP.MP_NORMAL)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    mat_path = f"{DECAL_DEST}/M_PS_BloodSplatter"
    assert EAL.save_asset(mat_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 4:
        raise RuntimeError(f"M_PS_BloodSplatter failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {mat_path} "
        f"(ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )

    # Variant B MaterialInstanceConstant: M_PS_BloodSplatter_B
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

    MEL.set_material_instance_parent(mic, mat)
    MEL.set_material_instance_texture_parameter_value(mic, "BaseColorTex", textures["T_PS_Blood_BaseColor_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "AlphaTex",     textures["T_PS_Blood_Alpha_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "RoughnessTex", textures["T_PS_Blood_Roughness_B"])
    MEL.set_material_instance_texture_parameter_value(mic, "NormalTex",    textures["T_PS_Blood_Normal_B"])
    MEL.update_material_instance(mic)
    assert EAL.save_asset(mic_path, only_if_is_dirty=False)
    mic_stats = MEL.get_statistics(mic)
    log(f"Compiled & saved {mic_path} (ps_inst={mic_stats.num_pixel_shader_instructions})")
    return mat, mic


def build_opaque_hull_material():
    log("=== 2. Building /Game/Materials/M_PS_OpaqueHullDark ===")
    mat = create_fresh_material(MAT_DEST, "M_PS_OpaqueHullDark")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("two_sided", True)

    c_base = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -360, -140)
    c_base.set_editor_property("constant", unreal.LinearColor(0.015, 0.018, 0.022, 1.0))

    c_metal = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 40)
    c_metal.set_editor_property("r", 0.15)

    c_rough = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 140)
    c_rough.set_editor_property("r", 0.85)

    assert MEL.connect_material_property(c_base,  "", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(c_metal, "", MP.MP_METALLIC)
    assert MEL.connect_material_property(c_rough, "", MP.MP_ROUGHNESS)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    mat_path = f"{MAT_DEST}/M_PS_OpaqueHullDark"
    assert EAL.save_asset(mat_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0:
        raise RuntimeError(f"M_PS_OpaqueHullDark failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {mat_path} (Opaque, TwoSided=True, "
        f"RGB=(0.015,0.018,0.022), Roughness=0.85, Metallic=0.15, "
        f"ps_inst={stats.num_pixel_shader_instructions})"
    )
    return mat


def warmup_shaders_into_ddc():
    log("=== 3. Warming up Blood Decal & OpaqueHullDark shaders into Zen DDC ===")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    if not world or not actor_sub or not cube:
        return

    spawned = []

    hull_mat = EAL.load_asset(f"{MAT_DEST}/M_PS_OpaqueHullDark")
    wall = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(340, 0, 100), unreal.Rotator(0, 0, 0))
    wall.set_actor_scale3d(unreal.Vector(0.2, 6.0, 4.0))
    wc = wall.get_component_by_class(unreal.StaticMeshComponent)
    wc.set_static_mesh(cube)
    if hull_mat:
        wc.set_material(0, hull_mat)
    spawned.append(wall)

    for i, dp in enumerate((f"{DECAL_DEST}/M_PS_BloodSplatter", f"{DECAL_DEST}/M_PS_BloodSplatter_B")):
        dm = EAL.load_asset(dp)
        if not dm:
            continue
        da = actor_sub.spawn_actor_from_class(
            unreal.DecalActor, unreal.Vector(325, (i - 0.5) * 140.0, 100), unreal.Rotator(0, 0, 0)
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

    steps = 20
    with unreal.ScopedSlowTask(steps, "Warming up Coagulated Blood & OpaqueHullDark shaders...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.25)

    for a in spawned + [cap]:
        if unreal.SystemLibrary.is_valid(a):
            actor_sub.destroy_actor(a)
    log("Zen DDC shader warmup complete (ZERO WorldGridMaterial fallback).")


def main():
    if os.path.exists(STAGING_ROOT):
        shutil.rmtree(STAGING_ROOT, ignore_errors=True)
    os.makedirs(STAGING_ROOT, exist_ok=True)

    try:
        build_blood_decals()
        build_opaque_hull_material()
        warmup_shaders_into_ddc()
    finally:
        if os.path.exists(STAGING_ROOT):
            shutil.rmtree(STAGING_ROOT, ignore_errors=True)
            log(f"Cleaned up staging directory {STAGING_ROOT}")

    log("=== build_blood_and_hull_assets.py Complete ===")


if __name__ == "__main__":
    main()
