"""
Organic 1024x1024 PBR Horror Deferred Decal Generator for Primal Silence (Milestone 9 - Track 2).

Generates genuinely organic, non-geometric 1024x1024 RGBA textures (with smooth feathered
organic alpha silhouettes and strictly A=0 borders) plus matching tangent-space Normal maps
using a fast compiled C (-O3) painter and a zero-dependency pure-Python PNG writer.

Imports all textures into /Game/Materials/Decals/:
  - T_Decal_BloodSplatter_A     (RGBA, sRGB=True)  + T_Decal_BloodSplatter_A_N (TC_Normalmap, sRGB=False)
  - T_Decal_BloodSplatter_B     (RGBA, sRGB=True)  + T_Decal_BloodSplatter_B_N (TC_Normalmap, sRGB=False)
  - T_Decal_BloodDrag           (RGBA, sRGB=True)  + T_Decal_BloodDrag_N       (TC_Normalmap, sRGB=False)
  - T_Decal_ClawGouge_A         (RGBA, sRGB=True)  + T_Decal_ClawGouge_A_N     (TC_Normalmap, sRGB=False)
  - T_Decal_ClawGouge_B         (RGBA, sRGB=True)  + T_Decal_ClawGouge_B_N     (TC_Normalmap, sRGB=False)

Builds compiled UE Deferred Decal Materials (MD_DEFERRED_DECAL, BLEND_TRANSLUCENT, DBM_TRANSLUCENT):
  - Master Materials (with TextureSampleParameter2D "DecalTex" + "NormalTex"):
      * /Game/Materials/Decals/M_Decal_Blood
      * /Game/Materials/Decals/M_Decal_ClawGouge
  - Dedicated Saved MaterialInstanceConstant Variants (100% map-serialized for Editor, Screenshots & PIE):
      * /Game/Materials/Decals/M_Decal_BloodSplatter_A
      * /Game/Materials/Decals/M_Decal_BloodSplatter_B
      * /Game/Materials/Decals/M_Decal_BloodDrag
      * /Game/Materials/Decals/M_Decal_ClawGouge_A
      * /Game/Materials/Decals/M_Decal_ClawGouge_B

Cleans up /tmp/ps_decal_staging/ after importing & saving.

Usage:
  /Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
    /Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/create_horror_decals.py" \
    -unattended -nop4 -nosplash
"""

import os
import shutil
import struct
import subprocess
import zlib
import unreal


STAGING_DIR = "/tmp/ps_decal_staging"
DEST_PATH = "/Game/Materials/Decals"
TEX_SIZE = 1024

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[PSDecals] {msg}")


# ---------------------------------------------------------------------------
# Pure-Python 8-bit RGB / RGBA PNG writer (zero external dependencies)
# ---------------------------------------------------------------------------
def _png_chunk(chunk_type: bytes, chunk_data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + chunk_data) & 0xFFFFFFFF
    return struct.pack(">I", len(chunk_data)) + chunk_type + chunk_data + struct.pack(">I", crc)


def write_png(path: str, width: int, height: int, pixel_bytes: bytes, channels: int) -> None:
    """Write an 8-bit non-interlaced RGB (channels=3) or RGBA (channels=4) PNG."""
    color_type = 2 if channels == 3 else 6
    stride = width * channels
    raw_rows = bytearray(height * (stride + 1))
    for y in range(height):
        dst = y * (stride + 1)
        src = y * stride
        raw_rows[dst] = 0  # Filter None
        raw_rows[dst + 1 : dst + 1 + stride] = pixel_bytes[src : src + stride]

    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    idat = zlib.compress(bytes(raw_rows), level=6)
    png_data = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", idat)
        + _png_chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(png_data)


