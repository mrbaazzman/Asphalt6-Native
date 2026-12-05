#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "video.h"
#include "mem.h"

/* Verified DeviceConfig static data addresses in libasphalt6.so / build/guest.bin */
#define DC_MENU_CAR_LOD         0x0105fa88u /* int32 (0..3) */
#define DC_GAMEPLAY_CAR_LOD     0x0105fa8cu /* int32 (0..3) */
#define DC_DEFAULT_CAR_LOD      0x0105fa90u /* int32 (0..3) */
#define DC_DEVICE_TYPE          0x0105fa94u /* int32 (0..10) */
#define DC_GAMEPLAY_FACTOR_LOD  0x0105fa98u /* float */
#define DC_USE_MESH_SHADOW      0x0105fa9cu /* uint8 */
#define DC_RT_SCREEN_RATIO      0x0105faa0u /* float */
#define DC_USE_AI_PARTICLES     0x0105faa4u /* uint8 */
#define DC_USE_PLR_PARTICLES    0x0105faa5u /* uint8 */
#define DC_USE_FULL_SOUNDS      0x0105faa6u /* uint8 */
#define DC_CAR_PARTICLE_MULT    0x0105faa8u /* float */
#define DC_SKIDMARKS_LEN        0x0105faacu /* int32 */
#define DC_NITRO_TRAIL_LEN      0x0105fab0u /* int32 */
#define DC_NEAR_CLIP_DIST       0x0105fab4u /* float */
#define DC_CRASH_AMP_MOD        0x0105fab8u /* float */
#define DC_DRAW_INTERIOR        0x010f8bb0u /* uint8 */
#define DC_GAMEPLAY_FAR_CLIP    0x010f8bb4u /* float */
#define DC_USE_DYN_RATIO        0x010f8bb8u /* uint8 */
#define DC_USE_ADRENALINE_NITRO 0x010f8bb9u /* uint8 */
#define DC_USE_ROAD_REFLEXION   0x010f8bbau /* uint8 (GLES1-only planar check) */
#define DC_USE_GARAGE_REFL      0x010f8bbbu /* uint8 */
#define DC_USE_ONE_CAR_MODEL    0x010f8bbcu /* uint8 */
#define DC_USE_CAR_MORPH_MESH   0x010f8bbeu /* uint8 */
#define DC_NB_RACE_CAR_AUDIO    0x010f8bc0u /* int32 */
#define DC_IS_LOWRES_PLATFORM   0x010f8bc4u /* uint8 */
#define DC_IS_LOWRES_SCREEN     0x010f8bc5u /* uint8 */

static int g_res_preset   = VIDEO_RES_1080P;
static int g_fullscreen   = 1;
static int g_quality      = VIDEO_QUAL_ULTRA;
static int g_draw_dist    = VIDEO_DIST_ULTRA;
static int g_msaa         = 4;
static int g_aniso        = 16;
static int g_mesh_shadow  = 1;
static int g_ui_dirty     = 0;

static void write_f32(uint8_t *mem, uint32_t addr, float v) {
    uint32_t bits = 0;
    memcpy(&bits, &v, 4u);
    st4(mem, addr, bits);
}

static void video_cfg_path(char *out, size_t cap) {
    snprintf(out, cap, "userdata/video.cfg");
}

void video_reset_defaults(void) {
    g_res_preset  = VIDEO_RES_1080P;
    g_fullscreen  = 1;
    g_quality     = VIDEO_QUAL_ULTRA;
    g_draw_dist   = VIDEO_DIST_ULTRA;
    g_msaa        = 4;
    g_aniso       = 16;
    g_mesh_shadow = 1;
    g_ui_dirty    = 1;
}

void video_save(void) {
    char path[256];
    video_cfg_path(path, sizeof(path));
#ifdef _WIN32
    CreateDirectoryA("userdata", NULL);
#endif
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "# Asphalt 6 PC Video Configuration\n");
    fprintf(f, "res_preset=%d\n",  g_res_preset);
    fprintf(f, "fullscreen=%d\n",  g_fullscreen ? 1 : 0);
    fprintf(f, "quality=%d\n",     g_quality);
    fprintf(f, "draw_dist=%d\n",   g_draw_dist);
    fprintf(f, "msaa=%d\n",        g_msaa);
    fprintf(f, "aniso=%d\n",       g_aniso);
    fprintf(f, "mesh_shadow=%d\n", g_mesh_shadow ? 1 : 0);
    fclose(f);
}

