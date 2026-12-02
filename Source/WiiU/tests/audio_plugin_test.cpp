/*
 * Audio plugin self test: drives the RMG-Audio table with a fake AUDIO_INFO and RDRAM. It runs three phases,
 * buffers paced at real time, a burst faster than real time (exercises the drop path) and a gap, and logs the
 * counters after each phase. Also checks that a ROM controlled length and address are clamped.
 */
#include <coreinit/debug.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <whb/proc.h>

#include <cstdint>
#include <cstring>
#include <vector>

#include "m64p/api/m64p_plugin.h"
#include "m64p/api/m64p_types.h"

#include "WiiU/audio/wiiu_audio.hpp"
#include "WiiU/rmgcore/wiiu_registry.h"

namespace
{

constexpr uint32_t kRdramBytes = 0x800000u;
constexpr uint32_t kBufferBytes = 4096u;   // about 23 ms at 44100 Hz stereo 16-bit
constexpr int kDacSystemNtsc = 0;

std::vector<uint8_t> l_rdram(kRdramBytes);
uint32_t l_miIntr = 0;
uint32_t l_aiDram = 0;
uint32_t l_aiLen = 0;
uint32_t l_aiControl = 0;
uint32_t l_aiStatus = 0;
uint32_t l_aiDacrate = 0;
uint32_t l_aiBitrate = 0;
unsigned int l_checkCount = 0;

void check_interrupts(void)
{
    ++l_checkCount;
}

void fill_sine(void)
{
    // big-endian stereo 16-bit square wave, as the game would store it
    for (uint32_t i = 0; i + 3 < kRdramBytes; i += 4)
    {
        const int16_t value = ((i / 400) & 1) ? 12000 : -12000;
        l_rdram[i] = static_cast<uint8_t>(static_cast<uint16_t>(value) >> 8);
        l_rdram[i + 1] = static_cast<uint8_t>(static_cast<uint16_t>(value) & 0xFF);
        l_rdram[i + 2] = l_rdram[i];
        l_rdram[i + 3] = l_rdram[i + 1];
    }
}

void push(uint32_t address, uint32_t length)
{
    l_aiDram = address;
    l_aiLen = length;
    static auto lenChanged = reinterpret_cast<void (*)(void)>(wiiu_library_symbol(wiiu_rmg_audio_table, "AiLenChanged"));
    lenChanged();
}

void log_stats(const char* phase)
{
    // short lines, the Cemu log drops the tail of long OSReport lines
    const wiiu_audio::AudioStats stats = wiiu_audio::GetStats();
    OSReport("[audio-test] phase=%s buffers=%u\n", phase, static_cast<unsigned int>(stats.buffers));
    OSReport("[audio-test] pushedKB=%u droppedKB=%u\n", static_cast<unsigned int>(stats.pushedBytes / 1024),
             static_cast<unsigned int>(stats.droppedBytes / 1024));
    OSReport("[audio-test] queued=%u rate=%u interrupts=%u\n", static_cast<unsigned int>(stats.queuedBytes),
             static_cast<unsigned int>(stats.inputRate), l_checkCount);
}

}  // namespace

int main(void)
{
    WHBProcInit();

    AUDIO_INFO info{};
    info.RDRAM = l_rdram.data();
    info.MI_INTR_REG = &l_miIntr;
    info.AI_DRAM_ADDR_REG = &l_aiDram;
    info.AI_LEN_REG = &l_aiLen;
    info.AI_CONTROL_REG = &l_aiControl;
    info.AI_STATUS_REG = &l_aiStatus;
    info.AI_DACRATE_REG = &l_aiDacrate;
    info.AI_BITRATE_REG = &l_aiBitrate;
    info.CheckInterrupts = check_interrupts;

    auto initiate = reinterpret_cast<int (*)(AUDIO_INFO)>(wiiu_library_symbol(wiiu_rmg_audio_table, "InitiateAudio"));
    auto dacrate = reinterpret_cast<void (*)(int)>(wiiu_library_symbol(wiiu_rmg_audio_table, "AiDacrateChanged"));
    auto romOpen = reinterpret_cast<int (*)(void)>(wiiu_library_symbol(wiiu_rmg_audio_table, "RomOpen"));
    auto shutdown = reinterpret_cast<m64p_error (*)(void)>(wiiu_library_symbol(wiiu_rmg_audio_table, "PluginShutdown"));
    if (initiate == nullptr || dacrate == nullptr || romOpen == nullptr || shutdown == nullptr)
    {
        OSReport("[audio-test] FAIL: table lookup\n");
        WHBProcShutdown();
        return 1;
    }

    fill_sine();
    romOpen();
    initiate(info);

    // 32 kHz game rate: dacrate = clock / rate - 1
    l_aiDacrate = 48681812u / 32000u - 1u;
    dacrate(kDacSystemNtsc);

    // phase 1: real time, one buffer every 23 ms
    for (uint32_t i = 0; i < 200; ++i)
    {
        push((i * kBufferBytes) % kRdramBytes, kBufferBytes);
        OSSleepTicks(OSMillisecondsToTicks(23));
    }
    log_stats("realtime");

    // phase 2: burst, no waiting, the queue cap must drop the excess
    for (uint32_t i = 0; i < 400; ++i)
    {
        push((i * kBufferBytes) % kRdramBytes, kBufferBytes);
    }
    log_stats("burst");

    // phase 3: gap, the device drains and plays silence (underrun), nothing blocks
    OSSleepTicks(OSMillisecondsToTicks(500));
    push(0, kBufferBytes);
    log_stats("gap");

    // phase 4: ROM controlled address and length are clamped, nothing outside RDRAM is read
    push(0xFFFFFFF8u, 0x3FFF8u);
    push(kRdramBytes - 16, 0x3FFF8u);
    log_stats("clamped");

    romOpen();
    shutdown();
    OSReport("[audio-test] done, interrupts raised=%u\n", l_checkCount);
    WHBProcShutdown();
    return 0;
}
