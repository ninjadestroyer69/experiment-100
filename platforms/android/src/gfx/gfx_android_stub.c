/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "gfx_pc.h"
#include "plat_android.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>

/* Task 011: Android uses a real GLES diagnostic backend (gfx_gles_android.c).
 * Do NOT force Headless=1 and do NOT alias vk backend to null here.
 */

/* pc_* symbols expected by reused gfx_pc.c */
const char *pc_setting(const char *key, const char *def) {
    if (!key) return def;
    /* Real Android render path: no forced Headless */
    if (strcmp(key, "Headless") == 0) return "0";
    if (strcmp(key, "Width") == 0) return "1280";
    if (strcmp(key, "Height") == 0) return "720";
    if (strcmp(key, "VSync") == 0) return "1";
    if (strcmp(key, "ControllerHotPlug") == 0) return "1";
    /* Experimental Vulkan selection (Phase 7): env-driven, default GLES. */
    if (strcmp(key, "GfxBackend") == 0) {
        const char *v = getenv("RF_GFX_BACKEND");
        return (v && v[0]) ? v : def;
    }
    if (strcmp(key, "Vulkan") == 0) {
        const char *v = getenv("RF_VULKAN");
        return (v && v[0]) ? v : def;
    }
    return def;
}
int pc_setting_int(const char *key, int def) { const char *v = pc_setting(key, NULL); return (v && v[0]) ? atoi(v) : def; }
int pc_setting_given(const char *key) {
    if (!key) return 0;
    if (strcmp(key, "GfxBackend") == 0) { const char *v = getenv("RF_GFX_BACKEND"); return v && v[0]; }
    if (strcmp(key, "Vulkan") == 0) { const char *v = getenv("RF_VULKAN"); return v && v[0]; }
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
struct SDL_Window *pc_window_open(void) { return android_window(); }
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
