#pragma once

#include <EGL/egl.h>

#include <cstdint>
#include <mutex>

class EGLBootstrapRenderer
{
public:
  static EGLBootstrapRenderer& Get();

  bool Create(void* nativeWindow, std::uint64_t width, std::uint64_t height);
  bool Resize(std::uint64_t width, std::uint64_t height);
  void Destroy();

private:
  EGLBootstrapRenderer() = default;
  void DrawBootstrapFrame();
  void ClearRect(int x, int y, int width, int height, float red, float green, float blue);

  std::mutex m_mutex;
  EGLDisplay m_display{EGL_NO_DISPLAY};
  EGLContext m_context{EGL_NO_CONTEXT};
  EGLSurface m_surface{EGL_NO_SURFACE};
  std::uint64_t m_width{0};
  std::uint64_t m_height{0};
};
