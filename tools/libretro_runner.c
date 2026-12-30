/*
 * Headless libretro runner for mgba_libretro.so
 *
 * Build:
 *   gcc -O2 -Wall -Wextra -o tools/libretro_runner tools/libretro_runner.c -ldl -lm
 *
 * Usage:
 *   ./tools/libretro_runner --rom build/game.gba --frames 120 \
 *       --input 60:A:10 --input 90:RIGHT:30 \
 *       --shot 1:shots/boot.ppm --shot 120:shots/play.ppm \
 *       --audio-stats
 */

#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <glob.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

/* ---- Minimal self-contained libretro ABI definitions ---- */

#define RETRO_API_VERSION 1

#define RETRO_DEVICE_NONE   0
#define RETRO_DEVICE_JOYPAD 1

#define RETRO_DEVICE_ID_JOYPAD_B      0
#define RETRO_DEVICE_ID_JOYPAD_Y      1
#define RETRO_DEVICE_ID_JOYPAD_SELECT 2
#define RETRO_DEVICE_ID_JOYPAD_START  3
#define RETRO_DEVICE_ID_JOYPAD_UP     4
#define RETRO_DEVICE_ID_JOYPAD_DOWN   5
#define RETRO_DEVICE_ID_JOYPAD_LEFT   6
#define RETRO_DEVICE_ID_JOYPAD_RIGHT  7
#define RETRO_DEVICE_ID_JOYPAD_A      8
#define RETRO_DEVICE_ID_JOYPAD_X      9
#define RETRO_DEVICE_ID_JOYPAD_L      10
#define RETRO_DEVICE_ID_JOYPAD_R      11

#define RETRO_MEMORY_SAVE_RAM 0

#define RETRO_PIXEL_FORMAT_0RGB1555 0
#define RETRO_PIXEL_FORMAT_XRGB8888 1
#define RETRO_PIXEL_FORMAT_RGB565   2

#define RETRO_ENVIRONMENT_EXPERIMENTAL                      0x10000
#define RETRO_ENVIRONMENT_SET_ROTATION                      1
#define RETRO_ENVIRONMENT_GET_OVERSCAN                      2
#define RETRO_ENVIRONMENT_GET_CAN_DUPE                      3
#define RETRO_ENVIRONMENT_SET_MESSAGE                       6
#define RETRO_ENVIRONMENT_SHUTDOWN                          7
#define RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL             8
#define RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY              9
#define RETRO_ENVIRONMENT_SET_PIXEL_FORMAT                  10
#define RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS             11
#define RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK             12
#define RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE        13
#define RETRO_ENVIRONMENT_SET_HW_RENDER                     14
#define RETRO_ENVIRONMENT_GET_VARIABLE                      15
#define RETRO_ENVIRONMENT_SET_VARIABLES                     16
#define RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE               17
#define RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME               18
#define RETRO_ENVIRONMENT_GET_LIBRETRO_PATH                 19
#define RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE              23
#define RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES     24
#define RETRO_ENVIRONMENT_GET_LOG_INTERFACE                 27
#define RETRO_ENVIRONMENT_GET_PERF_INTERFACE                28
#define RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY         30
#define RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY                31
#define RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO                32
#define RETRO_ENVIRONMENT_SET_MEMORY_MAPS                   (36 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#define RETRO_ENVIRONMENT_SET_GEOMETRY                      37
#define RETRO_ENVIRONMENT_GET_USERNAME                      38
#define RETRO_ENVIRONMENT_GET_LANGUAGE                      39
#define RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS          (42 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#define RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS          44
#define RETRO_ENVIRONMENT_GET_VFS_INTERFACE                 (45 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#define RETRO_ENVIRONMENT_GET_LED_INTERFACE                 (46 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#define RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE            (47 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#define RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION          52
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS                  53
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL             54
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY          55
#define RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION 58
#define RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION     59
#define RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK  62
#define RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY         63
#define RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE         65
#define RETRO_ENVIRONMENT_GET_GAME_INFO_EXT                 66
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2               67
#define RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL          68
#define RETRO_ENVIRONMENT_GET_JIT_CAPABLE                   74
#define RETRO_ENVIRONMENT_SET_FASTFORWARDING_OVERRIDE       76

