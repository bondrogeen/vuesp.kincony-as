#ifndef AUDIO_H
#define AUDIO_H

#include <stddef.h>
#include <stdint.h>

void audioSetup();
void loopAudio(uint32_t now);
void audioBeep(uint16_t freq, uint16_t ms);
uint8_t audioMicLevel();

// WAV PCM recording (INMP441 I2S0, 16 kHz mono 16-bit) and playback
// (MAX98357A I2S1): WAV PCM mono/stereo 8/16-bit 8..96 kHz and MP3 via
// minimp3 (MPEG1/2/2.5, 8..48 kHz, mono/stereo averaged to mono).
// Path format: "/audio/name.wav" or "/audio/name.mp3" on LittleFS, or
// "sd:/audio/..." on SD; a missing extension defaults to ".wav".
// Recording and playback use separate I2S ports and may run together; the
// speaker output can be picked up by the microphone (acoustic echo).
//
// Microphone input (I2S0 RX) is owned exclusively by the audio_in task and
// speaker output (I2S1 TX) by audio_out. Recording is handled by the audio_rec
// task: audioRecordStart()/Stop() and audioRequestRecordStart()/Stop() only
// queue a command (no filesystem or I2S work in the caller) and the task
// opens/writes/finalizes the WAV file. Playback requests are asynchronous too:
// audioPlayFile()/audioBeep() queue commands and audio_out opens/parses/streams
// the file into a PSRAM ring buffer. Audio APIs are safe to call from the main
// and AsyncTCP tasks; script events (play_done/record_done) are emitted from
// loopAudio on the main task.
bool audioRecordStart(const char* pathOrNull, uint16_t seconds);
bool audioRecordStop();
// Thread-safe requests for the AsyncTCP HTTP task; they post to the same
// record command slot as audioRecordStart()/Stop(). Filesystem and SD work
// never runs in async_tcp or the main loop.
bool audioRequestRecordStart(const char* pathOrNull, uint16_t seconds);
bool audioRequestRecordStop();
bool audioIsRecording();
const char* audioRecordFile();
uint32_t audioRecordElapsedMs();
uint32_t audioRecordMaxMs();

bool audioRequestSettings(uint8_t micGain, uint8_t volume);
uint8_t audioMicGain();
uint8_t audioSpeakerVolume();

// Queues playback of a WAV or MP3 file on the audio task and returns true
// when the path is valid and the speaker/audio task are ready. The file is
// opened and decoded asynchronously; failures are reported via a
// play_done(0) event.
bool audioPlayFile(const char* path, bool loop);
void audioStopPlayback();
bool audioRequestPlay(const char* path, bool loop);
bool audioRequestPlayStop();
bool audioIsPlaying();
const char* audioPlayFile();
uint32_t audioPlayPositionMs();
uint32_t audioPlayDurationMs();
bool audioPlayLoop();
// Number of ring-buffer underruns in the current/last playback (reset on each
// new playback start).
uint32_t audioUnderrunCount();
// Number of record ring-buffer overflows (dropped capture chunks) in the
// current/last recording (reset on each new recording start).
uint32_t audioRecordOverflowCount();

// Cached storage info for the HTTP status handler: refreshed from the main
// task (audioSetup/loopAudio) so async_tcp never walks LittleFS/SD.
void audioRefreshStorageInfo();
uint64_t audioFsFreeBytes();
uint64_t audioSdFreeBytes();
bool audioSdReadyCached();

// Path helpers shared with the HTTP API. Logical paths are always under
// /audio/; optional "sd:" prefix selects the SD card.
bool audioResolvePath(const char* input, bool addWav, char* outPath,
                      size_t outCapacity, bool& outSd);
bool audioSanitizeFileName(const char* input, bool appendWav, char* outName,
                           size_t outCapacity);
bool audioMakeRecordPath(bool useSd, char* outPath, size_t outCapacity);

#endif
