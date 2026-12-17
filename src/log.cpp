// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Bounded local log only.
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNX__
#include <sys/slog.h>
#include <sys/slogcodes.h>
#endif
#include "app.hpp"

namespace ga {
namespace {

pthread_mutex_t g_logMutex = PTHREAD_MUTEX_INITIALIZER;
void appendTo(const char* path, const char* line, int n, int flags) {
    int fd = open(path, O_WRONLY | O_APPEND | flags, 0644);
    if (fd < 0) return;
    ssize_t w = write(fd, line, (size_t)n);
    (void)w;
    close(fd);
}

} // namespace

bool fileExists(const char* p) {
    struct stat st;
    return stat(p, &st) == 0;
}

long monoSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec;
}

Millis monoMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return Millis(ts.tv_sec)*1000+ts.tv_nsec/1000000;
}

void elog(const char* fmt, ...) {
    char msg[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    char line[400];
    int n = snprintf(line, sizeof(line), "[%5ld.%03ld] [CooperChen] %s\n", (long)ts.tv_sec,
                     (long)(ts.tv_nsec / 1000000), msg);
    if (n < 0) return;
    if (n >= (int)sizeof(line)) n = (int)sizeof(line) - 1;


#ifdef GAUGE_ENTRYNAV2
    {   // EntryEVO has no slog: a bounded log on the data partition, always on (read it over SSH).
        MutexLock lock(g_logMutex);
        struct stat st;
        if (stat(kAppLog, &st) == 0 && (long)st.st_size > kAppLogMaxBytes) rename(kAppLog, kAppLogOld);
        appendTo(kAppLog, line, n, O_CREAT);
    }
#endif
#ifdef __QNX__
    slogf(_SLOG_SETCODE(0x4e47, 1), _SLOG_INFO, "[CooperChen] %s", msg);
#elif !defined(__arm__)
    fputs(line, stderr);                                  // host tests
#endif
}

} // namespace ga