enum retro_log_level {
    RETRO_LOG_DEBUG = 0,
    RETRO_LOG_INFO  = 1,
    RETRO_LOG_WARN  = 2,
    RETRO_LOG_ERROR = 3
};

typedef void (*retro_log_printf_t)(enum retro_log_level level, const char *fmt, ...);

struct retro_log_callback {
    retro_log_printf_t log;
};

struct retro_system_info {
    const char *library_name;
    const char *library_version;
    const char *valid_extensions;
    bool need_fullpath;
    bool block_extract;
};

struct retro_game_geometry {
    unsigned base_width;
    unsigned base_height;
    unsigned max_width;
    unsigned max_height;
    float aspect_ratio;
};

struct retro_system_timing {
    double fps;
    double sample_rate;
};

struct retro_system_av_info {
    struct retro_game_geometry geometry;
    struct retro_system_timing timing;
};

struct retro_game_info {
    const char *path;
    const void *data;
    size_t size;
    const char *meta;
};

typedef bool (*retro_environment_t)(unsigned cmd, void *data);
typedef void (*retro_video_refresh_t)(const void *data, unsigned width, unsigned height, size_t pitch);
typedef void (*retro_audio_sample_t)(int16_t left, int16_t right);
typedef size_t (*retro_audio_sample_batch_t)(const int16_t *data, size_t frames);
typedef void (*retro_input_poll_t)(void);
typedef int16_t (*retro_input_state_t)(unsigned port, unsigned device, unsigned index, unsigned id);

/* ---- Runner data structures ---- */

#define MAX_INPUTS 512
#define MAX_SHOTS  256

typedef struct {
    unsigned start_frame;
    unsigned duration;
    uint32_t mask; /* bit (1u << RETRO_DEVICE_ID_JOYPAD_*) */
} InputEvent;

typedef struct {
    unsigned frame;
    const char *path;
    bool saved;
} ShotEvent;

static struct {
    int pixel_format;
    bool verbose;
    bool shutdown_requested;

    const char *core_path;
    char system_dir[1024];
    char save_dir[1024];

    struct retro_system_av_info av_info;

    /* Shadow framebuffer stored as packed RGB888 for dupe handling & PPM output */
    uint8_t *fb_rgb;
    unsigned fb_width;
    unsigned fb_height;
    size_t fb_rgb_cap;
    unsigned video_frames;

    /* Audio statistics */
    uint64_t audio_frames;
    uint64_t audio_samples;
    uint64_t audio_nonzero_samples;
    double audio_sum_sq;
    int32_t audio_peak;

    /* Active button bitmask for current frame */
    uint32_t current_buttons;
} g_state;

/* ---- Logging ---- */

