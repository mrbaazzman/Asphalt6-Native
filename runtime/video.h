#ifndef ASPHALT6_VIDEO_H
#define ASPHALT6_VIDEO_H

#include <stdint.h>

typedef enum {
    VIDEO_RES_1080P = 0,   /* 1920 x 1080 (default PC HD) */
    VIDEO_RES_NATIVE,      /* Monitor native resolution */
    VIDEO_RES_1440P,       /* 2560 x 1440 */
    VIDEO_RES_4K,          /* 3840 x 2160 */
    VIDEO_RES_900P,        /* 1600 x 900 */
    VIDEO_RES_720P,        /* 1280 x 720 */
    VIDEO_RES_COUNT
} VideoResPreset;

typedef enum {
    VIDEO_QUAL_STD = 0,    /* Android stock */
    VIDEO_QUAL_HIGH,       /* High mobile/PC */
    VIDEO_QUAL_ULTRA,      /* Ultra PC: max LOD, interior, particles, morph, trails, shadows */
    VIDEO_QUAL_COUNT
} VideoQualityPreset;

typedef enum {
    VIDEO_DIST_STD = 0,    /* Stock 70k / 200k clip */
    VIDEO_DIST_FAR,        /* 300k clip + extended fog */
    VIDEO_DIST_ULTRA,      /* 500k clip + far horizon + distant fog */
    VIDEO_DIST_COUNT
} VideoDistPreset;

void video_init(void);
void video_load(void);
void video_save(void);
void video_reset_defaults(void);

int  video_get_res_preset(void);
void video_cycle_res_preset(void);
void video_get_render_size(int mon_w, int mon_h, int *out_w, int *out_h);
const char *video_res_label(void);

int  video_get_fullscreen(void);
void video_set_fullscreen(int fs);

int  video_get_quality(void);
void video_cycle_quality(void);
const char *video_quality_label(void);

int  video_get_draw_dist(void);
void video_cycle_draw_dist(void);
const char *video_draw_dist_label(void);
float video_get_far_clip(void);
float video_get_fog_start(void);

int  video_get_msaa(void);
void video_cycle_msaa(void);

int  video_get_aniso(void);
void video_cycle_aniso(void);

int  video_get_mesh_shadow(void);
void video_set_mesh_shadow(int on);

int  video_consume_ui_dirty(void);
void video_mark_ui_dirty(void);

/* Apply current PC graphics & draw distance settings directly to guest DeviceConfig memory. */
void video_apply_device_config(uint8_t *mem);

#endif /* ASPHALT6_VIDEO_H */
