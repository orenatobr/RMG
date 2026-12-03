// Test-only watchdog: when the main thread stops making progress it logs the main thread's call stack.
#ifndef RMG_WIIU_APP_WATCHDOG_HPP
#define RMG_WIIU_APP_WATCHDOG_HPP

namespace wiiu_app {

/**
 * Stall detector for tests. A helper thread checks a progress counter; when it does not change for
 * kStallSeconds the watched thread is suspended and its PC, LR and the return addresses found along the
 * stack back chain are written to the log (resolve them with powerpc-eabi-addr2line on the .elf).
 * It only starts when the test log directory exists on the SD card, normal users never run it.
 */
namespace watchdog {

constexpr unsigned kStallSeconds = 10;

/** Starts the helper thread for the calling thread. Does nothing outside test mode. */
void start();

/** Reports progress. Cheap, call it once per frame from the thread being watched. */
void kick();

}  // namespace watchdog
}  // namespace wiiu_app

#endif  // RMG_WIIU_APP_WATCHDOG_HPP
