#include "millis.hpp"
#pragma once
#include <pthread.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#ifndef CC_TRACE
#define CC_TRACE "/run/cc7"
#endif
namespace ga {
// The lease is read outside the application mutex. Event producers share the data lock.
struct Recorder {
    unsigned session, mask, seq, drops;
    Millis checked;
    int fd;
    void finish(Millis t) {
        if(session)event(mask,t,"END");
        stop();
    }
    void stop() {
        if (session)
            close(fd);
        session = mask = seq = drops = 0;
    }
    void pollLease(Millis t, pthread_mutex_t *mutex = NULL) {

        if (checked && t >= checked && double(t) - checked < 1000)
            return;
        checked = t;
        unsigned a[4] = {};
        int f = open(CC_TRACE ".lease", O_RDONLY | O_NONBLOCK | O_NOFOLLOW);
        if (f >= 0) {
            if (read(f, a, sizeof a) != sizeof a)
                a[0] = 0;
            close(f);
        }
        struct Guard {
            pthread_mutex_t *m;
            explicit Guard(pthread_mutex_t *p) : m(p) {
                if (m)
                    pthread_mutex_lock(m);
            }
            ~Guard() {
                if (m)
                    pthread_mutex_unlock(m);
            }
        } guard(mutex);
        if (!a[1] || a[0] != 7001 || unsigned(t) - a[3] > 4500) {
            stop();
            return;
        }
        if (!a[2]) {
            if(session==a[1])finish(t);
            return;
        }
        if (session == a[1])
            return;
        stop();
        fd = socket(AF_UNIX, SOCK_DGRAM, 0);
        if (fd < 0)
            return;
        if (fcntl(fd, F_SETFD, FD_CLOEXEC) < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0) {
            close(fd);
            return;
        }
        session = a[1];
        mask = a[2];
    }
    void event(unsigned kind, Millis t, const char *fmt, ...) {
        if (!(mask & kind))
            return;
        char buf[512] = {};
        int n = snprintf(buf, 100, "CC7 %u %u %u %lld %u ", session, ++seq, drops, (long long)t, kind);
        va_list args;
        va_start(args, fmt);
        int len = vsnprintf(buf + n, sizeof buf - n, fmt, args);
        va_end(args);
        sockaddr_un a = {};
        a.sun_family = AF_UNIX;
        strcpy(a.sun_path, CC_TRACE ".sock");
        if (len < 0 || len + n >= 512 ||
            sendto(fd, buf, sizeof buf, MSG_DONTWAIT, (sockaddr *)&a, sizeof a) != sizeof buf)
            ++drops;
    }
};
inline Recorder &rec() {
    static Recorder r;
    return r;
}
} // namespace ga
