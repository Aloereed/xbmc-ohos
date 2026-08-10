#include "EGLBootstrapRenderer.h"

#include <GLES3/gl3.h>

#include <algorithm>

EGLBootstrapRenderer& EGLBootstrapRenderer::Get()
{
  static EGLBootstrapRenderer renderer;
  return renderer;
}

bool EGLBootstrapRenderer::Create(void* nativeWindow,
                                  std::uint64_t width,
                                  std::uint64_t height)
{
  std::scoped_lock lock(m_mutex);
  if (!nativeWindow)
    return false;

  if (m_display != EGL_NO_DISPLAY)
  {
    if (m_surface != EGL_NO_SURFACE)
      eglDestroySurface(m_display, m_surface);
    if (m_context != EGL_NO_CONTEXT)
      eglDestroyContext(m_display, m_context);
    eglTerminate(m_display);
  }

  m_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
  if (m_display == EGL_NO_DISPLAY || eglInitialize(m_display, nullptr, nullptr) != EGL_TRUE)
    return false;

  constexpr EGLint configAttributes[] = {EGL_SURFACE_TYPE,
                                         EGL_WINDOW_BIT,
                                         EGL_RENDERABLE_TYPE,
                                         EGL_OPENGL_ES3_BIT,
                                         EGL_RED_SIZE,
                                         8,
                                         EGL_GREEN_SIZE,
                                         8,
                                         EGL_BLUE_SIZE,
                                         8,
                                         EGL_ALPHA_SIZE,
                                         8,
                                         EGL_NONE};
  EGLConfig config = nullptr;
  EGLint configCount = 0;
  if (eglChooseConfig(m_display, configAttributes, &config, 1, &configCount) != EGL_TRUE ||
      configCount != 1)
    return false;

  constexpr EGLint contextAttributes[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
  m_context = eglCreateContext(m_display, config, EGL_NO_CONTEXT, contextAttributes);
  m_surface = eglCreateWindowSurface(m_display, config,
                                     reinterpret_cast<EGLNativeWindowType>(nativeWindow), nullptr);
  if (m_context == EGL_NO_CONTEXT || m_surface == EGL_NO_SURFACE ||
      eglMakeCurrent(m_display, m_surface, m_surface, m_context) != EGL_TRUE)
    return false;

  eglSwapInterval(m_display, 1);
  m_width = width;
  m_height = height;
  DrawBootstrapFrame();
  return eglSwapBuffers(m_display, m_surface) == EGL_TRUE;
}

bool EGLBootstrapRenderer::Resize(std::uint64_t width, std::uint64_t height)
{
  std::scoped_lock lock(m_mutex);
  if (m_display == EGL_NO_DISPLAY || m_surface == EGL_NO_SURFACE ||
      eglMakeCurrent(m_display, m_surface, m_surface, m_context) != EGL_TRUE)
    return false;

  m_width = width;
  m_height = height;
  DrawBootstrapFrame();
  return eglSwapBuffers(m_display, m_surface) == EGL_TRUE;
}

void EGLBootstrapRenderer::Destroy()
{
  std::scoped_lock lock(m_mutex);
  if (m_display == EGL_NO_DISPLAY)
    return;

  eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  if (m_surface != EGL_NO_SURFACE)
    eglDestroySurface(m_display, m_surface);
  if (m_context != EGL_NO_CONTEXT)
    eglDestroyContext(m_display, m_context);
  eglTerminate(m_display);
  m_surface = EGL_NO_SURFACE;
  m_context = EGL_NO_CONTEXT;
  m_display = EGL_NO_DISPLAY;
  m_width = 0;
  m_height = 0;
}

void EGLBootstrapRenderer::ClearRect(int x,
                                     int y,
                                     int width,
                                     int height,
                                     float red,
                                     float green,
                                     float blue)
{
  glScissor(x, y, std::max(width, 0), std::max(height, 0));
  glClearColor(red, green, blue, 1.0F);
  glClear(GL_COLOR_BUFFER_BIT);
}

void EGLBootstrapRenderer::DrawBootstrapFrame()
{
  const int width = static_cast<int>(m_width);
  const int height = static_cast<int>(m_height);
  glViewport(0, 0, width, height);
  glEnable(GL_SCISSOR_TEST);

  ClearRect(0, 0, width, height, 0.025F, 0.055F, 0.09F);
  ClearRect(0, 0, width / 5, height, 0.035F, 0.09F, 0.14F);
  ClearRect(width / 5, height - std::max(height / 7, 72), width * 4 / 5,
            std::max(height / 7, 72), 0.02F, 0.12F, 0.19F);
  ClearRect(width / 5 + width / 24, height / 2, width / 3, height / 4, 0.03F, 0.32F, 0.48F);
  ClearRect(width / 5 + width * 5 / 12, height / 2, width / 5, height / 4, 0.07F, 0.18F,
            0.26F);
  ClearRect(width / 5 + width * 2 / 3, height / 2, width / 7, height / 4, 0.07F, 0.18F,
            0.26F);

  glDisable(GL_SCISSOR_TEST);
}
