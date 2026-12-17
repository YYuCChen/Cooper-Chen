// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// JCW: one complete PNG for the selected raImageModel, no frame packs.
#include <math.h>
#include <string.h>
#include <strings.h>
#include "app.hpp"
#include "jcw_draw.hpp"
#include "jcw_png.hpp"

namespace ga {
namespace {
unsigned char rgb[jcw::row * jcw::height], png[jcw::maxPng];
jcw::Encoder g_encoder;
jcw::View shown[5];
bool valid[5];

Millis lastFallbackMs;
Millis lastWarmupMs;

pthread_mutex_t drawMutex = PTHREAD_MUTEX_INITIALIZER;
void field(jcw::View &v, int i, bool ok, double x) {
    if (ok) {
        v.ok[i] = true;
        v.v[i] = x;
    }
}

double snap(double x, double step) {
    if (step <= 0.0)
        return x;
    double q = x / step;
    double r = q >= 0.0 ? floor(q + 0.5) : -floor(-q + 0.5);
    return r * step;
}

double fieldStep(int i) {
    if (i == 37) return .01;
    if (i == 3 || (i >= 8 && i <= 13) || i == 23 || i == 33)
        return .01;
    if (i == 1 || i == 31 || i == 6 || i == 22 || i == 20 || i == 29 || i == 30)
        return 0;
    return (i == 7 || i == 17 || i == 18 || i == 26 || i == 32) ? .1 : 1;
}
void quantizeView(jcw::View &q, const jcw::View &v) {
    memset(&q, 0, sizeof(q));
    for (int i = 0; i < 46; ++i) {
        if (v.ok[i]) {
            q.ok[i] = true;
            q.v[i] = snap(v.v[i], fieldStep(i));
        }
    }
    for (int i = 0; i < 20; ++i) {
        if (v.historyOk[i]) {
            q.historyOk[i] = true;
            q.history[i] = v.history[i];
        }
    }
}

// driving.brakeContact on EntryNav2 F56/F40 is a coarse switch/contact byte (0=off, light press jumps to
// 16/20/23; 32 seen transiently). Scale stationary contact against >=100 so a light tap does not slam the
// arc near full; while moving, modulate active braking smoothly with real longitudinal deceleration (0.08
// floor, 0.85g = full).
double brakeFraction(const eng::Metrics &m, double brakeFull, Millis now) {
    if (!m.hasBrake || m.brake <= 0)
        return 0.0;
    const double rawFull = brakeFull > 100.0 ? brakeFull : 100.0;
    double rawFrac = m.brake / rawFull;
    if (rawFrac > 1.0)
        rawFrac = 1.0;
    const bool hasLonNow = m.hasLon || (m.hasLonFromSpeed && now - m.diffAtMs <= 2000);
    const bool moving = m.hasSpeed && m.speed >= 3.0;
    if (moving && hasLonNow) {
        double decel = -m.lonG();
        if (decel < 0.0)
            decel = 0.0;
        double gFrac = 0.08 + 0.92 * (decel >= 0.85 ? 1.0 : decel / 0.85);
        return (m.brake > 32.0 && rawFrac > gFrac) ? rawFrac : gFrac;
    }
    return rawFrac;
}

void snapshot(jcw::View &v, int page, Millis now) {
    const AppState &g = g_state;
    const eng::Metrics &m = g.metrics;
    const bool speedUncertain =
        m.hasSpeed && (now < m.speedAtMs || double(now) - m.speedAtMs > 3000);
    if (page == 0 || page == 1) {
        field(v, 0, m.hasCoolant, m.coolant);
        field(v, 1, m.hasOil && (!g.warm.running || g.warm.hasStartOil), m.oil);
        field(v, 5, m.hasRpm && m.rpmAtMs >= 0 && now >= m.rpmAtMs && double(now) - m.rpmAtMs <= 3000,
              m.rpm);
    }
    if (page == 0) {
        int gear=g.shift.show(now,m.hasGear?m.gear:0,m.gearAtMs);
        field(v,4,gear>0,gear);
        field(v, 28, m.hasSpeed && !speedUncertain, m.speed);
        field(v, 40, m.hasTempInt, m.tempInt);
        field(v, 41, m.hasEvaporator, m.evaporator);
    } else if (page == 1) {
        double mins = 0;
        field(v, 14, true, g.warm.hot);
        field(v, 15, m.hasOil && g.warm.hasStartOil, g.warm.progress(m) * 100);
        bool est = g.warm.hasStartOil && g.warm.minutesLeft(m, now, &mins);
        field(v, 16, est, ceil(mins));
    } else if (page == 2) {
        field(v, 2, m.hasPedal, m.pedal);
        field(v, 3, m.hasBrake, brakeFraction(m, g.brakeFull, now));
        field(v, 38, m.hasSteer, -m.steer);
        const bool stoppedStale = m.hasSpeed && !speedUncertain && m.speed == 0 &&
                                  double(now) - g.lastAccelMs > 3000;
        field(v, 8, m.hasLatG() && !stoppedStale, m.latG());
        field(v, 9, !stoppedStale && (m.hasLon || (m.hasLonFromSpeed && now - m.diffAtMs <= 2000)), m.lonG());
        const int dir[] = {eng::kGBrake, eng::kGLeft, eng::kGAccel, eng::kGRight};
        for (int i = 0; i < 4; i++)
            field(v, 10 + i, g.gmax.has[dir[i]], g.gmax.v[dir[i]]);
    } else if (page == 3) {
        const eng::Trip &t = g.trip;
        bool movingData=t.hasSpeed && !t.holding;
        field(v,36,g.volume.partial,1);
        field(v,34,(t.estimated || !t.distanceOK) && movingData,1);
        field(v, 20, m.hasFuel, m.fuel);
        field(v, 21, movingData && t.elapsed > 0, t.elapsed > 0 ? t.km * 3600000 / t.elapsed : 0);
        field(v,22,m.hasAvgConsumption,m.avgConsumption);
        field(v,23,g.cal.factor>0 && (g.volume.seen || g.volume.steps>0),g.volume.steps*g.cal.factor);
        field(v, 26, movingData, t.km);
        field(v, 27, movingData, floor(t.elapsed / 60000));
        if(g.history.valid && now>=g.history.at && double(now)-g.history.at<=120000)
            for(int j=0;j<16;++j){v.historyOk[j]=true;v.history[j]=g.history.bars[j]*.1;}
    }
    if (g.visible == page) {
        static const int slots[] = {6, 7, 17, 18, 19, 24, 29, 30, 31, 32, 33, 25};
        for (int i = 0; i < 12; i++)
            if (g.valid[i] && now >= g.sampled[i] && double(now) - g.sampled[i] <= (i < 2 ? 1200 : 3000))
                field(v, slots[i], true, i == 4 ? floor(g.extra[i] / 60) : g.extra[i]);
    }
}
} // namespace

int renderScreen(const FrameSink &sink, int page, RenderMode mode) {
    if (page < 0 || page > 4)
        return 0;
    MutexLock serial(drawMutex);
    jcw::View v;
    memset(&v, 0, sizeof(v));
    Millis now = monoMs();
    {
        MutexLock lock(g_dataMutex);
        snapshot(v, page, now);
    }
    jcw::View q;
    quantizeView(q, v);

    bool changed = !valid[page] || memcmp(&q, &shown[page], sizeof(q)) != 0;
    if (mode == kOnlyChanged && !changed)
        return 0;
    const int ids[] = {10, 15, 16, 17, 18};
    jcw::draw(ids[page], v, rgb);
    unsigned n = g_encoder.encode(rgb, png);
    if (!n || !sink.send(sink.ctx, 99 + 1000 * page, png, n))
        return 0;
    {
        MutexLock lock(g_dataMutex);
        rec().event(8,monoMs(),"F %lld %d %d %.1f %.5f %.3f %d %d %u",(long long)now,page,int(v.v[4]),v.ok[22]?v.v[22]:-1,v.ok[23]?v.v[23]:-1,v.v[26],v.ok[36],v.historyOk[0],n);
        rec().event(16,monoMs(),"T %d %u %lld",page,n,(long long)(monoMs()-now));
    }
    shown[page] = q;
    valid[page] = true;
    return 1;
}
void renderVisible(const FrameSink &sink) {
    int page;
    Millis subAtMs;
    int graphicSeen;
    {
        MutexLock lock(g_dataMutex);
        page = g_state.visible;
        subAtMs = g_state.subscribedAtMs;
        graphicSeen = g_state.seen[eng::kGraphic];
    }
    if (page >= overview)
        return;
    if (page >= 0 && page <= 4) {
        renderScreen(sink, page, kOnlyChanged);
        return;
    }
    Millis now = monoMs();
    // Stagger one-time initial placeholder render for secondary pages (1..3) after boot settles,
    // so native hmiAction transitions never open a blank state without spiking boot CPU.
    if (subAtMs >= 0 && now - subAtMs >= 5000 && (lastWarmupMs < 0 || now - lastWarmupMs >= 2000)) {
        int nextInit = -1;
        {
            MutexLock serial(drawMutex);
            for (int p = 1; p < 5; ++p) {
                if (!valid[p]) {
                    nextInit = p;
                    break;
                }
            }
        }
        if (nextInit > 0) {
            lastWarmupMs = now;
            renderScreen(sink, nextInit, kEverything);
            return;
        }
    }
    // Never render in background (kVisOther / kVisSomeApp). For kVisUnknown, only fall back to
    // 1 Hz page-0 updates if the car truly never emits hmi.graphicalContext after kGraphicFallbackMs.
    if (page == kVisUnknown && subAtMs >= 0 && graphicSeen == 0 && now - subAtMs >= kGraphicFallbackMs) {
        if (lastFallbackMs < 0 || now - lastFallbackMs >= 1000) {
            lastFallbackMs = now;
            renderScreen(sink, 0, kOnlyChanged);
        }
    }
}
void invalidateScreens() {
    MutexLock lock(drawMutex);
    memset(valid, 0, sizeof(valid));
    memset(shown, 0, sizeof(shown));
    lastFallbackMs = -1;
    lastWarmupMs = -1;
}
void releaseRenderer() {
    MutexLock lock(drawMutex);
    g_encoder.release();
}
int screenForTitle(const char *t) {
    static const char *names[] = {"Cooper Chen",        "热车与润滑", "操控与车身动态", "油耗与行程",
                                  "燃油修正与三元温度", "故障检查",   "故障详情"};
    if (!t)
        return -1;
    if (!strcmp(t, "日常驾驶"))
        return 0;
    for (int i = 0; i < 7; i++)
        if (!strcmp(t, names[i]))
            return i;
    const char *codes[] = {"DME ", "EGS ", "DSC ", "BDC ", "KOMBI ", "HU "};
    for (int i = 0; i < 6; i++)
        if (!strncmp(t, codes[i], strlen(codes[i])) && strstr(t, "故障详情"))
            return detail;
    return -1;
}
} // namespace ga