# ---------------------------------------------------------------------------
# Fast C (-O3) procedural 1024x1024 organic decal & normal-map painter
# ---------------------------------------------------------------------------
PAINTER_C_SOURCE = r"""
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
        freq *= 2.03f;
    }
    return val / norm;
}

// Convert linear color [0..1] to sRGB byte [0..255] so UE sRGB texture decode hits exact linear targets
static inline uint8_t lin_to_srgb_u8(float c) {
    c = clampf(c, 0.0f, 1.0f);
    float s = (c <= 0.0031308f) ? (12.92f * c) : (1.055f * powf(c, 1.0f / 2.4f) - 0.055f);
    return (uint8_t)clampi((int)lroundf(s * 255.0f), 0, 255);
}

static inline uint8_t lin_to_u8(float c) {
    return (uint8_t)clampi((int)lroundf(clampf(c, 0.0f, 1.0f) * 255.0f), 0, 255);
}

// Strict border fade to guarantee A=0 across a >= 44px margin on all 4 edges (ZERO square edges!)
static float border_mask(float u, float v) {
    float mx = smoothstep(0.045f, 0.125f, u) * smoothstep(0.045f, 0.125f, 1.0f - u);
    float my = smoothstep(0.045f, 0.125f, v) * smoothstep(0.045f, 0.125f, 1.0f - v);
    return mx * my;
}

// Distance from point (px,py) to line segment (ax,ay)-(bx,by), returning also parameter t in [0,1]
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

// Bake tangent-space normal map from a heightfield using Scharr gradient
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
// 1. T_Decal_BloodSplatter_A : Organic multi-lobe arterial pool + directional spray
// ---------------------------------------------------------------------------
static void paint_blood_splatter_a(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.48f, 0.50f, 0.145f, 1.30f,  0.35f },
        { 0.57f, 0.44f, 0.110f, 1.45f, -0.40f },
        { 0.40f, 0.56f, 0.105f, 1.25f,  0.90f },
        { 0.53f, 0.60f, 0.088f, 1.50f,  0.15f },
        { 0.37f, 0.43f, 0.075f, 1.35f, -0.80f },
        { 0.64f, 0.52f, 0.068f, 1.60f,  0.22f },
        { 0.46f, 0.38f, 0.065f, 1.40f,  1.15f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    typedef struct { float ax, ay, bx, by, r0, r1; } Streak;
    Streak streaks[24];
    uint32_t rng = 0x51A77E11u;
    for (int i = 0; i < 24; ++i) {
        float ang = ((float)i / 24.0f) * 6.2831853f + (rand_seq(&rng) - 0.5f) * 0.28f;
        float d0 = 0.10f + rand_seq(&rng) * 0.08f;
        float len = 0.08f + rand_seq(&rng) * 0.21f;
        streaks[i].ax = 0.50f + cosf(ang) * d0;
        streaks[i].ay = 0.50f + sinf(ang) * d0;
        streaks[i].bx = 0.50f + cosf(ang) * (d0 + len);
        streaks[i].by = 0.50f + sinf(ang) * (d0 + len);
        streaks[i].r0 = 0.008f + rand_seq(&rng) * 0.014f;
        streaks[i].r1 = 0.002f + rand_seq(&rng) * 0.005f;
    }

    typedef struct { float x, y, r; } Drop;
    Drop drops[64];
    for (int i = 0; i < 64; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.14f + powf(rand_seq(&rng), 0.72f) * 0.28f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.50f + sinf(ang) * dist;
        drops[i].r = 0.0035f + powf(rand_seq(&rng), 1.8f) * 0.017f;
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Organic domain warp so zero circular or geometric edges exist
            float wx = (fbm(u * 7.5f, v * 7.5f, 4, 101) - 0.5f) * 0.075f;
            float wy = (fbm(u * 7.5f + 13.7f, v * 7.5f + 5.1f, 4, 202) - 0.5f) * 0.075f;
            float wu = u + wx;
            float wv = v + wy;

            // Fine edge-ruffle noise
            float ruffle = (fbm(u * 26.0f, v * 26.0f, 3, 303) - 0.5f) * 0.022f;

            // Accumulate organic metaball pool field
            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + ruffle;
                float r = lobes[i].r;
                if (d < r * 2.2f) {
                    float q = clampf(1.0f - d / (r * 1.45f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }

            // Add directional arterial spray streaks
            float streak_field = 0.0f;
            for (int i = 0; i < 24; ++i) {
                float t = 0.0f;
                float d = dist_seg(u + wx * 0.38f, v + wy * 0.38f,
                                   streaks[i].ax, streaks[i].ay,
                                   streaks[i].bx, streaks[i].by, &t);
                float rad = lerpf(streaks[i].r0, streaks[i].r1, t) * (1.0f + 0.35f * sinf(t * 3.14159f));
                if (d < rad * 1.8f) {
                    float s = smoothstep(rad * 1.45f, rad * 0.35f, d);
                    if (s > streak_field) streak_field = s;
                }
            }

            // Add satellite droplets
            float drop_field = 0.0f;
            for (int i = 0; i < 64; ++i) {
                float dx = (u + wx * 0.20f) - drops[i].x;
                float dy = (v + wy * 0.20f) - drops[i].y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d < drops[i].r * 1.6f) {
                    float s = smoothstep(drops[i].r * 1.35f, drops[i].r * 0.35f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            float pool_alpha = smoothstep(0.26f, 0.58f, field);
            float raw_alpha = fmaxf(pool_alpha, fmaxf(streak_field * 0.94f, drop_field * 0.92f));
            float bmask = border_mask(u, v);
            float alpha = clampf(raw_alpha * bmask, 0.0f, 1.0f);

            // Coagulation / pooling thickness variation inside the blood
            float thick = clampf(smoothstep(0.28f, 1.35f, field) * 0.85f + streak_field * 0.35f + drop_field * 0.30f, 0.0f, 1.0f);
            float clot_n = fbm(u * 18.0f, v * 18.0f, 4, 404);
            float edge_ring = smoothstep(0.15f, 0.55f, alpha) * (1.0f - smoothstep(0.55f, 0.92f, alpha));

            // Deep oxidized arterial blood linear color: (0.14..0.28, 0.008..0.018, 0.008..0.015)
            float r_lin = lerpf(0.26f, 0.14f, thick * 0.72f + clot_n * 0.28f) - edge_ring * 0.04f;
            float g_lin = lerpf(0.017f, 0.008f, thick * 0.65f + clot_n * 0.35f);
            float b_lin = lerpf(0.014f, 0.008f, thick * 0.65f + clot_n * 0.35f);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Wet blood pooling height (subtle raised meniscus rim + glossy fluid thickness)
            height[idx] = (alpha * 0.60f + thick * 0.25f + edge_ring * 0.15f) * (0.90f + 0.10f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 6.5f);
    write_raw(dir, "T_Decal_BloodSplatter_A.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodSplatter_A_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 2. T_Decal_BloodSplatter_B : Asymmetric impact splash + downward gravity drips (great for walls & floors!)
// ---------------------------------------------------------------------------
static void paint_blood_splatter_b(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.47f, 0.32f, 0.135f, 1.35f, -0.25f },
        { 0.58f, 0.35f, 0.095f, 1.40f,  0.42f },
        { 0.38f, 0.37f, 0.085f, 1.25f, -0.55f },
        { 0.51f, 0.25f, 0.078f, 1.50f,  0.10f },
        { 0.63f, 0.29f, 0.055f, 1.45f, -0.35f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    // 7 organic gravity drip rivulets running downward (+v) from the upper impact smear
    typedef struct { float x0, y0, y1, w, wobble; } Drip;
    const Drip drips[] = {
        { 0.37f, 0.35f, 0.72f, 0.011f,  0.012f },
        { 0.43f, 0.33f, 0.84f, 0.014f, -0.010f },
        { 0.49f, 0.31f, 0.89f, 0.016f,  0.014f },
        { 0.54f, 0.34f, 0.78f, 0.012f, -0.013f },
        { 0.59f, 0.35f, 0.68f, 0.010f,  0.009f },
        { 0.64f, 0.32f, 0.59f, 0.008f, -0.008f },
        { 0.46f, 0.36f, 0.64f, 0.009f,  0.007f },
    };
    const int nd = (int)(sizeof(drips) / sizeof(drips[0]));

    typedef struct { float x, y, r; } Drop;
    Drop drops[56];
    uint32_t rng = 0xB100D882u;
    for (int i = 0; i < 56; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.11f + powf(rand_seq(&rng), 0.75f) * 0.27f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.36f + sinf(ang) * dist * 0.9f;
        drops[i].r = 0.003f + powf(rand_seq(&rng), 1.9f) * 0.015f;
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx = (fbm(u * 8.0f, v * 8.0f, 4, 511) - 0.5f) * 0.060f;
            float wy = (fbm(u * 8.0f + 9.2f, v * 8.0f + 3.4f, 4, 612) - 0.5f) * 0.060f;
            float wu = u + wx;
            float wv = v + wy;
            float ruffle = (fbm(u * 28.0f, v * 28.0f, 3, 713) - 0.5f) * 0.018f;

            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + ruffle;
                if (d < lobes[i].r * 2.0f) {
                    float q = clampf(1.0f - d / (lobes[i].r * 1.42f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }

            // Gravity drip streaks with bulbous droplet tips
            float drip_alpha = 0.0f;
            for (int i = 0; i < nd; ++i) {
                if (v >= drips[i].y0 - 0.02f && v <= drips[i].y1 + 0.03f) {
                    float t = clampf((v - drips[i].y0) / (drips[i].y1 - drips[i].y0), 0.0f, 1.0f);
                    float cx = drips[i].x0 + sinf(t * 7.5f + (float)i * 1.7f) * drips[i].wobble + wx * 0.22f;
                    // Neck thins slightly, then swells into a wet teardrop bulb at the tip
                    float tip_bulb = smoothstep(0.84f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                    float half_w = drips[i].w * (lerpf(1.05f, 0.55f, t) + tip_bulb * 0.85f);
                    float dx = fabsf(u - cx);
                    float s = smoothstep(half_w * 1.4f, half_w * 0.35f, dx);
                    float end_cap = smoothstep(drips[i].y1 + 0.016f, drips[i].y1 - 0.008f, v);
                    float top_fade = smoothstep(drips[i].y0 - 0.015f, drips[i].y0 + 0.025f, v);
                    float da = s * end_cap * top_fade;
                    if (da > drip_alpha) drip_alpha = da;
                }
            }

            float drop_alpha = 0.0f;
            for (int i = 0; i < 56; ++i) {
                float dx = (u + wx * 0.18f) - drops[i].x;
                float dy = (v + wy * 0.18f) - drops[i].y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d < drops[i].r * 1.6f) {
                    float s = smoothstep(drops[i].r * 1.35f, drops[i].r * 0.35f, d);
                    if (s > drop_alpha) drop_alpha = s;
                }
            }

            float pool_alpha = smoothstep(0.26f, 0.56f, field);
            float raw_alpha = fmaxf(pool_alpha, fmaxf(drip_alpha * 0.95f, drop_alpha * 0.90f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick = clampf(smoothstep(0.28f, 1.25f, field) * 0.85f + drip_alpha * 0.55f, 0.0f, 1.0f);
            float clot_n = fbm(u * 20.0f, v * 20.0f, 4, 814);

            float r_lin = lerpf(0.27f, 0.14f, thick * 0.70f + clot_n * 0.30f);
            float g_lin = lerpf(0.018f, 0.008f, thick * 0.65f + clot_n * 0.35f);
            float b_lin = lerpf(0.015f, 0.008f, thick * 0.65f + clot_n * 0.35f);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (alpha * 0.58f + thick * 0.32f) * (0.90f + 0.10f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 6.5f);
    write_raw(dir, "T_Decal_BloodSplatter_B.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodSplatter_B_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 3. T_Decal_BloodDrag : Smeared wet drag trails with streaky finger/heel smears & stray droplets
// ---------------------------------------------------------------------------
static void paint_blood_drag(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r; } Drop;
    Drop drops[48];
    uint32_t rng = 0xD4A67711u;
    for (int i = 0; i < 48; ++i) {
        drops[i].x = 0.12f + rand_seq(&rng) * 0.76f;
        drops[i].y = 0.50f + (rand_seq(&rng) - 0.5f) * 0.44f;
        drops[i].r = 0.0035f + powf(rand_seq(&rng), 1.9f) * 0.014f;
    }

    // 7 parallel streaky smear bands running along U (left heavy pool -> right wispy smear)
    const float band_y[7] = { 0.34f, 0.40f, 0.45f, 0.50f, 0.55f, 0.60f, 0.66f };
    const float band_w[7] = { 0.022f, 0.032f, 0.026f, 0.040f, 0.028f, 0.030f, 0.020f };
    const float band_end[7] = { 0.74f, 0.86f, 0.80f, 0.90f, 0.84f, 0.77f, 0.69f };

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Anisotropic domain warp: stretched along U for long wet drag streaks
            float streak_n = fbm(u * 4.5f, v * 34.0f, 4, 901);
            float fine_streak = fbm(u * 9.0f, v * 72.0f, 3, 902);
            float wobble_y = (fbm(u * 3.5f, v * 3.5f, 3, 903) - 0.5f) * 0.065f;
            float wave = sinf(u * 6.5f) * 0.022f;

            // Heavy origin pool on the left side (u ~ 0.16..0.28)
            float px = (u - 0.21f) / 0.115f;
            float py = (v - (0.50f + wave + wobble_y * 0.5f)) / 0.175f;
            float origin_d = sqrtf(px * px + py * py) + (streak_n - 0.5f) * 0.28f;
            float origin_a = smoothstep(1.08f, 0.45f, origin_d);

            // Parallel finger / heel / body smear bands
            float smear_a = 0.0f;
            for (int i = 0; i < 7; ++i) {
                float u_start = 0.14f + (i % 3) * 0.02f;
                float u_end = band_end[i];
                if (u >= u_start - 0.05f && u <= u_end + 0.05f) {
                    float t = clampf((u - u_start) / (u_end - u_start), 0.0f, 1.0f);
                    float cy = band_y[i] + wave + wobble_y * (0.6f + 0.6f * t);
                    float half_w = band_w[i] * lerpf(1.15f, 0.50f, t);
                    float dy = fabsf(v - cy);
                    float band_core = smoothstep(half_w * 1.45f, half_w * 0.25f, dy);

                    // Progressive dry-brush breakup along the drag trail
                    float start_env = smoothstep(u_start - 0.04f, u_start + 0.06f, u);
                    float end_env = smoothstep(u_end + 0.03f, u_end - 0.14f, u);
                    float dry_brush = smoothstep(lerpf(0.18f, 0.58f, t), lerpf(0.55f, 0.88f, t),
                                                 streak_n * 0.65f + fine_streak * 0.35f);
                    float val = band_core * start_env * end_env * lerpf(0.88f, dry_brush, 0.25f + 0.75f * t);
                    if (val > smear_a) smear_a = val;
                }
            }

            // Stray flanking droplets
            float drop_a = 0.0f;
            for (int i = 0; i < 48; ++i) {
                float dx = u - drops[i].x;
                float dy = v - drops[i].y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d < drops[i].r * 1.5f) {
                    float s = smoothstep(drops[i].r * 1.3f, drops[i].r * 0.35f, d);
                    if (s > drop_a) drop_a = s;
                }
            }

            float raw_alpha = fmaxf(origin_a * 0.96f, fmaxf(smear_a * 0.92f, drop_a * 0.88f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick = clampf(origin_a * 0.90f + smear_a * 0.50f, 0.0f, 1.0f);
            float r_lin = lerpf(0.25f, 0.14f, thick * 0.65f + (1.0f - fine_streak) * 0.35f);
            float g_lin = lerpf(0.017f, 0.008f, thick * 0.65f + streak_n * 0.35f);
            float b_lin = lerpf(0.014f, 0.008f, thick * 0.65f + streak_n * 0.35f);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (alpha * 0.55f + thick * 0.30f) * (0.85f + 0.15f * fine_streak);
        }
    }

    bake_normal_from_height(height, norm_rgb, 6.0f);
    write_raw(dir, "T_Decal_BloodDrag.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodDrag_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 4 & 5. T_Decal_ClawGouge_A (3-claw) & T_Decal_ClawGouge_B (4-claw)
//        Curved, tapered, ragged deep Indoraptor claw tears with chipped concrete rim
//        + matching deep tangent-space normal maps!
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

static void paint_claw_gouge(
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
    // Pre-sample each curved claw into 48 piecewise linear segments for fast exact distance
    const int SEG = 48;
    float pts_x[4][49];
    float pts_y[4][49];
    for (int a = 0; a < num_arcs; ++a) {
        for (int s = 0; s <= SEG; ++s) {
            float t = (float)s / (float)SEG;
            eval_quad_bezier(&arcs[a], t, &pts_x[a][s], &pts_y[a][s]);
        }
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Ragged chipped-concrete noise
            float chip_n = fbm(u * 26.0f, v * 26.0f, 4, seed + 17);
            float fine_n = fbm(u * 68.0f, v * 68.0f, 3, seed + 53);
            float warp_u = (fbm(u * 14.0f, v * 14.0f, 3, seed + 91) - 0.5f) * 0.014f;
            float warp_v = (fbm(u * 14.0f + 7.1f, v * 14.0f + 2.3f, 3, seed + 131) - 0.5f) * 0.014f;
            float pu = u + warp_u;
            float pv = v + warp_v;

            float best_groove = 0.0f;   // 0..1 deep recessed claw cut
            float best_rim    = 0.0f;   // 0..1 chipped concrete/paint collar
            float best_depth  = 0.0f;

            for (int a = 0; a < num_arcs; ++a) {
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

                // Organic taper: sharp claw entry at t=0, deepest mid-slash, sharp ragged exit at t=1
                float taper = powf(sinf(clampf(best_t, 0.0f, 1.0f) * 3.14159265f), 0.62f);
                // Slight jagged width modulation along the tear
                float jag = 0.80f + 0.45f * chip_n;
                float half_w = arcs[a].max_w * taper * jag;

                // Deep recessed groove core
                if (half_w > 1e-4f) {
                    float g = smoothstep(half_w * 1.15f, half_w * 0.15f, min_d);
                    float d_val = g * arcs[a].depth * taper;
                    if (g > best_groove) best_groove = g;
                    if (d_val > best_depth) best_depth = d_val;

                    // Chipped concrete/paint rim outside the tear
                    float rim_outer = half_w * (2.35f + 1.35f * chip_n);
                    float rim_mask = smoothstep(rim_outer, half_w * 0.85f, min_d) * (1.0f - g * 0.85f);
                    // Break rim up into jagged concrete chips
                    float chip_break = smoothstep(0.28f, 0.68f, chip_n * 0.70f + fine_n * 0.30f);
                    float r_val = rim_mask * chip_break * taper;
                    if (r_val > best_rim) best_rim = r_val;
                }
            }

            float raw_alpha = clampf(fmaxf(best_groove, best_rim * 0.88f), 0.0f, 1.0f);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Color:
            // - Deep gouge interior: dark recessed charcoal (linear ~0.015..0.032) with faint dried blood traces in deepest cut
            // - Chipped concrete/paint rim: lighter scuffed concrete dust (linear ~0.22..0.34) so slashes READ crisply on dark walls!
            float blood_trace = smoothstep(0.55f, 0.92f, best_depth) * smoothstep(0.45f, 0.78f, chip_n);
            float g_r = lerpf(0.022f, 0.095f, blood_trace) * (0.80f + 0.40f * fine_n);
            float g_g = lerpf(0.020f, 0.010f, blood_trace) * (0.80f + 0.40f * fine_n);
            float g_b = lerpf(0.022f, 0.010f, blood_trace) * (0.80f + 0.40f * fine_n);

            float rim_lum = lerpf(0.20f, 0.34f, fine_n * 0.6f + chip_n * 0.4f);
            float rim_r = rim_lum * 1.02f;
            float rim_g = rim_lum * 0.99f;
            float rim_b = rim_lum * 0.94f;

            float blend_core = smoothstep(0.18f, 0.62f, best_groove);
            float r_lin = lerpf(rim_r, g_r, blend_core);
            float g_lin = lerpf(rim_g, g_g, blend_core);
            float b_lin = lerpf(rim_b, g_b, blend_core);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Heightfield: neutral wall = 0.55, raised chipped lip = +0.18, deep recessed claw groove = -0.50
            float h = 0.55f + best_rim * 0.18f * (0.6f + 0.4f * fine_n)
                            - best_depth * 0.50f
                            + (fine_n - 0.5f) * 0.04f * alpha;
            height[idx] = clampf(h, 0.0f, 1.0f);
        }
    }

    bake_normal_from_height(height, norm_rgb, 18.0f);
    write_raw(dir, base_name, rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, norm_name, norm_rgb, (size_t)SZ * SZ * 3);
}

int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "Usage: %s <out_dir>\n", argv[0]);
        return 1;
    }
    const char *dir = argv[1];

    uint8_t *rgba     = (uint8_t *)malloc((size_t)SZ * SZ * 4);
    float   *height   = (float   *)malloc((size_t)SZ * SZ * sizeof(float));
    uint8_t *norm_rgb = (uint8_t *)malloc((size_t)SZ * SZ * 3);

    paint_blood_splatter_a(dir, rgba, height, norm_rgb);
    paint_blood_splatter_b(dir, rgba, height, norm_rgb);
    paint_blood_drag(dir, rgba, height, norm_rgb);

    // ClawGouge_A: 3 curved, tapered, ragged Indoraptor claw slashes
    const ClawArc claw_a[3] = {
        { 0.30f, 0.14f, 0.35f, 0.50f, 0.29f, 0.85f, 0.023f, 0.92f },
        { 0.49f, 0.09f, 0.55f, 0.50f, 0.48f, 0.91f, 0.028f, 1.00f },
        { 0.68f, 0.16f, 0.73f, 0.52f, 0.67f, 0.84f, 0.022f, 0.88f },
    };
    paint_claw_gouge(dir, "T_Decal_ClawGouge_A.rgba", "T_Decal_ClawGouge_A_N.rgb",
                     claw_a, 3, 1337u, rgba, height, norm_rgb);

    // ClawGouge_B: 4 savage wider-splayed curved raking claw tears
    const ClawArc claw_b[4] = {
        { 0.21f, 0.18f, 0.27f, 0.52f, 0.20f, 0.83f, 0.019f, 0.84f },
        { 0.40f, 0.10f, 0.46f, 0.48f, 0.38f, 0.89f, 0.025f, 1.00f },
        { 0.59f, 0.12f, 0.65f, 0.51f, 0.58f, 0.88f, 0.024f, 0.96f },
        { 0.77f, 0.20f, 0.82f, 0.54f, 0.76f, 0.81f, 0.018f, 0.80f },
    };
    paint_claw_gouge(dir, "T_Decal_ClawGouge_B.rgba", "T_Decal_ClawGouge_B_N.rgb",
                     claw_b, 4, 4242u, rgba, height, norm_rgb);

    free(rgba);
    free(height);
    free(norm_rgb);
    printf("DECAL_PAINTER_OK\n");
    return 0;
}
"""


