# Phase 2 — Vulkan Android Portability Audit (experiment-100)

Date: 2026-12-29
Repo: `/data/data/com.termux/files/home/experiment-100` (`origin` = experiment-100, `upstream` push disabled)
Scope: **audit only**. No renderer/game code modified in Phase 2.

## Objective

Port the **original PC Vulkan renderer** (`platforms/pc/src/vulkan/`) to Android ARM64 while keeping the existing Android GLES renderer as default/fallback. This is a portability audit, not a rewrite plan.

## Phase 1 build-check status (context)

Local (C compile/syntax checks only, not full build/runtime validation):
- PASS: `clang -c -DRF_ANDROID=1 -DRF_GFX_DEFAULT_GLES=1 ... platforms/pc/src/gfx/gfx_pc.c`
- PASS: `clang -c ... platforms/pc/src/gfx/gfx_pc.c` (PC path)

GitHub Actions (`experiment-100`, commit `a4f3ddb`):
- PASS: Android ARM64 (official NDK) — run 52383448710
- PASS: Android APK (MFactor) — run 52383448593
- IN PROGRESS at audit time: Build check (52383448751), PC build rerun (52383612796)
- Note: earlier failures on new repo were account billing/Actions-spending-limit blocks, not code.

## 1) Renderer dispatch / backend coexistence (current)

Files:
- `platforms/pc/src/gfx/gfx_pc.h` — declares `gfx_null_backend`, `gfx_vk_backend`, `gfx_gles_backend`; `GfxBackend` vtable from `GFX_BACKEND_API` X-macro.
- `platforms/pc/src/gfx/gfx_pc.c` — selects backend:
  - `Headless` setting != 0 => `&gfx_null_backend`
  - else `gfx_backend_default()` => `&gfx_gles_backend` when `RF_GFX_DEFAULT_GLES` is defined, else `&gfx_vk_backend`
  - logs `gfx: backend '<name>'`; generic init failure message.
- `platforms/pc/src/gfx/gfx_null.c` — exports `gfx_null_backend`.
- `platforms/pc/src/vulkan/vk_frame.c` — exports real Vulkan backend as `gfx_vk_backend` (line ~6237).
- `platforms/android/src/gfx/gfx_gles_android.c` — exports Android GLES backend as `gfx_gles_backend` (line ~3586), name `"gles-android-diagnostic"`.
- `platforms/android/src/gfx/gfx_android_stub.c` — Android `pc_*` shims; returns `Headless="0"`, `pc_window_open()` => `android_window()`.

Implication: symbol collision is removed. Vulkan and GLES can coexist as separate backend identities, but current Android NDK build links only GLES + null.

## 2) Original PC Vulkan implementation (files to reuse)

`platforms/pc/src/vulkan/`:
- `vk_core.c` (61k) — instance/device/surface/swapchain/present mode/device-loss/surface-loss/FSE.
- `vk_frame.c` (271k) — frame acquire/submit/present, command recording, render targets, state, draws/readback/captures; exports `gfx_vk_backend`.
- `vk_mem.c` (31k) — GPU memory/page allocation, host-visible arenas/staging, deferred free.
- `vk_tex.c` (43k) — textures/images/samplers/uploads/bindless table.
- `vk_prog.c` (197k) — GLSL/HLSL->SPIR-V via glslang, SPIR-V disk cache, pipelines/pipeline cache.
- `vk_hlsl.c` (69k) — HLSL/mod shader handling.
- `vk_post.c` (59k), `vk_tone.c` (44k), `vk_rain.c` (27k), `vk_glass.c` (64k) — post/tonemap/rain/glass.
- `vk_int.h` (37k) — shared Vulkan internals (`VK_NO_PROTOTYPES`, loaded function tables, `VkCore`, shared APIs).
- `GT7-tone-mapping-LICENSE.txt`.

PC build wiring (`platforms/pc/CMakeLists.txt`): compiles all `vk_*.c`, includes `${RFPC_VULKAN_SDK}/Include` (default `C:/VulkanSDK/1.4.363.1`), copies `glslang.dll` next to exe, hashes `vk_prog.c`.

## 3) Android build/runtime integration (current)

Android NDK (`platforms/android-ndk/CMakeLists.txt`):
- Builds shared lib `Open-rFactor` (`libOpen-rFactor.so`).
- Sources: `RFV_SOURCES_COMMON` + Android platform (`plat_android.c`, fs/input/net, `android_entry.c`) + Android gfx (`gfx_android_stub.c`, `gfx_gles_android.c`, `platforms/pc/src/gfx/gfx_pc.c`, `gfx_null.c`) + `RFV_SOURCES_VIDEO` + cartool/dedicated public.
- Defines: `${RFV_DEFINITIONS_PC} RF_ANDROID=1 RF_GFX_DEFAULT_GLES=1`.
- Links: `rfpc_lua rfv_ffmpeg SDL3::SDL3 zlib m dl log GLESv2`.
- No Vulkan sources/includes/libs. Hard-links GLESv2.

