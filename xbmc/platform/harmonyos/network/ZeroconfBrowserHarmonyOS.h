/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "network/ZeroconfBrowser.h"

class CZeroconfBrowserHarmonyOS : public CZeroconfBrowser
{
public:
  CZeroconfBrowserHarmonyOS() = default;
  ~CZeroconfBrowserHarmonyOS() override = default;

protected:
  bool doAddServiceType(const std::string& serviceType) override;
  bool doRemoveServiceType(const std::string& serviceType) override;
  std::vector<ZeroconfService> doGetFoundServices() override;
  bool doResolveService(ZeroconfService& service, double timeout) override;
};
