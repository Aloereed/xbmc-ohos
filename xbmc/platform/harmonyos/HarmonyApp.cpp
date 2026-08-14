/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "HarmonyRuntime.h"
#include "HarmonyFileAssociation.h"
#include "ServiceBroker.h"
#include "application/AppEnvironment.h"
#include "application/AppInboundProtocol.h"
#include "application/AppParamParser.h"
#include "input/mouse/MouseStat.h"
#include "input/touch/generic/GenericTouchActionHandler.h"
#include "input/touch/generic/GenericTouchInputHandler.h"
#include "interfaces/AnnouncementManager.h"
#include "platform/xbmc.h"
#include "utils/Variant.h"
#include "windowing/XBMC_events.h"

#include "platform/posix/PlatformPosix.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include <ace/xcomponent/native_interface_xcomponent.h>
#include <fcntl.h>
#include <napi/native_api.h>
#include <native_window/external_window.h>
#include <sys/stat.h>
#include <unistd.h>

namespace
{
std::atomic_bool g_kodiStarted{false};
OHNativeWindow* g_videoWindow{nullptr};
constexpr std::size_t TAR_BLOCK_SIZE = 512;
constexpr const char* RUNTIME_MARKER = ".aloecodi-runtime-api23-v2";

std::string GetStringArgument(napi_env env, napi_value value)
{
  std::size_t size = 0;
  if (napi_get_value_string_utf8(env, value, nullptr, 0, &size) != napi_ok)
    return {};
  std::string result(size, '\0');
  if (napi_get_value_string_utf8(env, value, result.data(), result.size() + 1, &size) != napi_ok)
    return {};
  return result;
}

std::string GetStringProperty(napi_env env, napi_value value, const char* name)
{
  napi_value property = nullptr;
  if (napi_get_named_property(env, value, name, &property) != napi_ok)
    return {};
  return GetStringArgument(env, property);
}

std::string NormalizeMdnsType(std::string type)
{
  if (!type.empty() && type.back() != '.')
    type.push_back('.');
  return type;
}

std::map<std::string, std::string> GetMdnsTxtRecords(napi_env env, napi_value value)
{
  std::map<std::string, std::string> records;
  bool isArray = false;
  std::uint32_t length = 0;
  if (napi_is_array(env, value, &isArray) != napi_ok || !isArray ||
      napi_get_array_length(env, value, &length) != napi_ok)
    return records;

  for (std::uint32_t index = 0; index < length; ++index)
  {
    napi_value attribute = nullptr;
    if (napi_get_element(env, value, index, &attribute) != napi_ok)
      continue;
    const std::string key = GetStringProperty(env, attribute, "key");
    if (key.empty())
      continue;

    napi_value bytes = nullptr;
    bool bytesAreArray = false;
    std::uint32_t byteCount = 0;
    if (napi_get_named_property(env, attribute, "value", &bytes) != napi_ok ||
        napi_is_array(env, bytes, &bytesAreArray) != napi_ok || !bytesAreArray ||
        napi_get_array_length(env, bytes, &byteCount) != napi_ok)
      continue;

    std::string text;
    text.reserve(byteCount);
    for (std::uint32_t byteIndex = 0; byteIndex < byteCount; ++byteIndex)
    {
      napi_value byteValue = nullptr;
      std::uint32_t byte = 0;
      if (napi_get_element(env, bytes, byteIndex, &byteValue) == napi_ok &&
          napi_get_value_uint32(env, byteValue, &byte) == napi_ok)
        text.push_back(static_cast<char>(byte & 0xffU));
    }
    records.emplace(key, std::move(text));
  }
  return records;
}

void AnnounceZeroconfUpdate()
{
  if (!g_kodiStarted.load())
    return;
  const auto manager = CServiceBroker::GetAnnouncementManager();
  if (manager)
    manager->Announce(ANNOUNCEMENT::Sources, "OnUpdated", CVariant{"zeroconf://"});
}

bool EnsureDirectory(const std::string& path)
{
  if (path.empty())
    return false;

  std::size_t position = path.front() == '/' ? 1 : 0;
  while ((position = path.find('/', position)) != std::string::npos)
  {
    const std::string component = path.substr(0, position++);
    if (!component.empty() && mkdir(component.c_str(), 0755) != 0 && errno != EEXIST)
      return false;
  }
  return mkdir(path.c_str(), 0755) == 0 || errno == EEXIST;
}

bool ReadExact(int fd, void* buffer, std::size_t size, std::int64_t offset)
{
  auto* output = static_cast<unsigned char*>(buffer);
  std::size_t completed = 0;
  while (completed < size)
  {
    const ssize_t result =
        pread(fd, output + completed, size - completed, static_cast<off_t>(offset + completed));
    if (result > 0)
    {
      completed += static_cast<std::size_t>(result);
      continue;
    }
    if (result < 0 && errno == EINTR)
      continue;
    return false;
  }
  return true;
}

std::string ReadTarField(const unsigned char* field, std::size_t size)
{
  std::size_t length = 0;
  while (length < size && field[length] != '\0')
    ++length;
  return std::string(reinterpret_cast<const char*>(field), length);
}

bool ParseOctal(const unsigned char* field, std::size_t size, std::uint64_t& value)
{
  value = 0;
  std::size_t position = 0;
  while (position < size && (field[position] == ' ' || field[position] == '\0'))
    ++position;
  for (; position < size && field[position] != ' ' && field[position] != '\0'; ++position)
  {
    if (field[position] < '0' || field[position] > '7')
      return false;
    value = (value << 3U) + static_cast<std::uint64_t>(field[position] - '0');
  }
  return true;
}

bool NormalizeTarPath(std::string path, std::string& normalized)
{
  normalized.clear();
  while (path.rfind("./", 0) == 0)
    path.erase(0, 2);
  if (path.empty())
    return true;
  if (path.front() == '/')
    return false;

  std::size_t start = 0;
  while (start <= path.size())
  {
    const std::size_t end = path.find('/', start);
    const std::string part = path.substr(start, end == std::string::npos ? end : end - start);
    if (part == "..")
      return false;
    if (!part.empty() && part != ".")
    {
      if (!normalized.empty())
        normalized += '/';
      normalized += part;
    }
    if (end == std::string::npos)
      break;
    start = end + 1;
  }
  return true;
}

bool ExtractRegularFile(int archiveFd,
                        std::int64_t archiveOffset,
                        std::uint64_t size,
                        const std::string& outputPath)
{
  const std::size_t slash = outputPath.rfind('/');
  if (slash == std::string::npos || !EnsureDirectory(outputPath.substr(0, slash)))
    return false;

  const int outputFd = open(outputPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (outputFd < 0)
    return false;

  std::vector<unsigned char> buffer(64 * 1024);
  std::uint64_t completed = 0;
  bool success = true;
  while (completed < size)
  {
    const std::size_t count =
        static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), size - completed));
    if (!ReadExact(archiveFd, buffer.data(), count, archiveOffset + completed))
    {
      success = false;
      break;
    }

