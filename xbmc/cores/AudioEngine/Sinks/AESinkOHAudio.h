/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#pragma once

#include "cores/AudioEngine/Interfaces/AESink.h"
#include "cores/AudioEngine/Utils/AEDeviceInfo.h"

#include <ohaudio/native_audiorenderer.h>

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class CAESinkOHAudio final : public IAESink
{
public:
  CAESinkOHAudio() = default;
  ~CAESinkOHAudio() override;

  const char* GetName() override { return "OHAUDIO"; }
  bool Initialize(AEAudioFormat& format, std::string& device) override;
  void Deinitialize() override;
  double GetCacheTotal() override;
  double GetLatency() override;
  unsigned int AddPackets(uint8_t** data, unsigned int frames, unsigned int offset) override;
  void GetDelay(AEDelayStatus& status) override;
  void Drain() override;
  bool HasVolume() override { return true; }
  void SetVolume(float volume) override;

  static void Register();
  static std::unique_ptr<IAESink> Create(std::string& device, AEAudioFormat& desiredFormat);
  static void EnumerateDevicesEx(AEDeviceInfoList& list, bool force = false);

private:
  static OH_AudioData_Callback_Result OnWriteData(OH_AudioRenderer* renderer,
                                                   void* userData,
                                                   void* audioData,
                                                   int32_t audioDataSize);
  OH_AudioData_Callback_Result WriteData(void* audioData, int32_t audioDataSize);

  OH_AudioRenderer* m_renderer{nullptr};
  AEAudioFormat m_format;
  std::vector<uint8_t> m_buffer;
  std::size_t m_readPosition{0};
  std::size_t m_writePosition{0};
  std::size_t m_queuedBytes{0};
  int32_t m_callbackFrames{1024};
  double m_hardwareLatency{0.0};
  bool m_shutdown{true};
  std::mutex m_mutex;
  std::condition_variable m_spaceAvailable;
  std::condition_variable m_drained;
};
