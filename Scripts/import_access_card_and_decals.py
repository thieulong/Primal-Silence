"""
Milestone 16 Asset Importer & Decal Generator:
  1. Access Card (/Game/Assets/Tools/AccessCard/):
     - Unzips Models/lab-assets/access-card/source/umbrella_id_card_02.zip into /tmp/ps_m16_staging/access_card/
     - Imports SM_PS_AccessCard (scaled cleanly to ~13.5 x 30.5 cm game-readable ID card w/ lanyard clip)
     - Imports T_PS_AccessCard_D (basecolor), T_PS_AccessCard_G (gloss), T_PS_AccessCard_M (metalness), T_PS_AccessCard_N (normal)
     - Builds M_PS_AccessCard wiring BaseColor, inverted (1 - Gloss) -> Roughness, Metalness -> Metallic, Normal -> Normal
     - Compiles shaders synchronously via MEL.get_statistics() + Zen DDC warmup pass (zero WorldGridMaterial fallback!)
  2. High-Detail 1024x1024 Blood & Claw Decals (/Game/Materials/Decals/):
     - Generates 1024x1024 RGBA + Tangent-Space Normal PNGs via compiled C (-O3) painter + pure-Python PNG writer:
         * T_PS_BloodSplatter   (+ _N) & T_PS_BloodSplatter_B (+ _N)
         * T_PS_ClawMarks       (+ _N) & T_PS_ClawMarks_B     (+ _N)
     - Builds UE5 DeferredDecal materials (MD_DEFERRED_DECAL, BLEND_TRANSLUCENT, DBM_TRANSLUCENT):
         * M_PS_BloodSplatter   (wet specular roughness 0.14, arterial crimson + dried dark-brown outer rim)
         * M_PS_BloodSplatter_B (dripping smear & splatter variant)
         * M_PS_ClawMarks       (3-claw deep normal-mapped parallel metallic gouges + scratched steel + blood trace)
         * M_PS_ClawMarks_B     (4-claw wider parallel metallic gouges + scratched steel + blood trace)
     - Compiles all decal shaders synchronously + Zen DDC warmup pass
  3. Cleans up /tmp/ps_m16_staging/ on completion.

Usage:
  "/Volumes/SSD-250GB/UnrealEngine/UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd" \
    "/Volumes/SSD-250GB/Primal-Silence/PrimalSilence.uproject" \
    -ExecutePythonScript="/Volumes/SSD-250GB/Primal-Silence/Scripts/import_access_card_and_decals.py" \
    -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
"""

import os
import shutil
import struct
import subprocess
import time
import zipfile
import zlib
import unreal


PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
ACCESS_CARD_ROOT = os.path.normpath(os.path.join(PROJECT_DIR, "Models", "lab-assets", "access-card"))
STAGING_ROOT = "/tmp/ps_m16_staging"

CARD_DEST = "/Game/Assets/Tools/AccessCard"
DECAL_DEST = "/Game/Materials/Decals"
TEX_SIZE = 1024

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty


def log(msg: str) -> None:
    unreal.log(f"[ImportM16Assets] {msg}")


def log_err(msg: str) -> None:
    unreal.log_error(f"[ImportM16Assets] {msg}")


def ensure_ue_dir(ue_path: str) -> None:
    if not EAL.does_directory_exist(ue_path):
        EAL.make_directory(ue_path)


# ---------------------------------------------------------------------------
# Pure-Python 8-bit RGB / RGBA PNG writer (zero external dependencies)
# ---------------------------------------------------------------------------
def _png_chunk(chunk_type: bytes, chunk_data: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + chunk_data) & 0xFFFFFFFF
    return struct.pack(">I", len(chunk_data)) + chunk_type + chunk_data + struct.pack(">I", crc)


def write_png(path: str, width: int, height: int, pixel_bytes: bytes, channels: int) -> None:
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
# Fast C (-O3) procedural 1024x1024 Blood Splatter & Metallic Claw Marks painter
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

static inline uint8_t lin_to_srgb_u8(float c) {
    c = clampf(c, 0.0f, 1.0f);
    float s = (c <= 0.0031308f) ? (12.92f * c) : (1.055f * powf(c, 1.0f / 2.4f) - 0.055f);
    return (uint8_t)clampi((int)lroundf(s * 255.0f), 0, 255);
}

static inline uint8_t lin_to_u8(float c) {
    return (uint8_t)clampi((int)lroundf(clampf(c, 0.0f, 1.0f) * 255.0f), 0, 255);
}

