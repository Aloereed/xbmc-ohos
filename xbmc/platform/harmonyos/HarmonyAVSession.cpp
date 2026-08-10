/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "HarmonyAVSession.h"

#include "FileItem.h"
#include "ServiceBroker.h"
#include "application/Application.h"
#include "application/ApplicationComponents.h"
#include "application/ApplicationPlayer.h"
#include "input/actions/Action.h"
#include "input/actions/ActionIDs.h"
#include "interfaces/AnnouncementManager.h"
#include "messaging/ApplicationMessenger.h"
#include "utils/log.h"

#include <algorithm>
#include <chrono>
#include <multimedia/av_session/native_avmetadata.h>

using namespace ANNOUNCEMENT;

namespace
{
constexpr const char* BUNDLE_NAME = "com.aloereed.aloecodi";
constexpr const char* ABILITY_NAME = "EntryAbility";

void LogResult(const char* operation, AVSession_ErrCode result)
{
  if (result != AV_SESSION_ERR_SUCCESS)
    CLog::Log(LOGWARNING, "HarmonyOS AVSession {} failed: {}", operation,
              static_cast<int>(result));
}

int64_t NowMs()
{
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::system_clock::now().time_since_epoch())
      .count();
}
} // namespace

CHarmonyAVSession::CHarmonyAVSession()
{
  const AVSession_ErrCode result =
      OH_AVSession_Create(SESSION_TYPE_AUDIO, "AloeCodi", BUNDLE_NAME, ABILITY_NAME, &m_session);
  if (result != AV_SESSION_ERR_SUCCESS || !m_session)
  {
    m_session = nullptr;
    LogResult("create", result);
    return;
  }

  for (const AVSession_ControlCommand command : {CONTROL_CMD_PLAY, CONTROL_CMD_PAUSE,
                                                  CONTROL_CMD_STOP, CONTROL_CMD_PLAY_NEXT,
                                                  CONTROL_CMD_PLAY_PREVIOUS})
    LogResult("register command", OH_AVSession_RegisterCommandCallback(
                                      m_session, command, &CHarmonyAVSession::OnCommand, this));
  LogResult("register seek",
            OH_AVSession_RegisterSeekCallback(m_session, &CHarmonyAVSession::OnSeek, this));
  LogResult("register forward",
            OH_AVSession_RegisterForwardCallback(m_session, &CHarmonyAVSession::OnForward, this));
  LogResult("register rewind",
            OH_AVSession_RegisterRewindCallback(m_session, &CHarmonyAVSession::OnRewind, this));
}

CHarmonyAVSession::~CHarmonyAVSession()
{
  if (!m_session)
    return;

  for (const AVSession_ControlCommand command : {CONTROL_CMD_PLAY, CONTROL_CMD_PAUSE,
                                                  CONTROL_CMD_STOP, CONTROL_CMD_PLAY_NEXT,
                                                  CONTROL_CMD_PLAY_PREVIOUS})
    OH_AVSession_UnregisterCommandCallback(m_session, command, &CHarmonyAVSession::OnCommand);
  OH_AVSession_UnregisterSeekCallback(m_session, &CHarmonyAVSession::OnSeek);
  OH_AVSession_UnregisterForwardCallback(m_session, &CHarmonyAVSession::OnForward);
  OH_AVSession_UnregisterRewindCallback(m_session, &CHarmonyAVSession::OnRewind);
  if (m_active)
    LogResult("deactivate", OH_AVSession_Deactivate(m_session));
  LogResult("destroy", OH_AVSession_Destroy(m_session));
}

void CHarmonyAVSession::Announce(AnnouncementFlag flag,
                                 const std::string& sender,
                                 const std::string& message,
                                 const CVariant& data)
{
  if (!m_session || sender != CAnnouncementManager::ANNOUNCEMENT_SENDER)
    return;

  if (flag & Player)
  {
    if (message == "OnPlay" || message == "OnResume")
    {
      if (!m_active)
        m_active = OH_AVSession_Activate(m_session) == AV_SESSION_ERR_SUCCESS;
      if (m_active)
      {
        UpdateMetadataAndPosition();
        SetPlaybackState(PLAYBACK_STATE_PLAYING);
      }
    }
    else if (message == "OnPause")
    {
      UpdateMetadataAndPosition();
      SetPlaybackState(PLAYBACK_STATE_PAUSED);
    }
    else if (message == "OnStop")
    {
      UpdateMetadataAndPosition();
      SetPlaybackState(PLAYBACK_STATE_COMPLETED);
    }
    else if (message == "OnSeek" || message == "OnSpeedChanged" || message == "OnAVStart" ||
             message == "OnAVChange")
    {
      UpdateMetadataAndPosition();
    }
  }
  else if ((flag & Info) && message == "OnChanged")
  {
    UpdateMetadataAndPosition();
  }
}

