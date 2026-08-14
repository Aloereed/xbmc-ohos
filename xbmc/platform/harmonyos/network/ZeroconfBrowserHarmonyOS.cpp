/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "ZeroconfBrowserHarmonyOS.h"

#include "platform/harmonyos/HarmonyRuntime.h"
#include "utils/log.h"

bool CZeroconfBrowserHarmonyOS::doAddServiceType(const std::string& serviceType)
{
  CLog::Log(LOGDEBUG, "ZeroconfBrowserHarmonyOS: browsing service type {}", serviceType);
  return true;
}

bool CZeroconfBrowserHarmonyOS::doRemoveServiceType(const std::string& serviceType)
{
  CLog::Log(LOGDEBUG, "ZeroconfBrowserHarmonyOS: stopped browsing service type {}", serviceType);
  return true;
}

std::vector<CZeroconfBrowser::ZeroconfService>
CZeroconfBrowserHarmonyOS::doGetFoundServices()
{
  std::vector<ZeroconfService> result;
  for (const auto& current : CHarmonyRuntime::Get().MdnsServices())
  {
    ZeroconfService service(current.name, current.type, "local");
    result.emplace_back(std::move(service));
  }
  return result;
}

bool CZeroconfBrowserHarmonyOS::doResolveService(ZeroconfService& service, double timeout)
{
  HarmonyMdnsService resolved;
  if (!CHarmonyRuntime::Get().ResolveMdnsService(service.GetName(), service.GetType(), resolved))
  {
    CLog::Log(LOGWARNING, "ZeroconfBrowserHarmonyOS: unresolved service {} ({})",
              service.GetName(), service.GetType());
    return false;
  }

  service.SetHostname(resolved.hostname);
  service.SetIP(resolved.address);
  service.SetPort(resolved.port);
  service.SetTxtRecords(resolved.txtRecords);
  return true;
}
