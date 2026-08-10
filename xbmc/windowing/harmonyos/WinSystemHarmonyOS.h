/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "rendering/gles/RenderSystemGLES.h"
#include "threads/CriticalSection.h"
#include "utils/EGLUtils.h"
#include "windowing/WinSystem.h"

#include <set>

class CWinSystemHarmonyOS : public CWinSystemBase, public CRenderSystemGLES
{
public:
  static void Register();
  static std::unique_ptr<CWinSystemBase> CreateWinSystem();

  const std::string GetName() override { return "harmonyos"; }
  CRenderSystemBase* GetRenderSystem() override { return this; }
  bool InitWindowSystem() override;
  bool DestroyWindowSystem() override;
  bool CreateNewWindow(const std::string& name, bool fullScreen, RESOLUTION_INFO& res) override;
  bool DestroyWindow() override;
  bool ResizeWindow(int width, int height, int left, int top) override;
  void FinishModeChange(RESOLUTION res) override;
  bool SetFullScreen(bool fullScreen, RESOLUTION_INFO& res, bool blankOtherDisplays) override;
  void UpdateResolutions() override;
  bool CanDoWindowed() override { return false; }
  bool HasCursor() override { return true; }
  bool MessagePump() override;
  void Register(IDispResource* resource) override;
  void Unregister(IDispResource* resource) override;

protected:
  void SetVSyncImpl(bool enable) override;
  void PresentRenderImpl(bool rendered) override;

private:
  CEGLContextUtils m_egl;
  CCriticalSection m_resourceSection;
  std::set<IDispResource*> m_resources;
};
