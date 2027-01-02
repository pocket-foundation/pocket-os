/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RETRO_ENVIRONMENT_SET_ROTATION          1
#define RETRO_ENVIRONMENT_GET_CAN_DUPE          3
#define RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY  9
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT      10
#define RETRO_ENVIRONMENT_GET_VARIABLE          15
#define RETRO_ENVIRONMENT_SET_VARIABLES         16
#define RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE   17
#define RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY    31
#define RETRO_ENVIRONMENT_SET_GEOMETRY          37
#define RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE (47 | 0x10000)   /* int: bit 0 video, bit 1 audio */
#define RA_ENVIRONMENT_PICTURE_STAYS             (1 | 0x20000)    /* ours (melonDS DS patch 0002): the next picture stays where it is until the core draws again or goes */
#define RA_ENVIRONMENT_PICTURE_GOES              (2 | 0x20000)    /* ours: the core is about to draw over such a picture; returns when nobody reads it any more */
#define RA_ENVIRONMENT_UNTIL_SHOWN              (3 | 0x20000)    /* ours: int *, frames until one is shown (0 = this one); false = no fast forward, every frame counts */
#define RETRO_ENVIRONMENT_GET_THROTTLE_STATE     (71 | 0x10000)   /* how fast the frontend wants to run */
#define RETRO_THROTTLE_FAST_FORWARD 2
struct retro_throttle_state { unsigned mode; float rate; };
#define RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE         13
#define RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION 57
#define RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE     58
#define RETRO_ENVIRONMENT_SHUTDOWN               7
#define RETRO_ENVIRONMENT_SET_HW_RENDER          14
#define RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO     32
#define RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER 56
#define RETRO_ENVIRONMENT_GET_CLEAR_ALL_THREAD_WAITS_CB (3 | 0x800000)
typedef bool (*retro_environment_t)(unsigned cmd, void *data);

/* Cores that draw with the gpu (retroarch_hw.c). */
#define RETRO_HW_FRAME_BUFFER_VALID ((const void *)-1)
#define RETRO_HW_CONTEXT_OPENGLES2        2
#define RETRO_HW_CONTEXT_OPENGLES3        4
#define RETRO_HW_CONTEXT_OPENGLES_VERSION 5
typedef void (*lr_proc_t)(void);
struct retro_hw_render_callback {
    int       context_type;
    void    (*context_reset)(void);
    uintptr_t (*get_current_framebuffer)(void);
    lr_proc_t (*get_proc_address)(const char *sym);
    bool      depth, stencil, bottom_left_origin;
    unsigned  version_major, version_minor;
    bool      cache_context;
    void    (*context_destroy)(void);
    bool      debug_context;
};

struct retro_variable {
    const char *key;
    const char *value;
};

#define RETRO_PIXEL_FORMAT_0RGB1555 0
#define RETRO_PIXEL_FORMAT_XRGB8888 1
#define RETRO_PIXEL_FORMAT_RGB565   2

#define RETRO_DEVICE_JOYPAD   1
#define RETRO_DEVICE_ANALOG   5
#define RETRO_DEVICE_MASK     0xff   /* subclassed device ids keep the base type in the low byte */
#define RETRO_DEVICE_INDEX_ANALOG_LEFT  0
#define RETRO_DEVICE_INDEX_ANALOG_RIGHT 1
#define RETRO_DEVICE_ID_ANALOG_X        0
#define RETRO_DEVICE_ID_ANALOG_Y        1
#define RETRO_DEVICE_POINTER            6
#define RETRO_DEVICE_ID_POINTER_X       0
#define RETRO_DEVICE_ID_POINTER_Y       1
#define RETRO_DEVICE_ID_POINTER_PRESSED 2
#define RETRO_MEMORY_SAVE_RAM 0

enum {
    LR_B = 0, LR_Y = 1, LR_SELECT = 2, LR_START = 3,
    LR_UP = 4, LR_DOWN = 5, LR_LEFT = 6, LR_RIGHT = 7,
    LR_A = 8, LR_X = 9, LR_L = 10, LR_R = 11, LR_L2 = 12, LR_R2 = 13, LR_L3 = 14, LR_R3 = 15,
};

struct retro_system_info {
    const char *library_name, *library_version, *valid_extensions;
    bool        need_fullpath, block_extract;
};
struct retro_game_geometry {
    unsigned base_width, base_height, max_width, max_height;
    float    aspect_ratio;
};
struct retro_system_timing {
    double fps, sample_rate;
};
struct retro_system_av_info {
    struct retro_game_geometry geometry;
    struct retro_system_timing timing;
};
struct retro_game_info {
    const char *path;
    const void *data;
    size_t      size;
    const char *meta;
};

typedef bool    (*lr_env_cb_t)(unsigned, void *);
typedef void    (*lr_vid_cb_t)(const void *, unsigned, unsigned, size_t);
typedef void    (*lr_aud_cb_t)(int16_t, int16_t);
typedef size_t  (*lr_aud_batch_cb_t)(const int16_t *, size_t);
typedef void    (*lr_in_poll_cb_t)(void);
typedef int16_t (*lr_in_state_cb_t)(unsigned, unsigned, unsigned, unsigned);

/* Disk control (multi-disc games; retroarch_disk.c). The ext struct starts with the
 * same seven callbacks as the old one. */
struct retro_disk_control_ext_callback {
    bool     (*set_eject_state)(bool ejected);
    bool     (*get_eject_state)(void);
    unsigned (*get_image_index)(void);
    bool     (*set_image_index)(unsigned index);
    unsigned (*get_num_images)(void);
    bool     (*replace_image_index)(unsigned index, const struct retro_game_info *info);
    bool     (*add_image_index)(void);
    /* ext (interface version 1) only */
    bool     (*set_initial_image)(unsigned index, const char *path);
    bool     (*get_image_path)(unsigned index, char *path, size_t len);
    bool     (*get_image_label)(unsigned index, char *label, size_t len);
};