static void core_log_cb(enum retro_log_level level, const char *fmt, ...) {
    if (!g_state.verbose && level < RETRO_LOG_WARN) {
        return;
    }
    const char *tag = "INFO";
    switch (level) {
        case RETRO_LOG_DEBUG: tag = "DEBUG"; break;
        case RETRO_LOG_INFO:  tag = "INFO";  break;
        case RETRO_LOG_WARN:  tag = "WARN";  break;
        case RETRO_LOG_ERROR: tag = "ERROR"; break;
    }
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[core:%s] ", tag);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* ---- Libretro callbacks ---- */

static bool env_cb(unsigned cmd, void *data) {
    switch (cmd) {
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            if (data) *(bool *)data = true;
            return true;

        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
            if (!data) return false;
            int fmt = *(const int *)data;
            if (fmt == RETRO_PIXEL_FORMAT_XRGB8888 ||
                fmt == RETRO_PIXEL_FORMAT_RGB565 ||
                fmt == RETRO_PIXEL_FORMAT_0RGB1555) {
                g_state.pixel_format = fmt;
                return true;
            }
            return false;
        }

        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY:
            if (data) *(const char **)data = g_state.system_dir;
            return true;

        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            if (data) *(const char **)data = g_state.save_dir;
            return true;

        case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH:
            if (data) *(const char **)data = g_state.core_path;
            return true;

        case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
            if (data) ((struct retro_log_callback *)data)->log = core_log_cb;
            return true;

        case RETRO_ENVIRONMENT_GET_OVERSCAN:
            if (data) *(bool *)data = false;
            return true;

        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
            if (data) *(bool *)data = false;
            return true;

        case RETRO_ENVIRONMENT_GET_VARIABLE:
        case RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE:
        case RETRO_ENVIRONMENT_GET_PERF_INTERFACE:
        case RETRO_ENVIRONMENT_GET_VFS_INTERFACE:
        case RETRO_ENVIRONMENT_GET_LED_INTERFACE:
        case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION:
        case RETRO_ENVIRONMENT_GET_GAME_INFO_EXT:
        case RETRO_ENVIRONMENT_GET_JIT_CAPABLE:
        case RETRO_ENVIRONMENT_SET_HW_RENDER:
        case RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE:
        case RETRO_ENVIRONMENT_SET_AUDIO_BUFFER_STATUS_CALLBACK:
        case RETRO_ENVIRONMENT_SET_FASTFORWARDING_OVERRIDE:
            return false;

        case RETRO_ENVIRONMENT_GET_INPUT_DEVICE_CAPABILITIES:
            if (data) *(uint64_t *)data = (1ULL << RETRO_DEVICE_JOYPAD);
            return true;

        case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:
            if (data) *(int *)data = 3; /* video | audio */
            return true;

        case RETRO_ENVIRONMENT_GET_USERNAME:
            if (data) *(const char **)data = "headless";
            return true;

        case RETRO_ENVIRONMENT_GET_LANGUAGE:
            if (data) *(unsigned *)data = 0; /* English */
            return true;

        case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:
            if (data) *(unsigned *)data = 0;
            return true;

        case RETRO_ENVIRONMENT_GET_MESSAGE_INTERFACE_VERSION:
            if (data) *(unsigned *)data = 0;
            return true;

        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
            if (data) g_state.av_info = *(const struct retro_system_av_info *)data;
            return true;

        case RETRO_ENVIRONMENT_SET_GEOMETRY:
            if (data) g_state.av_info.geometry = *(const struct retro_game_geometry *)data;
            return true;

        case RETRO_ENVIRONMENT_SHUTDOWN:
            g_state.shutdown_requested = true;
            return true;

        case RETRO_ENVIRONMENT_SET_ROTATION:
        case RETRO_ENVIRONMENT_SET_MESSAGE:
        case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
        case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
        case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
        case RETRO_ENVIRONMENT_SET_DISK_CONTROL_INTERFACE:
        case RETRO_ENVIRONMENT_SET_VARIABLES:
        case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:
        case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:
        case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
        case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
        case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
        case RETRO_ENVIRONMENT_SET_MINIMUM_AUDIO_LATENCY:
            return true;

        default:
            return false;
    }
}

