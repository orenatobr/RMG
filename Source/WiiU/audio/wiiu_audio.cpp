/*
 * Audio output for the Wii U port: a static mupen64plus audio plugin (registered as "RMG-Audio.so").
 *
 * The plugin takes the 16-bit stereo buffers the game DMAs with AiLenChanged(), resamples them from the
 * N64 DAC rate to the 48 kHz output with an SDL_AudioStream, and queues them on an SDL audio device
 * (wiiu-sdl2 uses AX underneath). The queue is capped: when the emulator produces audio faster than real
 * time, the excess is dropped and counted, so latency stays bounded and nothing blocks. When the emulator
 * is slower than real time, SDL plays silence (an underrun), which is also harmless.
 *
 * Samples are read as they are stored in RDRAM: mupen64plus keeps RDRAM in host byte order on big-endian
 * hosts, so the Wii U (big-endian PowerPC) needs no byte swap.
 *
 * Everything runs on the emulation thread, the plugin has no locking.
 */
#include "wiiu_audio.hpp"

#include <coreinit/debug.h>

#include <SDL.h>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "m64p/api/m64p_plugin.h"

#define AUDIO_LOG(fmt, ...) OSReport("[audio] " fmt "\n", ##__VA_ARGS__)

namespace wiiu_audio
{
namespace
{

// output format of the SDL device
constexpr int kOutputRate = 48000;
constexpr int kOutputChannels = 2;
constexpr Uint16 kDeviceBufferSamples = 1024;

// the queue never holds more than this, excess audio is dropped (about 200 ms)
constexpr uint32_t kMaxQueuedBytes = kOutputRate * kOutputChannels * sizeof(int16_t) / 5;

// N64 RDRAM size (4 MiB, 8 MiB with the expansion pak), the upper bound for DMA addresses
constexpr uint32_t kRdramMaxSize = 0x800000u;

// AI_LEN is a 18-bit length in bytes, 8-byte aligned; the top bits of AI_DRAM_ADDR are ignored
constexpr uint32_t kAiLenMask = 0x3FFF8u;
constexpr uint32_t kAiAddrMask = 0xFFFFF8u;

// MI interrupt bit of the audio interface
constexpr uint32_t kMiIntrAi = 0x04u;

// VI clock per system type (AiDacrateChanged), NTSC, PAL, MPAL
constexpr uint32_t kViClock[] = {48681812u, 49656530u, 48628316u};

// chunk size of the resampler output
constexpr size_t kChunkBytes = 4096;

struct State
{
    AUDIO_INFO info{};
    bool hasInfo = false;
    SDL_AudioDeviceID device = 0;
    SDL_AudioStream* stream = nullptr;
    uint32_t inputRate = 0;
    int speedPercent = 100;
    int volume = 100;
    bool mute = false;
    uint64_t pushedBytes = 0;
    uint64_t droppedBytes = 0;
    uint32_t buffers = 0;
    char volumeText[16] = "100%";
};

State l_state;

void free_stream(void)
{
    if (l_state.stream != nullptr)
    {
        SDL_FreeAudioStream(l_state.stream);
        l_state.stream = nullptr;
    }
}

// Rebuilds the resampler for the current input rate. Input rate 0 or equal to the output rate needs none.
void update_stream(uint32_t rate)
{
    free_stream();
    l_state.inputRate = rate;
    if (rate == 0 || rate == kOutputRate)
    {
        return;
    }
    l_state.stream = SDL_NewAudioStream(AUDIO_S16SYS, kOutputChannels, static_cast<int>(rate),
                                        AUDIO_S16SYS, kOutputChannels, kOutputRate);
    if (l_state.stream == nullptr)
    {
        AUDIO_LOG("cannot create resampler %u -> %d Hz: %s", static_cast<unsigned int>(rate), kOutputRate,
                  SDL_GetError());
    }
}

// Queues PCM (already at the output rate) on the device, dropping it when the queue is full.
void queue_output(const int16_t* samples, size_t bytes)
{
    if (l_state.device == 0)
    {
        l_state.droppedBytes += bytes;
        return;
    }

    if (SDL_GetQueuedAudioSize(l_state.device) + bytes > kMaxQueuedBytes)
    {
        l_state.droppedBytes += bytes;
        return;
    }

    // apply the volume in place on a copy, the input buffer belongs to RDRAM
    int16_t chunk[kChunkBytes / sizeof(int16_t)];
    size_t offset = 0;
    while (offset < bytes)
    {
        const size_t n = (bytes - offset) < kChunkBytes ? (bytes - offset) : kChunkBytes;
        std::memcpy(chunk, reinterpret_cast<const uint8_t*>(samples) + offset, n);
        const int scale = l_state.mute ? 0 : l_state.volume;
        for (size_t i = 0; i < n / sizeof(int16_t); ++i)
        {
            chunk[i] = static_cast<int16_t>((static_cast<int32_t>(chunk[i]) * scale) / 100);
        }
        if (SDL_QueueAudio(l_state.device, chunk, static_cast<Uint32>(n)) != 0)
        {
            l_state.droppedBytes += bytes - offset;
            AUDIO_LOG("SDL_QueueAudio failed: %s", SDL_GetError());
            return;
        }
        offset += n;
    }
    l_state.pushedBytes += bytes;
}

// Feeds a buffer through the resampler (when needed) to the device.
void push_buffer(const uint8_t* data, size_t bytes)
{
    if (l_state.stream == nullptr)
    {
        queue_output(reinterpret_cast<const int16_t*>(data), bytes);
        return;
    }

    if (SDL_AudioStreamPut(l_state.stream, data, static_cast<int>(bytes)) != 0)
    {
        l_state.droppedBytes += bytes;
        return;
    }

    uint8_t out[kChunkBytes];
    int got = 0;
    while ((got = SDL_AudioStreamGet(l_state.stream, out, sizeof(out))) > 0)
    {
        queue_output(reinterpret_cast<const int16_t*>(out), static_cast<size_t>(got));
    }
}

void raise_ai_interrupt(void)
{
    if (l_state.hasInfo && l_state.info.MI_INTR_REG != nullptr)
    {
        *l_state.info.MI_INTR_REG |= kMiIntrAi;
        if (l_state.info.CheckInterrupts != nullptr)
        {
            l_state.info.CheckInterrupts();
        }
    }
}

m64p_error audio_PluginStartup(m64p_dynlib_handle core, void* context, void (*debugCallback)(void*, int, const char*))
{
    (void)core;
    (void)context;
    (void)debugCallback;
    return M64ERR_SUCCESS;
}

m64p_error audio_PluginShutdown(void)
{
    free_stream();
    if (l_state.device != 0)
    {
        SDL_CloseAudioDevice(l_state.device);
        l_state.device = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    l_state.hasInfo = false;
    return M64ERR_SUCCESS;
}

m64p_error audio_PluginGetVersion(m64p_plugin_type* type, int* version, int* apiVersion, const char** name, int* caps)
{
    if (type != nullptr) *type = M64PLUGIN_AUDIO;
    if (version != nullptr) *version = 0x020000;
    if (apiVersion != nullptr) *apiVersion = 0x020000;
    if (name != nullptr) *name = "RMG Wii U audio";
    if (caps != nullptr) *caps = 0;
    return M64ERR_SUCCESS;
}

int audio_InitiateAudio(AUDIO_INFO info)
{
    l_state.info = info;
    l_state.hasInfo = info.RDRAM != nullptr && info.AI_LEN_REG != nullptr && info.AI_DRAM_ADDR_REG != nullptr &&
                      info.AI_DACRATE_REG != nullptr;
    if (!l_state.hasInfo)
    {
        AUDIO_LOG("InitiateAudio: incomplete AUDIO_INFO");
        return 0;
    }

    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0)
    {
        AUDIO_LOG("SDL audio init failed, audio disabled: %s", SDL_GetError());
        return 1;
    }

    SDL_AudioSpec want{};
    SDL_AudioSpec have{};
    want.freq = kOutputRate;
    want.format = AUDIO_S16SYS;
    want.channels = kOutputChannels;
    want.samples = kDeviceBufferSamples;
    l_state.device = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0);
    if (l_state.device == 0)
    {
        AUDIO_LOG("cannot open audio device, audio disabled: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return 1;
    }
    SDL_PauseAudioDevice(l_state.device, 0);
    AUDIO_LOG("device open: %d Hz, %d channels, format 0x%04x", have.freq, have.channels,
              static_cast<unsigned int>(have.format));
    return 1;
}

void audio_AiDacrateChanged(int systemType)
{
    if (!l_state.hasInfo)
    {
        return;
    }
    const uint32_t dacrate = *l_state.info.AI_DACRATE_REG;
    if (dacrate == 0)
    {
        return;
    }
    const uint32_t clock = kViClock[(systemType >= 0 && systemType < 3) ? systemType : 0];
    const uint32_t rate = clock / (dacrate + 1);
    if (rate != l_state.inputRate)
    {
        AUDIO_LOG("DAC rate %u Hz (dacrate=%u)", static_cast<unsigned int>(rate), static_cast<unsigned int>(dacrate));
        update_stream(rate);
    }
}

void audio_AiLenChanged(void)
{
    if (!l_state.hasInfo)
    {
        return;
    }

    // ROM controlled values: clamp to RDRAM before touching memory
    const uint32_t length = *l_state.info.AI_LEN_REG & kAiLenMask;
    uint32_t address = *l_state.info.AI_DRAM_ADDR_REG & kAiAddrMask;
    if (length == 0 || address >= kRdramMaxSize)
    {
        return;
    }
    uint32_t bytes = length;
    if (bytes > kRdramMaxSize - address)
    {
        bytes = kRdramMaxSize - address;
    }
    bytes &= ~7u;

    push_buffer(l_state.info.RDRAM + address, bytes);
    raise_ai_interrupt();

    ++l_state.buffers;
    if (l_state.buffers % 300 == 0)
    {
        AUDIO_LOG("buffers=%u pushed=%llu dropped=%llu queued=%u", static_cast<unsigned int>(l_state.buffers),
                  static_cast<unsigned long long>(l_state.pushedBytes),
                  static_cast<unsigned long long>(l_state.droppedBytes),
                  static_cast<unsigned int>(l_state.device != 0 ? SDL_GetQueuedAudioSize(l_state.device) : 0));
    }
}

void audio_ProcessAList(void)
{
}

int audio_RomOpen(void)
{
    if (l_state.device != 0)
    {
        SDL_ClearQueuedAudio(l_state.device);
    }
    free_stream();
    l_state.inputRate = 0;
    return 1;
}

void audio_RomClosed(void)
{
    if (l_state.device != 0)
    {
        SDL_ClearQueuedAudio(l_state.device);
    }
    free_stream();
    l_state.inputRate = 0;
}

void audio_SetSpeedFactor(int percent)
{
    // the speed factor changes how fast samples arrive, the queue cap absorbs the difference
    l_state.speedPercent = percent;
}

void audio_VolumeUp(void)
{
    l_state.volume = l_state.volume + 10 > 100 ? 100 : l_state.volume + 10;
    l_state.mute = false;
}

void audio_VolumeDown(void)
{
    l_state.volume = l_state.volume - 10 < 0 ? 0 : l_state.volume - 10;
}

int audio_VolumeGetLevel(void)
{
    return l_state.volume;
}

void audio_VolumeSetLevel(int level)
{
    l_state.volume = level < 0 ? 0 : (level > 100 ? 100 : level);
}

void audio_VolumeMute(void)
{
    l_state.mute = !l_state.mute;
}

const char* audio_VolumeGetString(void)
{
    if (l_state.mute)
    {
        std::strcpy(l_state.volumeText, "mute");
    }
    else
    {
        std::snprintf(l_state.volumeText, sizeof(l_state.volumeText), "%d%%", l_state.volume);
    }
    return l_state.volumeText;
}

}  // namespace

AudioStats GetStats(void)
{
    AudioStats stats;
    stats.pushedBytes = l_state.pushedBytes;
    stats.droppedBytes = l_state.droppedBytes;
    stats.buffers = l_state.buffers;
    stats.queuedBytes = l_state.device != 0 ? SDL_GetQueuedAudioSize(l_state.device) : 0;
    stats.inputRate = l_state.inputRate;
    return stats;
}

}  // namespace wiiu_audio