def generate_decal_pngs() -> dict:
    """Compile and run the C decal painter, converting raw RGBA/RGB buffers to 1024x1024 PNGs."""
    os.makedirs(STAGING_DIR, exist_ok=True)
    c_src = os.path.join(STAGING_DIR, "paint_decals.c")
    c_bin = os.path.join(STAGING_DIR, "paint_decals")
    with open(c_src, "w") as f:
        f.write(PAINTER_C_SOURCE)

    log("Compiling 1024x1024 organic decal C painter (-O3)...")
    subprocess.check_call(["/usr/bin/clang", "-O3", c_src, "-lm", "-o", c_bin])
    out = subprocess.check_output([c_bin, STAGING_DIR], text=True).strip()
    log(f"C painter finished: {out}")

    specs = [
        ("T_Decal_BloodSplatter_A",   "T_Decal_BloodSplatter_A.rgba",   4, False),
        ("T_Decal_BloodSplatter_A_N", "T_Decal_BloodSplatter_A_N.rgb",  3, True),
        ("T_Decal_BloodSplatter_B",   "T_Decal_BloodSplatter_B.rgba",   4, False),
        ("T_Decal_BloodSplatter_B_N", "T_Decal_BloodSplatter_B_N.rgb",  3, True),
        ("T_Decal_BloodDrag",         "T_Decal_BloodDrag.rgba",         4, False),
        ("T_Decal_BloodDrag_N",       "T_Decal_BloodDrag_N.rgb",        3, True),
        ("T_Decal_ClawGouge_A",       "T_Decal_ClawGouge_A.rgba",       4, False),
        ("T_Decal_ClawGouge_A_N",     "T_Decal_ClawGouge_A_N.rgb",      3, True),
        ("T_Decal_ClawGouge_B",       "T_Decal_ClawGouge_B.rgba",       4, False),
        ("T_Decal_ClawGouge_B_N",     "T_Decal_ClawGouge_B_N.rgb",      3, True),
    ]

    png_map = {}
    for asset_name, raw_file, channels, is_normal in specs:
        raw_path = os.path.join(STAGING_DIR, raw_file)
        png_path = os.path.join(STAGING_DIR, f"{asset_name}.png")
        with open(raw_path, "rb") as f:
            raw_bytes = f.read()

        # Quick border-alpha sanity check on all RGBA decals
        if channels == 4:
            max_border_a = 0
            for i in range(TEX_SIZE):
                for bx, by in ((i, 0), (i, TEX_SIZE - 1), (0, i), (TEX_SIZE - 1, i)):
                    a = raw_bytes[(by * TEX_SIZE + bx) * 4 + 3]
                    if a > max_border_a:
                        max_border_a = a
            if max_border_a != 0:
                raise RuntimeError(f"{asset_name} has non-zero border alpha ({max_border_a})!")

        write_png(png_path, TEX_SIZE, TEX_SIZE, raw_bytes, channels)
        log(f"Wrote {png_path} ({os.path.getsize(png_path) / 1024.0:.1f} KB, ch={channels})")
        png_map[asset_name] = (png_path, is_normal)

    return png_map