    std::size_t written = 0;
    while (written < count)
    {
      const ssize_t result = write(outputFd, buffer.data() + written, count - written);
      if (result > 0)
      {
        written += static_cast<std::size_t>(result);
        continue;
      }
      if (result < 0 && errno == EINTR)
        continue;
      success = false;
      break;
    }
    if (!success)
      break;
    completed += count;
  }
  close(outputFd);
  return success;
}

bool ExtractRuntime(int archiveFd,
                    std::int64_t archiveOffset,
                    std::int64_t archiveLength,
                    const std::string& runtimeRoot)
{
  const std::string marker = runtimeRoot + "/" + RUNTIME_MARKER;
  const std::string settings = runtimeRoot + "/system/settings/settings.xml";
  if (access(marker.c_str(), F_OK) == 0 && access(settings.c_str(), R_OK) == 0)
    return true;
  if (archiveFd < 0 || archiveOffset < 0 ||
      archiveLength < static_cast<std::int64_t>(TAR_BLOCK_SIZE) || !EnsureDirectory(runtimeRoot))
    return false;

  std::int64_t position = 0;
  unsigned char header[TAR_BLOCK_SIZE];
  while (position + static_cast<std::int64_t>(TAR_BLOCK_SIZE) <= archiveLength)
  {
    if (!ReadExact(archiveFd, header, sizeof(header), archiveOffset + position))
      return false;
    bool empty = true;
    for (const unsigned char byte : header)
      empty &= byte == 0;
    if (empty)
      break;

    std::string path = ReadTarField(header, 100);
    const std::string prefix = ReadTarField(header + 345, 155);
    if (!prefix.empty())
      path = prefix + "/" + path;
    std::string relativePath;
    if (!NormalizeTarPath(path, relativePath))
      return false;

    std::uint64_t size = 0;
    if (!ParseOctal(header + 124, 12, size))
      return false;
    const std::uint64_t paddedSize = (size + TAR_BLOCK_SIZE - 1) & ~(TAR_BLOCK_SIZE - 1);
    if (paddedSize > static_cast<std::uint64_t>(archiveLength - position - TAR_BLOCK_SIZE))
      return false;

    const std::string outputPath = runtimeRoot + "/" + relativePath;
    const unsigned char type = header[156];
    if (relativePath.empty())
    {
      if (type != '5')
        return false;
    }
    else if (type == '5')
    {
      if (!EnsureDirectory(outputPath))
        return false;
    }
    else if (type == '0' || type == '\0')
    {
      if (!ExtractRegularFile(archiveFd, archiveOffset + position + TAR_BLOCK_SIZE, size,
                              outputPath))
        return false;
    }
    else
      return false;

    position += static_cast<std::int64_t>(TAR_BLOCK_SIZE + paddedSize);
  }

  if (access(settings.c_str(), R_OK) != 0 ||
      access((runtimeRoot + "/system/settings/harmonyos.xml").c_str(), R_OK) != 0 ||
      access((runtimeRoot + "/addons/resource.language.zh_cn/resources/strings.po").c_str(),
             R_OK) != 0 ||
      access((runtimeRoot + "/addons/skin.estuary/media/Textures.xbt").c_str(), R_OK) != 0)
    return false;
  const int markerFd = open(marker.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (markerFd < 0)
    return false;
  close(markerFd);
  return true;
}

void PushKodiEvent(XBMC_Event& event)
{
  const std::shared_ptr<CAppInboundProtocol> appPort = CServiceBroker::GetAppPort();
  if (appPort)
    appPort->OnEvent(event);
}

XBMCKey TranslateKey(OH_NativeXComponent_KeyCode code)
{
  if (code >= KEY_0 && code <= KEY_9)
    return static_cast<XBMCKey>(static_cast<int>(XBMCK_0) + static_cast<int>(code) -
                                static_cast<int>(KEY_0));
  if (code >= KEY_A && code <= KEY_Z)
    return static_cast<XBMCKey>(static_cast<int>(XBMCK_a) + static_cast<int>(code) -
                                static_cast<int>(KEY_A));
  if (code >= KEY_F1 && code <= KEY_F12)
    return static_cast<XBMCKey>(static_cast<int>(XBMCK_F1) + static_cast<int>(code) -
                                static_cast<int>(KEY_F1));
  if (code >= KEY_NUMPAD_0 && code <= KEY_NUMPAD_9)
    return static_cast<XBMCKey>(static_cast<int>(XBMCK_KP0) + static_cast<int>(code) -
                                static_cast<int>(KEY_NUMPAD_0));

  switch (code)
  {
    case KEY_BACK:
    case KEY_ESCAPE:
      return XBMCK_ESCAPE;
    case KEY_DPAD_UP:
      return XBMCK_UP;
    case KEY_DPAD_DOWN:
      return XBMCK_DOWN;
    case KEY_DPAD_LEFT:
      return XBMCK_LEFT;
    case KEY_DPAD_RIGHT:
      return XBMCK_RIGHT;
    case KEY_DPAD_CENTER:
    case KEY_ENTER:
      return XBMCK_RETURN;
    case KEY_DEL:
      return XBMCK_BACKSPACE;
    case KEY_FORWARD_DEL:
      return XBMCK_DELETE;
    case KEY_TAB:
      return XBMCK_TAB;
    case KEY_SPACE:
      return XBMCK_SPACE;
    case KEY_COMMA:
      return XBMCK_COMMA;
    case KEY_PERIOD:
      return XBMCK_PERIOD;
    case KEY_MINUS:
      return XBMCK_MINUS;
    case KEY_EQUALS:
      return XBMCK_EQUALS;
    case KEY_LEFT_BRACKET:
      return XBMCK_LEFTBRACKET;
    case KEY_RIGHT_BRACKET:
      return XBMCK_RIGHTBRACKET;
    case KEY_BACKSLASH:
      return XBMCK_BACKSLASH;
    case KEY_SEMICOLON:
      return XBMCK_SEMICOLON;
    case KEY_APOSTROPHE:
      return XBMCK_QUOTE;
    case KEY_SLASH:
      return XBMCK_SLASH;
    case KEY_GRAVE:
      return XBMCK_BACKQUOTE;
    case KEY_PAGE_UP:
      return XBMCK_PAGEUP;
    case KEY_PAGE_DOWN:
      return XBMCK_PAGEDOWN;
    case KEY_MOVE_HOME:
      return XBMCK_HOME;
    case KEY_MOVE_END:
      return XBMCK_END;
    case KEY_INSERT:
      return XBMCK_INSERT;
    case KEY_SHIFT_LEFT:
      return XBMCK_LSHIFT;
    case KEY_SHIFT_RIGHT:
      return XBMCK_RSHIFT;
    case KEY_CTRL_LEFT:
      return XBMCK_LCTRL;
    case KEY_CTRL_RIGHT:
      return XBMCK_RCTRL;
    case KEY_ALT_LEFT:
      return XBMCK_LALT;
    case KEY_ALT_RIGHT:
      return XBMCK_RALT;
    case KEY_META_LEFT:
      return XBMCK_LSUPER;
    case KEY_META_RIGHT:
      return XBMCK_RSUPER;
    case KEY_NUMPAD_DIVIDE:
      return XBMCK_KP_DIVIDE;
    case KEY_NUMPAD_MULTIPLY:
      return XBMCK_KP_MULTIPLY;
    case KEY_NUMPAD_SUBTRACT:
      return XBMCK_KP_MINUS;
    case KEY_NUMPAD_ADD:
      return XBMCK_KP_PLUS;
    case KEY_NUMPAD_DOT:
      return XBMCK_KP_PERIOD;
    case KEY_NUMPAD_ENTER:
      return XBMCK_KP_ENTER;
    case KEY_NUMPAD_EQUALS:
      return XBMCK_KP_EQUALS;
    case KEY_MEDIA_PLAY_PAUSE:
      return XBMCK_MEDIA_PLAY_PAUSE;
    case KEY_MEDIA_STOP:
      return XBMCK_MEDIA_STOP;
    case KEY_MEDIA_NEXT:
      return XBMCK_MEDIA_NEXT_TRACK;
    case KEY_MEDIA_PREVIOUS:
      return XBMCK_MEDIA_PREV_TRACK;
    case KEY_MEDIA_REWIND:
      return XBMCK_MEDIA_REWIND;
    case KEY_MEDIA_FAST_FORWARD:
      return XBMCK_MEDIA_FASTFORWARD;
    case KEY_VOLUME_UP:
      return XBMCK_VOLUME_UP;
    case KEY_VOLUME_DOWN:
      return XBMCK_VOLUME_DOWN;
    case KEY_VOLUME_MUTE:
    case KEY_MUTE:
      return XBMCK_VOLUME_MUTE;
    default:
      return XBMCK_UNKNOWN;
  }
}

XBMCMod TranslateModifiers(uint64_t modifiers)
{
  uint16_t translated = XBMCKMOD_NONE;
  if ((modifiers & ARKUI_MODIFIER_KEY_CTRL) != 0)
    translated |= XBMCKMOD_LCTRL;
  if ((modifiers & ARKUI_MODIFIER_KEY_SHIFT) != 0)
    translated |= XBMCKMOD_LSHIFT;
  if ((modifiers & ARKUI_MODIFIER_KEY_ALT) != 0)
    translated |= XBMCKMOD_LALT;
  return static_cast<XBMCMod>(translated);
}

uint16_t TranslateUnicode(XBMCKey key, XBMCMod modifiers)
{
  if (key >= XBMCK_a && key <= XBMCK_z)
  {
    const bool uppercase = (modifiers & XBMCKMOD_SHIFT) != 0;
    return static_cast<uint16_t>(uppercase ? 'A' + key - XBMCK_a : key);
  }
  if ((key >= XBMCK_SPACE && key <= XBMCK_AT) || key == XBMCK_BACKSPACE || key == XBMCK_TAB ||
      key == XBMCK_RETURN)
    return static_cast<uint16_t>(key);
  return 0;
}

void RunKodi()
{
  char executable[] = "aloecodi";
  char* argv[] = {executable, nullptr};
  CAppParamParser parser;
  parser.Parse(argv, 1);
  CAppEnvironment::SetUp(parser.GetAppParams());
  XBMC_Run(true);
  CAppEnvironment::TearDown();
}

void SurfaceCreated(OH_NativeXComponent* component, void* window)
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  if (OH_NativeXComponent_GetXComponentSize(component, window, &width, &height) !=
      OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
    return;

  CHarmonyRuntime::Get().SetNativeWindow(window, width, height);
  if (!g_kodiStarted.exchange(true))
    std::thread(RunKodi).detach();
}

void SurfaceChanged(OH_NativeXComponent* component, void* window)
{
  std::uint64_t width = 0;
  std::uint64_t height = 0;
  if (OH_NativeXComponent_GetXComponentSize(component, window, &width, &height) ==
      OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
    CHarmonyRuntime::Get().Resize(window, width, height);
}

void SurfaceDestroyed(OH_NativeXComponent* component, void* window)
{
  CHarmonyRuntime::Get().ClearNativeWindow(window);
  CPlatformPosix::RequestQuit();
}

void DispatchTouchEvent(OH_NativeXComponent* component, void* window)
{
  OH_NativeXComponent_TouchEvent event{};
  if (OH_NativeXComponent_GetTouchEvent(component, window, &event) !=
          OH_NATIVEXCOMPONENT_RESULT_SUCCESS ||
      event.numPoints == 0)
    return;

  OH_NativeXComponent_TouchPointToolType toolType = OH_NATIVEXCOMPONENT_TOOL_TYPE_UNKNOWN;
  if (OH_NativeXComponent_GetTouchPointToolType(component, 0, &toolType) ==
          OH_NATIVEXCOMPONENT_RESULT_SUCCESS &&
      toolType == OH_NATIVEXCOMPONENT_TOOL_TYPE_MOUSE)
    return;

  CHarmonyRuntime::Get().SetMouseInputActive(false);

  auto& input = CGenericTouchInputHandler::GetInstance();
  const uint32_t points =
      std::min<uint32_t>(event.numPoints, CGenericTouchInputHandler::MAX_POINTERS);
  uint32_t changedPointer = 0;
  for (uint32_t pointer = 0; pointer < points; ++pointer)
  {
    const auto& point = event.touchPoints[pointer];
    input.UpdateTouchPointer(pointer, point.x, point.y, point.timeStamp,
                             static_cast<float>(point.size));
    if (point.id == event.id)
      changedPointer = pointer;
  }

  TouchInput action = TouchInputAbort;
  switch (event.type)
  {
    case OH_NATIVEXCOMPONENT_DOWN:
      action = TouchInputDown;
      break;
    case OH_NATIVEXCOMPONENT_UP:
      action = TouchInputUp;
      break;
    case OH_NATIVEXCOMPONENT_MOVE:
      action = TouchInputMove;
      break;
    case OH_NATIVEXCOMPONENT_CANCEL:
    case OH_NATIVEXCOMPONENT_UNKNOWN:
      break;
  }

  if (action == TouchInputDown)
    CGenericTouchActionHandler::GetInstance().QuerySupportedGestures(event.x, event.y);
  input.HandleTouchInput(action, event.x, event.y, event.timeStamp, changedPointer,
                         static_cast<float>(event.size));
}

unsigned char TranslateMouseButton(OH_NativeXComponent_MouseEventButton button)
{
  switch (button)
  {
    case OH_NATIVEXCOMPONENT_LEFT_BUTTON:
      return XBMC_BUTTON_LEFT;
    case OH_NATIVEXCOMPONENT_RIGHT_BUTTON:
      return XBMC_BUTTON_RIGHT;
    case OH_NATIVEXCOMPONENT_MIDDLE_BUTTON:
      return XBMC_BUTTON_MIDDLE;
    case OH_NATIVEXCOMPONENT_BACK_BUTTON:
      return XBMC_BUTTON_X1;
    case OH_NATIVEXCOMPONENT_FORWARD_BUTTON:
      return XBMC_BUTTON_X2;
    case OH_NATIVEXCOMPONENT_NONE_BUTTON:
      return 0;
  }
  return 0;
}

void DispatchMouseEvent(OH_NativeXComponent* component, void* window)
{
  OH_NativeXComponent_MouseEvent mouse{};
  if (OH_NativeXComponent_GetMouseEvent(component, window, &mouse) !=
      OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
    return;

  CHarmonyRuntime::Get().SetMouseInputActive(true);

  XBMC_Event event{};
  if (mouse.action == OH_NATIVEXCOMPONENT_MOUSE_MOVE)
  {
    event.type = XBMC_MOUSEMOTION;
    event.motion.x = static_cast<uint16_t>(std::clamp(mouse.x, 0.0F, 65535.0F));
    event.motion.y = static_cast<uint16_t>(std::clamp(mouse.y, 0.0F, 65535.0F));
  }
  else if (mouse.action == OH_NATIVEXCOMPONENT_MOUSE_PRESS ||
           mouse.action == OH_NATIVEXCOMPONENT_MOUSE_RELEASE)
  {
    event.button.button = TranslateMouseButton(mouse.button);
    if (event.button.button == 0)
      return;
    event.type =
        mouse.action == OH_NATIVEXCOMPONENT_MOUSE_PRESS ? XBMC_MOUSEBUTTONDOWN : XBMC_MOUSEBUTTONUP;
    event.button.x = static_cast<uint16_t>(std::clamp(mouse.x, 0.0F, 65535.0F));
    event.button.y = static_cast<uint16_t>(std::clamp(mouse.y, 0.0F, 65535.0F));
  }
  else
    return;
  PushKodiEvent(event);
}

void DispatchHoverEvent(OH_NativeXComponent* component, bool isHover)
{
}

void DispatchKeyEvent(OH_NativeXComponent* component, void* window)
{
  OH_NativeXComponent_KeyEvent* nativeEvent = nullptr;
  OH_NativeXComponent_KeyAction action = OH_NATIVEXCOMPONENT_KEY_ACTION_UNKNOWN;
  OH_NativeXComponent_KeyCode code = KEY_UNKNOWN;
  if (OH_NativeXComponent_GetKeyEvent(component, &nativeEvent) !=
          OH_NATIVEXCOMPONENT_RESULT_SUCCESS ||
      nativeEvent == nullptr ||
      OH_NativeXComponent_GetKeyEventAction(nativeEvent, &action) !=
          OH_NATIVEXCOMPONENT_RESULT_SUCCESS ||
      OH_NativeXComponent_GetKeyEventCode(nativeEvent, &code) != OH_NATIVEXCOMPONENT_RESULT_SUCCESS)
    return;

  const XBMCKey key = TranslateKey(code);
  if (key == XBMCK_UNKNOWN)
    return;
  uint64_t nativeModifiers = 0;
  OH_NativeXComponent_GetKeyEventModifierKeyStates(nativeEvent, &nativeModifiers);
  const XBMCMod modifiers = TranslateModifiers(nativeModifiers);

  XBMC_Event event{};
  event.type = action == OH_NATIVEXCOMPONENT_KEY_ACTION_UP ? XBMC_KEYUP : XBMC_KEYDOWN;
  event.key.keysym.scancode = static_cast<uint32_t>(code);
  event.key.keysym.sym = key;
  event.key.keysym.mod = modifiers;
  event.key.keysym.unicode =
      action == OH_NATIVEXCOMPONENT_KEY_ACTION_DOWN ? TranslateUnicode(key, modifiers) : 0;
  PushKodiEvent(event);
}

napi_value MouseWheel(napi_env env, napi_callback_info info)
{
  std::size_t argc = 3;
  napi_value argv[3] = {nullptr, nullptr, nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  double x = 0.0;
  double y = 0.0;
  double delta = 0.0;
  const bool valid = argc == 3 && napi_get_value_double(env, argv[0], &x) == napi_ok &&
                     napi_get_value_double(env, argv[1], &y) == napi_ok &&
                     napi_get_value_double(env, argv[2], &delta) == napi_ok && delta != 0.0;
  if (valid)
  {
    CHarmonyRuntime::Get().SetMouseInputActive(true);
    XBMC_Event event{};
    event.type = XBMC_MOUSEBUTTONDOWN;
    event.button.button = delta < 0.0 ? XBMC_BUTTON_WHEELUP : XBMC_BUTTON_WHEELDOWN;
    event.button.x = static_cast<uint16_t>(std::clamp(x, 0.0, 65535.0));
    event.button.y = static_cast<uint16_t>(std::clamp(y, 0.0, 65535.0));
    PushKodiEvent(event);
    event.type = XBMC_MOUSEBUTTONUP;
    PushKodiEvent(event);
  }

  napi_value result = nullptr;
  napi_get_boolean(env, valid, &result);
  return result;
}

napi_value Back(napi_env env, napi_callback_info info)
{
  const std::shared_ptr<CAppInboundProtocol> appPort = CServiceBroker::GetAppPort();
  if (appPort)
  {
    XBMC_Event event{};
    event.type = XBMC_KEYDOWN;
    event.key.keysym.sym = XBMCK_ESCAPE;
    appPort->OnEvent(event);
    event.type = XBMC_KEYUP;
    appPort->OnEvent(event);
  }

  napi_value result = nullptr;
  napi_get_boolean(env, appPort != nullptr, &result);
  return result;
}

napi_value Configure(napi_env env, napi_callback_info info)
{
  std::size_t argc = 4;
  napi_value argv[4] = {nullptr, nullptr, nullptr, nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  std::int32_t archiveFd = -1;
  std::int64_t archiveOffset = -1;
  std::int64_t archiveLength = -1;
  const std::string filesPath = argc == 4 ? GetStringArgument(env, argv[3]) : std::string{};
  bool configured = argc == 4 && napi_get_value_int32(env, argv[0], &archiveFd) == napi_ok &&
                    napi_get_value_int64(env, argv[1], &archiveOffset) == napi_ok &&
                    napi_get_value_int64(env, argv[2], &archiveLength) == napi_ok &&
                    !filesPath.empty();
  if (configured)
  {
    const std::string runtimePath = filesPath + "/aloecodi-runtime";
    const std::string dataPath = filesPath + "/aloecodi-data";
    configured = ExtractRuntime(archiveFd, archiveOffset, archiveLength, runtimePath) &&
                 EnsureDirectory(dataPath) && EnsureDirectory(dataPath + "/temp");
    if (configured)
    {
      CHarmonyRuntime::Get().ConfigurePaths(runtimePath, dataPath);
      setenv("HOME", dataPath.c_str(), 1);
      setenv("KODI_HOME", runtimePath.c_str(), 1);
      setenv("KODI_DATA", dataPath.c_str(), 1);
      setenv("KODI_TEMP", (dataPath + "/temp").c_str(), 1);
      setenv("TMPDIR", (dataPath + "/temp").c_str(), 1);
    }
  }

  napi_value result = nullptr;
  napi_get_boolean(env, configured, &result);
  return result;
}

napi_value NativeVersion(napi_env env, napi_callback_info info)
{
  napi_value result = nullptr;
  napi_create_string_utf8(env, "AloeCodi HarmonyOS native core", NAPI_AUTO_LENGTH, &result);
  return result;
}

napi_value SetDownloadDirectory(napi_env env, napi_callback_info info)
{
  std::size_t argc = 1;
  napi_value argv[1] = {nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  std::string path = argc == 1 ? GetStringArgument(env, argv[0]) : std::string{};
  const bool valid = !path.empty();
  if (valid)
    CHarmonyRuntime::Get().SetDownloadDirectory(std::move(path));

  napi_value result = nullptr;
  napi_get_boolean(env, valid, &result);
  return result;
}

napi_value OpenUri(napi_env env, napi_callback_info info)
{
  std::size_t argc = 1;
  napi_value argv[1] = {nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  const std::string uri = argc == 1 ? GetStringArgument(env, argv[0]) : std::string{};
  const bool accepted = !uri.empty() && CHarmonyFileAssociation::Queue(uri);

  napi_value result = nullptr;
  napi_get_boolean(env, accepted, &result);
  return result;
}

napi_value MdnsServiceUpsert(napi_env env, napi_callback_info info)
{
  std::size_t argc = 5;
  napi_value argv[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);

  HarmonyMdnsService service;
  service.name = argc == 5 ? GetStringArgument(env, argv[0]) : std::string{};
  service.type = argc == 5 ? NormalizeMdnsType(GetStringArgument(env, argv[1])) : std::string{};
  service.address = argc == 5 ? GetStringArgument(env, argv[2]) : std::string{};
  service.hostname = service.address;
  std::int32_t port = 0;
  const bool valid = argc == 5 && !service.name.empty() && !service.type.empty() &&
                     !service.address.empty() && napi_get_value_int32(env, argv[3], &port) == napi_ok &&
                     port > 0 && port <= 65535;
  if (valid)
  {
    service.port = port;
    service.txtRecords = GetMdnsTxtRecords(env, argv[4]);
    if (CHarmonyRuntime::Get().UpsertMdnsService(std::move(service)))
      AnnounceZeroconfUpdate();
  }

  napi_value result = nullptr;
  napi_get_boolean(env, valid, &result);
  return result;
}

napi_value MdnsServiceRemove(napi_env env, napi_callback_info info)
{
  std::size_t argc = 2;
  napi_value argv[2] = {nullptr, nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  const std::string name = argc == 2 ? GetStringArgument(env, argv[0]) : std::string{};
  const std::string type =
      argc == 2 ? NormalizeMdnsType(GetStringArgument(env, argv[1])) : std::string{};
  const bool valid = !name.empty() && !type.empty();
  if (valid && CHarmonyRuntime::Get().RemoveMdnsService(name, type))
    AnnounceZeroconfUpdate();

  napi_value result = nullptr;
  napi_get_boolean(env, valid, &result);
  return result;
}

napi_value SetVideoSurface(napi_env env, napi_callback_info info)
{
  std::size_t argc = 1;
  napi_value argv[1] = {nullptr};
  napi_get_cb_info(env, info, &argc, argv, nullptr, nullptr);
  const std::string surfaceId = argc == 1 ? GetStringArgument(env, argv[0]) : std::string{};

  bool success = false;
  if (!surfaceId.empty())
  {
    try
    {
      const std::uint64_t id = std::stoull(surfaceId);
      OHNativeWindow* window = nullptr;
      if (OH_NativeWindow_CreateNativeWindowFromSurfaceId(id, &window) == 0 && window)
      {
        if (OH_NativeWindow_NativeWindowSetScalingModeV2(
                window, OH_SCALING_MODE_SCALE_FIT_V2) != 0)
        {
          OH_NativeWindow_DestroyNativeWindow(window);
          window = nullptr;
        }
      }
      if (window)
      {
        if (g_videoWindow)
          OH_NativeWindow_DestroyNativeWindow(g_videoWindow);
        g_videoWindow = window;
        CHarmonyRuntime::Get().SetVideoNativeWindow(window);
        success = true;
      }
    }
    catch (...)
    {
    }
  }

  napi_value result = nullptr;
  napi_get_boolean(env, success, &result);
  return result;
}

napi_value ClearVideoSurface(napi_env env, napi_callback_info info)
{
  CHarmonyRuntime::Get().SetVideoNativeWindow(nullptr);
  if (g_videoWindow)
  {
    OH_NativeWindow_DestroyNativeWindow(g_videoWindow);
    g_videoWindow = nullptr;
  }
  napi_value result = nullptr;
  napi_get_undefined(env, &result);
  return result;
}

napi_value Init(napi_env env, napi_value exports)
{
  const napi_property_descriptor properties[] = {
      {"back", nullptr, Back, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"clearVideoSurface", nullptr, ClearVideoSurface, nullptr, nullptr, nullptr, napi_default,
       nullptr},
      {"configure", nullptr, Configure, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"mouseWheel", nullptr, MouseWheel, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"mdnsServiceRemove", nullptr, MdnsServiceRemove, nullptr, nullptr, nullptr, napi_default,
       nullptr},
      {"mdnsServiceUpsert", nullptr, MdnsServiceUpsert, nullptr, nullptr, nullptr, napi_default,
       nullptr},
      {"nativeVersion", nullptr, NativeVersion, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"openUri", nullptr, OpenUri, nullptr, nullptr, nullptr, napi_default, nullptr},
      {"setDownloadDirectory", nullptr, SetDownloadDirectory, nullptr, nullptr, nullptr, napi_default,
       nullptr},
      {"setVideoSurface", nullptr, SetVideoSurface, nullptr, nullptr, nullptr, napi_default, nullptr},
  };
  napi_define_properties(env, exports, sizeof(properties) / sizeof(properties[0]), properties);

  napi_value value = nullptr;
  if (napi_get_named_property(env, exports, OH_NATIVE_XCOMPONENT_OBJ, &value) == napi_ok)
  {
    OH_NativeXComponent* component = nullptr;
    if (napi_unwrap(env, value, reinterpret_cast<void**>(&component)) == napi_ok && component)
    {
      CGenericTouchInputHandler::GetInstance().RegisterHandler(
          &CGenericTouchActionHandler::GetInstance());
      static OH_NativeXComponent_Callback callbacks = {
          .OnSurfaceCreated = SurfaceCreated,
          .OnSurfaceChanged = SurfaceChanged,
          .OnSurfaceDestroyed = SurfaceDestroyed,
          .DispatchTouchEvent = DispatchTouchEvent,
      };
      static OH_NativeXComponent_MouseEvent_Callback mouseCallbacks = {
          .DispatchMouseEvent = DispatchMouseEvent,
          .DispatchHoverEvent = DispatchHoverEvent,
      };
      OH_NativeXComponent_RegisterCallback(component, &callbacks);
      OH_NativeXComponent_RegisterMouseEventCallback(component, &mouseCallbacks);
      OH_NativeXComponent_RegisterKeyEventCallback(component, DispatchKeyEvent);
    }
  }
  return exports;
}
} // namespace

static napi_module aloecodiModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Init,
    .nm_modname = "aloecodi",
    .nm_priv = nullptr,
    .reserved = {nullptr},
};

extern "C" __attribute__((constructor)) void RegisterAloeCodiHarmonyOS()
{
  napi_module_register(&aloecodiModule);
}
