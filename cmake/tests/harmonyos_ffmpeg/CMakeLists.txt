cmake_minimum_required(VERSION 3.18)

project(KodiHarmonyOSFFmpegProbe NONE)

if(NOT KODI_SOURCE_DIR)
  get_filename_component(KODI_SOURCE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
endif()

set(APP_NAME_LC kodi)
set(CORE_SYSTEM_NAME harmonyos)
set(CPU arm64-v8a)
set(DISABLE_FFMPEG_SOURCE_PLUGINS ON)
list(PREPEND CMAKE_MODULE_PATH "${KODI_SOURCE_DIR}/cmake/modules")

find_package(FFMPEG REQUIRED MODULE)

foreach(_component IN ITEMS libavcodec libavfilter libavformat libavutil libswscale libswresample)
  if(NOT TARGET ffmpeg::${_component})
    message(FATAL_ERROR "Missing imported target ffmpeg::${_component}")
  endif()

  get_target_property(_location ffmpeg::${_component} IMPORTED_LOCATION)
  if(NOT EXISTS "${_location}")
    message(FATAL_ERROR "Imported target ffmpeg::${_component} has no usable library: ${_location}")
  endif()
  message(STATUS "${_component}: ${_location}")
endforeach()

if(NOT TARGET kodi::FFMPEG)
  message(FATAL_ERROR "Missing aggregate target kodi::FFMPEG")
endif()

if(NOT EXISTS "${FFMPEG_INCLUDE_DIRS}/libavcodec/ohosavcodec.h")
  message(FATAL_ERROR "The imported FFmpeg does not expose the OHOSAVCodec extension")
endif()

message(STATUS "HarmonyOS FFmpeg probe passed (${FFMPEG_VERSION})")
