// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Cooper Chen, F56. One serialized RGBA surface, coordinates in the 1280x480 design.
#include "jcw_draw.hpp"
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
namespace jcw {
namespace {
typedef unsigned char Byte;
typedef unsigned Color;
const Color W = 0xfaf9f4, white = 0xffffff, M = 0xabb2bc, L = 0x343940, B = 0x090a0d, A = 0xf4f6f7,
            Y = 0xffda00, Z = 0x202127;
const double rad = .017453292519943295;
struct Glyph {
    unsigned short code, row;
    Byte face, h;
    short x, y;
    Byte w, t;
    unsigned short adv;
};
#include "cc_atlas.inc"
int rnd(double k) {
    return (int)floor(k + .5);
}
double clamp(double n, double a, double b) {
    return n < a ? a : n > b ? b : n;
}
struct Point {
    double x, y;
    Point(double a = 0, double b = 0) : x(a), y(b) {}
};
Point point(double x, double r, double a) {
    return Point(x + r * cos(a * rad), 240 + r * sin(a * rad));
}
void unpack(const Glyph &g, int y, Byte *buf) {
    buf[0] = buf[g.w + 1] = 0;
    if (y < 0 || y >= g.t) {
        memset(buf + 1, 0, g.w);
        return;
    }
    const Byte *p = runs + offsets[g.row + y];
    for (int i = 1; i <= g.w;) {
        Byte k = *p++;
        int n = k >> 4;
        if (n == 15)
            n = *p++;
        memset(buf + i, (k & 15) * 17, n);
        i += n;
    }
}
struct Canvas {
    Byte *pixels;
    const View &view;
    const double *v;
    const bool *ok;
    Canvas(Byte *p, const View &d) : pixels(p), view(d), v(d.v), ok(d.ok) {}
    int n(int i) { return ok[i] ? rnd(v[i]) : 0; }
    void put(int x, int y, Color c, int alpha = 255) {
        if ((unsigned)x >= 1280 || (unsigned)y >= 480 || alpha <= 0)
            return;
        Byte *p = pixels + 4 * (1280 * y + x);
        if (alpha >= 255) {
            p[0] = c >> 16;
            p[1] = c >> 8;
            p[2] = c;
            p[3] = 255;
        } else
            for (int i = 0; i < 3; i++)
                p[i] = (p[i] * (255 - alpha) + ((c >> (16 - 8 * i)) & 255) * alpha + 127) / 255;
    }
    void line(int x, int y, int u, int b, Color c) {
        for (int j = y; j < b; j++)
            for (int i = x; i < u; i++)
                put(i, j, c);
    }
    void poly(const Point *p, int size, Color c) {
        double low = 480, high = 0;
        for (int i = 0; i < size; i++) {
            low = fmin(low, p[i].y);
            high = fmax(high, p[i].y);
        }
        for (int y = rnd(low); y < rnd(high); y++) {
            double a[16];
            int k = 0;
            for (int i = 0, j = size - 1; i < size; j = i++) {
                if ((p[i].y > y + .5) == (p[j].y > y + .5))
                    continue;
                double x = p[i].x + (y + .5 - p[i].y) * (p[j].x - p[i].x) / (p[j].y - p[i].y);
                int t = k++;
                while (t > 0 && a[t - 1] > x) {
                    a[t] = a[t - 1];
                    t--;
                }
                a[t] = x;
            }
            for (int j = 0; j + 1 < k; j += 2) {
                double x = a[j], u = a[j + 1];
                int l = (int)floor(x), r = (int)floor(u);
                put(l, y, c, rnd((fmin(u, l + 1.) - x) * 255));
                if (r > l) {
                    line(l + 1, y, r, y + 1, c);
                    put(r, y, c, rnd((u - r) * 255));
                }
            }
        }
    }
    void strip(double x, double y, double w, double h, double d, Color c) {
        Point p[] = {Point(x, y), Point(x + w, y), Point(x + w - d, y + h), Point(x - d, y + h)};
        poly(p, 4, c);
    }
    void dot(double x, double y, double r, Color c) {
        for (int j = int(y - r - 1); j <= y + r + 1; j++) {
            double s = (j - y) * (j - y);
            for (int i = int(x - r - 1); i <= x + r + 1; i++) {
                double d = (i - x) * (i - x) + s;
                if (d < (r + 1) * (r + 1))
                    put(i, j, c, rnd(255 * (r + .5 - sqrt(d))));
            }
        }
    }
    void arc(int cx, double lo, double hi, double a, double b, Color c) {
        if (hi <= lo || a == b)
            return;
        if (a > b) {
            double t = a;
            a = b;
            b = t;
        }
        double ax = cos(a * rad), ay = sin(a * rad), bx = cos(b * rad), by = sin(b * rad);
        double ll = (lo - 1) * (lo - 1), hh = (hi + 1) * (hi + 1);
        int l = cx - 1 - hi, r = cx + 1 + hi;
        if (cx < 640)
            r = cx - 290;
        if (cx > 640)
            l = cx + 290;
        // Visit only the two annular spans of each scanline. Leave an extra
        // pixel at each edge for fractional radii and antialiasing.
        const double inside = (lo + .5) * (lo + .5), outside = (hi - .5) * (hi - .5);
        for (int j = -226; j <= 226; j++) {
            int s = j * j;
            if (s > hh)
                continue;
            int outer = (int)sqrt(hh - s) + 1;
            int inner = s < ll ? (int)sqrt(ll - s) : 0;
            for (int half = 0; half < 2; half++) {
                int left = cx + (half ? inner : -outer);
                int right = cx + (half ? outer : (inner ? -inner : -1));
                if (left < l)
                    left = l;
                if (right > r)
                    right = r;
                for (int i = left; i <= right; i++) {
                    int x = i - cx;
                    double d = s + x * x;
                    if (d < ll || d > hh)
                        continue;
                    if (b - a < 360) {
                        bool k = ax * j - ay * x >= 0, m = by * x - bx * j >= 0;
                        if (b - a <= 180 ? (!k || !m) : (!k && !m))
                            continue;
                    }
                    if (d >= inside && d <= outside)
                        put(i, j + 240, c);
                    else {
                        double z = sqrt(d);
                        put(i, j + 240, c, rnd(255 * fmin(hi + .5 - z, z - lo + .5)));
                    }
                }
            }
        }
    }
    void tick(int x, int r, int R, double a, double w, Color c) {
        Point p = point(x, r, a), q = point(x, R, a);
        double u = sin(a * rad) * w / 2, d = cos(a * rad) * w / 2;
        Point a4[] = {Point(p.x - u, p.y + d), Point(q.x - u, q.y + d), Point(q.x + u, q.y - d),
                      Point(p.x + u, p.y - d)};
        poly(a4, 4, c);
    }
    void glyph(const Glyph &g, int x, int y, double scale, Color c) {
        Byte buf[2][196];
        int prev = -999;
        int w = rnd(scale * g.w), h = rnd(scale * g.t);
        for (int j = 0; j < h; j++) {
            double fy = (j + .5) * g.t / h - .5;
            int y0 = (int)floor(fy), f = rnd(256 * (fy - y0));
            if (prev != y0) {
                unpack(g, y0, buf[0]);
                unpack(g, y0 + 1, buf[1]);
                prev = y0;
            }
            for (int i = 0; i < w; i++) {
                int pos = ((2 * i + 1) * g.w * 128) / w + 128, k = pos >> 8, e = pos & 255;
                int a = buf[0][k] * (256 - e) + buf[0][k + 1] * e,
                    b = buf[1][k] * (256 - e) + buf[1][k + 1] * e;
                put(x + i, y + j, c, (a * (256 - f) + b * f) >> 16);
            }
        }
    }
    void text(int x, int y, const char *s, int h, Color c = W, int face = 1, int limit = 0) {
        const Glyph *list[48];
        int count = 0, top = 0, bot = -256, len = 0, minX = 0, maxX = 0;
        if (face == 1 && h >= 70 && !strchr(s, ' '))
            face = 0;
        while (*s && count < 48) {
            unsigned k = (Byte)*s++;
            if (k >= 192 && *s) {
                k = (k & 31) * 64 + (*s++ & 63);
            }
            const Glyph *g = glyphs;
            for (; g < glyphs + sizeof(glyphs) / sizeof(*g); g++)
                if (g->face == face && g->code == k)
                    break;
            if (g == glyphs + sizeof(glyphs) / sizeof(*g)) {
#ifdef CC_PIXELS
                fprintf(stderr, "missing %d U+%x\n", face, k);
                abort();
#endif
                continue;
            }
            if (!count)
                minX = g->x * 8;
            if (k != ' ') {
                if (g->y < top)
                    top = g->y;
                if (g->y + g->t > bot)
                    bot = g->y + g->t;
            }
            maxX = len + 8 * (g->w + g->x);
            len += g->adv;
            list[count++] = g;
        }
        if (!count)
            return;
        double scale = double(h) / list[0]->h;
        if (limit && (maxX - minX) * scale > limit * 8)
            scale = limit * 8. / (maxX - minX);
        double xx = x - (minX + maxX) * scale / 16, yy = y - (top + bot) * scale / 2;
        for (int i = 0; i < count; i++) {
            const Glyph &g = *list[i];
            glyph(g, rnd(xx + scale * g.x), rnd(yy + scale * g.y), scale, c);
            xx += scale * g.adv / 8.;
        }
    }
    void value(int x, int y, int i, const char *fmt, int h, Color c, int face, int limit) {
        char s[48];
        if (ok[i])
            snprintf(s, sizeof s, fmt, strstr(fmt, ".0f") ? double(n(i)) : v[i]);
        else
            strcpy(s, "-");
        text(x, y, s, h, c, face, limit);
    }
    Point tach(double rpm, int h) {
        return Point(581 + 586 * rpm / 7000 - h * .21, 82 + 142 * fmax(0, 1 - rpm / 2000) + h);
    }
    void band(double l, double r, int y, int end, Color c) {
        Point p[] = {tach(l, y), tach(r, y), tach(r, end), tach(l, end)};
        poly(p, 4, c);
    }
    void daily() {
        line(0, 0, 1280, 480, 0x090909);
        strip(-10, 0, 538, 480, 100, 0xdf2019);
        strip(539, 0, 8, 480, 100, 0xdf2019);
        value(254, 207, 28, "%.0f", 248, white, 3, 393);
        text(340, 360, "km/h", 48, white, 4);
        text(89, 431, "LOAD", 18, white, 2);
        value(398, 431, 6, "%.0f%%", 25, white, 1, 64);
        for (int i = 0; i < 20; i++) {
            double x = 130 + 11.45 * i;
            strip(x, 434, 9.8, 4, 1, 0x911713);
            if (ok[6] && v[6] > 5 * i)
                strip(x, 424, 9.8 * fmin(1, v[6] / 5 - i), 14, 3, white);
        }
        double rpm = clamp(v[5], 0, 7000);
        int q[] = {0, 2000, 6500, 7000};
        Color base[] = {0x36383b, 0x393118, 0x841c22}, bright[] = {white, 0xffdf00, 0xff3636};
        for (int i = 0; i < 3; i++) {
            band(q[i], q[i + 1], 22, 33, base[i]);
            if (ok[5] && rpm > q[i])
                band(q[i], fmin(q[i + 1], rpm), 0, 33, bright[i]);
        }
        for (int i = 0; i <= 7; i++) {
            Point a = tach(i * 1000, 0);
            char s[] = {'0', 0};
            s[0] += i;
            text(rnd(a.x), rnd(a.y) - 27, s, 28, i == 7 ? 0xff3020 : W);
            if (i && i < 7)
                band(i * 1000 - 12, i * 1000, 0, 33, 0x090909);
        }
        if (ok[5])
            band(rpm - 38, rpm, -4, 37, rpm >= 6500 ? bright[2] : white);
        value(917, 202, 5, "%.0f", 151, W, 1, 350);
        text(1130, 246, "RPM", 23, M);
        const char *gears[] = {"-", "N", "R", "P", "D", "D1", "D2", "D3", "D4", "D5", "D6", "D7", "S", "M"};
        int g = n(4);
        char shifted[3] = {0};
        if ((g >= 21 && g <= 27) || (g >= 31 && g <= 37)) {
            shifted[0] = g < 30 ? 'S' : 'M';
            shifted[1] = char('0'+g%10);
            g = g < 30 ? 12 : 13;
        }
        if (g>=41 && g<=47) { shifted[0]=char('0'+g-40); g=4; }
        if (g < 0 || g > 13)
            g = 0;
        Color gear = g == 0    ? M
                     : g == 1  ? white
                     : g == 2  ? 0xff89be
                     : g == 3  ? 0x51e58b
                     : g == 12 ? 0xff922d
                     : g == 13 ? 0x5bcaff
                               : Y;
        strip(548, 276, 195, 92, 19, gear);
        text(636, 322, shifted[0] ? shifted : gears[g], 94, B, 7);
        if (ok[7] && fabs(v[7]) < .05) text(948,320,"0",80,W,1,169);
        else value(948, 320, 7, "%.1f", 80, W, 1, 169);
        text(1060, 339, "bar", 30, M);
        line(502, 388, 1178, 390, L);
        int slots[] = {0, 1, 40, 41};
        const char *names[] = {"WTR", "OIL", "CABIN", "EVAP"};
        for (int i = 0; i < 4; i++) {
            int x = 587 + 169 * i, j = slots[i];
            text(x - (i < 2 ? 45 : 42), 429, names[i], 19, 0xc5cbd2, 2);
            value(x + (i < 2 ? 26 : 36), 427, j, "%.0f°", fabs(v[j]) >= 100 || v[j] < -9 ? 32 : 36, W, 6,
                  84);
            if (i)
                line(x - 85, 413, x - 83, 443, L);
        }
    }
    void lamps(bool cat, int index) {
        double temp = v[index];
        int on = 0;
        if (ok[index]) {
            if (cat && temp > 0)
                on = temp < 400   ? 1 + int(temp / 100)
                     : temp < 650 ? 5 + int((temp - 400) / 62.5)
                                  : 9 + int((temp - 650) * 3 / 250);
            if (!cat && temp >= 0)
                on = 1 + (temp >= 30) + (temp >= 60) + (temp >= 90) + (temp >= 90 + 25. / 3) +
                     (temp >= 90 + 50. / 3) + (temp > 115) + (temp >= 135);
        }
        for (int i = 0; i < (cat ? 12 : 8); i++) {
            int group = i / (cat ? 4 : 3);
            Color a[] = {0x64d3ff, 0x60eb9b, 0xff5245}, b[] = {0x152937, 0x183426, 0x411d1e};
            for (int s = -1; s <= 1; s += 2) {
                double x = 640 + s * (i + .5) * (cat ? 43 : 64), k = (i + .5) / (cat ? 11.5 : 7.5),
                       y = (cat ? 52 : 50) + 14 * k * k;
                dot(x, y, cat ? 16 : 17, Z);
                dot(x, y, cat ? 13 : 14,
                    i < on ? a[group] : b[group]);
                if (i < on)
                    dot(x, y, cat ? 5.5 : 6, 0xecfff9);
            }
        }
    }
    void warm() {
        line(0, 0, 1280, 480, 0x08090a);
        lamps(false, 1);
        for (int j = 0; j < 2; j++) {
            int x = j ? 1000 : 280;
            line(x - 154, 104, x + 154, 350, A);
            value(x, 253, 1 - j, "%.0f", v[1 - j] >= 100 ? 126 : 145, B, 3, 196);
            text(x + 124, 203, "°C", 29, B, 2);
        }
        Point can[] = {Point(253, 140), Point(281, 140), Point(290, 147), Point(315, 136),
                       Point(323, 142), Point(314, 141), Point(289, 165), Point(253, 165)};
        poly(can, 8, B);
        line(265, 131, 270, 141, B);
        line(256, 128, 279, 133, B);
        Point hole[] = {Point(258, 145), Point(279, 145), Point(289, 152),
                        Point(301, 147), Point(287, 160), Point(258, 160)};
        poly(hole, 6, A);
        Point handle[] = {Point(254, 141), Point(239, 141), Point(239, 147), Point(255, 162),
                          Point(255, 155), Point(244, 145), Point(254, 145)};
        poly(handle, 7, B);
        Point drop[] = {Point(321, 146), Point(316, 155), Point(326, 155)};
        poly(drop, 3, B);
        dot(321, 156, 5, B);
        dot(998, 122, 5, B);
        line(993, 122, 1003, 147, B);
        dot(998, 147, 9, B);
        line(997, 122, 1000, 137, A);
        for (int j = 0; j < 3; j++)
            line(1002, 121 + 6 * j, 1010, 124 + 6 * j, B);
        for (int i = -33; i <= 33; i++)
            for (int j = 156; j <= 164; j += 8)
                dot(1001 + i, j + 2.3 * sin(i * rad * 180 / 11), 2, B);
        bool hot = ok[14] && n(14);
        if (!hot) {
            text(640, 145, "W A R M   U P", 24, Y, 2);
            value(640, 230, 15, "%.0f%%", 117, W, 1, 305);
            text(567, 318, "EST.", 23, M);
            value(681, 313, 16, "%.0f min", 42, Y, 1, 165);
        } else {
            text(640, 145, "OIL PRESSURE", 26, Y, 2);
            value(640, 227, 17, "%.1f", 114, W, 1, 220);
            text(778, 257, "bar", 28, M);
            value(640, 312, 5, "%.0f", 44, W, 1, 132);
            text(741, 320, "RPM", 21, M);
        }
        line(126, 373, 1154, 375, L);
        const char *titles[] = {"OIL LEVEL", hot ? "RUN TIME" : "OIL PRESS", "VOLTAGE",
                                hot ? "INTAKE" : "RUN TIME"};
        int fields[] = {25, hot ? 19 : 17, 18, hot ? 24 : 19};
        const char *formats[] = {"%.0f mm", hot ? "%.0f min" : "%.1f bar", "%.1f V",
                                 hot ? "%.0f °C" : "%.0f min"};
        for (int i = 0; i < 4; i++) {
            int x = 255 + i * 257;
            if (i)
                line(x - 129, 395, x - 127, 459, L);
            text(x, 401, titles[i], 18, M, 2);
            if (i == 0 && !ok[25])
                text(x, 442, "-", 36);
            else
                value(x, 442, fields[i], formats[i], 36, W, 1, 224);
        }
    }
    void control() {
        Color black = 0x080a0e;
        line(0, 0, 1280, 480, black);
        arc(640, 218, 220, 0, 360, 0x303640);
        arc(640, 198.5, 213.5, 0, 360, 0x2a3039);
        double a = n(38), first = clamp(a, -360, 360), extra = a - first;
        if (fabs(extra) > 360)
            extra = fmod(extra, 360.);
        if (first)
            arc(640, 203.5, 208.5, -90, -90 + first, Y);
        if (extra)
            arc(640, 219, 225, -90, -90 + extra, Y);
        tick(640, 190, 220, -90, 3, W);
        if (ok[38]) {
            Point p = point(640, fabs(a) > 360 ? 222 : 206, a - 90);
            dot(p.x, p.y, 13, black);
            dot(p.x, p.y, 10, Y);
        }
        int peaks[] = {10, 13, 12, 11};
        const char *labels[] = {"BRAKE MAX", "RIGHT MAX", "ACCEL MAX", "LEFT MAX"};
        for (int i = 0; i < 4; i++) {
            double angle = i * 90 - 90;
            int axis = i % 2 ? 8 : 9;
            double g = ok[axis] ? clamp((i == 1 || i == 2 ? 1 : -1) * v[axis], 0, 1) : 0;
            arc(640, 69, 190, angle - 44, angle + 44, 0x181e26);
            if (g > 0)
                arc(640, 69, 69 + 121 * g, angle - 44, angle + 44, 0x105273);
            Point p = point(640, 129, angle);
            int x = rnd(p.x), y = rnd(p.y);
            text(x, y - 22, labels[i], 15, 0xd9e5ee, 2);
            value(x - 7, y + 12, peaks[i], "%.2f", 37, W, 1, 82);
            if (ok[peaks[i]])
                text(x + 41, y + 16, "g", 22);

        }
        dot(640, 240, 63, 0x343c46);
        dot(640, 240, 61, 0x0b1016);
        int h = fabs(a) < 100 ? 53 : fabs(a) < 1000 ? 40 : 32;
        char angle[24];
        if (ok[38])
            snprintf(angle, sizeof angle, "%.0f", fabs(a));
        else
            strcpy(angle, "-");
        text(640, 240, angle, h, Y, 5, 91);
        if (ok[38])
            text(640 + rnd(strlen(angle) * h * .28) + 8, 240 - h * .24, "°", h * .60, Y, 5);
        if (fabs(a) >= 350 && fabs(remainder(a, 360)) <= 10) {
            int s = a > 0 ? 1 : -1;
            line(627, 275, 653, 278, Y);
            Point tri[] = {Point(640 + s * 16, 276), Point(640 + s * 5, 269), Point(640 + s * 5, 283)};
            poly(tri, 3, Y);
        }
        for (int s = -1; s <= 1; s += 2) {
            int x = 640 + s * 345, cx = 640 + s * 175, base = s < 0 ? 180 : 0, i = s < 0 ? 3 : 2;
            Color color = s < 0 ? 0xff6557 : 0x53ebbb;
            arc(cx, 358.5, 369.5, base - 31, base + 31, 0x303944);
            for (int j = -10; j <= 10; j++)
                tick(cx, j % 5 ? 345 : 338, 350, base + 3.1 * j, 2, j % 5 ? 0x323943 : 0x909baa);
            text(x, 155, s < 0 ? "BRAKE" : "ACCEL PEDAL", 22, 0xc9ced5, 2);
            if (!ok[i]) {
                text(x, 266, "-", 88, M);
                continue;
            }
            int k = rnd(clamp(v[i] * (s < 0 ? 100 : 1), 0, 100)), h = k < 100 ? 116 : 91;
            if (k) {
                double da = .31 * k;
                arc(cx, 356.5, 371.5, base - da, base + da, color);
                tick(cx, 353, 375, base - da, 3, W);
                tick(cx, 353, 375, base + da, 3, W);
            }
            char t[8];
            snprintf(t, sizeof t, "%d", k);
            text(x - 19, 266, t, h);
            text(x + 10 + strlen(t) * h * .278, 253 + .36 * h, "%", 36, color);
        }
    }
    int bandColor(double rate) {
        return rate <= 8 + 1e-10 ? 0 : rate <= 10 + 1e-10 ? 1 : 2;
    }
    void trip() {
        Color colors[] = {0x65e7b4, 0x66caff, 0xe5b78c, 0x656970},
              panels[] = {0x064c3c, 0x12416c, 0xe5b78c, 0x272b30};
        int k = ok[22] ? bandColor(v[22]) : 3;
        Color c = k == 2 ? B : white;
        line(0, 0, 1280, 480, 0x090b0d);
        strip(-10, 0, 538, 480, 100, panels[k]);
        strip(539, 0, 8, 480, 100, colors[k]);
        text(244, 86, "TRIP AVG", 25, c, 2);
        char avg[32];
        if (ok[22])
            snprintf(avg, sizeof avg, "%.1f", rnd(v[22] * 10) / 10.);
        else
            strcpy(avg, "-");
        text(248, 231, avg, v[22] < 10 ? 226 : 180, c, 3, 394);
        text(244, 395, "L/100 km", 39, c);
        line(550, 62, 573, 90, white);
        line(554, 66, 569, 74, B);
        line(547, 89, 576, 92, white);
        line(572, 76, 581, 79, white);
        line(578, 76, 581, 87, white);
        line(578, 85, 588, 88, white);
        line(585, 70, 588, 87, white);
        for (int i = 0; i < 9; i++)
            dot(578 + i, 62 + i, 1.5, white);
        value(694, 74, 20, "%.0f L", 50, white, 1, 166);
        for (int i = 0; i < 22; i++) {
            double x = 800 + i * 16.5;
            strip(x - 3.4, 81, 14.8, 8, 1.6, 0x50565e);
            double fill = clamp(n(20) / 2. - i, 0, 1);
            if (fill > 0)
                strip(x, 64, 14.8 * fill, 25, 5, white);
        }
        text(871, 141, "1 MIN    /    L/100 km", 19, M, 2);
        const int baseline = 325, height = 156, full = 20;
        const char *ticks[] = {"0", "5", "10", "15", "20"};
        for (int i = 0; i <= 4; ++i) {
            int y = baseline - i * height / 4;
            line(582, y, 1160, y + (i ? 2 : 1), i ? 0x4b5258 : L);
            text(561, y, ticks[i], 18, M, 2);
        }
        for (int i = 0; i < 16; ++i) {
            if (!view.historyOk[i])
                continue;
            double rate = view.history[i];
            int x = 583 + 36 * i;
            int h = rnd(clamp(rate, 0, full) * height / full);
            if (h)
                line(x, baseline - h, x + 32, baseline, colors[bandColor(rate)]);
            else
                line(x, baseline, x + 32, baseline + 1, colors[0]);
        }
        text(614,346,"16 MIN",16,M,2);
        text(1125,346,"LATEST",16,M,2);
        line(500, 376, 1180, 378, L);
        const char *labels[] = {"AVG SPEED", "TRIP", "TIME", "FUEL USED"};
        for (int i = 0; i < 4; i++) {
            int x = 585 + 170 * i;
            if (i)
                line(x - 85, 393, x - 83, 457, L);
            text(x, 402, labels[i], 17, M, 2);
        }
        value(585, 440, 21, "%.0f km/h", 32, white, 1, 154);
        value(755, 440, 26, "%.1f km", 32, white, 1, 154);
        char time[24];
        snprintf(time, sizeof time, "%d:%02d", n(27) / 60, n(27) % 60);
        text(925, 440, ok[27] ? time : "-", 32, white);
        value(1095, 440, 23, "%.2f L", 32, white, 1, 154);
    }
    void trim() {
        line(0, 0, 1280, 480, 0x08090a);
        lamps(true, 31);
        for (int i = 29; i <= 30; i++) {
            int x = i == 29 ? 280 : 1000;
            line(x - 154, 106, x + 154, 352, A);
            text(x, 150, i == 29 ? "SHORT TRIM" : "LONG TRIM", 24, B, 2);
            value(x, 228, i, "%+.1f%%", fabs(v[i]) < 10 ? 92 : 76, B, 3, 274);
            line(x - 112, 307, x + 112, 313, 0xbcc2c5);
            if (ok[i]) {
                int u = x + rnd(112 * clamp(v[i] / 20, -1, 1));
                line(u < x ? u : x, 301, u < x ? x : u, 319, B);
            }
            line(x - 2, 296, x + 2, 324, B);
            text(x - 128, 310, "-", 22, B, 2);
            text(x + 128, 310, "+", 22, B, 2);
        }
        text(640, 149, "CAT TEMP", 27, Y, 2);
        if (ok[31] && v[31] >= 0) {
            char temp[24];
            snprintf(temp, sizeof temp, "%.0f", floor(v[31]));
            text(640, 240, temp, 138, W, 1, 348);
        } else value(640, 240, 31, "%.0f", 138, W, 1, 348);
        text(640, 329, "°C", 32, M);
        line(126, 377, 1154, 379, L);
        line(640, 395, 642, 456, L);
        text(288, 428, "AIR FLOW", 20, M, 2);
        value(447, 425, 32, "%.1f g/s", 43, W, 1, 215);
        text(802, 428, "ACTUAL  λ", 20, M, 2);
        value(961, 425, 33, "%.2f", 43, W, 1, 165);
    }
};
} // namespace
void draw(int state, const View &v, Byte *p) {
    Canvas c(p, v);
    switch (state) {
    case 10:
        c.daily();
        break;
    case 15:
        c.warm();
        break;
    case 16:
        c.control();
        break;
    case 17:
        c.trip();
        break;
    case 18:
        c.trim();
        break;
    default:
        memset(p, 0, 1280 * 480 * 4);
    }
}
} // namespace jcw
