/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "HarmonyRuntime.h"

CHarmonyRuntime& CHarmonyRuntime::Get()
{
  static CHarmonyRuntime runtime;
  return runtime;
}

void CHarmonyRuntime::SetNativeWindow(void* window, std::uint64_t width, std::uint64_t height)
{
  std::lock_guard lock(m_mutex);
  m_window = window;
  m_width = width;
  m_height = height;
  m_resizePending = false;
  m_windowReady.notify_all();
}

void CHarmonyRuntime::Resize(void* window, std::uint64_t width, std::uint64_t height)
{
  std::lock_guard lock(m_mutex);
  if (window != m_window || width == 0 || height == 0 ||
      (width == m_width && height == m_height))
    return;

  m_width = width;
  m_height = height;
  m_resizePending = true;
}

bool CHarmonyRuntime::ConsumeResize(std::uint64_t& width, std::uint64_t& height)
{
  std::lock_guard lock(m_mutex);
  if (!m_resizePending || m_window == nullptr)
    return false;

  width = m_width;
  height = m_height;
  m_resizePending = false;
  return true;
}

void CHarmonyRuntime::ClearNativeWindow(void* window)
{
  std::lock_guard lock(m_mutex);
  if (m_window == window)
  {
    m_window = nullptr;
    m_resizePending = false;
  }
}

void* CHarmonyRuntime::WaitForNativeWindow(std::uint64_t& width, std::uint64_t& height)
{
  std::unique_lock lock(m_mutex);
  m_windowReady.wait(lock, [this] { return m_window != nullptr; });
  width = m_width;
  height = m_height;
  m_resizePending = false;
  return m_window;
}

void* CHarmonyRuntime::GetNativeWindow(std::uint64_t& width, std::uint64_t& height) const
{
  std::lock_guard lock(m_mutex);
  width = m_width;
  height = m_height;
  return m_window;
}

void CHarmonyRuntime::SetVideoNativeWindow(void* window)
{
  std::lock_guard lock(m_mutex);
  m_videoWindow = window;
}

void* CHarmonyRuntime::GetVideoNativeWindow() const
{
  std::lock_guard lock(m_mutex);
  return m_videoWindow;
}

void CHarmonyRuntime::ConfigurePaths(std::string homePath, std::string dataPath)
{
  std::lock_guard lock(m_mutex);
  if (!homePath.empty())
    m_homePath = std::move(homePath);
  if (!dataPath.empty())
    m_dataPath = std::move(dataPath);
}

std::string CHarmonyRuntime::HomePath() const
{
  std::lock_guard lock(m_mutex);
  return m_homePath;
}

std::string CHarmonyRuntime::DataPath() const
{
  std::lock_guard lock(m_mutex);
  return m_dataPath;
}

void CHarmonyRuntime::SetDownloadDirectory(std::string path)
{
  std::lock_guard lock(m_mutex);
  m_downloadDirectory = std::move(path);
}

std::string CHarmonyRuntime::DownloadDirectory() const
{
  std::lock_guard lock(m_mutex);
  return m_downloadDirectory;
}

void CHarmonyRuntime::SetMouseInputActive(bool active)
{
  std::unique_lock lock(m_mutex);
  m_mouseInputActive = active;
}

bool CHarmonyRuntime::IsMouseInputActive() const
{
  std::unique_lock lock(m_mutex);
  return m_mouseInputActive;
}

bool CHarmonyRuntime::UpsertMdnsService(HarmonyMdnsService service)
{
  std::lock_guard lock(m_mutex);
  for (auto& current : m_mdnsServices)
  {
    if (current.name == service.name && current.type == service.type)
    {
      const bool changed = current.hostname != service.hostname ||
                           current.address != service.address || current.port != service.port ||
                           current.txtRecords != service.txtRecords;
      current = std::move(service);
      return changed;
    }
  }
  m_mdnsServices.emplace_back(std::move(service));
  return true;
}

bool CHarmonyRuntime::RemoveMdnsService(const std::string& name, const std::string& type)
{
  std::lock_guard lock(m_mutex);
  for (auto it = m_mdnsServices.begin(); it != m_mdnsServices.end(); ++it)
  {
    if (it->name == name && it->type == type)
    {
      m_mdnsServices.erase(it);
      return true;
    }
  }
  return false;
}

std::vector<HarmonyMdnsService> CHarmonyRuntime::MdnsServices() const
{
  std::lock_guard lock(m_mutex);
  return m_mdnsServices;
}

bool CHarmonyRuntime::ResolveMdnsService(const std::string& name,
                                         const std::string& type,
                                         HarmonyMdnsService& service) const
{
  std::lock_guard lock(m_mutex);
  for (const auto& current : m_mdnsServices)
  {
    if (current.name == name && current.type == type && !current.address.empty() &&
        current.port > 0)
    {
      service = current;
      return true;
    }
  }
  return false;
}
