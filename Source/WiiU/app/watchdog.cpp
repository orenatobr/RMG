#include "app/watchdog.hpp"

#include <coreinit/debug.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <pthread.h>
#include <sys/stat.h>

#include <cstdint>

extern "C" void rmg_report_no_file(const char *format, ...);

namespace wiiu_app {
namespace watchdog {

namespace {

constexpr const char *kTestLogDirectory = "/vol/external01/rmg/logs";
constexpr std::size_t kStackSize = 32 * 1024;
constexpr int kMaxFrames = 24;

volatile unsigned g_progress = 0;
OSThread *g_watched = nullptr;
pthread_t g_thread;

// Reads a word from the watched thread's stack, rejecting addresses outside user memory so a
// corrupt back chain can never make the watchdog itself fault.
bool readWord(uint32_t address, uint32_t *out) {
    // User memory on the Wii U: code from 0x02000000, data and heaps up to 0x50000000.
    if (address < 0x02000000u || address >= 0x50000000u || (address & 3u) != 0)
        return false;
    *out = *reinterpret_cast<const uint32_t *>(address);
    return true;
}

void dumpStack(const char *why) {
    // Keep the thread suspended only while copying plain memory. Logging while it is suspended can deadlock,
    // because the suspended thread may hold a lock that OSReport or the SD card file system needs.
    uint32_t pc = 0;
    uint32_t lr = 0;
    uint32_t sp = 0;
    uint32_t frames[kMaxFrames];
    int count = 0;

    OSSuspendThread(g_watched);
    // Suspending a thread that runs on another core is asynchronous: wait until it really stopped, otherwise
    // the saved context is stale.
    for (int wait = 0; wait < 200 && !OSIsThreadSuspended(g_watched); ++wait)
        OSSleepTicks(OSMillisecondsToTicks(1));
    pc = g_watched->context.srr0;
    lr = g_watched->context.lr;
    sp = g_watched->context.gpr[1];
    // PowerPC EABI frames: [sp] is the caller's sp, [sp + 4] is the return address into the caller.
    uint32_t walk = sp;
    while (count < kMaxFrames) {
        uint32_t next = 0;
        uint32_t ret = 0;
        if (!readWord(walk, &next) || !readWord(next + 4, &ret) || next <= walk)
            break;
        frames[count++] = ret;
        walk = next;
    }
    OSResumeThread(g_watched);

    rmg_report_no_file("[watchdog] %s: pc=%08x lr=%08x sp=%08x\n", why, pc, lr, sp);
    for (int i = 0; i < count; ++i)
        rmg_report_no_file("[watchdog] frame %2d ret=%08x\n", i, frames[i]);
}

// pthread, not a raw OSThread: the C library keeps per thread state (reent) that stdio needs, so logging from a
// raw OSThread can fault.
void *threadMain(void *) {
    unsigned last = g_progress;
    unsigned stalledFor = 0;
    for (;;) {
        OSSleepTicks(OSSecondsToTicks(1));
        if (g_progress != last) {
            last = g_progress;
            stalledFor = 0;
            continue;
        }
        ++stalledFor;
        // After kStallSeconds dump a sample every 2 seconds for a while: a loop shows a moving pc and lr, a
        // blocked thread shows the same ones every time.
        if (stalledFor >= kStallSeconds && stalledFor < kStallSeconds + 12 && (stalledFor - kStallSeconds) % 2 == 0)
            dumpStack("main thread has not made progress");
    }
    return nullptr;
}

}  // namespace

void start() {
    struct stat info;
    if (stat(kTestLogDirectory, &info) != 0 || !S_ISDIR(info.st_mode))
        return;
    g_watched = OSGetCurrentThread();
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setstacksize(&attributes, kStackSize);
    if (pthread_create(&g_thread, &attributes, threadMain, nullptr) != 0)
        OSReport("[watchdog] cannot start the watchdog thread\n");
    pthread_attr_destroy(&attributes);
}

void kick() {
    g_progress = g_progress + 1;
}

}  // namespace watchdog
}  // namespace wiiu_app
