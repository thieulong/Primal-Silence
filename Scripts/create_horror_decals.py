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
// 1. T_Decal_BloodSplatter_A : Photorealistic high-contrast arterial pool,
//    crisp meniscus edges, dried oxidized outer rim, radial teardrop spray & micro-droplets
// ---------------------------------------------------------------------------
static void paint_blood_splatter_a(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.48f, 0.50f, 0.132f, 1.35f,  0.32f },
        { 0.57f, 0.44f, 0.098f, 1.52f, -0.44f },
        { 0.39f, 0.56f, 0.092f, 1.30f,  0.88f },
        { 0.53f, 0.60f, 0.076f, 1.58f,  0.14f },
        { 0.37f, 0.43f, 0.064f, 1.42f, -0.82f },
        { 0.64f, 0.52f, 0.056f, 1.68f,  0.20f },
        { 0.46f, 0.38f, 0.054f, 1.45f,  1.15f },
        { 0.50f, 0.49f, 0.105f, 1.15f, -0.15f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    // 42 sharp arterial velocity streaks radiating from impact center
    typedef struct { float ax, ay, bx, by, r0, r1; } Streak;
    Streak streaks[42];
    uint32_t rng = 0x51A77E19u;
    for (int i = 0; i < 42; ++i) {
        float ang = ((float)i / 42.0f) * 6.2831853f + (rand_seq(&rng) - 0.5f) * 0.22f;
        float d0 = 0.07f + rand_seq(&rng) * 0.09f;
        float len = 0.05f + powf(rand_seq(&rng), 0.9f) * 0.25f;
        streaks[i].ax = 0.50f + cosf(ang) * d0;
        streaks[i].ay = 0.50f + sinf(ang) * d0;
        streaks[i].bx = 0.50f + cosf(ang) * (d0 + len);
        streaks[i].by = 0.50f + sinf(ang) * (d0 + len);
        streaks[i].r0 = 0.0055f + rand_seq(&rng) * 0.010f;
        streaks[i].r1 = 0.0012f + rand_seq(&rng) * 0.0032f;
    }

    // 160 crisp directional teardrop droplets + fine micro-spray satellites
    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[160];
    for (int i = 0; i < 160; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.12f + powf(rand_seq(&rng), 0.78f) * 0.31f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.50f + sinf(ang) * dist;
        float base_r = (i < 55)
            ? (0.0032f + powf(rand_seq(&rng), 1.7f) * 0.0135f)
            : (0.0014f + powf(rand_seq(&rng), 2.1f) * 0.0052f);
        float elong = 1.25f + rand_seq(&rng) * 1.45f;
        drops[i].rx = base_r * elong;
        drops[i].ry = base_r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // Multi-scale organic warp + fine surface-tension edge ripple
            float wx = (fbm(u * 8.5f, v * 8.5f, 4, 101) - 0.5f) * 0.062f;
            float wy = (fbm(u * 8.5f + 13.7f, v * 8.5f + 5.1f, 4, 202) - 0.5f) * 0.062f;
            float wu = u + wx;
            float wv = v + wy;
            float ruffle = (fbm(u * 38.0f, v * 38.0f, 3, 303) - 0.5f) * 0.016f
                         + (fbm(u * 92.0f, v * 92.0f, 2, 307) - 0.5f) * 0.005f;

            // Organic metaball arterial pool field
            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + ruffle;
                float r = lobes[i].r;
                if (d < r * 2.0f) {
                    float q = clampf(1.0f - d / (r * 1.38f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }

            // Crisp directional arterial streaks (narrow feather = sharp wet edge!)
            float streak_field = 0.0f;
            for (int i = 0; i < 42; ++i) {
                float t = 0.0f;
                float d = dist_seg(u + wx * 0.25f, v + wy * 0.25f,
                                   streaks[i].ax, streaks[i].ay,
                                   streaks[i].bx, streaks[i].by, &t);
                float tip_swell = smoothstep(0.82f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                float rad = lerpf(streaks[i].r0, streaks[i].r1, t) * (1.0f + 0.55f * tip_swell);
                if (d < rad * 1.35f) {
                    float s = smoothstep(rad * 1.15f, rad * 0.72f, d);
                    if (s > streak_field) streak_field = s;
                }
            }

            // Crisp elongated impact droplets
            float drop_field = 0.0f;
            for (int i = 0; i < 160; ++i) {
                float dx = (u + wx * 0.12f) - drops[i].x;
                float dy = (v + wy * 0.12f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.25f) {
                    float s = smoothstep(1.10f, 0.72f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            // Crisp liquid surface-tension pool alpha (NO blurry blobs!)
            float pool_alpha = smoothstep(0.42f, 0.50f, field);
            // Very thin dried oxidized stain halo just outside the wet liquid edge
            float dried_halo = smoothstep(0.35f, 0.44f, field) * (1.0f - pool_alpha) * 0.58f;
            float raw_alpha = fmaxf(fmaxf(pool_alpha, dried_halo), fmaxf(streak_field * 0.96f, drop_field * 0.96f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Center pool depth vs dried oxidized outer rim
            float wet_core = smoothstep(0.49f, 0.95f, field);
            float outer_rim = smoothstep(0.36f, 0.50f, field) * (1.0f - smoothstep(0.50f, 0.72f, field));
            float clot_n = fbm(u * 28.0f, v * 28.0f, 4, 404);
            float micro_n = fbm(u * 80.0f, v * 80.0f, 2, 409);

            // Photorealistic blood shading:
            // - Deep wet crimson center pool: rich dark arterial red (0.11..0.22, 0.005, 0.005)
            // - Darker dried oxidized outer halo: brownish-black coagulated crust (0.045..0.075, 0.006, 0.005)
            float r_wet = lerpf(0.24f, 0.10f, wet_core * 0.78f + clot_n * 0.22f);
            float g_wet = lerpf(0.011f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);
            float b_wet = lerpf(0.010f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);

            float dry_mix = clampf(outer_rim * 0.85f + (dried_halo > 0.01f ? 0.90f : 0.0f), 0.0f, 1.0f);
            float r_lin = lerpf(r_wet, 0.055f + 0.020f * micro_n, dry_mix);
            float g_lin = lerpf(g_wet, 0.007f + 0.003f * micro_n, dry_mix);
            float b_lin = lerpf(b_wet, 0.006f + 0.002f * micro_n, dry_mix);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Glossy wet fluid meniscus height (raised edge tension + thick center pool)
            height[idx] = (pool_alpha * 0.55f + wet_core * 0.30f + outer_rim * 0.14f + streak_field * 0.32f + drop_field * 0.28f)
                        * (0.92f + 0.08f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 10.5f);
    write_raw(dir, "T_Decal_BloodSplatter_A.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodSplatter_A_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 2. T_Decal_BloodSplatter_B : High-contrast impact splash + crisp gravity drips & teardrop beads
// ---------------------------------------------------------------------------
static void paint_blood_splatter_b(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.47f, 0.30f, 0.120f, 1.38f, -0.25f },
        { 0.58f, 0.34f, 0.086f, 1.44f,  0.42f },
        { 0.38f, 0.36f, 0.078f, 1.30f, -0.55f },
        { 0.51f, 0.24f, 0.068f, 1.52f,  0.10f },
        { 0.64f, 0.28f, 0.048f, 1.48f, -0.35f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    // 10 crisp gravity drip rivulets with bulbous hanging blood droplets
    typedef struct { float x0, y0, y1, w, wobble; } Drip;
    const Drip drips[] = {
        { 0.35f, 0.35f, 0.69f, 0.0075f,  0.009f },
        { 0.40f, 0.33f, 0.80f, 0.0095f, -0.008f },
        { 0.44f, 0.31f, 0.87f, 0.0110f,  0.010f },
        { 0.49f, 0.30f, 0.91f, 0.0125f, -0.011f },
        { 0.53f, 0.33f, 0.77f, 0.0090f,  0.009f },
        { 0.57f, 0.34f, 0.84f, 0.0100f, -0.008f },
        { 0.61f, 0.33f, 0.66f, 0.0070f,  0.007f },
        { 0.65f, 0.30f, 0.58f, 0.0060f, -0.006f },
        { 0.46f, 0.35f, 0.63f, 0.0070f,  0.006f },
        { 0.51f, 0.36f, 0.72f, 0.0080f, -0.007f },
    };
    const int nd = (int)(sizeof(drips) / sizeof(drips[0]));

    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[120];
    uint32_t rng = 0xB100D889u;
    for (int i = 0; i < 120; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.09f + powf(rand_seq(&rng), 0.78f) * 0.30f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.34f + sinf(ang) * dist * 0.92f;
        float r = (i < 40)
            ? (0.0028f + powf(rand_seq(&rng), 1.8f) * 0.011f)
            : (0.0014f + powf(rand_seq(&rng), 2.1f) * 0.0045f);
        drops[i].rx = r * (1.2f + rand_seq(&rng) * 1.2f);
        drops[i].ry = r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx = (fbm(u * 9.0f, v * 9.0f, 4, 511) - 0.5f) * 0.052f;
            float wy = (fbm(u * 9.0f + 9.2f, v * 9.0f + 3.4f, 4, 612) - 0.5f) * 0.052f;
            float wu = u + wx;
            float wv = v + wy;
            float ruffle = (fbm(u * 40.0f, v * 40.0f, 3, 713) - 0.5f) * 0.014f;

            float field = 0.0f;
            for (int i = 0; i < nl; ++i) {
                float dx = wu - lobes[i].x;
                float dy = wv - lobes[i].y;
                float ca = cosf(lobes[i].angle), sa = sinf(lobes[i].angle);
                float lx = (dx * ca + dy * sa) / lobes[i].stretch;
                float ly = (-dx * sa + dy * ca);
                float d = sqrtf(lx * lx + ly * ly) + ruffle;
                if (d < lobes[i].r * 1.9f) {
                    float q = clampf(1.0f - d / (lobes[i].r * 1.38f), 0.0f, 1.0f);
                    field += q * q * (3.0f - 2.0f * q);
                }
            }

            float drip_alpha = 0.0f;
            float drip_core = 0.0f;
            for (int i = 0; i < nd; ++i) {
                if (v >= drips[i].y0 - 0.015f && v <= drips[i].y1 + 0.025f) {
                    float t = clampf((v - drips[i].y0) / (drips[i].y1 - drips[i].y0), 0.0f, 1.0f);
                    float cx = drips[i].x0 + sinf(t * 8.5f + (float)i * 1.7f) * drips[i].wobble + wx * 0.16f;
                    float tip_bulb = smoothstep(0.86f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                    float half_w = drips[i].w * (lerpf(1.05f, 0.45f, t) + tip_bulb * 1.15f);
                    float dx = fabsf(u - cx);
                    float s = smoothstep(half_w * 1.18f, half_w * 0.72f, dx);
                    float end_cap = smoothstep(drips[i].y1 + 0.010f, drips[i].y1 - 0.004f, v);
                    float top_fade = smoothstep(drips[i].y0 - 0.010f, drips[i].y0 + 0.020f, v);
                    float da = s * end_cap * top_fade;
                    if (da > drip_alpha) {
                        drip_alpha = da;
                        drip_core = da * (0.45f + 0.55f * tip_bulb);
                    }
                }
            }

            float drop_alpha = 0.0f;
            for (int i = 0; i < 120; ++i) {
                float dx = (u + wx * 0.10f) - drops[i].x;
                float dy = (v + wy * 0.10f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.25f) {
                    float s = smoothstep(1.10f, 0.72f, d);
                    if (s > drop_alpha) drop_alpha = s;
                }
            }

            float pool_alpha = smoothstep(0.42f, 0.50f, field);
            float dried_halo = smoothstep(0.35f, 0.44f, field) * (1.0f - pool_alpha) * 0.55f;
            float raw_alpha = fmaxf(fmaxf(pool_alpha, dried_halo), fmaxf(drip_alpha * 0.97f, drop_alpha * 0.95f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float wet_core = clampf(smoothstep(0.48f, 0.95f, field) + drip_core * 0.75f, 0.0f, 1.0f);
            float outer_rim = smoothstep(0.36f, 0.50f, field) * (1.0f - smoothstep(0.50f, 0.72f, field));
            float clot_n = fbm(u * 28.0f, v * 28.0f, 4, 814);

            float r_wet = lerpf(0.24f, 0.10f, wet_core * 0.75f + clot_n * 0.25f);
            float g_wet = lerpf(0.011f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);
            float b_wet = lerpf(0.010f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);

            float dry_mix = clampf(outer_rim * 0.80f + (dried_halo > 0.01f ? 0.88f : 0.0f), 0.0f, 1.0f);
            float r_lin = lerpf(r_wet, 0.055f, dry_mix);
            float g_lin = lerpf(g_wet, 0.007f, dry_mix);
            float b_lin = lerpf(b_wet, 0.006f, dry_mix);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (pool_alpha * 0.52f + wet_core * 0.34f + drip_alpha * 0.36f) * (0.92f + 0.08f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 10.5f);
    write_raw(dir, "T_Decal_BloodSplatter_B.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodSplatter_B_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 3. T_Decal_BloodDrag : Crisp streaky wet drag/hand smears with dry-brush breakup & flung droplets
// ---------------------------------------------------------------------------
static void paint_blood_drag(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, rx, ry; } Drop;
    Drop drops[90];
    uint32_t rng = 0xD4A67719u;
    for (int i = 0; i < 90; ++i) {
        drops[i].x = 0.11f + rand_seq(&rng) * 0.78f;
        drops[i].y = 0.50f + (rand_seq(&rng) - 0.5f) * 0.46f;
        float r = 0.0018f + powf(rand_seq(&rng), 1.9f) * 0.0095f;
        drops[i].rx = r * (1.4f + rand_seq(&rng) * 1.4f);
        drops[i].ry = r;
    }

    // 10 crisp parallel finger/heel/drag smear bands
    const float band_y[10]   = { 0.30f, 0.35f, 0.39f, 0.44f, 0.48f, 0.52f, 0.56f, 0.61f, 0.65f, 0.70f };
    const float band_w[10]   = { 0.014f, 0.022f, 0.018f, 0.028f, 0.024f, 0.030f, 0.020f, 0.025f, 0.017f, 0.013f };
    const float band_end[10] = { 0.72f, 0.86f, 0.81f, 0.91f, 0.88f, 0.92f, 0.84f, 0.79f, 0.75f, 0.68f };

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            // High-frequency anisotropic drag streaks (crisp bristle/finger separation)
            float streak_n = fbm(u * 4.0f, v * 52.0f, 4, 901);
            float fine_streak = fbm(u * 10.0f, v * 120.0f, 3, 902);
            float wobble_y = (fbm(u * 3.5f, v * 3.5f, 3, 903) - 0.5f) * 0.055f;
            float wave = sinf(u * 6.5f) * 0.020f;

            // Heavy wet origin pool on the left side (u ~ 0.14..0.27) with crisp meniscus edge
            float px = (u - 0.20f) / 0.105f;
            float py = (v - (0.50f + wave + wobble_y * 0.4f)) / 0.165f;
            float origin_d = sqrtf(px * px + py * py) + (streak_n - 0.5f) * 0.24f;
            float origin_a = smoothstep(1.02f, 0.82f, origin_d);

            float smear_a = 0.0f;
            for (int i = 0; i < 10; ++i) {
                float u_start = 0.13f + (i % 3) * 0.018f;
                float u_end = band_end[i];
                if (u >= u_start - 0.04f && u <= u_end + 0.04f) {
                    float t = clampf((u - u_start) / (u_end - u_start), 0.0f, 1.0f);
                    float cy = band_y[i] + wave + wobble_y * (0.55f + 0.55f * t);
                    float half_w = band_w[i] * lerpf(1.10f, 0.42f, t);
                    float dy = fabsf(v - cy);
                    float band_core = smoothstep(half_w * 1.18f, half_w * 0.62f, dy);

                    float start_env = smoothstep(u_start - 0.025f, u_start + 0.045f, u);
                    float end_env = smoothstep(u_end + 0.02f, u_end - 0.12f, u);
                    // Crisp dry-brush breakup into fine parallel blood streaks
                    float bristle = streak_n * 0.58f + fine_streak * 0.42f;
                    float dry_brush = smoothstep(lerpf(0.28f, 0.56f, t), lerpf(0.42f, 0.70f, t), bristle);
                    float val = band_core * start_env * end_env * lerpf(0.95f, dry_brush, 0.35f + 0.65f * t);
                    if (val > smear_a) smear_a = val;
                }
            }

            float drop_a = 0.0f;
            for (int i = 0; i < 90; ++i) {
                float lx = (u - drops[i].x) / drops[i].rx;
                float ly = (v - drops[i].y) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.25f) {
                    float s = smoothstep(1.10f, 0.72f, d);
                    if (s > drop_a) drop_a = s;
                }
            }

            float raw_alpha = fmaxf(origin_a * 0.97f, fmaxf(smear_a * 0.95f, drop_a * 0.94f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float thick = clampf(origin_a * 0.92f + smear_a * 0.45f, 0.0f, 1.0f);
            float r_lin = lerpf(0.18f, 0.085f, thick * 0.65f + (1.0f - fine_streak) * 0.35f);
            float g_lin = lerpf(0.011f, 0.004f, thick * 0.65f + streak_n * 0.35f);
            float b_lin = lerpf(0.010f, 0.004f, thick * 0.65f + streak_n * 0.35f);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (alpha * 0.48f + thick * 0.38f) * (0.86f + 0.14f * fine_streak);
        }
    }

    bake_normal_from_height(height, norm_rgb, 9.0f);
    write_raw(dir, "T_Decal_BloodDrag.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_Decal_BloodDrag_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 4 & 5. T_Decal_ClawGouge_A (3-claw) & T_Decal_ClawGouge_B (4-claw)
//        Deep 3-to-4-claw parallel gouges tapering sharply at entry/exit,
//        chipped/torn concrete/paint edges, and strong normal map depth!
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
    const int SEG = 56;
    float pts_x[4][57];
    float pts_y[4][57];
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

            // High-frequency chipped concrete & torn paint flaking noise
            float chip_n = fbm(u * 34.0f, v * 34.0f, 4, seed + 17);
            float fine_n = fbm(u * 96.0f, v * 96.0f, 3, seed + 53);
            float stria_n = fbm(u * 140.0f, v * 28.0f, 2, seed + 71);
            float warp_u = (fbm(u * 18.0f, v * 18.0f, 3, seed + 91) - 0.5f) * 0.011f;
            float warp_v = (fbm(u * 18.0f + 7.1f, v * 18.0f + 2.3f, 3, seed + 131) - 0.5f) * 0.011f;
            float pu = u + warp_u;
            float pv = v + warp_v;

            float best_groove = 0.0f;   // 0..1 deep sharp recessed V-cut
            float best_rim    = 0.0f;   // 0..1 crisp spalled concrete/paint chips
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

                // Razor-sharp claw entry & exit taper
                float taper = powf(sinf(clampf(best_t, 0.0f, 1.0f) * 3.14159265f), 0.85f);
                float jag = 0.72f + 0.55f * chip_n;
                float half_w = arcs[a].max_w * taper * jag;

                if (half_w > 1e-4f) {
                    // Crisp V-shaped recessed claw tear (sharp bevel walls, zero soft blobbing)
                    float g = smoothstep(half_w * 1.08f, half_w * 0.45f, min_d);
                    float v_profile = clampf(1.0f - (min_d / (half_w * 1.05f)), 0.0f, 1.0f);
                    float d_val = powf(v_profile, 0.75f) * arcs[a].depth * taper;
                    if (g > best_groove) best_groove = g;
                    if (d_val > best_depth) best_depth = d_val;

                    // Jagged spalled concrete/paint chips flanking the gouge
                    float rim_outer = half_w * (2.2f + 1.9f * chip_n);
                    float rim_mask = smoothstep(rim_outer, half_w * 0.92f, min_d) * (1.0f - g * 0.90f);
                    float chip_flake = smoothstep(0.42f, 0.54f, chip_n * 0.65f + fine_n * 0.35f);
                    float r_val = rim_mask * chip_flake * powf(taper, 0.7f);
                    if (r_val > best_rim) best_rim = r_val;
                }
            }

            float raw_alpha = clampf(fmaxf(best_groove, best_rim * 0.92f), 0.0f, 1.0f);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Deep dark gouge core with faint dried blood & metallic/concrete striations
            float blood_trace = smoothstep(0.50f, 0.88f, best_depth) * smoothstep(0.48f, 0.76f, chip_n);
            float g_r = lerpf(0.014f, 0.095f, blood_trace) * (0.75f + 0.45f * stria_n);
            float g_g = lerpf(0.013f, 0.008f, blood_trace) * (0.75f + 0.45f * stria_n);
            float g_b = lerpf(0.014f, 0.008f, blood_trace) * (0.75f + 0.45f * stria_n);

            // Crisp lighter fractured concrete & torn paint rim so slashes read sharply on dark walls
            float rim_lum = lerpf(0.24f, 0.44f, fine_n * 0.55f + chip_n * 0.45f);
            float rim_r = rim_lum * 1.02f;
            float rim_g = rim_lum * 0.99f;
            float rim_b = rim_lum * 0.93f;

            float blend_core = smoothstep(0.22f, 0.55f, best_groove);
            float r_lin = lerpf(rim_r, g_r, blend_core);
            float g_lin = lerpf(rim_g, g_g, blend_core);
            float b_lin = lerpf(rim_b, g_b, blend_core);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Steep heightfield: neutral wall = 0.58, torn raised paint lip = +0.24, deep V-gouge = -0.56
            float h = 0.58f + best_rim * 0.24f * (0.55f + 0.45f * fine_n)
                            - best_depth * 0.56f
                            + (stria_n - 0.5f) * 0.06f * best_groove;
            height[idx] = clampf(h, 0.0f, 1.0f);
        }
    }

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
            roughness_val=0.12,
            metallic_val=0.0,
            specular_val=0.78,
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
