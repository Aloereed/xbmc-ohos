/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "HarmonyStorageProvider.h"

#include "HarmonyRuntime.h"
#include "filesystem/Directory.h"
#include "utils/log.h"

std::unique_ptr<IStorageProvider> IStorageProvider::CreateInstance()
{
  return std::make_unique<CHarmonyStorageProvider>();
}

void CHarmonyStorageProvider::Initialize()
{
  CLog::Log(LOGDEBUG, "Selected HarmonyOS storage provider");
}

void CHarmonyStorageProvider::GetLocalDrives(std::vector<CMediaSource>& localDrives)
{
  const std::string downloadDirectory = CHarmonyRuntime::Get().DownloadDirectory();
  if (downloadDirectory.empty())
  {
    CLog::Log(LOGDEBUG, "HarmonyOS Downloads directory has not been authorized yet");
    return;
  }

  if (!XFILE::CDirectory::Exists(downloadDirectory))
  {
    CLog::Log(LOGWARNING, "Authorized HarmonyOS Downloads directory is unavailable: {}",
              downloadDirectory);
    return;
  }

  CMediaSource source;
  source.strPath = downloadDirectory;
  source.strName = "Downloads";
  source.m_ignore = true;
  source.m_iDriveType = SourceType::LOCAL;
  localDrives.emplace_back(std::move(source));
}
