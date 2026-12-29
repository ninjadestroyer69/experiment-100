/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gfx_pc.h"
#include "plat_android.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <stdlib.h>
#ifdef RF_ANDROID_VULKAN
#include <SDL3/SDL_vulkan.h>
#endif

/* Task 011: Android uses a real GLES diagnostic backend (gfx_gles_android.c).
 * Do NOT force Headless=1 and do NOT alias vk backend to null here.
 */

static void android_trim_setting(char *s) {
    char *p = s, *e;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) { e--; *e = 0; }
}

static int android_read_setting_file(const char *path, char *buf, size_t cap) {
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) return 0;
    n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    android_trim_setting(buf);
    return buf[0] != 0;
}

static const char *android_gfx_backend_override(void) {
    /* Reliable experimental selection on Android (env vars are unreliable for apps).
       Checked locations (first match wins):
       - env RF_GFX_BACKEND / RF_VULKAN
       - /sdcard/Download/rf_gfx_backend.txt  (content: vulkan|gles)
       - /sdcard/Android/data/com.mfactor.openrfactor/files/rf_gfx_backend.txt
       - <plat_port_dir()>/rf_gfx_backend.txt (if port dir is initialized)
       Caches positive results; caches negative only after port dir is available so an
       early call before android_paths_init() does not hide a later port-dir config file. */
    static char buf[64];
    static int cached = 0;
    const char *v;
    const char *paths[] = {
        "/sdcard/Download/rf_gfx_backend.txt",
        "/sdcard/Android/data/com.mfactor.openrfactor/files/rf_gfx_backend.txt",
        NULL
    };
    int i;
    const char *pd;
    if (cached) return buf[0] ? buf : NULL;
    v = getenv("RF_GFX_BACKEND");
    if (v && v[0]) { strncpy(buf, v, sizeof(buf) - 1); buf[sizeof(buf)-1] = 0; android_trim_setting(buf); if (buf[0]) { cached = 1; return buf; } }
    v = getenv("RF_VULKAN");
    if (v && v[0] && strcmp(v, "0") != 0) { strncpy(buf, "vulkan", sizeof(buf) - 1); buf[sizeof(buf)-1] = 0; cached = 1; return buf; }
    for (i = 0; paths[i]; i++) {
        if (android_read_setting_file(paths[i], buf, sizeof(buf))) { cached = 1; return buf; }
    }
    /* try port dir if initialized */
    pd = plat_port_dir();
    if (pd && pd[0]) {
        char p[1024];
        snprintf(p, sizeof(p), "%s/rf_gfx_backend.txt", pd);
        if (android_read_setting_file(p, buf, sizeof(buf))) { cached = 1; return buf; }
        cached = 1; /* port dir checked: negative result is stable */
        buf[0] = 0;
        return NULL;
    }
    /* port dir not ready yet: do not cache negative result */
    buf[0] = 0;
    return NULL;
}

/* rf_vk_settings.txt: one Key=Value a line, read once, so renderer options change without a rebuild. */
static const char *android_file_setting(const char *key) {
    static char text[1024];
    static char value[64];
    static int loaded = 0;
    const char *p;
    size_t k = strlen(key);
    if (!loaded) {
        const char *pd = plat_port_dir();
        char path[1024];
        loaded = android_read_setting_file("/sdcard/Android/data/com.mfactor.openrfactor/files/rf_vk_settings.txt", text, sizeof(text));
        if (!loaded && pd && pd[0]) {
            snprintf(path, sizeof(path), "%s/rf_vk_settings.txt", pd);
            if (!android_read_setting_file(path, text, sizeof(text))) text[0] = 0;
            loaded = 1;
        }
    }
    for (p = text; *p;) {
        size_t line = strcspn(p, "\r\n");
        if (line > k && p[k] == '=' && strncmp(p, key, k) == 0) {
            snprintf(value, sizeof(value), "%.*s", (int)(line - k - 1), p + k + 1);
            return value;
        }
        p += line;
        p += strspn(p, "\r\n");
    }
    return NULL;
}

