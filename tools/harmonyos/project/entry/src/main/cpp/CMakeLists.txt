cmake_minimum_required(VERSION 3.18)
project(aloecodi_harmony_bootstrap LANGUAGES CXX)

if(NOT DEFINED ENV{KODI_OHOS_PREBUILT_ROOT})
  message(FATAL_ERROR "KODI_OHOS_PREBUILT_ROOT is required")
endif()

file(TO_CMAKE_PATH "$ENV{KODI_OHOS_PREBUILT_ROOT}" KODI_OHOS_PREBUILT_ROOT)
set(FFMPEG_INCLUDE_DIR "${KODI_OHOS_PREBUILT_ROOT}/include")
set(FFMPEG_LIBRARY_DIR "${KODI_OHOS_PREBUILT_ROOT}/lib")

if(NOT EXISTS "${FFMPEG_INCLUDE_DIR}/libavcodec/ohosavcodec.h" OR
   NOT EXISTS "${FFMPEG_LIBRARY_DIR}/libavcodec.so")
  message(FATAL_ERROR "The staged HarmonyOS FFmpeg prefix is incomplete")
endif()

add_library(aloecodi_harmony_bootstrap SHARED napi_init.cpp EGLBootstrapRenderer.cpp)
target_compile_features(aloecodi_harmony_bootstrap PRIVATE cxx_std_17)
target_include_directories(aloecodi_harmony_bootstrap PRIVATE "${FFMPEG_INCLUDE_DIR}")
target_link_options(aloecodi_harmony_bootstrap PRIVATE "-Wl,-rpath-link,${FFMPEG_LIBRARY_DIR}")
target_link_libraries(aloecodi_harmony_bootstrap PRIVATE
  libace_napi.z.so
  libace_ndk.z.so
  libhilog_ndk.z.so
  libEGL.so
  libGLESv3.so
  libnative_window.so
  "${FFMPEG_LIBRARY_DIR}/libavcodec.so"
  "${FFMPEG_LIBRARY_DIR}/libavutil.so"
)
