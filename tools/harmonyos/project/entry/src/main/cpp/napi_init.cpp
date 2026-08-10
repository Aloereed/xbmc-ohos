#include "napi/native_api.h"

#include "EGLBootstrapRenderer.h"

#include <ace/xcomponent/native_interface_xcomponent.h>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavcodec/ohosavcodec.h>
#include <libavutil/avutil.h>
}

#include <cstdio>

namespace
{
void SurfaceCreated(OH_NativeXComponent* component, void* window)
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  if (OH_NativeXComponent_GetXComponentSize(component, window, &width, &height) ==
      OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
  {
    EGLBootstrapRenderer::Get().Create(window, width, height);
  }
}

void SurfaceChanged(OH_NativeXComponent* component, void* window)
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  if (OH_NativeXComponent_GetXComponentSize(component, window, &width, &height) ==
      OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
  {
    EGLBootstrapRenderer::Get().Resize(width, height);
  }
}

void SurfaceDestroyed(OH_NativeXComponent* component, void* window)
{
  EGLBootstrapRenderer::Get().Destroy();
}

void DispatchTouchEvent(OH_NativeXComponent* component, void* window)
{
}

napi_value NativeVersion(napi_env env, napi_callback_info info)
{
  char status[160];
  const unsigned int codecVersion = avcodec_version();
  std::snprintf(status, sizeof(status),
                "AloeCodi native bridge ready | FFmpeg %s | libavcodec %u.%u.%u | OHOSAVCodec enabled",
                av_version_info(), codecVersion >> 16, (codecVersion >> 8) & 0xff,
                codecVersion & 0xff);

  napi_value result = nullptr;
  napi_create_string_utf8(env, status, NAPI_AUTO_LENGTH, &result);
  return result;
}

napi_value Init(napi_env env, napi_value exports)
{
  napi_property_descriptor properties[] = {
      {"nativeVersion", nullptr, NativeVersion, nullptr, nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(env, exports, sizeof(properties) / sizeof(properties[0]), properties);

  napi_value nativeXComponentValue = nullptr;
  if (napi_get_named_property(env, exports, OH_NATIVE_XCOMPONENT_OBJ, &nativeXComponentValue) ==
      napi_ok)
  {
    OH_NativeXComponent* nativeXComponent = nullptr;
    if (napi_unwrap(env, nativeXComponentValue,
                    reinterpret_cast<void**>(&nativeXComponent)) == napi_ok &&
        nativeXComponent)
    {
      static OH_NativeXComponent_Callback callbacks = {
          .OnSurfaceCreated = SurfaceCreated,
          .OnSurfaceChanged = SurfaceChanged,
          .OnSurfaceDestroyed = SurfaceDestroyed,
          .DispatchTouchEvent = DispatchTouchEvent,
      };
      OH_NativeXComponent_RegisterCallback(nativeXComponent, &callbacks);
    }
  }
  return exports;
}
} // namespace

static napi_module aloecodiModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Init,
    .nm_modname = "aloecodi_harmony_bootstrap",
    .nm_priv = nullptr,
    .reserved = {nullptr},
};

extern "C" __attribute__((constructor)) void RegisterAloeCodiHarmonyBootstrap()
{
  napi_module_register(&aloecodiModule);
}
