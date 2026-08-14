if(NOT CMAKE_TOOLCHAIN_FILE)
  message(FATAL_ERROR "CMAKE_TOOLCHAIN_FILE required for HarmonyOS")
endif()

set(ARCH_DEFINES -DTARGET_POSIX -DTARGET_HARMONYOS)
set(APP_NAME AloeCodi)
set(APP_PACKAGE com.aloereed.aloecodi)
set(SYSTEM_DEFINES -D__STDC_CONSTANT_MACROS -D_FILE_OFFSET_BITS=64
                   -D_LIBCPP_ENABLE_EXPERIMENTAL -DHAS_ZEROCONF)
set(CORE_MAIN_SOURCE ${CMAKE_SOURCE_DIR}/xbmc/platform/harmonyos/HarmonyApp.cpp)
set(PLATFORM_DIR platform/harmonyos)
set(PLATFORMDEFS_DIR platform/posix)

# CMake resets these while initializing an unknown system after reading the
# toolchain file. Restore the standard OHOS ELF naming before package configs
# (notably HarfBuzz) construct their imported-library paths.
set(CMAKE_SHARED_LIBRARY_PREFIX "lib")
set(CMAKE_SHARED_LIBRARY_SUFFIX ".so")
set(CMAKE_STATIC_LIBRARY_PREFIX "lib")
set(CMAKE_STATIC_LIBRARY_SUFFIX ".a")
set(CMAKE_C_OUTPUT_EXTENSION ".o")
set(CMAKE_CXX_OUTPUT_EXTENSION ".o")

if(WITH_ARCH)
  set(ARCH ${WITH_ARCH})
elseif(CPU STREQUAL arm64-v8a OR CPU MATCHES "aarch64|arm64")
  set(ARCH aarch64)
  set(NEON TRUE)
else()
  message(FATAL_ERROR "Unsupported HarmonyOS CPU: ${CPU}")
endif()

set(ENABLE_X11 OFF CACHE BOOL "" FORCE)
set(ENABLE_OPTICAL OFF CACHE BOOL "" FORCE)
set(ENABLE_MDNS OFF CACHE BOOL "" FORCE)
set(ENABLE_DBUS OFF CACHE BOOL "" FORCE)
set(ENABLE_UPNP ON CACHE BOOL "" FORCE)

# Enable Kodi's native SMB implementation when the imported OpenHarmony
# libsmbclient client bundle is present in the depends prefix.
if(EXISTS "${DEPENDS_PATH}/include/libsmbclient.h" AND
   EXISTS "${DEPENDS_PATH}/lib/libsmbclient.so")
  set(ENABLE_SMBCLIENT ON CACHE BOOL "" FORCE)
endif()

# HarmonyOS musl exposes iconv through libc. CMake's stock FindIconv cannot
# prove that for the custom OHOS system name, so provide the SDK locations.
if(OHOS_SDK_NATIVE)
  set(Iconv_INCLUDE_DIR "${OHOS_SDK_NATIVE}/sysroot/usr/include" CACHE PATH "" FORCE)
  set(Iconv_LIBRARY
      "${OHOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libc.so"
      CACHE FILEPATH "" FORCE)

  # Stock CMake does not know the OHOS platform layout, so its GLES/EGL find
  # modules do not descend into the target-specific SDK sysroot automatically.
  set(OPENGLES_INCLUDE_DIR "${OHOS_SDK_NATIVE}/sysroot/usr/include" CACHE PATH "" FORCE)
  set(OPENGLES3_INCLUDE_DIR "${OHOS_SDK_NATIVE}/sysroot/usr/include" CACHE PATH "" FORCE)
  set(OPENGLES_gl_LIBRARY
      "${OHOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libGLESv2.so"
      CACHE FILEPATH "" FORCE)
  set(OPENGLES3_gl_LIBRARY
      "${OHOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libGLESv3.so"
      CACHE FILEPATH "" FORCE)
  set(EGL_INCLUDE_DIR "${OHOS_SDK_NATIVE}/sysroot/usr/include" CACHE PATH "" FORCE)
  set(EGL_LIBRARY
      "${OHOS_SDK_NATIVE}/sysroot/usr/lib/aarch64-linux-ohos/libEGL.so"
      CACHE FILEPATH "" FORCE)
endif()

list(APPEND DEPLIBS ace_napi.z ace_ndk.z hilog_ndk.z native_drawing native_window ohaudio ohavsession
                    "${KODI_OHOS_PREBUILT_ROOT}/lib/libuuid.a")
