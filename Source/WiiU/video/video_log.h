/* OSReport based logging for the Wii U video code. OSReport is the only output channel that reaches the
 * Cemu log and the console; stdio is not used. */
#ifndef RMG_WIIU_VIDEO_LOG_H
#define RMG_WIIU_VIDEO_LOG_H

#include <coreinit/debug.h>

#define WIIU_VIDEO_LOG(fmt, ...) OSReport("[video] " fmt "\n", ##__VA_ARGS__)

#endif /* RMG_WIIU_VIDEO_LOG_H */
