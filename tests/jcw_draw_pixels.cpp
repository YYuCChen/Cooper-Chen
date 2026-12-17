#include <initializer_list>
#include "jcw_draw.hpp"
#include "jcw_png.hpp"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cassert>
#include <cstring>
using namespace jcw;
#ifdef BENCH
#include "timing.inc"
#else
#include "road.hpp"
static unsigned char buf[row * height], out[maxPng];
static Encoder enc;
void save(int s, const View &v, const char *k) {
    draw(s, v, buf);
    unsigned n = enc.encode(buf, out);
    assert(n && n < maxPng);
    for (int i = 3; i < row * height; i += 4)
        assert(buf[i] == 255);
    char path[128];
    snprintf(path, sizeof path, "out/screens/%d-%s.png", s, k);
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fwrite(out, 1, n, f) == n);
    fclose(f);
    printf("%s %d\n", path, n);
}
#endif
int main() {
    View v = {};
    int pages[] = {10, 15, 16, 17, 18};
    for (int s : pages)
        save(s, v, "empty");
    double vals[] = {96,  104,  36, 0,  8,  4200, 48,   .8, -.48, .23, .81, .68, .46, .72,  0,   60, 5,
                     3.2, 14.2, 7,  27, 48, 8.5,  3.06, 38, 54,   36,  45,  96,  3.9, -1.6, 642, 42, .98};
    for (int i = 0; i < 34; i++) {
        v.ok[i] = true;
        v.v[i] = vals[i];
    }
    v.ok[40] = v.ok[41] = v.ok[38] = true;
    v.v[40] = 24;
    v.v[41] = 6;
    v.v[38] = -45;
    double hist[] = {6,   6.7, 7,   7.8, 8.2, 9,     15.6, 9.7, 7,   6,
                     5.9, 7.2, 8.3, 9.4, 7.5, 11, 13.1666667, 7, 8.6666667, 8.5};
    for (int i = 0; i < 20; i++) {
        v.historyOk[i] = true;
        v.history[i] = hist[i];
    }
    for (int s : pages)
        if (s != 15)
            save(s, v, "sample");
#ifndef BENCH
    // Verify the physical scale, including zero, absent and a special high sample.
    View axis = v;
    for (int i = 0; i < 5; ++i)
        axis.history[i] = i * 5;
    axis.historyOk[5] = false;
    axis.history[6] = 19.9;
    save(17, axis, "axis");
    auto rgbAt = [](int x,int y) {
        const unsigned char* p=buf+4*(1280*y+x);
        return (p[0]<<16)|(p[1]<<8)|p[2];
    };
    for (int i = 0; i < 5; ++i) {
        int y=325-39*i, x=599+36*i;
        assert(rgbAt(582,y)==(i ? 0x4b5258 : 0x343940));
        assert(rgbAt(x,y)==(i<2 ? 0x65e7b4 : i==2 ? 0x66caff : 0xe5b78c));
        assert(rgbAt(x,y-1)==0x090b0d);
    }
    assert(rgbAt(779,325)==0x343940 && rgbAt(743,160)==0x090b0d);
    assert(rgbAt(815,160)==0x090b0d && rgbAt(815,170)==0xe5b78c);
    puts("PASS 0/5/10/15/20 axis, 39px steps, zero, missing and 19.9 vs 20");
#endif
    for (int i : {21,32}) {
        View w=v; w.v[4]=i; w.v[7]=i==21 ? -.049 : -.051;
        save(10,w,i==21 ? "S1" : "M2");
    }
#ifndef BENCH
    View zero=v;
    zero.v[7]=0; save(10,zero,"zero");
    unsigned long checksum=crc32(0,buf,sizeof buf);
    for(double x : {-.049,.049,-.05,.05,-.051,.051}) {
        zero.v[7]=x; draw(10,zero,buf);
        assert((checksum==crc32(0,buf,sizeof buf))==(fabs(x)<.05));
    }
    zero.v[4]=47; save(10,zero,"fallback");
#endif
    v.v[25]=52;
    v.v[0] = 84;
    v.v[1] = 62;
#ifndef BENCH
    save(15, v, "level");
#endif
    v.ok[25] = false;
    save(15, v, "cold");
#ifndef BENCH
    int first=500,last=0;
    for(int y=418;y<468;y++) for(int x=143;x<367;x++)
        if(buf[y*row+x*4]>100) { if(x<first)first=x; if(x>last)last=x; }
    assert(first<=255 && last>=255 && last-first<30);
#endif
    v.v[0] = 98;
    v.v[1] = 108;
    v.v[5] = 2200;
    v.v[14] = 1;
    v.v[19] = 18;
    save(15, v, "hot");
    v.v[21] = 36;
    v.v[22] = 9.3;
    v.v[23] = .28;
    v.v[26] = 3;
    v.v[27] = 5;
    for (int i = 0; i < 14; i++)
        v.historyOk[i] = false;
    save(17, v, "short");
    v.ok[34] = true;
    v.ok[36] = true;
    save(17, v, "estimate");
    v.ok[34] = false;
    v.ok[36] = false;
    View partial = v;
    partial.ok[36] = true;
    partial.ok[37] = true;
    partial.v[37]=2.8; partial.v[22]=10;
    partial.historyOk[16] = false;
    save(17, partial, "partial");
    v.v[8] = v.v[9] = v.v[2] = 0;
    for (int a : {349, 350, 360, 370, 371, 440, 710, 720, 730, 731})
        for (int s : {-1, 1}) {
            v.v[38] = s * a;
            draw(16, v, buf);
            assert((buf[276 * row + 640 * 4] > 200) == (a != 349 && a != 371 && a != 440 && a != 731));
        }
    for (int a : {-440, 360, 440}) {
        v.v[38] = a;
        save(16, v, a < 0 ? "left" : a == 360 ? "turn" : "right");
    }
    for (int t : {399, 400, 649, 650, 899, 900, 1000}) {
        v.v[31] = t;
        draw(18, v, buf);
        int lit = 0;
        for (int i = 0; i < 12; i++) {
            int x = 640 + (i + .5) * 43, y = 52 + 14 * (i + .5) * (i + .5) / (11.5 * 11.5);
            if (buf[row * y + x * 4] > 100)
                lit++;
        }
        assert(lit == (t < 400 ? 4 : t == 400 ? 5 : t < 650 ? 8 : t == 650 ? 9 : t < 900 ? 11 : 12));
    }
    for (int t : {350, 520, 780, 900}) {
        char b[8];
        snprintf(b, 8, "%d", t);
        v.v[31] = t;
        save(18, v, b);
    }
    v.v[28] = 255;
    v.v[5] = 7300;
    v.v[7] = -.9;
    v.v[6] = 100;
    v.v[4] = 11;
    v.v[0] = -38;
    v.v[1] = 135;
    v.v[29] = -100;
    v.v[30] = 31;
    v.v[31] = 1000;
    v.v[32] = 553.4;
    v.v[2] = 100;
    v.v[3] = 1;
    v.v[8] = -1.1;
    v.v[9] = 1.3;
    v.v[20] = 44;
    v.v[22] = 24.3;
    v.v[23] = 100.2;
    v.v[26] = 1000;
    v.v[21] = 142;
    v.v[27] = 6666;
    v.ok[25] = false;
    for (int i = 0; i < 20; i++) {
        v.historyOk[i] = true;
        v.history[i] = 18;
    }
    for (int s : pages)
        save(s, v, "max");
}