// Strict border fade: guarantees A=0 across >= 44px margin on all 4 edges (ZERO box edges)
static float border_mask(float u, float v) {
    float mx = smoothstep(0.045f, 0.125f, u) * smoothstep(0.045f, 0.125f, 1.0f - u);
    float my = smoothstep(0.045f, 0.125f, v) * smoothstep(0.045f, 0.125f, 1.0f - v);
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
// 1. T_PS_BloodSplatter : Deep arterial crimson pool + dried dark-brown outer rim,
//    organic radial arterial velocity streaks & fine micro-droplet spray
// ---------------------------------------------------------------------------
static void paint_blood_splatter(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.47f, 0.51f, 0.138f, 1.38f,  0.34f },
        { 0.58f, 0.44f, 0.102f, 1.54f, -0.42f },
        { 0.38f, 0.57f, 0.095f, 1.32f,  0.86f },
        { 0.54f, 0.61f, 0.078f, 1.62f,  0.16f },
        { 0.36f, 0.42f, 0.068f, 1.46f, -0.84f },
        { 0.65f, 0.53f, 0.058f, 1.70f,  0.22f },
        { 0.46f, 0.37f, 0.056f, 1.44f,  1.12f },
        { 0.50f, 0.49f, 0.108f, 1.16f, -0.18f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    typedef struct { float ax, ay, bx, by, r0, r1; } Streak;
    Streak streaks[48];
    uint32_t rng = 0x51A77E29u;
    for (int i = 0; i < 48; ++i) {
        float ang = ((float)i / 48.0f) * 6.2831853f + (rand_seq(&rng) - 0.5f) * 0.24f;
        float d0 = 0.06f + rand_seq(&rng) * 0.09f;
        float len = 0.05f + powf(rand_seq(&rng), 0.88f) * 0.27f;
        streaks[i].ax = 0.50f + cosf(ang) * d0;
        streaks[i].ay = 0.50f + sinf(ang) * d0;
        streaks[i].bx = 0.50f + cosf(ang) * (d0 + len);
        streaks[i].by = 0.50f + sinf(ang) * (d0 + len);
        streaks[i].r0 = 0.0052f + rand_seq(&rng) * 0.0105f;
        streaks[i].r1 = 0.0011f + rand_seq(&rng) * 0.0030f;
    }

    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[180];
    for (int i = 0; i < 180; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.11f + powf(rand_seq(&rng), 0.76f) * 0.32f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.50f + sinf(ang) * dist;
        float base_r = (i < 60)
            ? (0.0030f + powf(rand_seq(&rng), 1.65f) * 0.014f)
            : (0.0013f + powf(rand_seq(&rng), 2.15f) * 0.005f);
        float elong = 1.25f + rand_seq(&rng) * 1.55f;
        drops[i].rx = base_r * elong;
        drops[i].ry = base_r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx = (fbm(u * 8.5f, v * 8.5f, 4, 101) - 0.5f) * 0.064f;
            float wy = (fbm(u * 8.5f + 13.7f, v * 8.5f + 5.1f, 4, 202) - 0.5f) * 0.064f;
            float wu = u + wx;
            float wv = v + wy;
            float ruffle = (fbm(u * 38.0f, v * 38.0f, 3, 303) - 0.5f) * 0.017f
                         + (fbm(u * 94.0f, v * 94.0f, 2, 307) - 0.5f) * 0.0055f;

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

            float streak_field = 0.0f;
            for (int i = 0; i < 48; ++i) {
                float t = 0.0f;
                float d = dist_seg(u + wx * 0.25f, v + wy * 0.25f,
                                   streaks[i].ax, streaks[i].ay,
                                   streaks[i].bx, streaks[i].by, &t);
                float tip_swell = smoothstep(0.82f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                float rad = lerpf(streaks[i].r0, streaks[i].r1, t) * (1.0f + 0.58f * tip_swell);
                if (d < rad * 1.38f) {
                    float s = smoothstep(rad * 1.18f, rad * 0.68f, d);
                    if (s > streak_field) streak_field = s;
                }
            }

            float drop_field = 0.0f;
            for (int i = 0; i < 180; ++i) {
                float dx = (u + wx * 0.12f) - drops[i].x;
                float dy = (v + wy * 0.12f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.28f) {
                    float s = smoothstep(1.12f, 0.70f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            float pool_alpha = smoothstep(0.41f, 0.51f, field);
            float dried_halo = smoothstep(0.32f, 0.43f, field) * (1.0f - pool_alpha) * 0.62f;
            float raw_alpha = fmaxf(fmaxf(pool_alpha, dried_halo), fmaxf(streak_field * 0.95f, drop_field * 0.95f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float wet_core = smoothstep(0.48f, 0.96f, field);
            float outer_rim = smoothstep(0.34f, 0.49f, field) * (1.0f - smoothstep(0.49f, 0.72f, field));
            float clot_n = fbm(u * 28.0f, v * 28.0f, 4, 404);
            float micro_n = fbm(u * 82.0f, v * 82.0f, 2, 409);

            // Deep arterial crimson center + dried dark-brown oxidized outer rim
            float r_wet = lerpf(0.28f, 0.11f, wet_core * 0.76f + clot_n * 0.24f);
            float g_wet = lerpf(0.012f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);
            float b_wet = lerpf(0.011f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);

            float dry_mix = clampf(outer_rim * 0.88f + (dried_halo > 0.01f ? 0.92f : 0.0f), 0.0f, 1.0f);
            float r_lin = lerpf(r_wet, 0.048f + 0.018f * micro_n, dry_mix);
            float g_lin = lerpf(g_wet, 0.012f + 0.004f * micro_n, dry_mix);
            float b_lin = lerpf(b_wet, 0.006f + 0.002f * micro_n, dry_mix);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (pool_alpha * 0.56f + wet_core * 0.30f + outer_rim * 0.15f + streak_field * 0.32f + drop_field * 0.28f)
                        * (0.91f + 0.09f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 11.0f);
    write_raw(dir, "T_PS_BloodSplatter.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_PS_BloodSplatter_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 2. T_PS_BloodSplatter_B : Violent wall impact smear + gravity drips & droplets
// ---------------------------------------------------------------------------
static void paint_blood_splatter_b(const char *dir, uint8_t *rgba, float *height, uint8_t *norm_rgb) {
    typedef struct { float x, y, r, stretch, angle; } Lobe;
    const Lobe lobes[] = {
        { 0.46f, 0.29f, 0.124f, 1.40f, -0.24f },
        { 0.58f, 0.33f, 0.088f, 1.46f,  0.40f },
        { 0.37f, 0.35f, 0.080f, 1.32f, -0.52f },
        { 0.51f, 0.23f, 0.070f, 1.50f,  0.12f },
        { 0.64f, 0.27f, 0.050f, 1.46f, -0.34f },
    };
    const int nl = (int)(sizeof(lobes) / sizeof(lobes[0]));

    typedef struct { float x0, y0, y1, w, wobble; } Drip;
    const Drip drips[] = {
        { 0.34f, 0.34f, 0.70f, 0.0076f,  0.009f },
        { 0.39f, 0.32f, 0.81f, 0.0096f, -0.008f },
        { 0.44f, 0.30f, 0.88f, 0.0112f,  0.010f },
        { 0.49f, 0.29f, 0.91f, 0.0128f, -0.011f },
        { 0.53f, 0.32f, 0.78f, 0.0092f,  0.009f },
        { 0.57f, 0.33f, 0.85f, 0.0102f, -0.008f },
        { 0.61f, 0.32f, 0.67f, 0.0072f,  0.007f },
        { 0.65f, 0.29f, 0.59f, 0.0062f, -0.006f },
        { 0.46f, 0.34f, 0.64f, 0.0072f,  0.006f },
        { 0.51f, 0.35f, 0.73f, 0.0082f, -0.007f },
    };
    const int nd = (int)(sizeof(drips) / sizeof(drips[0]));

    typedef struct { float x, y, rx, ry, ca, sa; } Drop;
    Drop drops[130];
    uint32_t rng = 0xB100D899u;
    for (int i = 0; i < 130; ++i) {
        float ang = rand_seq(&rng) * 6.2831853f;
        float dist = 0.09f + powf(rand_seq(&rng), 0.78f) * 0.31f;
        drops[i].x = 0.50f + cosf(ang) * dist;
        drops[i].y = 0.34f + sinf(ang) * dist * 0.92f;
        float r = (i < 42)
            ? (0.0028f + powf(rand_seq(&rng), 1.8f) * 0.0115f)
            : (0.0014f + powf(rand_seq(&rng), 2.1f) * 0.0046f);
        drops[i].rx = r * (1.2f + rand_seq(&rng) * 1.25f);
        drops[i].ry = r;
        drops[i].ca = cosf(ang);
        drops[i].sa = sinf(ang);
    }

    for (int y = 0; y < SZ; ++y) {
        float v = (y + 0.5f) / (float)SZ;
        for (int x = 0; x < SZ; ++x) {
            float u = (x + 0.5f) / (float)SZ;

            float wx = (fbm(u * 9.0f, v * 9.0f, 4, 511) - 0.5f) * 0.054f;
            float wy = (fbm(u * 9.0f + 9.2f, v * 9.0f + 3.4f, 4, 612) - 0.5f) * 0.054f;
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

            float drip_field = 0.0f;
            for (int i = 0; i < nd; ++i) {
                if (v >= drips[i].y0 - 0.02f && v <= drips[i].y1 + 0.03f) {
                    float t = clampf((v - drips[i].y0) / fmaxf(0.01f, drips[i].y1 - drips[i].y0), 0.0f, 1.0f);
                    float cx = drips[i].x0 + sinf(t * 9.5f + (float)i * 1.7f) * drips[i].wobble * (0.4f + 0.6f * t);
                    float tip_bulb = smoothstep(0.84f, 0.96f, t) * (1.0f - smoothstep(0.96f, 1.0f, t));
                    float w = drips[i].w * (1.0f - 0.35f * t + 0.95f * tip_bulb);
                    float d = fabsf(u - cx);
                    float top_fade = smoothstep(drips[i].y0 - 0.015f, drips[i].y0 + 0.025f, v);
                    float bot_fade = 1.0f - smoothstep(drips[i].y1 - 0.012f, drips[i].y1 + 0.018f, v);
                    float s = smoothstep(w * 1.25f, w * 0.62f, d) * top_fade * bot_fade;
                    if (s > drip_field) drip_field = s;
                }
            }

            float drop_field = 0.0f;
            for (int i = 0; i < 130; ++i) {
                float dx = (u + wx * 0.10f) - drops[i].x;
                float dy = (v + wy * 0.10f) - drops[i].y;
                float lx = (dx * drops[i].ca + dy * drops[i].sa) / drops[i].rx;
                float ly = (-dx * drops[i].sa + dy * drops[i].ca) / drops[i].ry;
                float d = sqrtf(lx * lx + ly * ly);
                if (d < 1.25f) {
                    float s = smoothstep(1.10f, 0.72f, d);
                    if (s > drop_field) drop_field = s;
                }
            }

            float pool_alpha = smoothstep(0.41f, 0.51f, field);
            float dried_halo = smoothstep(0.32f, 0.43f, field) * (1.0f - pool_alpha) * 0.60f;
            float raw_alpha = fmaxf(fmaxf(pool_alpha, dried_halo), fmaxf(drip_field * 0.96f, drop_field * 0.94f));
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            float wet_core = fmaxf(smoothstep(0.48f, 0.94f, field), drip_field * 0.78f);
            float outer_rim = smoothstep(0.34f, 0.49f, field) * (1.0f - smoothstep(0.49f, 0.70f, field));
            float clot_n = fbm(u * 26.0f, v * 26.0f, 4, 814);
            float micro_n = fbm(u * 80.0f, v * 80.0f, 2, 819);

            float r_wet = lerpf(0.26f, 0.10f, wet_core * 0.76f + clot_n * 0.24f);
            float g_wet = lerpf(0.011f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);
            float b_wet = lerpf(0.010f, 0.004f, wet_core * 0.75f + clot_n * 0.25f);

            float dry_mix = clampf(outer_rim * 0.85f + (dried_halo > 0.01f ? 0.90f : 0.0f), 0.0f, 1.0f);
            float r_lin = lerpf(r_wet, 0.046f + 0.016f * micro_n, dry_mix);
            float g_lin = lerpf(g_wet, 0.011f + 0.004f * micro_n, dry_mix);
            float b_lin = lerpf(b_wet, 0.006f + 0.002f * micro_n, dry_mix);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            height[idx] = (pool_alpha * 0.54f + drip_field * 0.46f + wet_core * 0.26f + drop_field * 0.26f)
                        * (0.91f + 0.09f * clot_n);
        }
    }

    bake_normal_from_height(height, norm_rgb, 10.5f);
    write_raw(dir, "T_PS_BloodSplatter_B.rgba", rgba, (size_t)SZ * SZ * 4);
    write_raw(dir, "T_PS_BloodSplatter_B_N.rgb", norm_rgb, (size_t)SZ * SZ * 3);
}

// ---------------------------------------------------------------------------
// 3 & 4. T_PS_ClawMarks (3-claw) & T_PS_ClawMarks_B (4-claw)
//        Deep normal-mapped parallel metallic gouges with bright scratched
//        steel burred edges and subtle dried arterial blood trace in grooves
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

            float chip_n = fbm(u * 36.0f, v * 36.0f, 4, seed + 17);
            float fine_n = fbm(u * 102.0f, v * 102.0f, 3, seed + 53);
            float stria_n = fbm(u * 150.0f, v * 26.0f, 2, seed + 71);
            float warp_u = (fbm(u * 18.0f, v * 18.0f, 3, seed + 91) - 0.5f) * 0.010f;
            float warp_v = (fbm(u * 18.0f + 7.1f, v * 18.0f + 2.3f, 3, seed + 131) - 0.5f) * 0.010f;
            float pu = u + warp_u;
            float pv = v + warp_v;

            float best_groove = 0.0f;
            float best_rim    = 0.0f;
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

                float taper = powf(sinf(clampf(best_t, 0.0f, 1.0f) * 3.14159265f), 0.82f);
                float jag = 0.74f + 0.52f * chip_n;
                float half_w = arcs[a].max_w * taper * jag;

                if (half_w > 1e-4f) {
                    float g = smoothstep(half_w * 1.06f, half_w * 0.44f, min_d);
                    float v_profile = clampf(1.0f - (min_d / (half_w * 1.04f)), 0.0f, 1.0f);
                    float d_val = powf(v_profile, 0.72f) * arcs[a].depth * taper;
                    if (g > best_groove) best_groove = g;
                    if (d_val > best_depth) best_depth = d_val;

                    // Scratched bare steel burred edges flanking the gouge
                    float rim_outer = half_w * (2.3f + 1.8f * chip_n);
                    float rim_mask = smoothstep(rim_outer, half_w * 0.90f, min_d) * (1.0f - g * 0.88f);
                    float steel_burr = smoothstep(0.38f, 0.54f, chip_n * 0.60f + fine_n * 0.40f);
                    float r_val = rim_mask * steel_burr * powf(taper, 0.68f);
                    if (r_val > best_rim) best_rim = r_val;
                }
            }

            float raw_alpha = clampf(fmaxf(best_groove, best_rim * 0.95f), 0.0f, 1.0f);
            float alpha = clampf(raw_alpha * border_mask(u, v), 0.0f, 1.0f);

            // Deep dark metallic V-gouge with subtle arterial blood trace in deepest score
            float blood_trace = smoothstep(0.46f, 0.86f, best_depth) * smoothstep(0.44f, 0.74f, chip_n);
            float g_r = lerpf(0.018f, 0.145f, blood_trace) * (0.76f + 0.48f * stria_n);
            float g_g = lerpf(0.020f, 0.009f, blood_trace) * (0.76f + 0.48f * stria_n);
            float g_b = lerpf(0.024f, 0.009f, blood_trace) * (0.76f + 0.48f * stria_n);

            // Cool bright scratched bare-steel edge burrs so slashes gleam sharply on dark sci-fi steel
            float steel_lum = lerpf(0.34f, 0.62f, fine_n * 0.55f + stria_n * 0.45f);
            float rim_r = steel_lum * 0.94f;
            float rim_g = steel_lum * 0.98f;
            float rim_b = steel_lum * 1.05f;

            float blend_core = smoothstep(0.22f, 0.54f, best_groove);
            float r_lin = lerpf(rim_r, g_r, blend_core);
            float g_lin = lerpf(rim_g, g_g, blend_core);
            float b_lin = lerpf(rim_b, g_b, blend_core);

            size_t idx = (size_t)y * SZ + x;
            rgba[idx * 4 + 0] = lin_to_srgb_u8(r_lin);
            rgba[idx * 4 + 1] = lin_to_srgb_u8(g_lin);
            rgba[idx * 4 + 2] = lin_to_srgb_u8(b_lin);
            rgba[idx * 4 + 3] = lin_to_u8(alpha);

            // Steep heightfield for deep normal-mapped metallic gouges
            float h = 0.58f + best_rim * 0.26f * (0.55f + 0.45f * fine_n)
                            - best_depth * 0.58f
                            + (stria_n - 0.5f) * 0.07f * best_groove;
            height[idx] = clampf(h, 0.0f, 1.0f);
        }
    }

    bake_normal_from_height(height, norm_rgb, 28.0f);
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

    paint_blood_splatter(dir, rgba, height, norm_rgb);
    paint_blood_splatter_b(dir, rgba, height, norm_rgb);

    // T_PS_ClawMarks: 3 parallel curved metallic Indoraptor gouges
    const ClawArc claw_3[3] = {
        { 0.29f, 0.14f, 0.35f, 0.50f, 0.28f, 0.85f, 0.023f, 0.94f },
        { 0.49f, 0.09f, 0.56f, 0.50f, 0.48f, 0.91f, 0.028f, 1.00f },
        { 0.69f, 0.16f, 0.74f, 0.52f, 0.67f, 0.84f, 0.022f, 0.90f },
    };
    paint_claw_marks(dir, "T_PS_ClawMarks.rgba", "T_PS_ClawMarks_N.rgb",
                     claw_3, 3, 2026u, rgba, height, norm_rgb);

    // T_PS_ClawMarks_B: 4 wider-splayed savage parallel metallic gouges
    const ClawArc claw_4[4] = {
        { 0.20f, 0.18f, 0.26f, 0.52f, 0.19f, 0.83f, 0.019f, 0.86f },
        { 0.39f, 0.10f, 0.46f, 0.48f, 0.38f, 0.89f, 0.025f, 1.00f },
        { 0.59f, 0.12f, 0.65f, 0.51f, 0.58f, 0.88f, 0.024f, 0.96f },
        { 0.78f, 0.20f, 0.83f, 0.54f, 0.76f, 0.81f, 0.018f, 0.82f },
    };
    paint_claw_marks(dir, "T_PS_ClawMarks_B.rgba", "T_PS_ClawMarks_B_N.rgb",
                     claw_4, 4, 7777u, rgba, height, norm_rgb);

    free(rgba);
    free(height);
    free(norm_rgb);
    printf("M16_DECAL_PAINTER_OK\n");
    return 0;
}
"""


# ---------------------------------------------------------------------------
# Generic Texture & Material Helpers
# ---------------------------------------------------------------------------
def import_texture(file_path: str, dest_dir: str, asset_name: str, tex_kind: str, clamp_uv: bool = False):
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


# ---------------------------------------------------------------------------
# 1. Access Card Import & PBR Material (with 1 - Gloss -> Roughness)
# ---------------------------------------------------------------------------
def import_access_card():
    log("=== 1. Importing Access Card (SM_PS_AccessCard & M_PS_AccessCard) ===")
    card_stage = os.path.join(STAGING_ROOT, "access_card")
    os.makedirs(card_stage, exist_ok=True)

    zip_path = os.path.join(ACCESS_CARD_ROOT, "source", "umbrella_id_card_02.zip")
    if not os.path.isfile(zip_path):
        raise RuntimeError(f"Missing access card zip: {zip_path}")

    with zipfile.ZipFile(zip_path, "r") as zf:
        zf.extractall(card_stage)

    obj_path = None
    for root, _, files in os.walk(card_stage):
        for fn in files:
            if fn.lower().endswith(".obj"):
                obj_path = os.path.join(root, fn)
                break
        if obj_path:
            break
    if not obj_path:
        raise RuntimeError(f"No .obj found in {zip_path}")
    log(f"Extracted OBJ: {obj_path}")

    tex_dir = os.path.join(ACCESS_CARD_ROOT, "textures")
    t_base = import_texture(os.path.join(tex_dir, "basecolor.tga.png"), CARD_DEST, "T_PS_AccessCard_D", "albedo")
    t_gloss = import_texture(os.path.join(tex_dir, "gloss.tga.png"), CARD_DEST, "T_PS_AccessCard_G", "linear")
    t_metal = import_texture(os.path.join(tex_dir, "metalness.tga.png"), CARD_DEST, "T_PS_AccessCard_M", "linear")
    t_norm = import_texture(os.path.join(tex_dir, "normal.tga.png"), CARD_DEST, "T_PS_AccessCard_N", "normal")

    # Build M_PS_AccessCard with inverted (1 - Gloss) -> Roughness
    mat = create_fresh_material(CARD_DEST, "M_PS_AccessCard")
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    n_base = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, -300)
    n_base.set_editor_property("texture", t_base)
    n_base.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    assert MEL.connect_material_property(n_base, "RGB", MP.MP_BASE_COLOR)

    n_metal = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, -80)
    n_metal.set_editor_property("texture", t_metal)
    n_metal.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    assert MEL.connect_material_property(n_metal, "R", MP.MP_METALLIC)

    # Roughness = 1 - Gloss (MaterialExpressionOneMinus)
    n_gloss = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 140)
    n_gloss.set_editor_property("texture", t_gloss)
    n_gloss.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    n_one_minus = MEL.create_material_expression(mat, unreal.MaterialExpressionOneMinus, -400, 140)
    assert MEL.connect_material_expressions(n_gloss, "R", n_one_minus, "")
    assert MEL.connect_material_property(n_one_minus, "", MP.MP_ROUGHNESS)

    n_norm = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -720, 360)
    n_norm.set_editor_property("texture", t_norm)
    n_norm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    assert MEL.connect_material_property(n_norm, "RGB", MP.MP_NORMAL)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    assert EAL.save_asset(f"{CARD_DEST}/M_PS_AccessCard", only_if_is_dirty=False)
    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 4:
        raise RuntimeError(f"M_PS_AccessCard failed shader compile verification: {stats}")
    log(
        f"Compiled & saved {CARD_DEST}/M_PS_AccessCard "
        f"(ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )

    # Import SM_PS_AccessCard (raw OBJ is ~54 x 122 x 8.8 mm -> scale 0.25 => ~13.5 x 30.5 x 2.2 cm)
    ensure_ue_dir(CARD_DEST)
    task = unreal.AssetImportTask()
    task.filename = obj_path
    task.destination_path = CARD_DEST
    task.destination_name = "SM_PS_AccessCard"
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
    sm_data.import_uniform_scale = 0.25
    task.options = opts

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    mesh_path = f"{CARD_DEST}/SM_PS_AccessCard"
    mesh = EAL.load_asset(mesh_path)
    if not mesh:
        for p in list(task.imported_object_paths):
            obj = EAL.load_asset(p)
            if isinstance(obj, unreal.StaticMesh):
                mesh = obj
                break
    if not mesh:
        raise RuntimeError(f"Failed to import {mesh_path}")

    for idx in range(len(mesh.static_materials)):
        mesh.set_material(idx, mat)
    assert EAL.save_asset(mesh_path, only_if_is_dirty=False)

    bb = mesh.get_bounding_box()
    sz = bb.max - bb.min
    log(
        f"BOUNDS [SM_PS_AccessCard] ({mesh.get_path_name()}): "
        f"Min=({bb.min.x:.2f}, {bb.min.y:.2f}, {bb.min.z:.2f}) "
        f"Max=({bb.max.x:.2f}, {bb.max.y:.2f}, {bb.max.z:.2f}) "
        f"Size=({sz.x:.2f}, {sz.y:.2f}, {sz.z:.2f}) Slots={len(mesh.static_materials)}"
    )
    return mat


# ---------------------------------------------------------------------------
# 2. High-Detail 1024x1024 Blood Splatter & Metallic Claw Marks Decals
# ---------------------------------------------------------------------------
def build_decal_material(
    name: str,
    albedo_tex: unreal.Texture2D,
    normal_tex: unreal.Texture2D,
    roughness_val: float,
    metallic_val: float,
    specular_val: float,
) -> unreal.Material:
    mat = create_fresh_material(DECAL_DEST, name)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    try:
        mat.set_editor_property("decal_blend_mode", unreal.DecalBlendMode.DBM_TRANSLUCENT)
    except Exception:
        pass

    decal_tex = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, -180)
    decal_tex.set_editor_property("parameter_name", "DecalTex")
    decal_tex.set_editor_property("texture", albedo_tex)
    decal_tex.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    normal_node = MEL.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -560, 220)
    normal_node.set_editor_property("parameter_name", "NormalTex")
    normal_node.set_editor_property("texture", normal_tex)
    normal_node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)

    rough_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 40)
    rough_c.set_editor_property("r", float(roughness_val))

    metal_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, -40)
    metal_c.set_editor_property("r", float(metallic_val))

    spec_c = MEL.create_material_expression(mat, unreal.MaterialExpressionConstant, -320, 120)
    spec_c.set_editor_property("r", float(specular_val))

    assert MEL.connect_material_property(decal_tex, "RGB", MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(decal_tex, "A", MP.MP_OPACITY)
    assert MEL.connect_material_property(metal_c, "", MP.MP_METALLIC)
    assert MEL.connect_material_property(spec_c, "", MP.MP_SPECULAR)
    assert MEL.connect_material_property(rough_c, "", MP.MP_ROUGHNESS)
    assert MEL.connect_material_property(normal_node, "RGB", MP.MP_NORMAL)

    MEL.layout_material_expressions(mat)
    MEL.recompile_material(mat)
    asset_path = f"{DECAL_DEST}/{name}"
    assert EAL.save_asset(asset_path, only_if_is_dirty=False)

    stats = MEL.get_statistics(mat)
    if stats.num_pixel_shader_instructions <= 0 or stats.num_pixel_texture_samples < 2:
        raise RuntimeError(f"Decal material {name} failed shader compile verification: {stats}")
    log(
        f"Compiled & saved DeferredDecal {asset_path} "
        f"(roughness={roughness_val}, metallic={metallic_val}, "
        f"ps_inst={stats.num_pixel_shader_instructions}, ps_tex={stats.num_pixel_texture_samples})"
    )
    return mat


def build_decal_instance(
    name: str,
    parent_mat: unreal.Material,
    albedo_tex: unreal.Texture2D,
    normal_tex: unreal.Texture2D,
) -> unreal.MaterialInstanceConstant:
    asset_path = f"{DECAL_DEST}/{name}"
    if EAL.does_asset_exist(asset_path):
        EAL.delete_asset(asset_path)
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mic = asset_tools.create_asset(name, DECAL_DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not mic:
        raise RuntimeError(f"Failed to create MIC {asset_path}")
    MEL.set_material_instance_parent(mic, parent_mat)
    MEL.set_material_instance_texture_parameter_value(mic, "DecalTex", albedo_tex)
    MEL.set_material_instance_texture_parameter_value(mic, "NormalTex", normal_tex)
    MEL.update_material_instance(mic)
    assert EAL.save_asset(asset_path, only_if_is_dirty=False)
    stats = MEL.get_statistics(mic)
    log(f"Compiled & saved DeferredDecal MIC {asset_path} (ps_inst={stats.num_pixel_shader_instructions})")
    return mic


def generate_and_import_decals():
    log("=== 2. Generating & Importing 1024x1024 Blood & Claw Decals ===")
    decal_stage = os.path.join(STAGING_ROOT, "decals")
    os.makedirs(decal_stage, exist_ok=True)

    c_src = os.path.join(decal_stage, "paint_m16_decals.c")
    c_bin = os.path.join(decal_stage, "paint_m16_decals")
    with open(c_src, "w") as f:
        f.write(PAINTER_C_SOURCE)

    subprocess.check_call(["/usr/bin/clang", "-O3", c_src, "-lm", "-o", c_bin])
    out = subprocess.check_output([c_bin, decal_stage], text=True).strip()
    log(f"C decal painter output: {out}")

    specs = [
        ("T_PS_BloodSplatter",     "T_PS_BloodSplatter.rgba",     4, "albedo"),
        ("T_PS_BloodSplatter_N",   "T_PS_BloodSplatter_N.rgb",    3, "normal"),
        ("T_PS_BloodSplatter_B",   "T_PS_BloodSplatter_B.rgba",   4, "albedo"),
        ("T_PS_BloodSplatter_B_N", "T_PS_BloodSplatter_B_N.rgb",  3, "normal"),
        ("T_PS_ClawMarks",         "T_PS_ClawMarks.rgba",         4, "albedo"),
        ("T_PS_ClawMarks_N",       "T_PS_ClawMarks_N.rgb",        3, "normal"),
        ("T_PS_ClawMarks_B",       "T_PS_ClawMarks_B.rgba",       4, "albedo"),
        ("T_PS_ClawMarks_B_N",     "T_PS_ClawMarks_B_N.rgb",      3, "normal"),
    ]

    textures = {}
    for asset_name, raw_file, channels, kind in specs:
        raw_path = os.path.join(decal_stage, raw_file)
        png_path = os.path.join(decal_stage, f"{asset_name}.png")
        with open(raw_path, "rb") as f:
            raw_bytes = f.read()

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
        textures[asset_name] = import_texture(png_path, DECAL_DEST, asset_name, kind, clamp_uv=True)

    m_blood = build_decal_material(
        "M_PS_BloodSplatter",
        textures["T_PS_BloodSplatter"],
        textures["T_PS_BloodSplatter_N"],
        roughness_val=0.14,
        metallic_val=0.0,
        specular_val=0.80,
    )
    m_blood_b = build_decal_instance(
        "M_PS_BloodSplatter_B",
        m_blood,
        textures["T_PS_BloodSplatter_B"],
        textures["T_PS_BloodSplatter_B_N"],
    )

    m_claw = build_decal_material(
        "M_PS_ClawMarks",
        textures["T_PS_ClawMarks"],
        textures["T_PS_ClawMarks_N"],
        roughness_val=0.38,
        metallic_val=0.55,
        specular_val=0.65,
    )
    m_claw_b = build_decal_instance(
        "M_PS_ClawMarks_B",
        m_claw,
        textures["T_PS_ClawMarks_B"],
        textures["T_PS_ClawMarks_B_N"],
    )

    return [m_blood, m_blood_b, m_claw, m_claw_b]


# ---------------------------------------------------------------------------
# 3. Zen DDC Shader Warmup (zero WorldGridMaterial / DefaultDecal fallback!)
# ---------------------------------------------------------------------------
def warmup_shaders_into_ddc():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    card_sm = EAL.load_asset(f"{CARD_DEST}/SM_PS_AccessCard")
    if not world or not actor_sub or not cube:
        return

    spawned = []
    if card_sm:
        a_card = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(240, 0, 100), unreal.Rotator(0, 0, 0))
        c = a_card.get_component_by_class(unreal.StaticMeshComponent)
        c.set_static_mesh(card_sm)
        spawned.append(a_card)

    # Spawn a receiver wall and all 4 decal materials projecting onto it
    wall = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(360, 0, 100), unreal.Rotator(0, 0, 0))
    wall.set_actor_scale3d(unreal.Vector(0.2, 6.0, 4.0))
    wall.get_component_by_class(unreal.StaticMeshComponent).set_static_mesh(cube)
    spawned.append(wall)

    decal_paths = [
        f"{DECAL_DEST}/M_PS_BloodSplatter",
        f"{DECAL_DEST}/M_PS_BloodSplatter_B",
        f"{DECAL_DEST}/M_PS_ClawMarks",
        f"{DECAL_DEST}/M_PS_ClawMarks_B",
    ]
    for i, dp in enumerate(decal_paths):
        dm = EAL.load_asset(dp)
        if not dm:
            continue
        da = actor_sub.spawn_actor_from_class(unreal.DecalActor, unreal.Vector(345, (i - 1.5) * 110.0, 100), unreal.Rotator(0, 0, 0))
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

    steps = 30
    with unreal.ScopedSlowTask(steps, "Warming up M16 AccessCard & Decal shaders into Zen DDC...") as task:
        for _ in range(steps):
            cc.capture_scene()
            task.enter_progress_frame(1)
            time.sleep(0.30)

    for a in spawned + [cap]:
        if unreal.SystemLibrary.is_valid(a):
            actor_sub.destroy_actor(a)
    log("Completed Zen DDC shader warmup for M_PS_AccessCard and all 4 M_PS_* decals.")


def main():
    if os.path.exists(STAGING_ROOT):
        shutil.rmtree(STAGING_ROOT, ignore_errors=True)
    os.makedirs(STAGING_ROOT, exist_ok=True)

    try:
        import_access_card()
        generate_and_import_decals()
        warmup_shaders_into_ddc()
    finally:
        if os.path.exists(STAGING_ROOT):
            shutil.rmtree(STAGING_ROOT, ignore_errors=True)
            log(f"Cleaned up staging directory {STAGING_ROOT}")

    log("=== Milestone 16 Access Card & Horror Decals Import Complete ===")


if __name__ == "__main__":
    main()
