// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Cooper Chen uses Gauge GMax, calibration and warm-up, with independent distance tracking.
#ifndef GAUGE_DRIVE_STATS_HPP
#define GAUGE_DRIVE_STATS_HPP

#include "cds_values.hpp"

namespace eng {

// ---- g per direction
// ------------------------------------------------------------------------------------------------ Two
// samples in a row are needed (the smaller one counts), like the maxima of the engine screen. Directions as
// the g-meter dot moves: + lat = right, + lon = down (accelerating, kLonSign).
enum GDir { kGLeft = 0, kGRight, kGAccel, kGBrake, kGDirCount };
struct GMax {
    bool has[kGDirCount];
    double v[kGDirCount];
    bool hasPrev, hasPrevLon;
    double prevLat, prevLon;
    GMax() : hasPrev(false), hasPrevLon(false), prevLat(0), prevLon(0) {
        for (int i = 0; i < kGDirCount; ++i) {
            has[i] = false;
            v[i] = 0;
        }
    }
    void put(int d, double x) {
        if (x <= 0)
            return;
        if (!has[d] || x > v[d]) {
            has[d] = true;
            v[d] = x;
        }
    }
    void axis(bool lateral, bool ok, double x) {
        bool &valid = lateral ? hasPrev : hasPrevLon;
        double &prev = lateral ? prevLat : prevLon;
        if (ok && valid && x * prev > 0)
            put(lateral ? (x < 0 ? kGLeft : kGRight) : (x > 0 ? kGAccel : kGBrake),
                fmin(fabs(prev), fabs(x)));
        valid = ok;
        prev = x;
    }
    void sample(bool ok, double lat, double lon) {
        axis(true, ok, lat);
        axis(false, ok, lon);
    }
};

// ---- fuel: litres per counter step
// ------------------------------------------------------------------------------------ engine.consumption
// counts injected fuel; its unit is not documented. 1 ul per step matches the idle of a cold 2.0 l engine
// on the EntryNav2 F40 (about 550 steps/s); the real factor is learned from the tank level: every time the
// level has dropped by kCalLitres since an anchor, factor = litres / steps (averaged with the previous
// one).
const double kFuelPerStepDefault = 1e-6; // litres
const double kCalLitres = 8;             // tank level drop needed for one calibration (level is in litres)
struct FuelCal {
    double factor;
    int calibrations;
    bool hasAnchor;
    double anchorTank, steps; // tank level at the anchor, counter steps since then
    bool changed;
    FuelCal()
        : factor(kFuelPerStepDefault), calibrations(0), hasAnchor(false), anchorTank(0), steps(0),
          changed(false) {}
    void addSteps(double s) {
        if (hasAnchor) {
            steps += s;
            changed = true;
        }
    }
    // A tank level reading. Returns true when the factor changed.
    bool tank(double litres) {
        if (!hasAnchor || litres > anchorTank + 2) { // first reading or refuelled: start again
            hasAnchor = true;
            anchorTank = litres;
            steps = 0;
            changed = true;
            return false;
        }
        if (anchorTank - litres < kCalLitres || steps < 1000)
            return false;
        double f = (anchorTank - litres) / steps;
        bool ok = f > 1e-8 && f < 1e-4; // 0.01 .. 100 ul per step
        if (ok) {
            factor = calibrations ? 0.5 * factor + 0.5 * f : f;
            ++calibrations;
        }
        anchorTank = litres;
        steps = 0;
        changed = true;
        return ok;
    }
};

inline void formatCal(const FuelCal &c, char *out, size_t n) {
    snprintf(out, n, "factor=%.6e\ncalibrations=%d\nanchor=%.1f\nsteps=%.0f\n", c.factor, c.calibrations,
             c.hasAnchor ? c.anchorTank : -1.0, c.steps);
}
inline void parseCal(FuelCal &c, const char *text) {
    double v;
    bool validFactor = false;
    const char *p;
    if ((p = strstr(text, "factor=")) != NULL) {
        v = strtod(p + 7, NULL);
        if (v > 1e-8 && v < 1e-4) {
            c.factor = v;
            validFactor = true;
        }
    }
    if ((p = strstr(text, "calibrations=")) != NULL) {
        long k = strtol(p + 13, NULL, 10);
        if (validFactor && k >= 0 && k < 100000)
            c.calibrations = (int)k;
    }
    if ((p = strstr(text, "anchor=")) != NULL) {
        v = strtod(p + 7, NULL);
        if (v >= 0 && v < 200) {
            c.hasAnchor = true;
            c.anchorTank = v;
        }
    }
    if ((p = strstr(text, "steps=")) != NULL) {
        v = strtod(p + 6, NULL);
        if (v >= 0 && v < 1e12)
            c.steps = v;
    }
}

// ---- the trip (since the app started)
// Distance matched to counter samples remains the calibration guard.
struct TripBuckets {
    double covered,lastKm;
    void clear(){covered=lastKm=0;}
    void settle(double distanceKm, double, bool known) {
        if (known && distanceKm > lastKm) covered += distanceKm - lastKm;
        lastKm = distanceKm;
    }
};

struct Trip : TripBuckets {
    // Hold one tentative interval, never a list of individual callbacks.
    TripBuckets provisional;
    unsigned gapSerial, reason;
    bool hasSpeed, hasCounter, paired, complete, holding, estimated, distanceOK;
    double heldSteps, speedKmh, km, elapsed, steps;
    Millis lastTick, speedMs, counterMs, lastSignal;
    unsigned counter, pendingSteps;
    double pendingKm, lastRate;
    Trip() { reset(0); }
    void reset(Millis now) {
        clear();
        provisional.clear();
        gapSerial = reason = 0;
        holding = hasSpeed = hasCounter = paired = estimated = false;
        complete = distanceOK = true;
        lastTick = speedMs = counterMs = lastSignal = now;
        counter = pendingSteps = 0;
        lastRate = pendingKm = 0;
        heldSteps = speedKmh = km = elapsed = steps = 0;
    }
    void gap(unsigned why=2) {
        if (hasCounter || holding) { ++gapSerial; reason=why; }
        if (holding) distanceOK = false;
        holding = false;
        heldSteps = lastRate = 0;
        pendingSteps = 0;
        if (hasCounter || km > 0) {
            complete = false;
            settle(km, 0, false);
        }
        hasCounter = paired = false;
    }
    void noSpeed() {
        if (hasSpeed) {
            distanceOK = false;
            gap(1);
        }
        hasSpeed = false;
    }
    double projected(Millis ms) const {
        return km + speedKmh * (double(ms) - speedMs) / 3600000.;
    }
    // Integrate the last observed speed up to each event, independent of
    // whether the speed notification or the counter arrives first.
    void tick(Millis ms, double) {
        if (hasSpeed) {
            double dt = double(ms) - lastTick;
            double silence = double(ms) - lastSignal;
            if (dt < 0 || dt > 3000 || (speedKmh > 0 && silence > 60000))
                noSpeed();
            else if (speedKmh > 0 && silence > 3000) {
                if (!holding) {
                    provisional = *this;
                    holding = true;
                }
            } else {
                km = projected(ms);
                elapsed += double(ms) - speedMs;
                speedMs = ms;
            }
        }
        lastTick = ms;
    }
    void speed(Millis ms, double speed) {
        tick(ms, 0);
        if (holding) {
            if (speed > 0 && fabs(speed - speedKmh) <= 1 && fresh(ms)) {
                km = projected(ms);
                elapsed += double(ms) - speedMs;
                steps += heldSteps;
                // lastKm stays at the LAST COUNTER, not at the speed event.
                static_cast<TripBuckets&>(*this) = provisional;
                estimated = true;
                holding = false;
                heldSteps = 0;
            } else
                noSpeed();
        }
        lastSignal = speedMs = ms;
        speedKmh = speed;
        hasSpeed = true;
    }
    void account(double distance, unsigned delta) {
        if (holding) {
            heldSteps += delta;
            provisional.settle(distance, delta, true);
        } else {
            steps += delta;
            settle(distance, delta, true);
        }
    }
    double counterValue(Millis ms, unsigned raw) {
        tick(ms, 0);
        if (!hasSpeed) return 0;
        unsigned diff = (raw - counter) & 65535u;
        double dt = double(ms) - counterMs;
        bool recent = dt > 0 && dt <= 3000;
        double rate = recent ? diff / dt : 0;
        bool wrap = raw < counter;
        bool ok = hasCounter && dt >= 0 && (dt <= 3000 || (speedKmh == 0 && km == lastKm)) &&
                  diff < 30000 && (!wrap || (recent && rate <= 30));
        // An accelerating wrap may be consistent with the *next* sample.
        // Keep at most one uncommitted delta and its original km boundary.
        // Reject isolated reset-like jumps without touching totals or bars.
        if (pendingSteps && (!recent || wrap || lastRate > 4 * rate))
            ok = false;
        if (holding && !ok) {
            noSpeed();
            return 0;
        }
        if (!ok && hasCounter) gap(wrap || pendingSteps ? 3 : 2);
        // The first fuel sample establishes only the fuel baseline.
        if (!ok && km > lastKm + 1e-8) {
            settle(km, 0, false);
            complete = false;
        }
        unsigned credited = 0;
        if (ok) {
            if (pendingSteps) {
                account(pendingKm, pendingSteps);
                credited = pendingSteps;
                pendingSteps = 0;
            }
            double distance = holding ? projected(ms) : km;
            if (wrap && (!paired || lastRate <= 0 || diff > 1 + dt * lastRate * 4)) {
                pendingSteps = diff;
                pendingKm = distance;
            } else {
                account(distance, diff);
                credited += diff;
            }
        }
        lastRate = ok ? rate : 0;
        counter = raw;
        counterMs = ms;
        hasCounter = true;
        paired = ok;
        return holding ? 0 : credited;
    }
    bool fresh(Millis now) const { return paired && now >= counterMs && double(now) - counterMs <= 3000; }
};
// ---- warm-up
// -----------------------------------------------------------------------------------------------------------
// Engine running = engine.status 2 (seen 0 -> 1 -> 2 at a start), or engine speed above 400 when the status
// is not sent. Warm = oil at kWarmOilTarget. The time to warm is estimated from how fast the oil warmed
// over the last minutes.
enum WarmStatus { kWarmNoData = 0, kWarmOff, kWarmWarming, kWarmReady, kWarmStatusCount };
const double kWarmOilTarget = 90;
const long kWarmRateMinMs = 60000;  // at least this much history for an estimate
const long kWarmRateMaxMs = 300000; // and at most this much
enum { kWarmHist = 32 };
struct WarmUp {
    bool hot;
    bool running;
    Millis runStartMs, stoppedAt, checkRestart;
    bool hasStartOil;
    double startOil;
    Millis histMs[kWarmHist];
    double histOil[kWarmHist];
    int histCount, histHead;
    WarmUp() { reset(); }
    void reset() {
        hot = false;
        running = false;
        runStartMs = 0;
        stoppedAt = checkRestart = -1;
        hasStartOil = false;
        startOil = 0;
        histCount = 0;
        histHead = 0;
    }
    static bool isRunning(const Metrics &m) {
        if (m.hasEngineStatus)
            return m.engineStatus == 2;
        return m.hasRpm && m.rpm > 400;
    }
    // After every engine.status / RPMSpeed / engine.temperature value.
    void update(const Metrics &m, Millis now) {
        bool r = isRunning(m);
        if (!r && running) {
            stoppedAt = now;
            checkRestart = -1;
        }
        if (r && !running && stoppedAt >= 0 && now - stoppedAt >= 20 * 60000)
            checkRestart = now;
        // A brief stop or a stale cached oil temperature must never unlock warm mode.
        if (r && checkRestart >= 0 && m.hasOil && m.oilAtMs >= checkRestart &&
            now >= m.oilAtMs && now - m.oilAtMs <= 3000) {
            if (m.oil <= 70)
                reset();
            checkRestart = -1;
        }
        if (r && !running && !hasStartOil)
            runStartMs = now;
        running = r;
        if (!running || !m.hasOil ||
            (!hasStartOil && m.oilAtMs >= 0 && double(runStartMs) - m.oilAtMs > 3000))
            return;
        if (m.oil >= kWarmOilTarget)
            hot = true;
        if (!hasStartOil) {
            hasStartOil = true;
            startOil = m.oil;
        }
        int last = (histHead + kWarmHist - 1) % kWarmHist;
        if (histCount && histOil[last] == m.oil)
            return; // only changes are kept
        histMs[histHead] = now;
        histOil[histHead] = m.oil;
        histHead = (histHead + 1) % kWarmHist;
        if (histCount < kWarmHist)
            ++histCount;
    }
    WarmStatus status(const Metrics &m) const {
        if (!m.hasOil)
            return kWarmNoData;
        if (hot)
            return kWarmReady;
        if (!running)
            return kWarmOff;
        return m.oil >= kWarmOilTarget ? kWarmReady : kWarmWarming;
    }
    // 0..1 from the oil temperature at the start to the target.
    double progress(const Metrics &m) const {
        if (!m.hasOil)
            return 0;
        if (hot || m.oil >= kWarmOilTarget)
            return 1;
        double s = hasStartOil && startOil < kWarmOilTarget ? startOil : m.oil;
        double f = (m.oil - s) / (kWarmOilTarget - s);
        return f < 0 ? 0 : f > 1 ? 1 : f;
    }
    Millis runMinutes(Millis now) const { return running ? (now - runStartMs) / 60000 : 0; }
    // Minutes until warm; false when it cannot be told yet (too little history, not warming).
    bool minutesLeft(const Metrics &m, Millis now, double *out) const {
        if (status(m) == kWarmReady) {
            *out = 0;
            return true;
        }
        if (status(m) != kWarmWarming || histCount < 2)
            return false;
        int last = (histHead + kWarmHist - 1) % kWarmHist;
        int ref = -1;
        for (int k = histCount - 1; k >= 1; --k) { // the oldest reading inside the window
            int i = (last + kWarmHist - k) % kWarmHist;
            if (now - histMs[i] <= kWarmRateMaxMs) {
                ref = i;
                break;
            }
        }
        if (ref < 0 || now - histMs[ref] < kWarmRateMinMs)
            return false;
        int prior = (last + kWarmHist - 1) % kWarmHist;
        if (now - histMs[last] > 60000 || histOil[last] <= histOil[prior])
            return false;
        double rate = (m.oil - histOil[ref]) / (double)(now - histMs[ref]); // deg per ms
        if (rate <= 0)
            return false;
        *out = (kWarmOilTarget - m.oil) / rate / 60000.0;
        return true;
    }
};

} // namespace eng
#endif