Android legacy (`platforms/android-lib/CMakeLists.txt`):
- Simpler shared lib, `RFV_SOURCES_VIDEO_NONE`, no GLES backend file, no GLESv2 link; uses pkg-config SDL3. Pre-existing mismatch; not APK workflow path.

App/workflow:
- `platforms/android-app/app/src/main/java/com/mfactor/openrfactor/MFactorActivity.java` extends `SDLActivity`, loads `SDL3` + `Open-rFactor`.
- `platforms/android/src/platform/android_entry.c` provides `SDL_main` adapter -> engine `main()`.
- `.github/workflows/android-apk.yml` builds `platforms/android-ndk` (arm64-v8a, API 24), packages `libOpen-rFactor.so` + `libSDL3.so`.
- FFmpeg/Bink: `cmake/ffmpeg.cmake` cross-compiles FFmpeg 7.1.5 for Android arm64 static libs; linked as `rfv_ffmpeg` (Bink demux/decoders enabled, asm disabled for PIC-safe shared link).

## 4) Portable vs Windows-only Vulkan code

### Reusable / mostly portable (keep original logic)
- `vk_frame.c`, `vk_tex.c`, `vk_post.c`, `vk_tone.c`, `vk_rain.c`, `vk_glass.c`, `vk_hlsl.c` — Vulkan rendering/resource logic; no Windows headers observed in initial scan (needs compile confirmation).
- Most of `vk_core.c` device/swapchain/present/device-lost logic.
- `vk_int.h` uses `VK_NO_PROTOTYPES` and SDL-independent Vulkan types.

### Windows-only blockers (must isolate/adapt)

**vk_core.c**
- Includes: `<windows.h>`, `<vulkan/vulkan_win32.h>` (lines ~17-18).
- Uses Win32 fullscreen-exclusive / HWND path: `VK_EXT_full_screen_exclusive`, `SDL_PROP_WINDOW_WIN32_HWND_POINTER`, `vkAcquireFullScreenExclusiveModeEXT` (`pc_window_exclusive()` gates FSE).
- Also has SDL Vulkan path already: `SDL_Vulkan_GetVkGetInstanceProcAddr()`, `SDL_Vulkan_GetInstanceExtensions()`, `SDL_Vulkan_CreateSurface()` (lines ~429/1036/1070/1168). This is the main reusable Android surface path.

**vk_prog.c**
- Includes `<windows.h>` (line ~37) and glslang C interface.
- Runtime loads `glslang.dll` via `LoadLibraryA/GetProcAddress` from `pc_exe_dir()` (`glslang_load()`, ~149+); logs "glslang.dll not found beside rfpc.exe".
- Uses `pc_cache_dir()` for SPIR-V cache (`run/cache/spirv`) — portable path concept.
- Uses `pc_setting_int` for debug options.

**vk_mem.c**
- Includes `<windows.h>`, `<psapi.h>` (lines ~15-16).
- Uses `VirtualAlloc` for host-visible memory allocation path (line ~219, "program's own memory... at an address that stays (VirtualAlloc: 64 KiB aligned...)").
- Needs POSIX/Android-compatible allocation replacement (e.g. `mmap`/`aligned_alloc`/`posix_memalign` + `mprotect` as needed) preserving alignment/behavior.

## 5) Android Vulkan integration gaps

Build/wiring:
- No Android CMake option for Vulkan (`RF_ANDROID_VULKAN` not present).
- No `vk_*.c` source selection for Android.
- No Vulkan link (`-lvulkan` / NDK Vulkan) and no Vulkan include path for Android build.
- No backend selection path that can pick real Vulkan at runtime on Android while keeping GLES default.

Platform/runtime:
- Need Android-safe compile guards for Win32 FSE and Windows headers.
- Need Android glslang strategy (cannot load `glslang.dll`):
  - Option A: build/link glslang static libs for Android arm64 and call C interface directly.
  - Option B: prebuilt/seeded SPIR-V cache/pipeline assets compatible with cache key/version.
  - Option C: shaderc/glslc tool path (larger behavior change; avoid unless necessary).
- Need Android window/surface lifecycle handling for pause/resume/surface destroyed-recreated/rotation; SDL3 may handle some via window events but Vulkan swapchain/out-of-date/suboptimal must be robust.
- Need to confirm SDL3 Android build used by app is Vulkan-capable (`SDL_Vulkan_*` works on Android) or adjust.

