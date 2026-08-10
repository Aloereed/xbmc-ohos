/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "PlatformHarmonyOS.h"

#include "HarmonyRuntime.h"
#include "HarmonyAVSession.h"
#include "HarmonyFileAssociation.h"
#include "ServiceBroker.h"
#include "cores/AudioEngine/Sinks/AESinkOHAudio.h"
#include "filesystem/SpecialProtocol.h"
#include "interfaces/AnnouncementManager.h"
#include "windowing/harmonyos/WinSystemHarmonyOS.h"

#include <cstdlib>

CPlatform* CPlatform::CreateInstance()
{
  return new CPlatformHarmonyOS();
}

bool CPlatformHarmonyOS::InitStageOne()
{
  const std::string appPath = CHarmonyRuntime::Get().HomePath();
  const std::string dataPath = CHarmonyRuntime::Get().DataPath();
  setenv("HOME", dataPath.c_str(), 1);
  setenv("KODI_HOME", appPath.c_str(), 1);
  setenv("KODI_DATA", dataPath.c_str(), 1);
  setenv("TMPDIR", (dataPath + "/temp").c_str(), 1);

  if (!CPlatformPosix::InitStageOne())
    return false;

  setenv("OS", "HarmonyOS", 1);
  setenv("SSL_CERT_FILE",
         CSpecialProtocol::TranslatePath("special://xbmc/system/certs/cacert.pem").c_str(), 1);
  CWinSystemHarmonyOS::Register();
  CAESinkOHAudio::Register();
  return true;
}

bool CPlatformHarmonyOS::InitStageTwo()
{
  if (!CPlatformPosix::InitStageTwo())
    return false;

  m_avSession = std::make_unique<CHarmonyAVSession>();
  CServiceBroker::GetAnnouncementManager()->AddAnnouncer(
      m_avSession.get(), ANNOUNCEMENT::Player | ANNOUNCEMENT::Info);
  CHarmonyFileAssociation::SetReady(true);
  return true;
}

void CPlatformHarmonyOS::DeinitStageTwo()
{
  CHarmonyFileAssociation::SetReady(false);
  if (m_avSession)
  {
    CServiceBroker::GetAnnouncementManager()->RemoveAnnouncer(m_avSession.get());
    m_avSession.reset();
  }
  CPlatformPosix::DeinitStageTwo();
}
