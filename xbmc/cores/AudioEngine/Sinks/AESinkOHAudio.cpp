/*
 *  SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "AESinkOHAudio.h"

#include "cores/AudioEngine/AESinkFactory.h"
#include "utils/log.h"

#include <ohaudio/native_audiostreambuilder.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstring>

namespace
{
constexpr unsigned int SAMPLE_RATE = 48000;
constexpr unsigned int CHANNEL_COUNT = 2;
constexpr unsigned int BYTES_PER_SAMPLE = sizeof(int16_t);
constexpr unsigned int FRAME_SIZE = CHANNEL_COUNT * BYTES_PER_SAMPLE;
constexpr int32_t REQUESTED_CALLBACK_FRAMES = 1024;
constexpr unsigned int BUFFER_MILLISECONDS = 500;
}

CAESinkOHAudio::~CAESinkOHAudio()
{
  Deinitialize();
}

void CAESinkOHAudio::Register()
{
  AE::AESinkRegEntry entry;
  entry.sinkName = "OHAUDIO";
  entry.createFunc = Create;
  entry.enumerateFunc = EnumerateDevicesEx;
  AE::CAESinkFactory::RegisterSink(entry);
}

std::unique_ptr<IAESink> CAESinkOHAudio::Create(std::string& device,
                                                AEAudioFormat& desiredFormat)
{
  auto sink = std::make_unique<CAESinkOHAudio>();
  if (sink->Initialize(desiredFormat, device))
    return sink;
  return {};
}

void CAESinkOHAudio::EnumerateDevicesEx(AEDeviceInfoList& list, bool force)
{
  CAEDeviceInfo info{};
  info.m_deviceName = "default";
  info.m_displayName = "HarmonyOS Audio";
  info.m_deviceType = AE_DEVTYPE_PCM;
  info.m_channels += AE_CH_FL;
  info.m_channels += AE_CH_FR;
  info.m_sampleRates.push_back(SAMPLE_RATE);
  info.m_dataFormats.push_back(AE_FMT_S16LE);
  info.m_wantsIECPassthrough = false;
  info.m_onlyPCM = true;
  list.emplace_back(std::move(info));
}

bool CAESinkOHAudio::Initialize(AEAudioFormat& format, std::string& device)
{
  Deinitialize();

  OH_AudioStreamBuilder* builder = nullptr;
  auto failed = [](OH_AudioStream_Result result) { return result != AUDIOSTREAM_SUCCESS; };
  if (failed(OH_AudioStreamBuilder_Create(&builder, AUDIOSTREAM_TYPE_RENDERER)))
  {
    CLog::Log(LOGERROR, "AESinkOHAudio: unable to create stream builder");
    return false;
  }

  const bool configured =
      !failed(OH_AudioStreamBuilder_SetSamplingRate(builder, SAMPLE_RATE)) &&
      !failed(OH_AudioStreamBuilder_SetChannelCount(builder, CHANNEL_COUNT)) &&
      !failed(OH_AudioStreamBuilder_SetSampleFormat(builder, AUDIOSTREAM_SAMPLE_S16LE)) &&
      !failed(OH_AudioStreamBuilder_SetEncodingType(builder, AUDIOSTREAM_ENCODING_TYPE_RAW)) &&
      !failed(OH_AudioStreamBuilder_SetLatencyMode(builder, AUDIOSTREAM_LATENCY_MODE_NORMAL)) &&
      !failed(OH_AudioStreamBuilder_SetRendererInfo(builder, AUDIOSTREAM_USAGE_MUSIC)) &&
      !failed(OH_AudioStreamBuilder_SetFrameSizeInCallback(builder, REQUESTED_CALLBACK_FRAMES)) &&
      !failed(OH_AudioStreamBuilder_SetRendererWriteDataCallback(builder, OnWriteData, this)) &&
      !failed(OH_AudioStreamBuilder_GenerateRenderer(builder, &m_renderer));
  OH_AudioStreamBuilder_Destroy(builder);

  if (!configured || !m_renderer)
  {
    CLog::Log(LOGERROR, "AESinkOHAudio: unable to configure PCM renderer");
    if (m_renderer)
      OH_AudioRenderer_Release(m_renderer);
    m_renderer = nullptr;
    return false;
  }

  OH_AudioRenderer_GetFrameSizeInCallback(m_renderer, &m_callbackFrames);
  if (m_callbackFrames <= 0)
    m_callbackFrames = REQUESTED_CALLBACK_FRAMES;

  int32_t latencyMs = 0;
  if (!failed(OH_AudioRenderer_GetLatency(m_renderer, AUDIOSTREAM_LATENCY_TYPE_ALL, &latencyMs)) &&
      latencyMs > 0)
    m_hardwareLatency = static_cast<double>(latencyMs) / 1000.0;
  else
    m_hardwareLatency = static_cast<double>(m_callbackFrames) / SAMPLE_RATE;

  format.m_dataFormat = AE_FMT_S16LE;
  format.m_sampleRate = SAMPLE_RATE;
  format.m_channelLayout.Reset();
  format.m_channelLayout += AE_CH_FL;
  format.m_channelLayout += AE_CH_FR;
  format.m_frameSize = FRAME_SIZE;
  format.m_frames = static_cast<unsigned int>(m_callbackFrames);
  m_format = format;
  device = "default";

  const std::size_t bufferFrames = SAMPLE_RATE * BUFFER_MILLISECONDS / 1000;
  m_buffer.assign(bufferFrames * FRAME_SIZE, 0);
  {
    std::lock_guard lock(m_mutex);
    m_readPosition = 0;
    m_writePosition = 0;
    m_queuedBytes = 0;
    m_shutdown = false;
  }

  if (failed(OH_AudioRenderer_Start(m_renderer)))
  {
    CLog::Log(LOGERROR, "AESinkOHAudio: unable to start renderer");
    Deinitialize();
    return false;
  }

  CLog::Log(LOGINFO, "AESinkOHAudio: started 48000 Hz stereo S16LE, callback {} frames",
            m_callbackFrames);
  return true;
}

void CAESinkOHAudio::Deinitialize()
{
  {
    std::lock_guard lock(m_mutex);
    m_shutdown = true;
  }
  m_spaceAvailable.notify_all();
  m_drained.notify_all();

  if (m_renderer)
  {
    OH_AudioRenderer_Stop(m_renderer);
    OH_AudioRenderer_Release(m_renderer);
    m_renderer = nullptr;
  }

  std::lock_guard lock(m_mutex);
  m_buffer.clear();
  m_readPosition = 0;
  m_writePosition = 0;
  m_queuedBytes = 0;
}

double CAESinkOHAudio::GetCacheTotal()
{
  const double bytesPerSecond = static_cast<double>(SAMPLE_RATE * FRAME_SIZE);
  return static_cast<double>(m_buffer.size()) / bytesPerSecond + m_hardwareLatency;
}

double CAESinkOHAudio::GetLatency()
{
  return m_hardwareLatency;
}

void CAESinkOHAudio::GetDelay(AEDelayStatus& status)
{
  std::lock_guard lock(m_mutex);
  const double queued = static_cast<double>(m_queuedBytes) / (SAMPLE_RATE * FRAME_SIZE);
  status.SetDelay(queued + m_hardwareLatency);
}

unsigned int CAESinkOHAudio::AddPackets(uint8_t** data,
                                        unsigned int frames,
                                        unsigned int offset)
{
  if (!data || !data[0] || frames == 0)
    return 0;

  const uint8_t* source = data[0] + static_cast<std::size_t>(offset) * FRAME_SIZE;
  const std::size_t requestedBytes = static_cast<std::size_t>(frames) * FRAME_SIZE;
  std::size_t writtenBytes = 0;
  std::unique_lock lock(m_mutex);

  while (writtenBytes < requestedBytes && !m_shutdown)
  {
    if (m_queuedBytes == m_buffer.size())
    {
      m_spaceAvailable.wait_for(lock, std::chrono::milliseconds(100),
                                [this] { return m_shutdown || m_queuedBytes < m_buffer.size(); });
      continue;
    }

    const std::size_t freeBytes = m_buffer.size() - m_queuedBytes;
    const std::size_t contiguous = m_buffer.size() - m_writePosition;
    const std::size_t count =
        std::min({requestedBytes - writtenBytes, freeBytes, contiguous});
    std::memcpy(m_buffer.data() + m_writePosition, source + writtenBytes, count);
    m_writePosition = (m_writePosition + count) % m_buffer.size();
    m_queuedBytes += count;
    writtenBytes += count;
  }

  if (writtenBytes == 0 && m_shutdown)
    return INT_MAX;
  return static_cast<unsigned int>(writtenBytes / FRAME_SIZE);
}

void CAESinkOHAudio::Drain()
{
  std::unique_lock lock(m_mutex);
  m_drained.wait_for(lock, std::chrono::seconds(2),
                     [this] { return m_shutdown || m_queuedBytes == 0; });
}

void CAESinkOHAudio::SetVolume(float volume)
{
  if (m_renderer)
    OH_AudioRenderer_SetVolume(m_renderer, std::clamp(volume, 0.0F, 1.0F));
}

OH_AudioData_Callback_Result CAESinkOHAudio::OnWriteData(OH_AudioRenderer* renderer,
                                                         void* userData,
                                                         void* audioData,
                                                         int32_t audioDataSize)
{
  return static_cast<CAESinkOHAudio*>(userData)->WriteData(audioData, audioDataSize);
}

OH_AudioData_Callback_Result CAESinkOHAudio::WriteData(void* audioData, int32_t audioDataSize)
{
  if (!audioData || audioDataSize <= 0)
    return AUDIO_DATA_CALLBACK_RESULT_VALID;

  auto* destination = static_cast<uint8_t*>(audioData);
  std::size_t copied = 0;
  bool emptied = false;
  {
    std::lock_guard lock(m_mutex);
    while (copied < static_cast<std::size_t>(audioDataSize) && m_queuedBytes > 0)
    {
      const std::size_t contiguous = m_buffer.size() - m_readPosition;
      const std::size_t count = std::min(
          {static_cast<std::size_t>(audioDataSize) - copied, m_queuedBytes, contiguous});
      std::memcpy(destination + copied, m_buffer.data() + m_readPosition, count);
      m_readPosition = (m_readPosition + count) % m_buffer.size();
      m_queuedBytes -= count;
      copied += count;
    }
    emptied = m_queuedBytes == 0;
  }

  if (copied < static_cast<std::size_t>(audioDataSize))
    std::memset(destination + copied, 0, static_cast<std::size_t>(audioDataSize) - copied);
  m_spaceAvailable.notify_one();
  if (emptied)
    m_drained.notify_all();
  return AUDIO_DATA_CALLBACK_RESULT_VALID;
}
