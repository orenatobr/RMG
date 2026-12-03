/*
 * Audio output for the Wii U port, see wiiu_audio.cpp.
 *
 * wiiu_rmg_audio_table is a static mupen64plus audio plugin, registered by the frontend as "RMG-Audio.so".
 */
#ifndef WIIU_AUDIO_WIIU_AUDIO_HPP
#define WIIU_AUDIO_WIIU_AUDIO_HPP

#include <cstdint>

#include "WiiU/rmgcore/wiiu_registry.h"

namespace wiiu_audio
{

// Counters of the audio path, for logs and tests. Read them on the emulation thread.
struct AudioStats
{
    uint64_t pushedBytes = 0;   // PCM bytes queued on the device
    uint64_t droppedBytes = 0;  // PCM bytes dropped because the queue was full or the device is missing
    uint32_t buffers = 0;       // AiLenChanged() calls handled
    uint32_t queuedBytes = 0;   // bytes still waiting in the device queue
    uint32_t inputRate = 0;     // current N64 DAC rate in Hz, 0 before the first AiDacrateChanged()
};

AudioStats GetStats(void);

}  // namespace wiiu_audio

// The plugin table, registered as "RMG-Audio.so" by the frontend.
extern "C" const wiiu_symbol wiiu_rmg_audio_table[];

#endif  // WIIU_AUDIO_WIIU_AUDIO_HPP
