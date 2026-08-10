set(PLATFORM_REQUIRED_DEPS OpenGLES EGL)
set(PLATFORM_OPTIONAL_DEPS_EXCLUDE CEC)
set(APP_RENDER_SYSTEM gles)

# HarmonyOS packages the Kodi core as a native shared library loaded by ArkUI.
set(${CORE_SYSTEM_NAME}_SEARCH_CONFIG NO_DEFAULT_PATH CACHE STRING "")