/* pc_* symbols expected by reused gfx_pc.c */
const char *pc_setting(const char *key, const char *def) {
    const char *over;
    if (!key) return def;
    over = android_file_setting(key);
    if (over) return over;
    /* Real Android render path: no forced Headless */
    if (strcmp(key, "Headless") == 0) return "0";
    if (strcmp(key, "Width") == 0) return "1280";
    if (strcmp(key, "Height") == 0) return "720";
    if (strcmp(key, "VSync") == 0) return "1";
    if (strcmp(key, "ControllerHotPlug") == 0) return "1";
    /* Experimental Vulkan selection (Phase 7/10): env/file-driven. When built with
       RF_ANDROID_VULKAN=ON default to Vulkan unless rf_gfx_backend.txt explicitly selects GLES.
       RF_ANDROID_VULKAN=OFF builds remain GLES-only/default. */
    if (strcmp(key, "GfxBackend") == 0) {
        const char *v = android_gfx_backend_override();
        if (v && v[0]) return v;
#ifdef RF_ANDROID_VULKAN
        return "vulkan";
#else
        return def;
#endif
    }
    if (strcmp(key, "Vulkan") == 0) {
        const char *v = android_gfx_backend_override();
        if (v && v[0] && (strcasecmp(v, "vulkan") == 0 || strcasecmp(v, "vk") == 0 || strcmp(v, "1") == 0)) return "1";
        if (v && v[0] && (strcasecmp(v, "gles") == 0 || strcasecmp(v, "gl") == 0 || strcmp(v, "0") == 0)) return "0";
#ifdef RF_ANDROID_VULKAN
        return "1";
#else
        return def;
#endif
    }
    return def;
}
int pc_setting_int(const char *key, int def) { const char *v = pc_setting(key, NULL); return (v && v[0]) ? atoi(v) : def; }
int pc_setting_given(const char *key) {
    if (!key) return 0;
    if (strcmp(key, "GfxBackend") == 0 || strcmp(key, "Vulkan") == 0) {
        const char *v = android_gfx_backend_override();
        return v && v[0] ? 1 : 0;
    }
    return 0;
}
void pc_log(const char *fmt, ...) { va_list ap; char b[1024]; va_start(ap,fmt); vsnprintf(b,sizeof(b),fmt,ap); va_end(ap); android_log("%s", b); }
void pc_log_attach(void (*fn)(const char *line)) { (void)fn; }
void pc_fatal(const char *title, const char *text) { android_log("FATAL %s: %s", title?title:"", text?text:""); }
void pc_on_exit(void (*fn)(void)) { (void)fn; }
void pc_surface_default(int *w, int *h) { if(w)*w=1280; if(h)*h=720; }
int pc_test_run(void) { return 0; }
int pc_dedicated(void) { return 0; }
int pc_window_exclusive(void) { return 0; }
struct SDL_Window *pc_window_open(void) {
    SDL_Window *w = android_window();
    if (w) return w;
    /* Phase 8: experimental Vulkan path needs an SDL window created with VULKAN flag.
       GLES backend creates its own GL window; this path is used by the Vulkan backend. */
#ifdef RF_ANDROID_VULKAN
    {
        if (!SDL_Vulkan_LoadLibrary(NULL)) {
            pc_log("rfpc: SDL_Vulkan_LoadLibrary failed: %s", SDL_GetError());
            /* continue: SDL_Vulkan_GetVkGetInstanceProcAddr may still work */
        }
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetStringProperty(props, SDL_PROP_WINDOW_CREATE_TITLE_STRING, "Open-rFactor");
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, 1280);
        SDL_SetNumberProperty(props, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, 720);
        SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_VULKAN_BOOLEAN, 1);
        SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_RESIZABLE_BOOLEAN, 1);
        SDL_SetBooleanProperty(props, SDL_PROP_WINDOW_CREATE_FULLSCREEN_BOOLEAN, 1);
        w = SDL_CreateWindowWithProperties(props);
        SDL_DestroyProperties(props);
        if (!w) {
            pc_log("rfpc: SDL_CreateWindowWithProperties(Vulkan) failed: %s", SDL_GetError());
            /* fallback: try simple create */
            w = SDL_CreateWindow("Open-rFactor", 1280, 720, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_FULLSCREEN);
        }
        if (w) {
            android_set_window(w);
            pc_log("rfpc: created Android Vulkan window (%p)", (void *)w);
        } else {
            pc_log("rfpc: failed to create Android Vulkan window: %s", SDL_GetError());
        }
        return w;
    }
#else
    return android_window();
#endif
}
struct SDL_Window *pc_window(void) { return android_window(); }
int pc_window_windowed(void) { return 0; }
int pc_quit_requested(void) { return 0; }
#ifndef RF_ANDROID_VULKAN
void pc_gfx_test_lost(int surface) { (void)surface; }
void pc_gfx_test_addr(unsigned long long addr) { (void)addr; }
void pc_gfx_test_record(int workers) { (void)workers; }
#endif
int pc_capture_take(char *name, size_t cap) { (void)name; (void)cap; return 0; }
const char *pc_exe_dir(void) { return "."; }
