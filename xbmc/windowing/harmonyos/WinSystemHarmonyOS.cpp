/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "WinSystemHarmonyOS.h"

#include "ServiceBroker.h"
#include "application/AppInboundProtocol.h"
#include "cores/VideoPlayer/VideoRenderers/LinuxRendererGLES.h"
#include "cores/VideoPlayer/VideoRenderers/HwDecRender/RendererOHOSSurface.h"
#include "guilib/DispResource.h"
#include "platform/harmonyos/HarmonyRuntime.h"
#include "settings/DisplaySettings.h"
#include "utils/log.h"
#include "windowing/XBMC_events.h"
#include "windowing/WindowSystemFactory.h"

#include <EGL/egl.h>
#include <limits>
#include <unistd.h>

void CWinSystemHarmonyOS::Register()
{
  KODI::WINDOWING::CWindowSystemFactory::RegisterWindowSystem(CreateWinSystem, "harmonyos");
}

std::unique_ptr<CWinSystemBase> CWinSystemHarmonyOS::CreateWinSystem()
{
  return std::make_unique<CWinSystemHarmonyOS>();
}

bool CWinSystemHarmonyOS::InitWindowSystem()
{
  CLinuxRendererGLES::Register();
  CRendererOHOSSurface::Register();

  if (!m_egl.CreateDisplay(EGL_DEFAULT_DISPLAY) ||
      !m_egl.InitializeDisplay(EGL_OPENGL_ES_API) || !m_egl.ChooseConfig(EGL_OPENGL_ES2_BIT))
    return false;

  CEGLAttributesVec attributes;
  attributes.Add({{EGL_CONTEXT_CLIENT_VERSION, 2}});
  if (!m_egl.CreateContext(attributes))
    return false;

  return CWinSystemBase::InitWindowSystem();
}

bool CWinSystemHarmonyOS::DestroyWindowSystem()
{
  DestroyWindow();
  m_egl.Destroy();
  return CWinSystemBase::DestroyWindowSystem();
}

bool CWinSystemHarmonyOS::CreateNewWindow(const std::string& name,
                                          bool fullScreen,
                                          RESOLUTION_INFO& res)
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  void* nativeWindow = CHarmonyRuntime::Get().WaitForNativeWindow(width, height);
  m_egl.DestroySurface();
  if (!m_egl.CreateSurface(reinterpret_cast<EGLNativeWindowType>(nativeWindow)) ||
      !m_egl.BindContext())
    return false;

  m_nWidth = static_cast<int>(width);
  m_nHeight = static_cast<int>(height);
  m_bFullScreen = true;
  m_bWindowCreated = true;
  res.iWidth = m_nWidth;
  res.iHeight = m_nHeight;
  res.iScreenWidth = m_nWidth;
  res.iScreenHeight = m_nHeight;
  CLog::Log(LOGINFO, "HarmonyOS XComponent EGL surface: {}x{}", m_nWidth, m_nHeight);
  return true;
}

bool CWinSystemHarmonyOS::DestroyWindow()
{
  if (!m_bWindowCreated)
    return true;
  m_egl.DestroySurface();
  m_bWindowCreated = false;
  return true;
}

bool CWinSystemHarmonyOS::ResizeWindow(int width, int height, int left, int top)
{
  m_nWidth = width;
  m_nHeight = height;
  CRenderSystemGLES::ResetRenderSystem(width, height);
  return true;
}

void CWinSystemHarmonyOS::FinishModeChange(RESOLUTION res)
{
  const RESOLUTION_INFO& info = CDisplaySettings::GetInstance().GetResolutionInfo(res);
  ResizeWindow(info.iWidth, info.iHeight, -1, -1);
}

bool CWinSystemHarmonyOS::SetFullScreen(bool fullScreen,
                                       RESOLUTION_INFO& res,
                                       bool blankOtherDisplays)
{
  m_bFullScreen = true;
  return ResizeWindow(res.iWidth, res.iHeight, 0, 0);
}

bool CWinSystemHarmonyOS::HasCursor()
{
  return CHarmonyRuntime::Get().IsMouseInputActive();
}

void CWinSystemHarmonyOS::UpdateResolutions()
{
  CWinSystemBase::UpdateResolutions();
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  CHarmonyRuntime::Get().GetNativeWindow(width, height);
  if (width == 0 || height == 0)
    return;

  RESOLUTION_INFO& desktop = CDisplaySettings::GetInstance().GetResolutionInfo(RES_DESKTOP);
  UpdateDesktopResolution(desktop, "HarmonyOS Display", static_cast<int>(width),
                          static_cast<int>(height), 60.0F, 0);
}

bool CWinSystemHarmonyOS::MessagePump()
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  if (!CHarmonyRuntime::Get().ConsumeResize(width, height))
    return false;

  if (width > static_cast<std::uint64_t>(std::numeric_limits<int>::max()) ||
      height > static_cast<std::uint64_t>(std::numeric_limits<int>::max()))
  {
    CLog::Log(LOGERROR, "Ignoring invalid HarmonyOS surface size: {}x{}", width, height);
    return false;
  }

  const int newWidth = static_cast<int>(width);
  const int newHeight = static_cast<int>(height);
  if (newWidth == m_nWidth && newHeight == m_nHeight)
    return false;

  // Kodi treats the HarmonyOS XComponent as a full-screen rendering surface even
  // when the application itself is in a floating or split-screen window. Update
  // RES_DESKTOP first, then apply it as a mode change so the GUI coordinate space,
  // input resolution and GLES viewport all change together.
  RESOLUTION_INFO& desktop = CDisplaySettings::GetInstance().GetResolutionInfo(RES_DESKTOP);
  UpdateDesktopResolution(desktop, "HarmonyOS Display", newWidth, newHeight, 60.0F, 0);

  XBMC_Event event{};
  event.type = XBMC_MODECHANGE;
  event.mode.res = RES_DESKTOP;

  CLog::Log(LOGINFO, "HarmonyOS XComponent surface changed: {}x{}", newWidth, newHeight);
  const std::shared_ptr<CAppInboundProtocol> appPort = CServiceBroker::GetAppPort();
  return appPort && appPort->OnEvent(event);
}

void CWinSystemHarmonyOS::Register(IDispResource* resource)
{
  std::unique_lock lock(m_resourceSection);
  m_resources.insert(resource);
}

void CWinSystemHarmonyOS::Unregister(IDispResource* resource)
{
  std::unique_lock lock(m_resourceSection);
  m_resources.erase(resource);
}

void CWinSystemHarmonyOS::SetVSyncImpl(bool enable)
{
  m_egl.SetVSync(enable);
}

void CWinSystemHarmonyOS::PresentRenderImpl(bool rendered)
{
  if (rendered && !m_egl.TrySwapBuffers())
    CEGLUtils::Log(LOGERROR, "HarmonyOS eglSwapBuffers failed");
  if (!rendered)
    usleep(1000);
}
