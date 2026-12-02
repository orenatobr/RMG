/* Test log mirror. The executables are linked with -Wl,--wrap=OSReport, so every OSReport call in the app and
 * in the static libraries lands here. The message still goes to the real OSReport (the Cemu log), and it is
 * also appended to /vol/external01/rmg/logs/last.log when that directory exists. The directory is only
 * created by Script/WiiU/cemu-run.sh, so normal users never get a log file written to their SD card.
 *
 * Why: the Cemu log is one shared file, another Cemu instance truncates it mid run, so Cemu's log cannot be
 * trusted to hold the output of our run. This file is ours alone. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include <coreinit/time.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <nsysnet/_socket.h>
#include <sys/socket.h>

extern void __real_OSReport(const char *format, ...);

#define RMG_LOG_DIR "/vol/external01/rmg/logs"
#define RMG_LOG_FILE RMG_LOG_DIR "/last.log"
#define RMG_LOG_MAX_LINE 1024
/* The SD card is not mounted yet during the first messages: retry only now and then instead of every call. */
#define RMG_LOG_RETRY_EVERY 64

static FILE *g_log_file;
static unsigned g_calls_since_try;
static OSTime g_start_time;

/* Out of band channel: every line is also sent over UDP to the host (127.0.0.1:RMG_LOG_UDP_PORT), where
 * Script/WiiU/cemu-run.sh listens. It does not depend on the SD card or on the shared Cemu log, so it survives
 * another Cemu truncating log.txt and a thread stuck inside the file system. Only used in test mode. */
#define RMG_LOG_UDP_PORT 47651

static int g_udp_socket = -1;
static int g_udp_state; /* 0 = not tried, 1 = ready, -1 = unavailable */
static struct sockaddr_in g_udp_target;

#define RMG_UDP_PENDING_LINES 48
#define RMG_UDP_PENDING_BYTES 240

static char g_pending[RMG_UDP_PENDING_LINES][RMG_UDP_PENDING_BYTES];
static int g_pending_length[RMG_UDP_PENDING_LINES];
static int g_pending_count;

static int rmg_udp_open(void)
{
    struct stat info;
    static OSTime first_call;
    static OSTime last_try;
    static int library_ready;
    const OSTime now = OSGetTime();

    if (g_udp_state == 1)
        return 1;
    if (first_call == 0)
        first_call = now;
    /* The network library is not usable right at process start, wait a little and then try about 4 times per
     * second. Early lines stay in the pending buffer meanwhile. */
    if (OSTicksToMilliseconds(now - first_call) < 500)
        return 0;
    if (last_try != 0 && OSTicksToMilliseconds(now - last_try) < 250)
        return 0;
    last_try = now;
    /* Test mode only: the SD log directory is created by cemu-run.sh. */
    if (stat(RMG_LOG_DIR, &info) != 0 || !S_ISDIR(info.st_mode))
        return 0;
    if (!library_ready) {
        socket_lib_init();
        library_ready = 1;
    }
    g_udp_socket = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_udp_socket < 0)
        return 0;
    memset(&g_udp_target, 0, sizeof(g_udp_target));
    g_udp_target.sin_family = AF_INET;
    g_udp_target.sin_port = htons(RMG_LOG_UDP_PORT);
    g_udp_target.sin_addr.s_addr = inet_addr("127.0.0.1");
    g_udp_state = 1;
    return 1;
}

static void rmg_udp_send(const char *line, int length)
{
    if (!rmg_udp_open()) {
        /* Not ready: keep the first lines and send them, in order, once the socket opens. */
        if (g_pending_count < RMG_UDP_PENDING_LINES) {
            int keep = length < RMG_UDP_PENDING_BYTES ? length : RMG_UDP_PENDING_BYTES;
            memcpy(g_pending[g_pending_count], line, (size_t)keep);
            g_pending_length[g_pending_count++] = keep;
        }
        return;
    }
    for (int i = 0; i < g_pending_count; ++i)
        sendto(g_udp_socket, g_pending[i], (size_t)g_pending_length[i], 0, (struct sockaddr *)&g_udp_target,
               sizeof(g_udp_target));
    g_pending_count = 0;
    sendto(g_udp_socket, line, (size_t)length, 0, (struct sockaddr *)&g_udp_target, sizeof(g_udp_target));
}

static void rmg_log_try_open(void)
{
    struct stat info;
    if (stat(RMG_LOG_DIR, &info) != 0 || !S_ISDIR(info.st_mode))
        return;
    g_log_file = fopen(RMG_LOG_FILE, "a");
}

void __wrap_OSReport(const char *format, ...)
{
    char line[RMG_LOG_MAX_LINE];
    va_list args;

    va_start(args, format);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length < 0)
        return;
    if ((size_t)length >= sizeof(line))
        length = (int)sizeof(line) - 1;

    __real_OSReport("%s", line);
    rmg_udp_send(line, length);

    if (g_log_file == NULL) {
        if (g_calls_since_try++ % RMG_LOG_RETRY_EVERY != 0)
            return;
        rmg_log_try_open();
        if (g_log_file == NULL)
            return;
    }
    /* Elapsed milliseconds since the first message, so long stalls and slow steps are visible in the log. */
    if (g_start_time == 0)
        g_start_time = OSGetTime();
    unsigned elapsed_ms = (unsigned)OSTicksToMilliseconds(OSGetTime() - g_start_time);
    fprintf(g_log_file, "[%4u.%03u] ", elapsed_ms / 1000u, elapsed_ms % 1000u);
    fwrite(line, 1, (size_t)length, g_log_file);
    fflush(g_log_file);
}

/* Same as OSReport but never touches the SD card. For diagnostics that must still work when the thread being
 * diagnosed is stuck inside the SD file system (a write from another thread would block behind it). */
void rmg_report_no_file(const char *format, ...)
{
    char line[RMG_LOG_MAX_LINE];
    va_list args;

    va_start(args, format);
    int length = vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    if (length < 0)
        return;
    if ((size_t)length >= sizeof(line))
        length = (int)sizeof(line) - 1;
    __real_OSReport("%s", line);
    rmg_udp_send(line, length);
}