static void video_refresh_cb(const void *data, unsigned width, unsigned height, size_t pitch) {
    if (!data || width == 0 || height == 0) {
        return; /* Dupe frame: keep previous shadow framebuffer */
    }
    size_t needed = (size_t)width * (size_t)height * 3u;
    if (needed > g_state.fb_rgb_cap) {
        uint8_t *nbuf = realloc(g_state.fb_rgb, needed);
        if (!nbuf) {
            fprintf(stderr, "ERROR: Out of memory allocating framebuffer (%zu bytes)\n", needed);
            return;
        }
        g_state.fb_rgb = nbuf;
        g_state.fb_rgb_cap = needed;
    }
    g_state.fb_width = width;
    g_state.fb_height = height;
    g_state.video_frames++;

    const uint8_t *src_bytes = (const uint8_t *)data;
    uint8_t *dst = g_state.fb_rgb;

    if (g_state.pixel_format == RETRO_PIXEL_FORMAT_XRGB8888) {
        for (unsigned y = 0; y < height; y++) {
            const uint32_t *row = (const uint32_t *)(src_bytes + (size_t)y * pitch);
            for (unsigned x = 0; x < width; x++) {
                uint32_t px = row[x];
                *dst++ = (uint8_t)((px >> 16) & 0xFF);
                *dst++ = (uint8_t)((px >> 8) & 0xFF);
                *dst++ = (uint8_t)(px & 0xFF);
            }
        }
    } else if (g_state.pixel_format == RETRO_PIXEL_FORMAT_RGB565) {
        for (unsigned y = 0; y < height; y++) {
            const uint16_t *row = (const uint16_t *)(src_bytes + (size_t)y * pitch);
            for (unsigned x = 0; x < width; x++) {
                uint16_t px = row[x];
                uint8_t r = (uint8_t)((px >> 11) & 0x1F);
                uint8_t g = (uint8_t)((px >> 5) & 0x3F);
                uint8_t b = (uint8_t)(px & 0x1F);
                *dst++ = (uint8_t)((r << 3) | (r >> 2));
                *dst++ = (uint8_t)((g << 2) | (g >> 4));
                *dst++ = (uint8_t)((b << 3) | (b >> 2));
            }
        }
    } else { /* RETRO_PIXEL_FORMAT_0RGB1555 */
        for (unsigned y = 0; y < height; y++) {
            const uint16_t *row = (const uint16_t *)(src_bytes + (size_t)y * pitch);
            for (unsigned x = 0; x < width; x++) {
                uint16_t px = row[x];
                uint8_t r = (uint8_t)((px >> 10) & 0x1F);
                uint8_t g = (uint8_t)((px >> 5) & 0x1F);
                uint8_t b = (uint8_t)(px & 0x1F);
                *dst++ = (uint8_t)((r << 3) | (r >> 2));
                *dst++ = (uint8_t)((g << 3) | (g >> 2));
                *dst++ = (uint8_t)((b << 3) | (b >> 2));
            }
        }
    }
}

static inline void accumulate_audio_sample(int16_t s) {
    int32_t v = (int32_t)s;
    int32_t av = v < 0 ? -v : v;
    if (av > g_state.audio_peak) {
        g_state.audio_peak = av;
    }
    if (v != 0) {
        g_state.audio_nonzero_samples++;
    }
    double dv = (double)v / 32768.0;
    g_state.audio_sum_sq += dv * dv;
    g_state.audio_samples++;
}

static void audio_sample_cb(int16_t left, int16_t right) {
    accumulate_audio_sample(left);
    accumulate_audio_sample(right);
    g_state.audio_frames++;
}

static size_t audio_sample_batch_cb(const int16_t *data, size_t frames) {
    if (!data || frames == 0) return frames;
    for (size_t i = 0; i < frames; i++) {
        accumulate_audio_sample(data[i * 2]);
        accumulate_audio_sample(data[i * 2 + 1]);
    }
    g_state.audio_frames += frames;
    return frames;
}

static void input_poll_cb(void) {
    /* State is updated per frame before retro_run(). */
}

static int16_t input_state_cb(unsigned port, unsigned device, unsigned index, unsigned id) {
    if (port != 0 || device != RETRO_DEVICE_JOYPAD || index != 0 || id >= 32) {
        return 0;
    }
    return (g_state.current_buttons & (1u << id)) ? 1 : 0;
}

/* ---- Helpers ---- */

static bool write_ppm(const char *path) {
    if (!g_state.fb_rgb || g_state.fb_width == 0 || g_state.fb_height == 0) {
        fprintf(stderr, "WARN: No video frame available to write to %s\n", path);
        return false;
    }
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        fprintf(stderr, "ERROR: Failed to open screenshot path %s: %s\n", path, strerror(errno));
        return false;
    }
    fprintf(fp, "P6\n%u %u\n255\n", g_state.fb_width, g_state.fb_height);
    size_t nbytes = (size_t)g_state.fb_width * (size_t)g_state.fb_height * 3u;
    size_t written = fwrite(g_state.fb_rgb, 1, nbytes, fp);
    fclose(fp);
    if (written != nbytes) {
        fprintf(stderr, "ERROR: Short write saving %s\n", path);
        return false;
    }
    return true;
}