def import_decal_texture(png_path: str, asset_name: str, is_normal: bool) -> unreal.Texture2D:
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
    tex = EAL.load_asset(asset_path)
    if not tex:
        raise RuntimeError(f"Failed to import decal texture {asset_path}")

    # Clamp UVs so decal edges never wrap across projection bounds
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)

    if is_normal:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb", True)

    EAL.save_asset(asset_path, only_if_is_dirty=False)
    log(
        f"Imported {tex.get_path_name()} "
        f"(compression={tex.get_editor_property('compression_settings')}, srgb={tex.get_editor_property('srgb')})"
    )
    return tex


def create_fresh_material(name: str):
    asset_path = f"{DEST_PATH}/{name}"
    if EAL.does_asset_exist(asset_path):
        EAL.delete_asset(asset_path)

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(name, DEST_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(f"Failed to create material {asset_path}")
    return mat, asset_path


def build_decal_master_material(
    name: str,
    default_albedo: unreal.Texture2D,
    default_normal: unreal.Texture2D,
    roughness_val: float,
    metallic_val: float,
    specular_val: float,
) -> unreal.Material:
    mat, asset_path = create_fresh_material(name)

    # Set BlendMode BEFORE MaterialDomain so UE never warns about Opaque + DeferredDecal.
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)

    # Exposed TextureSampleParameter2D: DecalTex (RGBA)
    decal_tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -520, -180)
    decal_tex.set_editor_property("parameter_name", "DecalTex")
    decal_tex.set_editor_property("texture", default_albedo)
    decal_tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    # Exposed TextureSampleParameter2D: NormalTex (Tangent-Space Normal)
    normal_tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -520, 220)
    normal_tex.set_editor_property("parameter_name", "NormalTex")
    normal_tex.set_editor_property("texture", default_normal)
    normal_tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    # Constants for Roughness, Metallic, Specular
    rough_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    rough_c.set_editor_property("r", float(roughness_val))

    metal_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, -40)
    metal_c.set_editor_property("r", float(metallic_val))

    spec_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 120)
    spec_c.set_editor_property("r", float(specular_val))

    # Connect BaseColor (RGB), Opacity (A), Metallic, Specular, Roughness, Normal
    ok_bc = MEL.connect_material_property(decal_tex, "RGB", MP.MP_BASE_COLOR)
    ok_op = MEL.connect_material_property(decal_tex, "A", MP.MP_OPACITY)
    ok_me = MEL.connect_material_property(metal_c, "", MP.MP_METALLIC)
    ok_sp = MEL.connect_material_property(spec_c, "", MP.MP_SPECULAR)
    ok_ro = MEL.connect_material_property(rough_c, "", MP.MP_ROUGHNESS)
    ok_no = MEL.connect_material_property(normal_tex, "RGB", MP.MP_NORMAL)

    if not all((ok_bc, ok_op, ok_me, ok_sp, ok_ro, ok_no)):
        raise RuntimeError(
            f"Pin connection failed in {name}: bc={ok_bc} op={ok_op} me={ok_me} sp={ok_sp} ro={ok_ro} no={ok_no}"
        )

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    if not EAL.save_asset(asset_path, only_if_is_dirty=False):
        raise RuntimeError(f"Failed to save {asset_path}")

    # Synchronously block until the Metal SM6 decal shader for this exact saved StateId
    # finishes compiling and is written into the Zen DDC (prevents DefaultDeferredDecalMaterial
    # grey-box fallback on headless SceneCapture2D first-load!).
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 2:
        raise RuntimeError(f"Decal material {name} failed shader compile verification: {stats}")

    log(
        f"Compiled & saved Deferred Decal master material {asset_path} "
        f"(roughness={roughness_val}, ps_inst={stats.num_pixel_shader_instructions}, "
        f"ps_tex={stats.num_pixel_texture_samples})"
    )
    return mat


