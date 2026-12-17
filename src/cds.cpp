// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// CDS values in. PluginApp::cdsAddPropertyChangedEventHandler (the call NBT-AAD / entry-aad use for
// driving.gear) delivers the value as UTF-16 JSON text, without the property's name: one stub per property
// (onCds<P>). The first value is the current state, then only changes. Runs on the HMI's thread: parse,
// update the shared state, log - no files, nothing slow (the render tick writes).
#include <stdio.h>
#include <string.h>
#include "app.hpp"

namespace ga {
namespace {

// The local EntryNav2 framework keeps ONE delegate per property. Use the
// same subscriber and run cookie for both changes and one-shot reads.
// Only inbound values can renew freshness. Requests never advance the trip.
struct RefreshRule {
    int prop;
    int periodMs;
};
const RefreshRule rules[] = {
    {eng::kSpeed, 1400}, {eng::kRpm, 1600}, {eng::kGear, 1600},
    {eng::kEngineTemp, 10000}, {eng::kTempInt, 20000}, {eng::kAcTemps, 20000}
};
struct Refresh {
    Millis lastValid, lastTry;
    unsigned attempts;
    bool logged;
};
Refresh reads[GA_COUNT(rules)];

Refresh *watch(int prop) {
    for (unsigned i = 0; i < GA_COUNT(rules); ++i)
        if (rules[i].prop == prop) return &reads[i];
    return NULL;
}

void handleCds(void *run, int prop, const bmw::BasicString<unsigned short> &value) {
    char text[384];
    eng::narrow(value.raw(), text, sizeof(text));
    const Millis now = monoMs();
    bool ok, wasOk;
    int seen;
    int logScreen = -2;       // -1 / 0: the screen on display changed (logged below)
    bool logCal = false;      // the fuel counter was calibrated (logged below)
    double logBrakePeak = -1; // >0 when brakeContact hits a new peak
    int visibleNow = kVisUnknown;
    char title[96];
    double factor;
    {
        MutexLock lock(g_dataMutex);
        if (!run || run != activeRun) return;
        AppState &g = g_state;
        Refresh *read = watch(prop);
        if (eng::apply(g.metrics, prop, text, now))
            g.dirty = true;
        if (eng::updateMaxima(g.maxima, g.metrics, prop)) {
            g.dirty = true;
            g.maxDirty = true;
        }
        const eng::Metrics &m = g.metrics;
        if((prop==eng::kGear && (!m.hasGear || m.gear!=3)) ||
           (prop==eng::kSpeed && (!m.hasSpeed || m.speed!=0)))++g.motion;
        if (prop == eng::kGear) g.shift.gear(now, m.hasGear ? m.gear : 0);
        switch (prop) { // five display pages
        case eng::kSpeed:
            if (!m.hasSpeed || m.speed <= 0 || !g.trip.hasSpeed ||
                now < g.trip.lastSignal || double(now)-g.trip.lastSignal > 3000)
                g.gmax.hasPrev = g.gmax.hasPrevLon = false;
            if (m.hasSpeed) {
                bool held = g.trip.holding;
                g.trip.speed(now, m.speed);
                if (held) g.cal.hasAnchor = false;
            }
            else if (!read || !read->attempts)
                g.trip.noSpeed();
            // A failed refresh hides speed but cannot by itself invalidate
            // the entire trip. Its normal silence and gap rules still apply.
            // Speed-derived longitudinal G is display-only. Peaks require direct samples.
            break;
        case eng::kAccel:
            if (now < g.lastAccelMs || double(now)-g.lastAccelMs > 3000)
                g.gmax.hasPrev = g.gmax.hasPrevLon = false;
            g.lastAccelMs=now;
            if (!m.hasSpeed || m.speed <= 0 || now < m.speedAtMs || double(now)-m.speedAtMs > 3000) {
                g.gmax.hasPrev = g.gmax.hasPrevLon = false;
                break;
            }
            g.gmax.axis(true, m.hasLatG(), m.latG());
            g.gmax.axis(false, m.hasLon, m.lonG());
            break;
        case eng::kRpm:
        case eng::kEngineTemp:
        case eng::kEngineStatus:
            g.warm.update(m, now);
            break;
        case eng::kConsumption:
            if (m.hasConsumption) {
                g.volume.read(now,m.consumption);
                if(g.volume.suspect || g.volume.decision==3 || g.volume.decision==5 || g.volume.decision==6)g.cal.hasAnchor=false;
                g.cal.addSteps(g.trip.counterValue(now, m.consumption));
                if (!g.trip.paired || g.trip.holding || g.trip.pendingSteps)
                    g.cal.hasAnchor = false;
            } else {
                g.volume.partial |= g.volume.seen; g.volume.seen=g.volume.suspect=false; g.volume.pending=0;g.volume.decision=8;
                g.trip.gap();
                g.cal.hasAnchor = false;
            }
            break;
        case eng::kFuel:
            if (m.hasFuel && m.hasConsumption && !g.trip.holding && g.cal.tank(m.fuel))
                logCal = true;
            break;
        case eng::kBrake:
            if (m.hasBrake && m.brake > g.brakeFull) {
                g.brakeFull = m.brake;
                logBrakePeak = m.brake;
            }
            break;
        case eng::kGraphic: {
            if (strstr(text, "\"menuTitle\"") || strstr(text, "\"appType\"") || strstr(text, "\"error\"")) {
                int v =
                    m.hasTitle && (!m.hasAppType || !strcmp(m.appType, "4")) ? screenForTitle(m.title) : -1;
                if (v < 0)
                    v = kVisOther;
                // An intervening page invalidates the inferred return path even
                // when native focus loss has already set kVisOther.
                if (v == kVisOther || (v < overview && g.visible < 0)) diag::outside();
                if (v != g.visible) {
                    logScreen = v < 0 ? -1 : 0;
                    visibleNow = v;
                    snprintf(title, sizeof title, "%s", m.hasTitle ? m.title : "(none)");
                }
            }
            break;
        }
        }
        ok = eng::propValid(g.metrics, prop);
        if(prop==eng::kGear || prop==eng::kSpeed || prop==eng::kConsumption || prop==eng::kAvgConsumption)
            rec().event(prop==eng::kGear?1:prop==eng::kSpeed?7:2,now,"C %d %d %.0f %d %u %u %.8g %s",prop,ok,g.volume.steps,g.volume.partial,g.volume.pending,g.volume.decision,g.cal.factor,text);
        if (ok && read) {
            read->lastValid = now;
            read->attempts = 0;
        }
        seen = ++g.seen[prop];
        wasOk = g.lastOk[prop];
        g.lastOk[prop] = ok;
        ++g.totalSeen;
        factor = g.cal.factor;
    }
    if (logScreen >= -1)
        elog("on screen: '%s' -> %s", title,
             visibleNow >= 0             ? "a screen of this app"
             : visibleNow == kVisSomeApp ? "another plugin app"
                                         : "something else (nothing written)");
    if (logCal)
        elog("fuel counter calibrated from the tank level: %.3f ul per step", factor * 1e6);
    if (logBrakePeak > 0 && seen > 5)
        elog("CDS driving.brakeContact peak = %.0f", logBrakePeak);
    if (ok != wasOk && seen<=5) elog("CDS %s valid=%d",eng::propName(prop),ok);
}

typedef bool (*CdsStub)(void *, const bmw::BasicString<unsigned short> &);

template <int P> bool onCds(void *run, const bmw::BasicString<unsigned short> &v) {
    handleCds(run, P, v);
    return true;
}

const CdsStub kStubs[] = {&onCds<0>,  &onCds<1>,  &onCds<2>,  &onCds<3>,  &onCds<4>,  &onCds<5>,
                          &onCds<6>,  &onCds<7>,  &onCds<8>,  &onCds<9>,  &onCds<10>, &onCds<11>,
                          &onCds<12>, &onCds<13>, &onCds<14>, &onCds<15>, &onCds<16>, &onCds<17>,
                          &onCds<18>, &onCds<19>, &onCds<20>, &onCds<21>};
GA_STATIC_ASSERT(GA_COUNT(kStubs) == eng::kPropCount, one_cds_stub_per_prop);

} // namespace

// Keep speed current for a moving trip on any gauge. Other fields
// only need confirmation while their consumer is on screen.
void refreshCds(bmw::PluginApp *app) {
    void *run;
    int prop = -1;
    bool first = false;
    {
        MutexLock lock(g_dataMutex);
        const AppState &g = g_state;
        const int page = g.visible;
        run = activeRun;
        if (!run || g.subscribedAtMs < 0 || page < 0 || (page >= overview && page!=7 && page!=8) || !diag::allowRefresh())
            return;
        const Millis now = monoMs();
        for (unsigned i = 0; i < GA_COUNT(rules); ++i) {
            const RefreshRule &rule = rules[i];
            const int p = rule.prop;
            if (page != 0) {
                if (p == eng::kSpeed) {
                    if (page != 3 && page!=7 && page!=8 && !(g.trip.hasSpeed && g.trip.speedKmh > 0)) continue;
                } else if (page != 1 || (p != eng::kEngineTemp &&
                                         !(p == eng::kRpm && !g.metrics.hasEngineStatus))) continue;
            }
            Refresh &r = reads[i];
            if (r.attempts) {
                // A silent or unsupported property cannot monopolize the tick.
                const Millis delay = r.attempts >= 6 ? 30000 : 1000L << (r.attempts - 1);
                if (double(now) - r.lastTry < delay) continue;
            } else if (r.lastValid >= 0) {
                if (double(now) - r.lastValid < rule.periodMs) continue;
            } else if (double(now) - g.subscribedAtMs < 800) continue;
            r.lastTry = now;
            if (r.attempts < 6) ++r.attempts;
            first = !r.logged;
            r.logged = true;
            prop = p;
            break;
        }
    }
    if (prop < 0) return;
    // Never call the framework under g_dataMutex. A callback may be immediate.
    bmw::BasicString<char> name(eng::propName(prop));
    bmw::CdsDelegate d = {run, kStubs[prop]};
    app->cdsGetPropertyAsync(name, d);
    if (first) elog("CDS first async read requested: %s", eng::propName(prop));
}

void subscribeAll(bmw::PluginApp *app, void *run) {
    {
        MutexLock lock(g_dataMutex);
        if (!run || run != activeRun) return;
        memset(reads, 0, sizeof reads);
        for (unsigned i=0; i<GA_COUNT(rules); ++i) reads[i].lastValid = -1;
    }
    for (int p = 0; p < eng::kPropCount; ++p) {
        switch (p) {
        case eng::kEngineTemp:
        case eng::kRpm:
        case eng::kGear:
        case eng::kAccel:
        case eng::kSpeed:
        case eng::kFuel:
        case eng::kPedal:
        case eng::kBrake:
        case eng::kSteer:
        case eng::kConsumption:
        case eng::kAvgConsumption:
        case eng::kGraphic:
        case eng::kTempInt:
        case eng::kAcTemps:
        case eng::kEngineStatus:
            break;
        default:
            continue;
        }
        bmw::BasicString<char> name(eng::propName(p));
        bmw::CdsDelegate d;
        d.object = run;
        d.stub = kStubs[p];
        app->cdsAddPropertyChangedEventHandler(name, 0, d);
        elog("CDS handler for %s registered", eng::propName(p));
    }
    MutexLock lock(g_dataMutex);
    if (run != activeRun) return;
    g_state.subscribedAt = monoSec();
    g_state.subscribedAtMs = monoMs();
}

} // namespace ga