static int parse_button_name(const char *name) {
    if (strcasecmp(name, "A") == 0)      return RETRO_DEVICE_ID_JOYPAD_A;
    if (strcasecmp(name, "B") == 0)      return RETRO_DEVICE_ID_JOYPAD_B;
    if (strcasecmp(name, "SELECT") == 0) return RETRO_DEVICE_ID_JOYPAD_SELECT;
    if (strcasecmp(name, "START") == 0)  return RETRO_DEVICE_ID_JOYPAD_START;
    if (strcasecmp(name, "UP") == 0)     return RETRO_DEVICE_ID_JOYPAD_UP;
    if (strcasecmp(name, "DOWN") == 0)   return RETRO_DEVICE_ID_JOYPAD_DOWN;
    if (strcasecmp(name, "LEFT") == 0)   return RETRO_DEVICE_ID_JOYPAD_LEFT;
    if (strcasecmp(name, "RIGHT") == 0)  return RETRO_DEVICE_ID_JOYPAD_RIGHT;
    if (strcasecmp(name, "L") == 0)      return RETRO_DEVICE_ID_JOYPAD_L;
    if (strcasecmp(name, "R") == 0)      return RETRO_DEVICE_ID_JOYPAD_R;
    return -1;
}

static bool parse_input_spec(const char *spec, InputEvent *ev) {
    char buf[256];
    strncpy(buf, spec, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';

    char *c1 = strchr(buf, ':');
    if (!c1) return false;
    *c1++ = '\0';

    char *c2 = strchr(c1, ':');
    unsigned dur = 1;
    if (c2) {
        *c2++ = '\0';
        char *end = NULL;
        long v = strtol(c2, &end, 10);
        if (!end || *end != '\0' || v <= 0) return false;
        dur = (unsigned)v;
    }

    char *end = NULL;
    long f = strtol(buf, &end, 10);
    if (!end || *end != '\0' || f < 0) return false;

    uint32_t mask = 0;
    char *tok = strtok(c1, "+,");
    if (!tok) return false;
    while (tok) {
        int id = parse_button_name(tok);
        if (id < 0) {
            fprintf(stderr, "ERROR: Unknown button '%s' in --input %s\n", tok, spec);
            return false;
        }
        mask |= (1u << id);
        tok = strtok(NULL, "+,");
    }

    ev->start_frame = (unsigned)f;
    ev->duration = dur;
    ev->mask = mask;
    return true;
}

static bool parse_shot_spec(const char *spec, ShotEvent *ev) {
    const char *colon = strchr(spec, ':');
    if (!colon || colon[1] == '\0') return false;
    char frame_buf[32];
    size_t flen = (size_t)(colon - spec);
    if (flen == 0 || flen >= sizeof(frame_buf)) return false;
    memcpy(frame_buf, spec, flen);
    frame_buf[flen] = '\0';
    char *end = NULL;
    long f = strtol(frame_buf, &end, 10);
    if (!end || *end != '\0' || f < 0) return false;
    ev->frame = (unsigned)f;
    ev->path = colon + 1;
    ev->saved = false;
    return true;
}

static char *auto_detect_core(void) {
    const char *patterns[] = {
        ".tools/sysroot/usr/lib64/libretro/mgba_libretro.so",
        ".tools/sysroot/usr/lib/libretro/mgba_libretro.so",
        ".tools/sysroot/usr/lib*/libretro/mgba_libretro.so",
        "/usr/lib64/libretro/mgba_libretro.so",
        "/usr/lib/libretro/mgba_libretro.so",
        NULL
    };
    for (int i = 0; patterns[i]; i++) {
        glob_t g;
        if (glob(patterns[i], 0, NULL, &g) == 0 && g.gl_pathc > 0) {
            char *res = strdup(g.gl_pathv[0]);
            globfree(&g);
            return res;
        }
        globfree(&g);
    }
    return NULL;
}

static uint8_t *read_file_all(const char *path, size_t *out_size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "ERROR: Failed to open %s: %s\n", path, strerror(errno));
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    long sz = ftell(fp);
    if (sz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);
    uint8_t *buf = malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(fp);
        return NULL;
    }
    size_t got = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (got != (size_t)sz) {
        free(buf);
        fprintf(stderr, "ERROR: Short read on %s\n", path);
        return NULL;
    }
    buf[sz] = 0;
    *out_size = (size_t)sz;
    return buf;
}

