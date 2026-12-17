#ifndef AUDIO_MP3_SOURCE_H
#define AUDIO_MP3_SOURCE_H

#include <stddef.h>
#include <stdint.h>

#include "./minimp3/minimp3.h"

// Pure streaming MP3 decoder over a caller-owned byte source. No Arduino,
// filesystem or dynamic allocation dependencies, so the same code runs in the
// device audio task and in host unit tests.
//
// Mp3Source owns the minimp3 decoder state, the input window and the
// interleaved frame scratch. It is large (~11 KB) and must not be placed on a
// small task stack.
typedef size_t (*Mp3ReadFn)(void* ctx, uint8_t* dst, size_t maxLen);

struct Mp3Source {
  mp3dec_t dec;
  uint8_t* inBuf;
  size_t inCap;
  size_t inPos;
  size_t inLen;
  int16_t pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
  bool initialized;
  bool eof;
};

// Initializes the decoder and binds the caller-owned input buffer. The buffer
// is reused as a sliding input window; 16 KB is recommended.
void mp3SourceInit(Mp3Source* s, uint8_t* inBuf, size_t inCap);

// Resets decoder state and drops buffered input (used when seeking for loop).
void mp3SourceReset(Mp3Source* s);

// Decodes one MP3 frame into mono signed 16-bit samples.
//
// Returns:
//   1  - one frame decoded; outMono/outSamples/outSampleRate/outBitrateKbps
//        are filled (outSamples <= 1152, stereo is averaged to mono);
//   0  - no complete frame yet (garbage skipped or more input needed),
//        call again;
//  -1  - end of stream or invalid arguments.
// read(ctx, dst, maxLen) returns bytes read; 0 means EOF.
// outMonoCapacity must be >= 1152 (MINIMP3_MAX_SAMPLES_PER_FRAME / 2).
int mp3SourceDecode(Mp3Source* s, Mp3ReadFn read, void* readCtx,
                    int16_t* outMono, size_t outMonoCapacity,
                    size_t* outSamples, uint32_t* outSampleRate,
                    uint32_t* outBitrateKbps);

#endif