Manifest/app:
- `AndroidManifest.xml` currently mentions "OpenGL ES 2.0+ / Vulkan-capable devices; engine currently uses null-renderer bootstrap path" (comment stale vs actual GLES backend) and has no explicit Vulkan feature/permission requirement. Vulkan can remain optional.

## 6) Shader/pipeline considerations

- `vk_prog.c` compiles GLSL/HLSL to SPIR-V at runtime (glslang C API). Runtime compiler is central to "original backend" behavior.
- Cache key includes format/version/stage/language/entry/text (`SPV_FORMAT "rfpc-spirv-2"`). Any Android glslang version change will invalidate cache but is functionally acceptable.
- PC CMake copies `glslang.dll`; Android cannot.
- `vk_hlsl.c` exists (HLSL/mod shader support) — must remain functional or explicitly guarded with evidence.

## 7) Risks / unknowns (must prove, not assume)

- Android NDK/SDL3 Vulkan surface support in this project’s SDL build: unproven.
- glslang Android arm64 static build integration complexity (deps: glslang, SPIRV-Tools, etc.).
- `vk_mem.c` Windows `VirtualAlloc` path may be used for performance/alignment invariants.
- Swapchain lifecycle on Android rotation/background/resume.
- GPU feature gaps on target device (BC textures, descriptor indexing features, etc.) may differ from PC assumptions.
- Full build on CI is currently green for Android GLES/ARM64; Vulkan integration may break build if not isolated behind option.

## 8) Stage 3+ implementation plan (proposed)

### Milestone 3 (isolate Windows-specific code)
- Add platform guards in `vk_core.c`, `vk_prog.c`, `vk_mem.c`.
- Keep Win32 FSE/HWND path only for `_WIN32`.
- Keep SDL3 `SDL_Vulkan_*` surface path common for PC+Android.
- Replace `VirtualAlloc` path with POSIX implementation for non-Windows (preserve alignment/size semantics).
- No Android Vulkan enablement yet.

### Milestone 4 (shader compiler / memory deps)
- Decide and implement Android glslang strategy (prefer real glslang static link for Android ARM64; fallback plan: preseeded SPIR-V cache only if runtime compile cannot be supported).
- Make `vk_prog.c` load/use glslang via platform abstraction: DLL on Windows, linked/static on Android.
- Validate cache dirs use existing `plat_cache_dir()`/Android-writable paths.

### Milestone 5 (Android NDK build integration behind option)
- Add `RF_ANDROID_VULKAN` option (default OFF) to `platforms/android-ndk/CMakeLists.txt`.
- When ON: compile `vk_*.c` + required support; link Vulkan (`vulkan` NDK lib) + glslang libs; keep FFmpeg/SDL/game sources unchanged.
- Keep GLES as default even when Vulkan compiled.

### Milestone 6 (compile/link ARM64)
- Fix compile/link issues for Android arm64 only under option.
- Do not regress default GLES build.

### Milestone 7 (Android surface/swapchain/lifecycle)
- Use SDL3 Vulkan surface creation on Android.
- Handle `VK_ERROR_OUT_OF_DATE_KHR`/`SURFACE_LOST`/window resize/app resume.
- Disable FSE on Android.

### Milestone 8 (explicit renderer selection + fallback)
- Runtime selection (setting/env) on Android: default GLES, optional Vulkan.
- Safe fallback to GLES on Vulkan init/surface/device failure.
- Clear logs: selected/requested/active renderer.

### Milestone 9/10 (device validation + APK)
- Real Android Vulkan device test required before claiming Vulkan works.
- Package APK only after build+runtime evidence.

## Evidence files inspected

- `platforms/pc/src/vulkan/vk_core.c`, `vk_frame.c`, `vk_mem.c`, `vk_prog.c`, `vk_int.h` (also directory listing)
- `platforms/pc/src/gfx/gfx_pc.c`, `gfx_pc.h`, `gfx_null.c`
- `platforms/android/src/gfx/gfx_gles_android.c`, `gfx_android_stub.c`, `gfx_android.c`
- `platforms/android/src/platform/android_entry.c`, `plat_android.c`, `plat_android_input.c`
- `platforms/android-ndk/CMakeLists.txt`, `platforms/android-lib/CMakeLists.txt`, `platforms/pc/CMakeLists.txt`
- `cmake/ffmpeg.cmake`, `cmake/sources.cmake`
- `.github/workflows/android-apk.yml`, `.github/workflows/android-arm64.yml` (presence/context)
- `platforms/android-app/app/src/main/AndroidManifest.xml`
