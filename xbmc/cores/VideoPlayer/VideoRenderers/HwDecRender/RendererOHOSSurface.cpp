/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "RendererOHOSSurface.h"

#include "cores/VideoPlayer/Buffers/VideoBuffer.h"
#include "cores/VideoPlayer/DVDCodecs/Video/DVDVideoCodec.h"
#include "cores/VideoPlayer/VideoRenderers/RenderFactory.h"
#include "utils/log.h"

extern "C"
{
#include <libavutil/pixfmt.h>
}

CRendererOHOSSurface::~CRendererOHOSSurface()
{
  Flush(false);
}

CBaseRenderer* CRendererOHOSSurface::Create(CVideoBuffer* buffer)
{
  return buffer && buffer->GetFormat() == AV_PIX_FMT_OHOSCODEC ? new CRendererOHOSSurface()
                                                               : nullptr;
}

bool CRendererOHOSSurface::Register()
{
  VIDEOPLAYER::CRendererFactory::RegisterRenderer("ohos_surface", Create);
  return true;
}

bool CRendererOHOSSurface::Configure(const VideoPicture& picture,
                                     float fps,
                                     unsigned int orientation)
{
  CLog::Log(LOGINFO, "CRendererOHOSSurface::Configure {}x{}", picture.iWidth, picture.iHeight);
  m_sourceWidth = picture.iWidth;
  m_sourceHeight = picture.iHeight;
  m_renderOrientation = orientation;
  CalculateFrameAspectRatio(picture.iDisplayWidth, picture.iDisplayHeight);
  SetViewMode(m_videoSettings.m_ViewMode);
  ManageRenderArea();
  m_configured = true;
  return true;
}

void CRendererOHOSSurface::AddVideoPicture(const VideoPicture& picture, int index)
{
  ReleaseBuffer(index);
  if (picture.videoBuffer)
  {
    m_buffers[index].videoBuffer = picture.videoBuffer;
    picture.videoBuffer->Acquire();
  }
}

void CRendererOHOSSurface::ReleaseVideoBuffer(int index, bool render)
{
  CVideoBuffer*& buffer = m_buffers[index].videoBuffer;
  if (!buffer)
    return;

  if (render && !buffer->RenderToSurface(0))
    CLog::Log(LOGERROR, "Failed to render OHOSAVCodec surface buffer");
  buffer->Release();
  buffer = nullptr;
}

bool CRendererOHOSSurface::Flush(bool saveBuffers)
{
  if (!saveBuffers)
  {
    for (int index = 0; index < NUM_BUFFERS; ++index)
      ReleaseVideoBuffer(index, false);
  }
  m_lastIndex = -1;
  return saveBuffers;
}

void CRendererOHOSSurface::ReleaseBuffer(int index)
{
  ReleaseVideoBuffer(index, false);
}

CRenderInfo CRendererOHOSSurface::GetRenderInfo()
{
  CRenderInfo info;
  info.max_buffer_size = 4;
  return info;
}

void CRendererOHOSSurface::Update()
{
  if (m_configured)
    ManageRenderArea();
}

void CRendererOHOSSurface::RenderUpdate(
    int index, int index2, bool clear, unsigned int flags, unsigned int alpha)
{
  if (index == m_lastIndex)
    return;
  ReleaseVideoBuffer(index, true);
  m_lastIndex = index;
}

bool CRendererOHOSSurface::ConfigChanged(const VideoPicture& picture)
{
  return !picture.videoBuffer || picture.videoBuffer->GetFormat() != AV_PIX_FMT_OHOSCODEC ||
         picture.iWidth != m_sourceWidth || picture.iHeight != m_sourceHeight;
}

bool CRendererOHOSSurface::Supports(ERENDERFEATURE feature) const
{
  return feature == RENDERFEATURE_ZOOM || feature == RENDERFEATURE_STRETCH ||
         feature == RENDERFEATURE_PIXEL_RATIO || feature == RENDERFEATURE_VERTICAL_SHIFT;
}