void video_load(void) {
    char path[256];
    video_cfg_path(path, sizeof(path));
    FILE *f = fopen(path, "rb");
    if (!f) {
        video_save();
        return;
    }
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        char *eq = strchr(line, '=');
        if (!eq || line[0] == '#') continue;
        *eq = '\0';
        const char *key = line;
        int val = atoi(eq + 1);
        if (strcmp(key, "res_preset") == 0) {
            if (val >= 0 && val < VIDEO_RES_COUNT) g_res_preset = val;
        } else if (strcmp(key, "fullscreen") == 0) {
            g_fullscreen = val ? 1 : 0;
        } else if (strcmp(key, "quality") == 0) {
            if (val >= 0 && val < VIDEO_QUAL_COUNT) g_quality = val;
        } else if (strcmp(key, "draw_dist") == 0) {
            if (val >= 0 && val < VIDEO_DIST_COUNT) g_draw_dist = val;
        } else if (strcmp(key, "msaa") == 0) {
            if (val == 0 || val == 2 || val == 4) g_msaa = val;
        } else if (strcmp(key, "aniso") == 0) {
            if (val == 0 || val == 4 || val == 8 || val == 16) g_aniso = val;
        } else if (strcmp(key, "mesh_shadow") == 0) {
            g_mesh_shadow = val ? 1 : 0;
        }
    }
    fclose(f);
}

void video_init(void) {
    video_reset_defaults();
    video_load();
    g_ui_dirty = 0;
}

int  video_get_res_preset(void) { return g_res_preset; }
void video_cycle_res_preset(void) {
    g_res_preset = (g_res_preset + 1) % VIDEO_RES_COUNT;
    g_ui_dirty = 1;
    video_save();
}

void video_get_render_size(int mon_w, int mon_h, int *out_w, int *out_h) {
    int w = 1920, h = 1080;
    switch (g_res_preset) {
    case VIDEO_RES_NATIVE:
        w = (mon_w >= 640) ? mon_w : 1920;
        h = (mon_h >= 480) ? mon_h : 1080;
        break;
    case VIDEO_RES_1440P: w = 2560; h = 1440; break;
    case VIDEO_RES_4K:     w = 3840; h = 2160; break;
    case VIDEO_RES_900P:   w = 1600; h = 900;  break;
    case VIDEO_RES_720P:   w = 1280; h = 720;  break;
    case VIDEO_RES_1080P:
    default:               w = 1920; h = 1080; break;
    }
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
}

const char *video_res_label(void) {
    switch (g_res_preset) {
    case VIDEO_RES_NATIVE: return "NATIVE";
    case VIDEO_RES_1440P:  return "1440P";
    case VIDEO_RES_4K:     return "4K UHD";
    case VIDEO_RES_900P:   return "900P";
    case VIDEO_RES_720P:   return "720P";
    case VIDEO_RES_1080P:
    default:               return "1080P FHD";
    }
}

int  video_get_fullscreen(void) { return g_fullscreen; }
void video_set_fullscreen(int fs) {
    g_fullscreen = fs ? 1 : 0;
    g_ui_dirty = 1;
    video_save();
}

int  video_get_quality(void) { return g_quality; }
void video_cycle_quality(void) {
    g_quality = (g_quality + 1) % VIDEO_QUAL_COUNT;
    g_ui_dirty = 1;
    video_save();
}
const char *video_quality_label(void) {
    switch (g_quality) {
    case VIDEO_QUAL_STD:   return "STANDARD";
    case VIDEO_QUAL_HIGH:  return "HIGH";
    case VIDEO_QUAL_ULTRA:
    default:               return "ULTRA";
    }
}

int  video_get_draw_dist(void) { return g_draw_dist; }
void video_cycle_draw_dist(void) {
    g_draw_dist = (g_draw_dist + 1) % VIDEO_DIST_COUNT;
    g_ui_dirty = 1;
    video_save();
}
const char *video_draw_dist_label(void) {
    switch (g_draw_dist) {
    case VIDEO_DIST_STD:   return "STANDARD";
    case VIDEO_DIST_FAR:   return "FAR";
    case VIDEO_DIST_ULTRA:
    default:               return "ULTRA FAR";
    }
}
float video_get_far_clip(void) {
    switch (g_draw_dist) {
    case VIDEO_DIST_STD:   return 200000.0f;
    case VIDEO_DIST_FAR:   return 320000.0f;
    case VIDEO_DIST_ULTRA:
    default:               return 500000.0f;
    }
}
float video_get_fog_start(void) {
    switch (g_draw_dist) {
    case VIDEO_DIST_STD:   return 5000.0f;
    case VIDEO_DIST_FAR:   return 14000.0f;
    case VIDEO_DIST_ULTRA:
    default:               return 24000.0f;
    }
}

int  video_get_msaa(void) { return g_msaa; }
void video_cycle_msaa(void) {
    if (g_msaa == 4) g_msaa = 2;
    else if (g_msaa == 2) g_msaa = 0;
    else g_msaa = 4;
    g_ui_dirty = 1;
    video_save();
}

int  video_get_aniso(void) { return g_aniso; }
void video_cycle_aniso(void) {
    if (g_aniso == 16) g_aniso = 8;
    else if (g_aniso == 8) g_aniso = 4;
    else if (g_aniso == 4) g_aniso = 0;
    else g_aniso = 16;
    g_ui_dirty = 1;
    video_save();
}

