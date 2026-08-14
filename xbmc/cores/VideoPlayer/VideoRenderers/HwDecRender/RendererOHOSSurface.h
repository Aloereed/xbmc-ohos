/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "cores/VideoPlayer/VideoRenderers/BaseRenderer.h"

class CRendererOHOSSurface : public CBaseRenderer
{
public:
  ~CRendererOHOSSurface() override;

  static CBaseRenderer* Create(CVideoBuffer* buffer);
  static bool Register();

  bool Configure(const VideoPicture& picture, float fps, unsigned int orientation) override;
  bool IsConfigured() override { return m_configured; }
  void AddVideoPicture(const VideoPicture& picture, int index) override;
  void UnInit() override { Flush(false); }
  bool Flush(bool saveBuffers) override;
  void ReleaseBuffer(int index) override;
  bool NeedBuffer(int index) override { return index == m_lastIndex; }
  bool IsGuiLayer() override { return false; }
  CRenderInfo GetRenderInfo() override;
  void Update() override;
  void RenderUpdate(
      int index, int index2, bool clear, unsigned int flags, unsigned int alpha) override;
  bool ConfigChanged(const VideoPicture& picture) override;
  bool SupportsMultiPassRendering() override { return false; }
  bool Supports(ERENDERFEATURE feature) const override;
  bool Supports(ESCALINGMETHOD method) const override { return false; }

private:
  void ReleaseVideoBuffer(int index, bool render);

  struct Buffer
  {
    CVideoBuffer* videoBuffer{nullptr};
  };

  Buffer m_buffers[NUM_BUFFERS];
  bool m_configured{false};
  int m_lastIndex{-1};
};