static void build_sram_path(char *dst, size_t dst_sz, const char *save_dir, const char *rom_path) {
    const char *base = strrchr(rom_path, '/');
    base = base ? base + 1 : rom_path;
    const char *dot = strrchr(base, '.');
    size_t stem_len = dot ? (size_t)(dot - base) : strlen(base);
    if (stem_len > 200) stem_len = 200;
    snprintf(dst, dst_sz, "%s/%.*s.srm", save_dir, (int)stem_len, base);
}

static void usage(const char *prog) {
    fprintf(stderr,
        "Usage: %s --rom <path.gba> [options]\n"
        "\n"
        "Options:\n"
        "  --core <path>                     Path to mgba_libretro.so (auto-detected if omitted)\n"
        "  --rom <path.gba>                  GBA ROM file to execute (required)\n"
        "  --frames <N>                      Number of frames to run (default: 60)\n"
        "  --input <frame>:<mask>[:<dur>]    Press button(s) starting at 1-based frame for dur frames\n"
        "                                    Buttons: A,B,SELECT,START,UP,DOWN,LEFT,RIGHT,L,R\n"
        "                                    Combine with '+' (e.g. 60:A+RIGHT:15)\n"
        "  --shot <frame>:<out.ppm>          Save binary PPM P6 screenshot after 1-based frame\n"
        "  --audio-stats                     Print audio sample rate, frames, RMS, peak, %% non-silent\n"
        "  --save-dir <dir>                  Optional SRAM/save directory (loads/saves <rom>.srm)\n"
        "  --verbose                         Print core INFO/DEBUG logs\n"
        "  --help                            Show this help\n",
        prog);
}

