/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "interfaces/IAnnouncer.h"

#include <multimedia/av_session/native_avsession.h>

class CHarmonyAVSession final : public ANNOUNCEMENT::IAnnouncer
{
public:
  CHarmonyAVSession();
  ~CHarmonyAVSession() override;

  void Announce(ANNOUNCEMENT::AnnouncementFlag flag,
                const std::string& sender,
                const std::string& message,
                const CVariant& data) override;

private:
  static AVSessionCallback_Result OnCommand(OH_AVSession* session,
                                             AVSession_ControlCommand command,
                                             void* userData);
  static AVSessionCallback_Result OnSeek(OH_AVSession* session,
                                          uint64_t seekTime,
                                          void* userData);
  static AVSessionCallback_Result OnForward(OH_AVSession* session,
                                             uint32_t seekTime,
                                             void* userData);
  static AVSessionCallback_Result OnRewind(OH_AVSession* session,
                                            uint32_t seekTime,
                                            void* userData);

  void DispatchCommand(AVSession_ControlCommand command);
  void SeekRelative(int64_t offsetMs);
  void SetPlaybackState(AVSession_PlaybackState state);
  void UpdateMetadataAndPosition();

  OH_AVSession* m_session{nullptr};
  bool m_active{false};
};
