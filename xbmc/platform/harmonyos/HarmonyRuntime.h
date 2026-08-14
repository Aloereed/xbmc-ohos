/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include <condition_variable>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

struct HarmonyMdnsService
{
  std::string name;
  std::string type;
  std::string hostname;
  std::string address;
  int port{0};
  std::map<std::string, std::string> txtRecords;
};

class CHarmonyRuntime
{
public:
  static CHarmonyRuntime& Get();

  void SetNativeWindow(void* window, std::uint64_t width, std::uint64_t height);
  void Resize(void* window, std::uint64_t width, std::uint64_t height);
  bool ConsumeResize(std::uint64_t& width, std::uint64_t& height);
  void ClearNativeWindow(void* window);
  void* WaitForNativeWindow(std::uint64_t& width, std::uint64_t& height);
  void* GetNativeWindow(std::uint64_t& width, std::uint64_t& height) const;
  void SetVideoNativeWindow(void* window);
  void* GetVideoNativeWindow() const;

  void ConfigurePaths(std::string homePath, std::string dataPath);
  std::string HomePath() const;
  std::string DataPath() const;
  void SetDownloadDirectory(std::string path);
  std::string DownloadDirectory() const;
  void SetMouseInputActive(bool active);
  bool IsMouseInputActive() const;
  bool UpsertMdnsService(HarmonyMdnsService service);
  bool RemoveMdnsService(const std::string& name, const std::string& type);
  std::vector<HarmonyMdnsService> MdnsServices() const;
  bool ResolveMdnsService(const std::string& name,
                          const std::string& type,
                          HarmonyMdnsService& service) const;

private:
  CHarmonyRuntime() = default;

  mutable std::mutex m_mutex;
  std::condition_variable m_windowReady;
  void* m_window{nullptr};
  void* m_videoWindow{nullptr};
  std::uint64_t m_width{0};
  std::uint64_t m_height{0};
  bool m_resizePending{false};
  std::string m_homePath{"/data/storage/el2/base/files"};
  std::string m_dataPath{"/data/storage/el2/base/files/aloecodi"};
  std::string m_downloadDirectory;
  bool m_mouseInputActive{false};
  std::vector<HarmonyMdnsService> m_mdnsServices;
};