void CHarmonyAVSession::UpdateMetadataAndPosition()
{
  if (!m_session || !m_active)
    return;

  const auto& components = CServiceBroker::GetAppComponents();
  const auto player = components.GetComponent<CApplicationPlayer>();
  const CFileItem& item = g_application.CurrentFileItem();
  std::string title = item.GetLabel();
  if (title.empty())
    title = item.GetPath();

  OH_AVMetadataBuilder* builder = nullptr;
  if (OH_AVMetadataBuilder_Create(&builder) == AVMETADATA_SUCCESS && builder)
  {
    const std::string& path = item.GetPath();
    OH_AVMetadataBuilder_SetAssetId(builder, path.c_str());
    OH_AVMetadataBuilder_SetTitle(builder, title.c_str());
    OH_AVMetadataBuilder_SetDuration(builder, std::max<int64_t>(0, player->GetTotalTime()));
    OH_AVMetadataBuilder_SetSkipIntervals(builder, SECONDS_10);
    OH_AVMetadata* metadata = nullptr;
    const AVMetadata_Result generated = OH_AVMetadataBuilder_GenerateAVMetadata(builder, &metadata);
    OH_AVMetadataBuilder_Destroy(builder);
    if (generated == AVMETADATA_SUCCESS && metadata)
    {
      LogResult("set metadata", OH_AVSession_SetAVMetadata(m_session, metadata));
      OH_AVMetadata_Destroy(metadata);
    }
  }

  AVSession_PlaybackPosition position{std::max<int64_t>(0, player->GetTime()), NowMs()};
  LogResult("set position", OH_AVSession_SetPlaybackPosition(m_session, &position));
}

void CHarmonyAVSession::SetPlaybackState(AVSession_PlaybackState state)
{
  if (m_session && m_active)
    LogResult("set playback state", OH_AVSession_SetPlaybackState(m_session, state));
}

AVSessionCallback_Result CHarmonyAVSession::OnCommand(OH_AVSession*,
                                                       AVSession_ControlCommand command,
                                                       void* userData)
{
  auto* session = static_cast<CHarmonyAVSession*>(userData);
  if (!session)
    return AVSESSION_CALLBACK_RESULT_FAILURE;
  session->DispatchCommand(command);
  return AVSESSION_CALLBACK_RESULT_SUCCESS;
}

AVSessionCallback_Result CHarmonyAVSession::OnSeek(OH_AVSession*, uint64_t seekTime, void* userData)
{
  if (!userData)
    return AVSESSION_CALLBACK_RESULT_FAILURE;
  CServiceBroker::GetAppMessenger()->PostMsg(TMSG_MEDIA_SEEK_TIME, static_cast<int64_t>(seekTime));
  return AVSESSION_CALLBACK_RESULT_SUCCESS;
}

AVSessionCallback_Result CHarmonyAVSession::OnForward(OH_AVSession*,
                                                       uint32_t seekTime,
                                                       void* userData)
{
  auto* session = static_cast<CHarmonyAVSession*>(userData);
  if (!session)
    return AVSESSION_CALLBACK_RESULT_FAILURE;
  session->SeekRelative(static_cast<int64_t>(seekTime) * 1000);
  return AVSESSION_CALLBACK_RESULT_SUCCESS;
}

AVSessionCallback_Result CHarmonyAVSession::OnRewind(OH_AVSession*,
                                                      uint32_t seekTime,
                                                      void* userData)
{
  auto* session = static_cast<CHarmonyAVSession*>(userData);
  if (!session)
    return AVSESSION_CALLBACK_RESULT_FAILURE;
  session->SeekRelative(-static_cast<int64_t>(seekTime) * 1000);
  return AVSESSION_CALLBACK_RESULT_SUCCESS;
}

void CHarmonyAVSession::SeekRelative(int64_t offsetMs)
{
  const auto player = CServiceBroker::GetAppComponents().GetComponent<CApplicationPlayer>();
  if (player->IsPlaying() || player->IsPaused())
    CServiceBroker::GetAppMessenger()->PostMsg(
        TMSG_MEDIA_SEEK_TIME, std::max<int64_t>(0, player->GetTime() + offsetMs));
}

void CHarmonyAVSession::DispatchCommand(AVSession_ControlCommand command)
{
  const auto player = CServiceBroker::GetAppComponents().GetComponent<CApplicationPlayer>();
  if (!player->IsPlaying() && !player->IsPaused())
    return;

  int action = ACTION_NONE;
  switch (command)
  {
    case CONTROL_CMD_PLAY:
      if (player->IsPaused())
        action = ACTION_PAUSE;
      break;
    case CONTROL_CMD_PAUSE:
      if (!player->IsPaused())
        action = ACTION_PAUSE;
      break;
    case CONTROL_CMD_STOP:
      action = ACTION_STOP;
      break;
    case CONTROL_CMD_PLAY_NEXT:
      action = ACTION_NEXT_ITEM;
      break;
    case CONTROL_CMD_PLAY_PREVIOUS:
      action = ACTION_PREV_ITEM;
      break;
    default:
      break;
  }
  if (action != ACTION_NONE)
    CServiceBroker::GetAppMessenger()->PostMsg(TMSG_GUI_ACTION, WINDOW_INVALID, -1,
                                               static_cast<void*>(new CAction(action)));
}
