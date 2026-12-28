cmake_minimum_required(VERSION 3.22)
project(OpenRFactorAndroidNDK C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

get_filename_component(RFPC_REPO_DIR "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT CMAKE_LIBRARY_OUTPUT_DIRECTORY)
  set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${RFPC_REPO_DIR}/dist/android-ndk")
endif()

find_package(SDL3 REQUIRED CONFIG)
# zlib is provided by Android NDK
find_library(ANDROID_LOG_LIB log)
find_library(ANDROID_ZLIB z)

include("${RFPC_REPO_DIR}/cmake/lua.cmake")
add_library(rfpc_lua STATIC ${RFV_LUA_SOURCES})
target_include_directories(rfpc_lua PUBLIC "${RFV_LUA_INCLUDE}")
target_compile_options(rfpc_lua PRIVATE -O2 -fPIC -w)

set(RFV_SRC_DIR "${RFPC_REPO_DIR}/game")
include("${RFPC_REPO_DIR}/cmake/sources.cmake")
include("${RFPC_REPO_DIR}/cmake/ffmpeg.cmake")

# FFmpeg (LGPL 2.1+): real Bink video playback for Android ARM64.
# Cross-compiled with the NDK toolchain; only the Bink demuxer/decoders are enabled.
if(NOT DEFINED ANDROID_NDK)
  if(DEFINED CMAKE_ANDROID_NDK)
    set(ANDROID_NDK "${CMAKE_ANDROID_NDK}")
  elseif(DEFINED ENV{ANDROID_NDK_HOME})
    set(ANDROID_NDK "$ENV{ANDROID_NDK_HOME}")
  elseif(DEFINED ENV{ANDROID_NDK})
    set(ANDROID_NDK "$ENV{ANDROID_NDK}")
  endif()
endif()
if(NOT DEFINED ANDROID_PLATFORM_LEVEL AND DEFINED ANDROID_PLATFORM)
  string(REGEX REPLACE ".*android-([0-9]+).*" "\\1" ANDROID_PLATFORM_LEVEL "${ANDROID_PLATFORM}")
endif()
if(NOT DEFINED ANDROID_PLATFORM_LEVEL AND DEFINED ANDROID_NATIVE_API_LEVEL)
  set(ANDROID_PLATFORM_LEVEL "${ANDROID_NATIVE_API_LEVEL}")
endif()
if(NOT ANDROID_PLATFORM_LEVEL)
  set(ANDROID_PLATFORM_LEVEL 24)
endif()
if(NOT DEFINED ANDROID_HOST_TAG)
  if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    set(ANDROID_HOST_TAG "darwin-x86_64")
  else()
    set(ANDROID_HOST_TAG "linux-x86_64")
  endif()
endif()
set(_rfv_ndk_bin "${ANDROID_NDK}/toolchains/llvm/prebuilt/${ANDROID_HOST_TAG}/bin")
set(_rfv_ndk_cc "${_rfv_ndk_bin}/aarch64-linux-android${ANDROID_PLATFORM_LEVEL}-clang")
set(_rfv_ndk_cxx "${_rfv_ndk_bin}/aarch64-linux-android${ANDROID_PLATFORM_LEVEL}-clang++")
if(NOT EXISTS "${_rfv_ndk_cc}")
  # Fallback: some NDK layouts use target+api naming differently
  file(GLOB _rfv_ndk_cc_glob "${_rfv_ndk_bin}/aarch64-linux-android*-clang")
  list(GET _rfv_ndk_cc_glob 0 _rfv_ndk_cc)
  string(REPLACE "-clang" "-clang++" _rfv_ndk_cxx "${_rfv_ndk_cc}")
endif()
set(_rfv_ndk_sysroot "${ANDROID_NDK}/toolchains/llvm/prebuilt/${ANDROID_HOST_TAG}/sysroot")
message(STATUS "FFmpeg Android NDK cc: ${_rfv_ndk_cc}")
rfv_ffmpeg(
  PATH "${_rfv_ndk_bin}"
  CONFIGURE
    --enable-cross-compile
    --target-os=android
    --arch=aarch64
    --cpu=armv8-a
    --sysroot=${_rfv_ndk_sysroot}
    --cc=${_rfv_ndk_cc}
    --cxx=${_rfv_ndk_cxx}
    --ar=${_rfv_ndk_bin}/llvm-ar
    --nm=${_rfv_ndk_bin}/llvm-nm
    --ranlib=${_rfv_ndk_bin}/llvm-ranlib
    --strip=${_rfv_ndk_bin}/llvm-strip
    --pkg-config=false
    --enable-pic
    --disable-asm
    --extra-cflags=-fPIC
    --extra-ldflags=-fPIC)

set(RFPC_BUILD_ID_H "${CMAKE_BINARY_DIR}/gen/build_id.h")
add_custom_target(rfpc_build_id
  COMMAND ${CMAKE_COMMAND} "-DSRC_DIR=${RFV_SRC_DIR}" "-DLISTS=${CMAKE_CURRENT_LIST_DIR}/CMakeLists.txt"
    "-DVITAGL=${RFPC_REPO_DIR}/platforms/pc/src/gfx/gfx_null.c" "-DOUT=${RFPC_BUILD_ID_H}"
    "-DCATALOG_PLATFORM=${RFPC_REPO_DIR}/platforms/android/src/platform/plat_android_fs.c"
    -P "${RFPC_REPO_DIR}/cmake/build_id.cmake"
  BYPRODUCTS "${RFPC_BUILD_ID_H}"
  WORKING_DIRECTORY "${RFPC_REPO_DIR}"
  COMMENT "build_id.h (cache identities)")

set(RF_ANDROID_PLATFORM
  ${RFPC_REPO_DIR}/platforms/android/src/platform/plat_android.c
  ${RFPC_REPO_DIR}/platforms/android/src/platform/plat_android_fs.c
  ${RFPC_REPO_DIR}/platforms/android/src/platform/plat_android_input.c
  ${RFPC_REPO_DIR}/platforms/android/src/platform/plat_android_net.c
  ${RFPC_REPO_DIR}/platforms/android/src/platform/android_entry.c
)
option(RF_ANDROID_VULKAN "Build original Vulkan backend for Android (experimental, default OFF)" OFF)

set(RF_ANDROID_GFX
  ${RFPC_REPO_DIR}/platforms/android/src/gfx/gfx_android_stub.c
  ${RFPC_REPO_DIR}/platforms/android/src/gfx/gfx_gles_android.c
  ${RFPC_REPO_DIR}/platforms/pc/src/gfx/gfx_pc.c
  ${RFPC_REPO_DIR}/platforms/pc/src/gfx/gfx_null.c
)

if(RF_ANDROID_VULKAN)
  list(APPEND RF_ANDROID_GFX
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_core.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_frame.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_mem.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_tex.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_prog.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_hlsl.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_post.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_tone.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_rain.c
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan/vk_glass.c
  )
endif()

add_library(Open-rFactor SHARED
  ${RFV_SOURCES_COMMON}
  ${RF_ANDROID_PLATFORM}
  ${RF_ANDROID_GFX}
  ${RFV_SOURCES_VIDEO}
  ${RFV_SOURCES_CARTOOL_PUBLIC}
  ${RFV_SOURCES_DEDICATED_PUBLIC})
add_dependencies(Open-rFactor rfpc_build_id)
set_target_properties(Open-rFactor PROPERTIES OUTPUT_NAME "Open-rFactor")

target_include_directories(Open-rFactor PRIVATE
  ${RFV_SRC_DIR}
  ${RFPC_REPO_DIR}/platforms/android/src/platform
  ${RFPC_REPO_DIR}/platforms/android/src/gfx
  ${RFPC_REPO_DIR}/platforms/pc/src/gfx
  ${CMAKE_BINARY_DIR}/gen)

if(RF_ANDROID_VULKAN)
  target_include_directories(Open-rFactor PRIVATE
    ${RFPC_REPO_DIR}/platforms/pc/src/vulkan
    ${RFPC_REPO_DIR}/platforms/pc/src/platform)
endif()

target_compile_definitions(Open-rFactor PRIVATE ${RFV_DEFINITIONS_PC} RF_ANDROID=1 RF_GFX_DEFAULT_GLES=1)
if(MF_BUILD_SHA)
  target_compile_definitions(Open-rFactor PRIVATE MF_BUILD_SHA="${MF_BUILD_SHA}")
endif()
target_compile_options(Open-rFactor PRIVATE -O2 -fPIC -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -Wno-sign-compare -Wno-unused-function)
find_library(ANDROID_GLESV2_LIB GLESv2)
target_link_libraries(Open-rFactor PRIVATE rfpc_lua rfv_ffmpeg SDL3::SDL3 ${ANDROID_ZLIB} m dl ${ANDROID_LOG_LIB} ${ANDROID_GLESV2_LIB})

if(RF_ANDROID_VULKAN)
  find_library(ANDROID_VULKAN_LIB vulkan)
  if(ANDROID_VULKAN_LIB)
    target_link_libraries(Open-rFactor PRIVATE ${ANDROID_VULKAN_LIB})
  else()
    message(STATUS "Android Vulkan library not found (libvulkan.so); Vulkan backend link may fail")
  endif()

  find_package(glslang QUIET CONFIG)
  if(NOT glslang_FOUND)
    include(FetchContent)
    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(ENABLE_SPVREMAPPER OFF CACHE BOOL "" FORCE)
    set(ENABLE_GLSLANG_JS OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL ON CACHE BOOL "" FORCE)
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ALLOW_EXTERNAL_SPIRV_TOOLS OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(SKIP_GLSLANG_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
      glslang
      GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
      GIT_TAG 16.7.0
      GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(glslang)
  endif()

  if(TARGET glslang::glslang)
    target_link_libraries(Open-rFactor PRIVATE glslang::glslang glslang::glslang-default-resource-limits glslang::SPIRV)
  elseif(TARGET glslang)
    target_link_libraries(Open-rFactor PRIVATE glslang glslang-default-resource-limits SPIRV)
  else()
    message(FATAL_ERROR "RF_ANDROID_VULKAN=ON but glslang targets not available")
  endif()
  if(DEFINED glslang_SOURCE_DIR)
    target_include_directories(Open-rFactor PRIVATE "${glslang_SOURCE_DIR}")
  endif()
  target_compile_definitions(Open-rFactor PRIVATE RF_ANDROID_VULKAN=1)
endif()

# Preserve FFmpeg LGPL notices alongside the built Android library.
if(RFV_FFMPEG_NOTICE)
  add_custom_command(TARGET Open-rFactor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RFV_FFMPEG_NOTICE}" "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/FFmpeg-NOTICE.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${RFV_FFMPEG_LICENSE}" "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/COPYING.LGPLv2.1"
    COMMENT "Copy FFmpeg LGPL notice/license")
endif()
