set(APP_BINARY ${APP_NAME_LC})
set(APP_PREFIX ${prefix})
set(APP_LIB_DIR ${libdir}/${APP_NAME_LC})
set(APP_DATA_DIR ${datarootdir}/${APP_NAME_LC})
set(APP_INCLUDE_DIR ${includedir}/${APP_NAME_LC})

configure_file(${CMAKE_SOURCE_DIR}/cmake/KodiConfig.cmake.in
               ${CORE_BUILD_DIR}/scripts/${APP_NAME}Config.cmake @ONLY)

# HAP assembly is performed by tools/buildsteps/harmonyos/build-bootstrap-hap.ps1.
add_custom_target(harmony-bundle
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/harmony-bundle/lib
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/harmony-bundle/data
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${APP_NAME_LC}>
          ${CMAKE_BINARY_DIR}/harmony-bundle/lib/$<TARGET_FILE_NAME:${APP_NAME_LC}>
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/addons
          ${CMAKE_BINARY_DIR}/harmony-bundle/data/addons
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/media
          ${CMAKE_BINARY_DIR}/harmony-bundle/data/media
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/system
          ${CMAKE_BINARY_DIR}/harmony-bundle/data/system
  COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_BINARY_DIR}/userdata
          ${CMAKE_BINARY_DIR}/harmony-bundle/data/userdata
  DEPENDS ${APP_NAME_LC})
