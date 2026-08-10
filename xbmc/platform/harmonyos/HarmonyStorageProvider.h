/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "storage/IStorageProvider.h"

class CHarmonyStorageProvider : public IStorageProvider
{
public:
  void Initialize() override;
  void Stop() override {}
  void GetLocalDrives(std::vector<CMediaSource>& localDrives) override;
  void GetRemovableDrives(std::vector<CMediaSource>& removableDrives) override {}
  std::vector<std::string> GetDiskUsage() override { return {}; }
  bool Eject(const std::string& mountpath) override { return false; }
  bool PumpDriveChangeEvents(IStorageEventsCallback* callback) override { return false; }
};
