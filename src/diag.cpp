// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// One foreground owner, one bounded request. No ECU wait in HmiMain3D.
#include "app.hpp"
#include "stats_dtc_dict.hpp"
#include "../worker/wire.h"
#include <time.h>
#include <sys/resource.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
namespace ga {
namespace diag {
typedef unsigned char Byte;
namespace {
#include "cc_native.inc"
#ifdef __arm__
GA_STATIC_ASSERT(sizeof(bmw::Variant) == 4, variant_size);
GA_STATIC_ASSERT(sizeof(bmw::DataTableBase) == 8, table_size);
GA_STATIC_ASSERT(sizeof(bmw::Map<unsigned, bmw::Variant>) == 24, map_size);
#endif
const char *codes[] = {"DME", "EGS", "DSC", "BDC", "KOMBI", "HU"};
const char *names[] = {"发动机", "变速箱", "车身稳定", "车身控制", "组合仪表", "主机"};
struct Result {
    Byte status, mask, error;
    unsigned count, current, records[32];
    bool readable() const { return status == 1 && count > 0; }
};
struct Summary {
    Result results[6];
    bool enabled, failed, busy, saveError, readError;
    unsigned done;
};
Summary state;
unsigned token, cursor;
int fd = -1, pending = -1, used, selected = -1;
Millis sent, retry;
Byte response[RESPONSE];
bool modified, opening, savePending, enteredDetail;
Millis lostAt = -1;
Millis retrySaveAt;
unsigned saveAttempts;

#define TRACE6(...) rec().event(16, monoMs(), __VA_ARGS__)
void closeChannel() {
    if (fd >= 0) {
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
    fd = pending = -1;
    used = 0;
}
void disconnect() {
    closeChannel();
    cursor = 0;
    g_state.shift = Shift();
    retry = 0;
    memset(g_state.valid, 0, sizeof g_state.valid);
}
void resetScan() {
    memset(state.results, 0, sizeof state.results);
    state.done = 0;
    state.busy = state.failed = false;
    modified = true;
    opening = false;
    selected = -1;
    enteredDetail = false;
    lostAt = -1;
}
bool skipTable, skipService;
void cancelService();
void serviceLinkLost();
void fail(Millis now) {
    TRACE6("link op=%d", pending);
    // A failed transfer cancels permission to write, not a still-fresh display.
    serviceLinkLost();
    disconnect();
    retry = now + 1000;
    if (state.busy) {
        resetScan();
        state.failed = true;
    }
}
struct Table {
    bmw::Map<unsigned, bmw::Variant> cols[4];
    void cell(unsigned row, unsigned col, const char *s) {
        unsigned short u[160];
        utf8ToUtf16(s, u, 160);
        bmw::Variant v(new bmw::WStringContainer(u));
        cols[col][row] = v;
    }
    void send(bmw::PluginApp *app, unsigned id, int width) {
        bmw::DataTableBase t(cols, width);
        app->updateModel(id, t);
        t.clear();
    }
};
void summary(bmw::PluginApp *app, const Summary &s) {
    char t[48];
    snprintf(t, sizeof t, "检查中 %u/6", s.done);
    sinkSetData(app, 101,
                !s.enabled    ? "采集暂停"
                : s.busy      ? t
                : s.failed    ? "失败重试"
                : s.done == 6 ? "重新检查"
                              : "手动检查");
    sinkSetData(app, 102,
                s.readError   ? "诊断采集（读取失败）"
                : s.saveError ? "诊断采集（保存失败）"
                              : "诊断采集");
    app->updateModel(104, s.enabled);
    Table list;
    const char *titles[] = {"模块", "当前", "历史", ""};
    for (unsigned j = 0; j < 4; j++)
        list.cell(0, j, titles[j]);
    for (unsigned i = 0; i < 6; i++) {
        const Result &r = s.results[i];
        char cur[12] = "-", old[12] = "-";
        if (r.status == 1 && (!r.count || (r.mask & 1))) {
            snprintf(cur, sizeof cur, "%u", r.current);
            snprintf(old, sizeof old, "%u", r.count - r.current);
        }
        if (r.status == 3 && r.error == SCAN_UNCERTAIN)
            strcpy(cur, "未决");
        static const char *const labels[] = {"发动机", "变速箱", "稳定", "车身", "仪表", "主机"};
        list.cell(i + 1, 0, labels[i]);
        list.cell(i + 1, 1, cur);
        list.cell(i + 1, 2, old);
        list.cell(i + 1, 3, !s.busy && s.done == 6 && r.readable() ? "›" : "");
    }
    list.send(app, 105, 4);
}
void show(bmw::PluginApp *app, unsigned index, const Result &r) {
    Table list;
    char t[128];
    snprintf(t, sizeof t, "%s  %s故障详情", codes[index], names[index]);
    if (r.count > 32)
        snprintf(t + strlen(t), sizeof(t) - strlen(t), "  共 %u 条，显示 32 条", r.count);
    sinkSetData(app, 103, t);
    for (unsigned i = 0; i < r.count && i < 32; i++) {
        unsigned code = r.records[i] >> 8, flags = r.records[i] & 255;
        const char *desc = mstats::lookupDtcCn(code);
        snprintf(t, sizeof t, "%06X", code);
        list.cell(i, 0, t);
        const char *when = (r.mask & 1) ? ((flags & 1) ? "当前" : "历史") : "-";
        const char *what = (r.mask & flags & 128) ? "亮灯确认"
                           : (r.mask & 8)         ? ((flags & 8) ? "已确认" : "未确认")
                                                  : "-";
        snprintf(t, sizeof t, "%s · %s", when, what);
        list.cell(i, 1, t);
        list.cell(i, 2, desc ? desc : "-");
    }
    list.send(app, 106, 3);
    app->triggerEvent(96);
}
#include "service_ui.inc"
bool connectWorker() {
    fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0 || fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0)
        return false;
#ifdef SO_NOSIGPIPE
    int yes = 1;
    if (setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes) < 0)
        return false;
#endif
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(CC_SOCKET) >= sizeof a.sun_path)
        return false;
    strcpy(a.sun_path, CC_SOCKET);
    return connect(fd, (struct sockaddr *)&a, sizeof a) == 0;
}
bool acceptReply() {
    if (memcmp(response, "CC\2", 3) || response[3] != pending || get32(response + 4) != token)
        return false;
    const Byte *p = response + 8;
    if (pending >= 13 && pending <= 16 && (rec().mask & (pending == 13 ? 2 : 4))) {
        char hex[175] = {};
        for (int i = 0; i < p[0] && i < 87; i++)
            snprintf(hex + 2 * i, 3, "%02x", p[4 + i]);
        rec().event(pending == 13 ? 2 : 4, monoMs(), "Q %u %d %lld %u %u %s", token, pending,
                    (long long)sent, p[0], p[1], hex);
    }
    if (pending < 13) {
        if (p[0] > 1)
            return false;
        bool good = p[0] == 1;
        if (pending == 12) {
            int x = good && double(monoMs()) - sent <= 1200 ? int32_t(get32(p + 4)) / 10000 : 0;
            g_state.shift.read(sent, x);
            rec().event(1, monoMs(), "G %u %lld %d %d %d %d %u %u %d %d %d", token, (long long)sent, p[8],
                        p[9], p[10], p[11], get32(p + 12), get32(p + 16), x, g_state.shift.count,
                        g_state.shift.held);
            parkAt = x == 3 ? sent : 0;
            if (stage && x != 3)
                stage = 0;
        }
        if (pending == 6 || pending == 7 || pending == 10) {
            static int last[11];
            static Millis missing[11];
            int why = p[1];
            if (why != last[pending]) {
                if (!last[pending])
                    missing[pending] = sent;
                TRACE6("trim op=%d reason=%d status=%u elapsed=%.0f", pending, why, p[2],
                       double(monoMs()) - missing[pending]);
                last[pending] = why;
            }
        }
        g_state.valid[pending] = good;
        g_state.extra[pending] = int32_t(get32(p + 4)) / 10000.;
        g_state.sampled[pending] = sent;
    } else if (pending < 17) {
        static const int lengths[] = {87, 11, 4, 7};
        static const int ids[] = {0x4205, 0xd10d, 0xd114, 0x48c8};
        int i = pending - 13;
        if (p[0] && (p[0] != lengths[i] || p[4] != 98 || p[5] * 256 + p[6] != ids[i]))
            return false;
        serviceReply(pending, p, monoMs());
    } else {
        if (state.busy && pending == 20 && !state.done && p[0] == REVALIDATE_SCAN) {
            // pump() has already checked focus, user intent and the token.
            // Reissue only the first request, without advancing the table.
            pending = -1;
            used = 0;
            return true;
        }
        if (!state.busy || pending != 20 + int(state.done) || state.done >= 6 || p[0] < 1 || p[0] > 3)
            return false;
        Result &r = state.results[state.done];
        r.status = p[0];
        r.mask = p[1];
        r.error = p[2];
        if (r.status == 1) {
            r.count = get32(p + 4);
            r.current = get32(p + 8);
            if (r.current > r.count || r.count > 1023)
                return false;
            for (unsigned j = 0; j < 32; j++)
                r.records[j] = get32(p + 12 + j * 4);
        }
        state.done++;
        modified = true;
        if (state.done == 6) {
            disconnect();
        }
    }
    pending = -1;
    used = 0;
    return true;
}
void pump(Millis now) {
    if (!state.enabled || (retry && now < retry))
        return;
    retry = 0;
    int page = g_state.visible;
    if (page != 0 && page != 1 && page != 4 && page != 3 && page != 7 && page != 8 &&
        !(page == overview && state.busy))
        return;
    if (pending >= 0) {
        int n = recv(fd, response + used, sizeof response - used, MSG_DONTWAIT);
        if (now < sent || double(now) - sent > (pending >= 20 ? 9500 : 4200) || n == 0 ||
            (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
            fail(now);
            return;
        }
        if (n <= 0 || (used += n) < RESPONSE)
            return;
        if (!acceptReply()) {
            fail(now);
            return;
        }
        if (fd < 0)
            return;
    }
    if ((page == 3 && skipTable) || ((page == 7 || page == 8) && skipService))
        return;
    int special = -1;
    if (page == 3 || page == 7 || page == 8) {
        special = serviceOp(page, now);
        if (special < 0) {
            // Worker expires idle clients after 2 s. Never keep an idle descriptor
            // across the 10/15/30 s poll intervals. No extra keepalive requests.
            closeChannel();
            return;
        }
    }
    if (fd < 0 && !connectWorker()) {
        fail(now);
        return;
    }
    static const int home[] = {12, 0, 12, 1}, warm[] = {2, 3, 4, 11, 5};
    int op = special >= 0 ? special
             : page == 0  ? home[cursor++ % 4]
             : page == 1  ? warm[cursor++ % (g_state.warm.hot ? 5 : 4)]
             : page == 4  ? 6 + int(cursor++ % 5)
                          : 20 + int(state.done);
    Byte req[REQUEST] = {'C', 'C', 2, (Byte)op};
    if (!++token)
        ++token;
    put32(req + 4, token);
    put32(req + 8, REQUEST);
    put32(req + 12, (unsigned)now);
    int flags = MSG_DONTWAIT;
#ifdef MSG_NOSIGNAL
    flags |= MSG_NOSIGNAL;
#endif
    if (send(fd, req, sizeof req, flags) != sizeof req) {
        fail(now);
        return;
    }
    pending = op;
    sent = now;
}
template <int id> bool action(void *run, const bmw::Parcel &parcel) {
    MutexLock lock(g_dataMutex);
    if (id >= 34) {
        if (!run || run != activeRun || writing)
            return true;
        Millis t = monoMs();
        if (id == 34 && g_state.visible == 7 && state.enabled && !skipService && base.gen && !stage) {
            disconnect();
            memset(due, 0, sizeof due);
            parkAt = kmAt = hoursAt = pairAt = 0;
            motion = g_state.motion;
            stage = 1;
            expires = t + 12000;
            failedSave = false;
        } else if (g_state.visible == 8 && stage == 2) {
            stage = id == 36 && parked(t) && t <= expires ? 3 : 0;
        }
        return true;
    }
    if (!run || run != activeRun || g_state.visible != overview || opening)
        return true;
    if (id == 30 && state.enabled && !state.busy) {
        resetScan();
        state.busy = true;
    } else if (id == 32) {
        disconnect();
        resetScan();
        state.enabled = !state.enabled;
        cancelService();
        g_state.history.valid = false;
        TRACE6("enabled=%d", state.enabled);
        state.readError = false;
        savePending = true;
        saveAttempts = 0;
    } else if (id == 31 && !state.busy && state.done == 6) {
        int row = -1;
        parcel.readInt32(row);
        if (row >= 1 && row <= 6 && state.results[row - 1].readable()) {
            selected = row - 1;
            opening = true;
        }
    }
    return true;
}
template <int page> bool nativeFocus(void *run, const bmw::Parcel &parcel) {
    bool active = false;
    if (!parcel.readBool(active))
        active = false;
    MutexLock lock(g_dataMutex);
    if (!run || run != activeRun)
        return true;
    if (active)
        focus(page);
    else if (g_state.visible == page)
        focus(kVisOther);
    return true;
}
} // namespace
void outside() {
    // A late title must never select a state or abort a focused scan.
    if (g_state.visible < 0) {
        g_state.visible = kVisOther;
        resetScan();
    } else if (g_state.visible == detail) {
        // Do not restore a previous scan after an intervening external context.
        resetScan();
    }
}
void focus(int page) {
    int old = g_state.visible;
    if (page == old)
        return;
    disconnect();
    Millis now = monoMs();
    bool transition = lostAt < 0 || (now >= lostAt && now - lostAt <= 350);
    if (page == detail && selected >= 0 && transition) {
        enteredDetail = true;
        lostAt = -1;
    } else if (page == overview && selected >= 0 && enteredDetail && lostAt >= 0 && transition) {
        // Probable BACK after detail lost focus. Leave model 105 untouched to retain selection.
        selected = -1;
        enteredDetail = false;
        lostAt = -1;
    } else if (page < 0 && selected >= 0 && (old == detail || old == overview)) {
        lostAt = now;
    } else
        resetScan();
    memset(previous, 0, sizeof previous);
    memset(due, 0, sizeof due);
    pairAt = 0;
    jumpTo = 0;
    if (page != 8 && page >= 0)
        stage = 0;
    if (page == 8 && stage != 2)
        stage = 0;
    if (old == 8)
        stage = 0;
    if (page == 8)
        parkAt = 0;
    if (page == 7)
        parkAt = 0;
    TRACE6("focus=%d", page);
    g_state.visible = page;
}
void init() {
    skipTable = fileExists(GAUGE_DATA_DIR "/history.off");
    skipService = fileExists(GAUGE_DATA_DIR "/service.off");
    base = loadBase();
    kmAt = hoursAt = parkAt = pairAt = 0;
    stage = jumpTo = 0;
    failedSave = writing = false;
    MutexLock lock(g_dataMutex);
    disconnect();
    resetScan();
    FILE *f = fopen(kSettingsFile, "r");
    state.enabled = !f && errno == ENOENT;
    state.readError = !f && !state.enabled;
    if (f) {
        unsigned char raw[3];
        size_t len = fread(raw, 1, sizeof raw, f);
        bool good = !ferror(f) && len == 2 && raw[1] == '\n' && (raw[0] == '0' || raw[0] == '1');
        state.enabled = good && raw[0] == '1';
        state.readError = !good;
        fclose(f);
    }
    saveAttempts = 0;
    savePending = state.saveError = fileExists(kPausePending);
    if (savePending)
        state.enabled = false;
}
void stop() {
    bool write, enabled;
    {
        MutexLock lock(g_dataMutex);
        rec().stop();
        activeRun = NULL;
        disconnect();
        resetScan();
        write = savePending;
        enabled = state.enabled;
        savePending = false;
        g_state.visible = kVisOther;
    }
    if (write && !saveSwitch(enabled))
        elog("switch persistence failed on exit");
}
void bind(bmw::PluginApp *app, void *run) {
    typedef bool (*Handler)(void *, const bmw::Parcel &);
    const Handler actions[] = {action<30>, action<31>, action<32>, action<34>, action<35>, action<36>};
    const Handler focuses[] = {nativeFocus<0>,      nativeFocus<1>, nativeFocus<2>,
                               nativeFocus<3>,      nativeFocus<4>, nativeFocus<overview>,
                               nativeFocus<detail>, nativeFocus<7>, nativeFocus<8>};
    const int ids[] = {10, 15, 16, 17, 18, 23, 24, 25, 26};
    bmw::ActionDelegate d = {run, NULL};
    for (int i = 0; i < 6; i++) {
        d.stub = actions[i];
        app->addHandler(30 + i + (i >= 3), d);
    }
    for (int i = 0; i < 9; i++) {
        d.stub = focuses[i];
        app->addHandler(ids[i], 1, d);
    }
}
bool allowRefresh() {
    return state.enabled && !state.busy;
}
void tick(bmw::PluginApp *app) {
    bool write, enabled;
    {
        MutexLock lock(g_dataMutex);
        write = savePending && saveAttempts < 4 && (!saveAttempts || monoMs() >= retrySaveAt);
        enabled = state.enabled;
        if (write)
            savePending = false;
    }
    if (write) {
        bool ok = saveSwitch(enabled);
        MutexLock lock(g_dataMutex);
        if (!savePending) {
            state.saveError = !ok;
            if (ok)
                state.readError = false;
            else {
                retrySaveAt = monoMs() + (1000L << saveAttempts++);
                savePending = true; // also retry once on finalization
                elog("settings save failed, attempt %u", saveAttempts);
            }
        }
        modified = true;
    }
    rec().pollLease(monoMs(), &g_dataMutex);
    static Millis lastUsage;
    bool usage;
    {
        MutexLock lock(g_dataMutex);
        usage = (rec().mask & 16) != 0;
    }
    if (usage && monoMs() - lastUsage >= 5000) {
        struct rusage u;
        lastUsage = monoMs();
        if (!getrusage(RUSAGE_SELF, &u)) {
            MutexLock lock(g_dataMutex);
            rec().event(16, lastUsage, "U %ld %ld %ld %ld %ld", long(u.ru_maxrss), long(u.ru_utime.tv_sec),
                        long(u.ru_utime.tv_usec), long(u.ru_stime.tv_sec), long(u.ru_stime.tv_usec));
        }
    }
    Summary snap;
    int jump = -1;
    bool update = false;
    {
        MutexLock lock(g_dataMutex);
        if (lostAt >= 0 && monoMs() - lostAt > 350)
            resetScan();
        if (state.busy && state.done == 6) {
            state.busy = false;
            modified = true;
        }
        {
            for (int i = 6; i <= 10; i++)
                if ((i == 6 || i == 7 || i == 10) && g_state.valid[i] &&
                    double(monoMs()) - g_state.sampled[i] > 3000) {
                    TRACE6("trim op=%d expired", i);
                    g_state.valid[i] = false;
                }
        }
        pump(monoMs());
        if (g_state.visible == overview) {
            if (opening) {
                jump = selected;
                opening = false;
            }
            if (modified) {
                modified = false;
                update = true;
            }
            if (update || jump >= 0)
                snap = state;
        }
    }
    refreshService(app);
    if (update)
        summary(app, snap);
    if (jump >= 0)
        show(app, jump, snap.results[jump]);
}
} // namespace diag
} // namespace ga