#define WIIU_AUDIO_ENTRY(name) {#name, reinterpret_cast<wiiu_function>(&wiiu_audio::audio_##name)}

extern "C" const wiiu_symbol wiiu_rmg_audio_table[] = {
    WIIU_AUDIO_ENTRY(PluginStartup),
    WIIU_AUDIO_ENTRY(PluginShutdown),
    WIIU_AUDIO_ENTRY(PluginGetVersion),
    WIIU_AUDIO_ENTRY(AiDacrateChanged),
    WIIU_AUDIO_ENTRY(AiLenChanged),
    WIIU_AUDIO_ENTRY(InitiateAudio),
    WIIU_AUDIO_ENTRY(ProcessAList),
    WIIU_AUDIO_ENTRY(RomOpen),
    WIIU_AUDIO_ENTRY(RomClosed),
    WIIU_AUDIO_ENTRY(SetSpeedFactor),
    WIIU_AUDIO_ENTRY(VolumeUp),
    WIIU_AUDIO_ENTRY(VolumeDown),
    WIIU_AUDIO_ENTRY(VolumeGetLevel),
    WIIU_AUDIO_ENTRY(VolumeSetLevel),
    WIIU_AUDIO_ENTRY(VolumeMute),
    WIIU_AUDIO_ENTRY(VolumeGetString),
    {nullptr, nullptr},
};
