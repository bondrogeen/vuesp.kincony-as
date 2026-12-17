#define MINIMP3_IMPLEMENTATION
#include "./mp3_source.h"

#include <string.h>

namespace {

// Keep enough tail bytes to preserve a frame header whose frame extends past
// the buffered window (MAX_FREE_FORMAT_FRAME_SIZE bounds any MP3 frame).
const size_t kMp3FrameGuardBytes = MAX_FREE_FORMAT_FRAME_SIZE;

// Compacts the window when it is full and refills it up to capacity.
void fillInput(Mp3Source* s, Mp3ReadFn read, void* readCtx) {
  if (s->eof) return;
  for (;;) {
    if (s->inLen == s->inCap) {
      if (s->inPos == 0) return;
      const size_t remaining = s->inLen - s->inPos;
      if (remaining > 0) {
        memmove(s->inBuf, s->inBuf + s->inPos, remaining);
      }
      s->inPos = 0;
      s->inLen = remaining;
    }
    const size_t want = s->inCap - s->inLen;
    if (want == 0) return;
    const size_t got = read(readCtx, s->inBuf + s->inLen, want);
    if (got == 0) {
      s->eof = true;
      return;
    }
    const size_t use = got > want ? want : got;
    s->inLen += use;
    if (s->inLen >= s->inCap) return;
  }
}

void dropKeepingGuard(Mp3Source* s) {
  const size_t avail = s->inLen - s->inPos;
  if (avail == 0) return;
  size_t keep = avail;
  if (keep > kMp3FrameGuardBytes) keep = kMp3FrameGuardBytes;
  if (keep >= avail) keep = avail / 2;
  s->inPos += avail - keep;
}

}  // namespace

void mp3SourceInit(Mp3Source* s, uint8_t* inBuf, size_t inCap) {
  if (!s) return;
  memset(s, 0, sizeof(*s));
  s->inBuf = inBuf;
  s->inCap = inBuf ? inCap : 0;
  mp3SourceReset(s);
}

void mp3SourceReset(Mp3Source* s) {
  if (!s) return;
  mp3dec_init(&s->dec);
  s->inPos = 0;
  s->inLen = 0;
  s->eof = false;
  s->initialized = true;
}

int mp3SourceDecode(Mp3Source* s, Mp3ReadFn read, void* readCtx,
                    int16_t* outMono, size_t outMonoCapacity,
                    size_t* outSamples, uint32_t* outSampleRate,
                    uint32_t* outBitrateKbps) {
  if (outSamples) *outSamples = 0;
  if (outSampleRate) *outSampleRate = 0;
  if (outBitrateKbps) *outBitrateKbps = 0;
  if (!s || !s->initialized || !s->inBuf || s->inCap < 4 || !read ||
      !outMono || outMonoCapacity == 0) {
    return -1;
  }

  fillInput(s, read, readCtx);
  const size_t avail = s->inLen - s->inPos;
  if (avail == 0) return -1;
  if (avail < 4) {
    if (s->eof) {
      s->inPos = s->inLen;
      return -1;
    }
    return 0;
  }

  mp3dec_frame_info_t info = {};
  const int samples =
      mp3dec_decode_frame(&s->dec, s->inBuf + s->inPos, (int)avail, s->pcm,
                          &info);
  if (samples > 0 && info.frame_bytes > 0) {
    if (info.channels != 1 && info.channels != 2) return -1;
    if ((size_t)samples > outMonoCapacity) return -1;

    if (info.channels == 1) {
      memcpy(outMono, s->pcm, (size_t)samples * sizeof(int16_t));
    } else {
      for (int i = 0; i < samples; i++) {
        const int32_t left = s->pcm[i * 2];
        const int32_t right = s->pcm[i * 2 + 1];
        outMono[i] = (int16_t)((left + right) / 2);
      }
    }
    s->inPos += (size_t)info.frame_bytes;
    if (outSamples) *outSamples = (size_t)samples;
    if (outSampleRate) {
      *outSampleRate = info.hz > 0 ? (uint32_t)info.hz : 0;
    }
    if (outBitrateKbps) {
      *outBitrateKbps =
          info.bitrate_kbps > 0 ? (uint32_t)info.bitrate_kbps : 0;
    }
    return 1;
  }

  if (info.frame_bytes > 0) {
    const size_t consumed = (size_t)info.frame_bytes;
    if (consumed < avail) {
      // Leading garbage or a frame that minimp3 rejected; skip it and let the
      // caller continue.
      s->inPos += consumed;
      return 0;
    }
    if (s->eof) {
      s->inPos = s->inLen;
      return -1;
    }
    dropKeepingGuard(s);
    return 0;
  }

  // frame_bytes == 0: no usable frame information yet.
  if (s->eof) {
    s->inPos = s->inLen;
    return -1;
  }
  if (avail == s->inCap) {
    dropKeepingGuard(s);
    return 0;
  }
  // Buffer was not full and not EOF; retry on the next call.
  return 0;
}