def build_decal_variant_instance(
    name: str,
    parent_mat: unreal.Material,
    albedo_tex: unreal.Texture2D,
    normal_tex: unreal.Texture2D,
) -> unreal.MaterialInstanceConstant:
    asset_path = f"{DEST_PATH}/{name}"
    if EAL.does_asset_exist(asset_path):
        EAL.delete_asset(asset_path)

    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    factory = unreal.MaterialInstanceConstantFactoryNew()
    mic = asset_tools.create_asset(name, DEST_PATH, unreal.MaterialInstanceConstant, factory)
    if not mic:
        raise RuntimeError(f"Failed to create MaterialInstanceConstant {asset_path}")

    MEL.set_material_instance_parent(mic, parent_mat)
    MEL.set_material_instance_texture_parameter_value(mic, "DecalTex", albedo_tex)
    MEL.set_material_instance_texture_parameter_value(mic, "NormalTex", normal_tex)
    MEL.update_material_instance(mic)

    if not EAL.save_asset(asset_path, only_if_is_dirty=False):
        raise RuntimeError(f"Failed to save {asset_path}")

    # Verify MIC shader stats synchronously so Zen DDC is warm for this variant too
    stats = MEL.get_statistics(mic)
    log(
        f"Saved Deferred Decal variant MIC {asset_path} "
        f"(parent={parent_mat.get_name()}, tex={albedo_tex.get_name()}, ps_inst={stats.num_pixel_shader_instructions})"
    )
    return mic


