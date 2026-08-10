/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "HarmonyFileAssociation.h"

#include "FileItem.h"
#include "ServiceBroker.h"
#include "messaging/ApplicationMessenger.h"
#include "utils/log.h"

#include <cctype>
#include <deque>
#include <mutex>
#include <utility>

namespace
{
std::mutex g_mutex;
std::deque<std::string> g_pendingPaths;
bool g_ready{false};

int HexValue(char value)
{
  if (value >= '0' && value <= '9')
    return value - '0';
  value = static_cast<char>(std::tolower(static_cast<unsigned char>(value)));
  return value >= 'a' && value <= 'f' ? value - 'a' + 10 : -1;
}

std::string DecodeFileUri(const std::string& uri)
{
  constexpr std::string_view prefix{"file://"};
  if (uri.compare(0, prefix.size(), prefix) != 0)
    return {};

  // HarmonyOS document URIs use an authority (for example file://docs/...).
  // Kodi's file readers need the decoded absolute path after that authority.
  const std::size_t pathStart = uri.find('/', prefix.size());
  if (pathStart == std::string::npos)
    return {};

  std::string path;
  path.reserve(uri.size() - pathStart);
  for (std::size_t index = pathStart; index < uri.size(); ++index)
  {
    if (uri[index] == '%' && index + 2 < uri.size())
    {
      const int high = HexValue(uri[index + 1]);
      const int low = HexValue(uri[index + 2]);
      if (high >= 0 && low >= 0)
      {
        const char decoded = static_cast<char>((high << 4) | low);
        if (decoded == '\0')
          return {};
        path.push_back(decoded);
        index += 2;
        continue;
      }
    }
    path.push_back(uri[index]);
  }
  return !path.empty() && path.front() == '/' ? path : std::string{};
}

void Play(const std::string& path)
{
  CLog::Log(LOGINFO, "Opening HarmonyOS associated media file: {}", path);
  CServiceBroker::GetAppMessenger()->PostMsg(TMSG_MEDIA_PLAY, 1, 0,
                                             static_cast<void*>(new CFileItem(path, false)));
}
} // namespace

bool CHarmonyFileAssociation::Queue(const std::string& uri)
{
  std::string path = DecodeFileUri(uri);
  if (path.empty())
  {
    CLog::Log(LOGWARNING, "Rejected unsupported HarmonyOS associated URI");
    return false;
  }

  bool playNow = false;
  {
    std::lock_guard lock(g_mutex);
    playNow = g_ready;
    if (!playNow)
      g_pendingPaths.emplace_back(path);
  }
  if (playNow)
    Play(path);
  return true;
}

void CHarmonyFileAssociation::SetReady(bool ready)
{
  std::deque<std::string> pending;
  {
    std::lock_guard lock(g_mutex);
    g_ready = ready;
    if (ready)
      pending.swap(g_pendingPaths);
  }
  for (const std::string& path : pending)
    Play(path);
}