int main(int argc, char **argv) {
    const char *rom_path = NULL;
    char *auto_core = NULL;
    const char *save_dir_arg = NULL;
    unsigned total_frames = 60;
    bool audio_stats = false;

    InputEvent inputs[MAX_INPUTS];
    size_t num_inputs = 0;
    ShotEvent shots[MAX_SHOTS];
    size_t num_shots = 0;

    memset(&g_state, 0, sizeof(g_state));
    g_state.pixel_format = RETRO_PIXEL_FORMAT_0RGB1555;
    strncpy(g_state.system_dir, ".", sizeof(g_state.system_dir) - 1);
    strncpy(g_state.save_dir, ".", sizeof(g_state.save_dir) - 1);

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--core") == 0 && i + 1 < argc) {
            g_state.core_path = argv[++i];
        } else if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            total_frames = (unsigned)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--input") == 0 && i + 1 < argc) {
            if (num_inputs >= MAX_INPUTS) {
                fprintf(stderr, "ERROR: Too many --input events (max %d)\n", MAX_INPUTS);
                return 1;
            }
            if (!parse_input_spec(argv[++i], &inputs[num_inputs])) {
                fprintf(stderr, "ERROR: Invalid --input format: %s\n", argv[i]);
                return 1;
            }
            num_inputs++;
        } else if (strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
            if (num_shots >= MAX_SHOTS) {
                fprintf(stderr, "ERROR: Too many --shot events (max %d)\n", MAX_SHOTS);
                return 1;
            }
            if (!parse_shot_spec(argv[++i], &shots[num_shots])) {
                fprintf(stderr, "ERROR: Invalid --shot format: %s\n", argv[i]);
                return 1;
            }
            num_shots++;
        } else if (strcmp(argv[i], "--audio-stats") == 0) {
            audio_stats = true;
        } else if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            save_dir_arg = argv[++i];
        } else if (strcmp(argv[i], "--verbose") == 0) {
            g_state.verbose = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "ERROR: Unknown or incomplete argument: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    if (!rom_path) {
        fprintf(stderr, "ERROR: --rom is required\n");
        usage(argv[0]);
        return 1;
    }

    if (!g_state.core_path) {
        auto_core = auto_detect_core();
        if (!auto_core) {
            fprintf(stderr,
                "ERROR: Could not auto-detect mgba_libretro.so. "
                "Extract it to .tools/sysroot/usr/lib*/libretro/ or pass --core <path>.\n");
            return 1;
        }
        g_state.core_path = auto_core;
    }

    if (save_dir_arg) {
        mkdir(save_dir_arg, 0755);
        strncpy(g_state.save_dir, save_dir_arg, sizeof(g_state.save_dir) - 1);
        strncpy(g_state.system_dir, save_dir_arg, sizeof(g_state.system_dir) - 1);
    }

    /* Load libretro core */
    void *dl = dlopen(g_state.core_path, RTLD_LAZY);
    if (!dl) {
        fprintf(stderr, "ERROR: dlopen(%s) failed: %s\n", g_state.core_path, dlerror());
        free(auto_core);
        return 1;
    }

    #define LOAD_SYM(ret, name, args) \
        ret (*p_##name) args = (ret (*) args)dlsym(dl, #name); \
        if (!p_##name) { \
            fprintf(stderr, "ERROR: Missing symbol %s in %s\n", #name, g_state.core_path); \
            dlclose(dl); \
            free(auto_core); \
            return 1; \
        }

    LOAD_SYM(unsigned, retro_api_version, (void));
    LOAD_SYM(void, retro_set_environment, (retro_environment_t));
    LOAD_SYM(void, retro_set_video_refresh, (retro_video_refresh_t));
    LOAD_SYM(void, retro_set_audio_sample, (retro_audio_sample_t));
    LOAD_SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t));
    LOAD_SYM(void, retro_set_input_poll, (retro_input_poll_t));
    LOAD_SYM(void, retro_set_input_state, (retro_input_state_t));
    LOAD_SYM(void, retro_init, (void));
    LOAD_SYM(void, retro_deinit, (void));
    LOAD_SYM(void, retro_get_system_info, (struct retro_system_info *));
    LOAD_SYM(void, retro_get_system_av_info, (struct retro_system_av_info *));
    LOAD_SYM(bool, retro_load_game, (const struct retro_game_info *));
    LOAD_SYM(void, retro_unload_game, (void));
    LOAD_SYM(void, retro_run, (void));
    LOAD_SYM(void *, retro_get_memory_data, (unsigned));
    LOAD_SYM(size_t, retro_get_memory_size, (unsigned));

    if (p_retro_api_version() != RETRO_API_VERSION) {
        fprintf(stderr, "ERROR: Unsupported libretro API version %u\n", p_retro_api_version());
        dlclose(dl);
        free(auto_core);
        return 1;
    }

    p_retro_set_environment(env_cb);
    p_retro_set_video_refresh(video_refresh_cb);
    p_retro_set_audio_sample(audio_sample_cb);
    p_retro_set_audio_sample_batch(audio_sample_batch_cb);
    p_retro_set_input_poll(input_poll_cb);
    p_retro_set_input_state(input_state_cb);

    p_retro_init();

    struct retro_system_info sys_info;
    memset(&sys_info, 0, sizeof(sys_info));
    p_retro_get_system_info(&sys_info);

    size_t rom_size = 0;
    uint8_t *rom_data = NULL;
    if (!sys_info.need_fullpath) {
        rom_data = read_file_all(rom_path, &rom_size);
        if (!rom_data) {
            p_retro_deinit();
            dlclose(dl);
            free(auto_core);
            return 1;
        }
    } else {
        struct stat st;
        if (stat(rom_path, &st) != 0) {
            fprintf(stderr, "ERROR: ROM not found: %s\n", rom_path);
            p_retro_deinit();
            dlclose(dl);
            free(auto_core);
            return 1;
        }
        rom_size = (size_t)st.st_size;
    }

    struct retro_game_info game_info;
    memset(&game_info, 0, sizeof(game_info));
    game_info.path = rom_path;
    game_info.data = rom_data;
    game_info.size = rom_size;

    if (!p_retro_load_game(&game_info)) {
        fprintf(stderr, "ERROR: retro_load_game failed for %s\n", rom_path);
        free(rom_data);
        p_retro_deinit();
        dlclose(dl);
        free(auto_core);
        return 1;
    }

    p_retro_get_system_av_info(&g_state.av_info);

    /* Load existing SRAM if --save-dir was supplied */
    char sram_path[1280];
    sram_path[0] = '\0';
    if (save_dir_arg) {
        build_sram_path(sram_path, sizeof(sram_path), save_dir_arg, rom_path);
        void *sram = p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        size_t sram_sz = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
        if (sram && sram_sz > 0) {
            FILE *fp = fopen(sram_path, "rb");
            if (fp) {
                size_t got = fread(sram, 1, sram_sz, fp);
                fclose(fp);
                if (g_state.verbose) {
                    fprintf(stderr, "Loaded %zu/%zu bytes SRAM from %s\n", got, sram_sz, sram_path);
                }
            }
        }
    }

    /* Execute frames (1-based frame counter: 1..total_frames) */
    for (unsigned frame = 1; frame <= total_frames && !g_state.shutdown_requested; frame++) {
        uint32_t buttons = 0;
        for (size_t i = 0; i < num_inputs; i++) {
            unsigned s = inputs[i].start_frame;
            if (frame >= s && frame < s + inputs[i].duration) {
                buttons |= inputs[i].mask;
            }
        }
        g_state.current_buttons = buttons;

        p_retro_run();

        for (size_t i = 0; i < num_shots; i++) {
            if (!shots[i].saved && (shots[i].frame == frame || (shots[i].frame == 0 && frame == 1))) {
                if (write_ppm(shots[i].path)) {
                    shots[i].saved = true;
                } else {
                    fprintf(stderr, "ERROR: Failed to save screenshot at frame %u\n", frame);
                    free(rom_data);
                    free(g_state.fb_rgb);
                    p_retro_unload_game();
                    p_retro_deinit();
                    dlclose(dl);
                    free(auto_core);
                    return 1;
                }
            }
        }
    }

    /* Save SRAM back if --save-dir was supplied */
    if (save_dir_arg && sram_path[0] != '\0') {
        void *sram = p_retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        size_t sram_sz = p_retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
        if (sram && sram_sz > 0) {
            FILE *fp = fopen(sram_path, "wb");
            if (fp) {
                fwrite(sram, 1, sram_sz, fp);
                fclose(fp);
            }
        }
    }

    if (audio_stats) {
        double rms = 0.0;
        double peak = (double)g_state.audio_peak / 32768.0;
        double pct_nonzero = 0.0;
        if (g_state.audio_samples > 0) {
            rms = sqrt(g_state.audio_sum_sq / (double)g_state.audio_samples);
            pct_nonzero = 100.0 * (double)g_state.audio_nonzero_samples / (double)g_state.audio_samples;
        }
        double rms_db = rms > 1e-9 ? 20.0 * log10(rms) : -180.0;
        double peak_db = peak > 1e-9 ? 20.0 * log10(peak) : -180.0;
        printf("AUDIO_STATS sample_rate=%.2f frames=%llu rms=%.6f (%.2f dBFS) peak=%.6f (%.2f dBFS) nonzero=%.2f%%\n",
               g_state.av_info.timing.sample_rate,
               (unsigned long long)g_state.audio_frames,
               rms, rms_db,
               peak, peak_db,
               pct_nonzero);
    }

    if (g_state.verbose) {
        fprintf(stderr, "Ran %u video frames (%ux%u), pixel_format=%d, core=%s %s\n",
                g_state.video_frames,
                g_state.fb_width,
                g_state.fb_height,
                g_state.pixel_format,
                sys_info.library_name ? sys_info.library_name : "unknown",
                sys_info.library_version ? sys_info.library_version : "");
    }

    for (size_t i = 0; i < num_shots; i++) {
        if (!shots[i].saved) {
            fprintf(stderr, "WARN: Screenshot requested for frame %u was never reached (ran %u frames)\n",
                    shots[i].frame, total_frames);
        }
    }

    p_retro_unload_game();
    p_retro_deinit();
    dlclose(dl);
    free(rom_data);
    free(g_state.fb_rgb);
    free(auto_core);
    return 0;
}