int  video_get_mesh_shadow(void) { return g_mesh_shadow; }
void video_set_mesh_shadow(int on) {
    g_mesh_shadow = on ? 1 : 0;
    g_ui_dirty = 1;
    video_save();
}

int  video_consume_ui_dirty(void) { int d = g_ui_dirty; g_ui_dirty = 0; return d; }
void video_mark_ui_dirty(void) { g_ui_dirty = 1; }

void video_apply_device_config(uint8_t *mem) {
    if (!mem || guest_mem_size < 0x01100000u) return;

    mem[DC_IS_LOWRES_PLATFORM] = 0u;
    mem[DC_IS_LOWRES_SCREEN]   = 0u;
    mem[DC_USE_DYN_RATIO]      = 0u;
    write_f32(mem, DC_RT_SCREEN_RATIO, 1.0f);
    mem[DC_USE_ADRENALINE_NITRO] = 1u;
    mem[DC_USE_ONE_CAR_MODEL]    = 0u;
    mem[DC_USE_ROAD_REFLEXION]   = 0u; /* Planar reflection in TrackScene requires GLES1 fixed-func */

    if (g_quality == VIDEO_QUAL_ULTRA) {
        st4(mem, DC_DEVICE_TYPE,      10u);
        st4(mem, DC_MENU_CAR_LOD,     3u);
        st4(mem, DC_GAMEPLAY_CAR_LOD, 3u);
        st4(mem, DC_DEFAULT_CAR_LOD,  3u);
        mem[DC_DRAW_INTERIOR]       = 1u;
        mem[DC_USE_GARAGE_REFL]     = 1u;
        mem[DC_USE_CAR_MORPH_MESH]  = 1u;
        mem[DC_USE_AI_PARTICLES]    = 1u;
        mem[DC_USE_PLR_PARTICLES]   = 1u;
        write_f32(mem, DC_CAR_PARTICLE_MULT, 1.5f);
        st4(mem, DC_SKIDMARKS_LEN,    48u);
        st4(mem, DC_NITRO_TRAIL_LEN,  12u);
        mem[DC_USE_FULL_SOUNDS]     = 1u;
        st4(mem, DC_NB_RACE_CAR_AUDIO, 3u);
        mem[DC_USE_MESH_SHADOW]     = g_mesh_shadow ? 1u : 0u;
    } else if (g_quality == VIDEO_QUAL_HIGH) {
        st4(mem, DC_DEVICE_TYPE,      7u);
        st4(mem, DC_MENU_CAR_LOD,     3u);
        st4(mem, DC_GAMEPLAY_CAR_LOD, 3u);
        st4(mem, DC_DEFAULT_CAR_LOD,  3u);
        mem[DC_DRAW_INTERIOR]       = 1u;
        mem[DC_USE_GARAGE_REFL]     = 1u;
        mem[DC_USE_CAR_MORPH_MESH]  = 1u;
        mem[DC_USE_AI_PARTICLES]    = 1u;
        mem[DC_USE_PLR_PARTICLES]   = 1u;
        write_f32(mem, DC_CAR_PARTICLE_MULT, 1.0f);
        st4(mem, DC_SKIDMARKS_LEN,    24u);
        st4(mem, DC_NITRO_TRAIL_LEN,  6u);
        mem[DC_USE_FULL_SOUNDS]     = 1u;
        st4(mem, DC_NB_RACE_CAR_AUDIO, 3u);
        mem[DC_USE_MESH_SHADOW]     = g_mesh_shadow ? 1u : 0u;
    } else {
        st4(mem, DC_DEVICE_TYPE,      2u);
        st4(mem, DC_MENU_CAR_LOD,     3u);
        st4(mem, DC_GAMEPLAY_CAR_LOD, 3u);
        st4(mem, DC_DEFAULT_CAR_LOD,  3u);
        mem[DC_DRAW_INTERIOR]       = 1u;
        mem[DC_USE_GARAGE_REFL]     = 1u;
        mem[DC_USE_CAR_MORPH_MESH]  = 0u;
        mem[DC_USE_AI_PARTICLES]    = 0u;
        mem[DC_USE_PLR_PARTICLES]   = 1u;
        write_f32(mem, DC_CAR_PARTICLE_MULT, 0.75f);
        st4(mem, DC_SKIDMARKS_LEN,    16u);
        st4(mem, DC_NITRO_TRAIL_LEN,  5u);
        mem[DC_USE_FULL_SOUNDS]     = 0u;
        st4(mem, DC_NB_RACE_CAR_AUDIO, 2u);
        mem[DC_USE_MESH_SHADOW]     = 0u;
    }

    write_f32(mem, DC_GAMEPLAY_FAR_CLIP, video_get_far_clip());
    write_f32(mem, DC_CRASH_AMP_MOD, 1.0f);
}