def main():
    log("Starting Track 2 organic 1024x1024 Deferred Decal pipeline...")
    try:
        png_map = generate_decal_pngs()

        textures = {}
        for asset_name, (png_path, is_normal) in png_map.items():
            textures[asset_name] = import_decal_texture(png_path, asset_name, is_normal)

        # 1. Master Deferred Decal Materials
        m_blood = build_decal_master_material(
            "M_Decal_Blood",
            textures["T_Decal_BloodSplatter_A"],
            textures["T_Decal_BloodSplatter_A_N"],
            roughness_val=0.15,
            metallic_val=0.0,
            specular_val=0.68,
        )
        m_claw = build_decal_master_material(
            "M_Decal_ClawGouge",
            textures["T_Decal_ClawGouge_A"],
            textures["T_Decal_ClawGouge_A_N"],
            roughness_val=0.78,
            metallic_val=0.05,
            specular_val=0.42,
        )

        # 2. Dedicated Saved Variant Material Assets (serialize cleanly into L_SectorB_Greybox.umap)
        build_decal_variant_instance(
            "M_Decal_BloodSplatter_A",
            m_blood,
            textures["T_Decal_BloodSplatter_A"],
            textures["T_Decal_BloodSplatter_A_N"],
        )
        build_decal_variant_instance(
            "M_Decal_BloodSplatter_B",
            m_blood,
            textures["T_Decal_BloodSplatter_B"],
            textures["T_Decal_BloodSplatter_B_N"],
        )
        build_decal_variant_instance(
            "M_Decal_BloodDrag",
            m_blood,
            textures["T_Decal_BloodDrag"],
            textures["T_Decal_BloodDrag_N"],
        )
        build_decal_variant_instance(
            "M_Decal_ClawGouge_A",
            m_claw,
            textures["T_Decal_ClawGouge_A"],
            textures["T_Decal_ClawGouge_A_N"],
        )
        build_decal_variant_instance(
            "M_Decal_ClawGouge_B",
            m_claw,
            textures["T_Decal_ClawGouge_B"],
            textures["T_Decal_ClawGouge_B_N"],
        )

        log("All 10 textures + 2 master materials + 5 saved decal variant assets built cleanly!")
    finally:
        if os.path.isdir(STAGING_DIR):
            shutil.rmtree(STAGING_DIR, ignore_errors=True)
            log(f"Cleaned up staging directory {STAGING_DIR}")


if __name__ == "__main__":
    main()
