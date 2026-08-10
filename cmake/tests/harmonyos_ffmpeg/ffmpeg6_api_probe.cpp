extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavcodec/codec.h>
#include <libavcodec/version.h>
}

#if LIBAVCODEC_VERSION_MAJOR != 60
#error "The HarmonyOS bootstrap expects libavcodec major 60"
#endif

// Keep this in sync with AEEncoderFFmpeg's FFmpeg 6 compatibility branch.
int CountChannelLayouts(const AVCodec* codec)
{
  if (!codec || !codec->ch_layouts)
    return 0;

  int count = 0;
  while (codec->ch_layouts[count].nb_channels != 0)
    ++count;
  return count;
}
