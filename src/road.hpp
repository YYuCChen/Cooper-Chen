#include "millis.hpp"
#pragma once
struct Shift {
    Millis at, heldAt;
    int candidate, count, held, raw;
    // CDS may announce the next digit before EGS leaves the previous one.
    // Guard only that specific reversal, never extend it on a repeated callback.
    Millis changedAt;
    int previous, current;
    void gear(Millis now, int value) {
        if (value >= 1 && value <= 3) {
            *this = Shift();
            return;
        }
        if (value < 5 || value > 11) value = 0;
        if (current == value) return;
        previous = value ? current : 0;
        current = value;
        changedAt = now;
    }
    void read(Millis t, int x) {
        if (x >= 1 && x <= 3) previous = current = 0;
        if (previous && x >= 5 && t >= changedAt &&
            (x >= 21 ? 4 + x % 10 : x) != previous)
            previous = 0;
        int m = x >= 31 ? 30 : x >= 21 ? 20 : x >= 5 ? 4 : 0;
        if (t < at || (!m && x))
            held = 0;
        count = m && candidate == m && t > at && double(t) - at <= 1600 ? (count < 3 ? count + 1 : 3)
                                                                        : int(m != 0);
        candidate = m;
        at = t;
        raw = x;
        if (count == 3) {
            held = m;
            heldAt = t;
        }
    }
    int show(Millis t, int base, Millis bt) const {
        if (bt < 0 || t < bt || double(t) - bt > 3000 || base > 11)
            base = 0;
        int x = t >= at && double(t) - at <= 1200 ? raw : 0;
        if (base > 0 && base < 4 && (!x || bt >= at || x >= 5))
            return base;
        if (x && x < 4 && (!base || bt <= at))
            return x;
        int d = base >= 5 ? base - 4 : 0;
        if (x >= 5 && (!d || at >= bt))
            d = x >= 21 ? x % 10 : x - 4;
        if (!d)
            return base;
        if (held && t >= heldAt && double(t) - heldAt <= 3500) {
            if (held == 4 && previous == 4 + d && base == current &&
                bt >= changedAt && double(t) - changedAt <= 2000)
                return current;
            return held + d;
        }
        // First complete forward pair is provisional. Never latch it as a
        // confirmed mode or attach it to a contradictory newer digit.
        if (!held && x >= 5 && candidate && d == (x >= 21 ? x % 10 : x - 4))
            return candidate + d;
        return 40 + d;
    }
};
// Keep accepted counter steps independent of speed, display refresh and the learned scale.
// An implausible sample alone never changes the accepted counter.
struct Volume {
    Millis at;
    unsigned last, pending, rejected, decision, streak;
    double steps, rate;
    bool seen, partial, suspect;
    void read(Millis t, unsigned x) {
        decision = 0;
        if (seen && (t <= at || x == last)) {
            decision = 1;
            return;
        }
        if (seen) {
            double dt = double(t) - at;
            unsigned d = (x - last) & 65535;
            bool wrap = x < last;
            if (d >= 30000 || d > 30 * dt || (wrap && dt > 3000)) {
                // A burst of reordered updates cannot move the trusted anchor backwards.
                if (!suspect || x<rejected) streak=1;
                else if(x>rejected) ++streak;
                suspect=true;
                rejected=x;
                if(dt<=16000 || streak<3){
                    decision=2;
                    return;
                }
                decision = 3;
                partial = true;
                suspect = false;
                pending = 0;
                last = x;
                at = t;
                return;
            }
            suspect = false;
            double r = d / dt;
            if (pending) {
                if (!wrap && dt <= 3000 && rate <= 4 * r) {
                    steps += pending;
                    decision = 4;
                } else {
                    partial = true;
                    decision = 5;
                }
                pending = 0;
            }
            if (dt > 16000 || (dt > 3000 && d > 128)) {
                partial = true;
                decision = 6;
            } else if (wrap) {
                pending = d;
                rate = r;
                decision = 7;
            } else
                steps += d;
        }
        seen = true;
        last = x;
        at = t;
    }
};
// KOMBI 62 42 05: two BE means, then 16 five-byte records, newest first.
struct History {
    Millis at;
    unsigned char bars[16];
    bool valid;
    bool parse(const unsigned char *p, int size, Millis t) {
        if (size != 87 || p[0] != 98 || p[1] != 66 || p[2] != 5)
            return false;
        int sum = 0;
        for (int i = 0; i < 16; i++) {
            const unsigned char *q = p + 7 + i * 5;
            if (q[0] || q[1] > 200 || q[2] || !q[3] || q[3] > 62 || (i && q[3] != ((q[-2] + 60) % 62 + 1)))
                return false;
            sum += q[1];
            if (i == 7 && sum / 8 != p[3] * 256 + p[4])
                return false;
        }
        if (sum / 16 != p[5] * 256 + p[6])
            return false;
        for (int i = 0; i < 16; i++)
            bars[15 - i] = p[8 + 5 * i];
        valid = true;
        at = t;
        return true;
    }
};
