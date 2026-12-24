// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Files in the data folder: max.txt (the last run's maxima, to read over SSH), settings.txt (diagnostic
// switch), fuel-cal.txt (learned, kept), and the EntryNav2 crash guard (app-guard). Every write goes
// through a temporary file, fsync and rename: power can go at any moment. Never called from a CDS or action callback.
#include <fcntl.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "app.hpp"

namespace ga {
namespace {

long g_savedAt = 0;                          // monotonic s of the last max.txt write (render thread)
long g_initAt = -1;                          // monotonic s of onInit, -1 before

// The whole (small) file into buf, NUL-terminated; false (and "") when it cannot be read.
bool readSmallFile(const char* path, char* buf, size_t n) {
    buf[0] = 0;
    FILE* f = fopen(path, "r");
    if (!f) return false;
    size_t k = fread(buf, 1, n - 1, f);
    fclose(f);
    buf[k] = 0;
    return true;
}

// path.new, optional fsync, rename over path: atomic replacement; fsync is reserved for settings / shutdown / guard
// so periodic background stats never stall HmiMain3D on eMMC I/O.
bool writeFileAtomically(const char* path, const char* text, bool doSync) {
    char tmp[256];
    int n = snprintf(tmp, sizeof(tmp), "%s.new", path);
    if (n < 0 || (size_t)n >= sizeof(tmp)) { elog("path too long: %s", path); return false; }
    mkdir(kDataDir, 0755);
    FILE* f = fopen(tmp, "w");
    if (!f) { elog("cannot write %s", tmp); return false; }
    bool ok=fputs(text,f)>=0 && fflush(f)==0 && (!doSync || fsync(fileno(f))==0);
    if(fclose(f)!=0 || !ok || rename(tmp,path)!=0){unlink(tmp);return false;}
    return true;
}

void oneLine(char* text) {
    for (char* p = text; *p; ++p) if (*p == '\n') *p = ' ';
}

} // namespace

// ---- the maxima -----------------------------------------------------------------------------------------------------
// They start from nothing every time the app starts (onInit); max.txt only keeps the maxima of the last run. The
// previous run's values are logged before they are dropped.
void resetMaxima() {
    char buf[256];
    readSmallFile(kMaxFile, buf, sizeof(buf));
    oneLine(buf);
    {
        MutexLock lock(g_dataMutex);
        g_state.maxima = eng::Maxima();
        g_state.maxDirty = false;
    }
    elog("maxima reset (last run: %s)", buf[0] ? buf : "none");
}

void saveMaxima(bool doSync) {
    char buf[256];
    {
        MutexLock lock(g_dataMutex);
        eng::formatMaxima(g_state.maxima, buf, sizeof(buf));
        g_state.maxDirty = false;
    }
    if (!writeFileAtomically(kMaxFile, buf, doSync)) {
        MutexLock lock(g_dataMutex);
        g_state.maxDirty = true;
    }
    g_savedAt = monoSec();
}

// ---- kept between runs: the fuel counter calibration ------------------------------
void loadKept() {
    char buf[1024];
    eng::FuelCal cal;
    if (readSmallFile(kCalFile, buf, sizeof(buf))) eng::parseCal(cal, buf);
    // Counter steps between two plugin runs were not observed. Keep the measured
    // factor but never learn a new one across that gap.
    cal.hasAnchor = false; cal.steps = 0;
    {
        MutexLock lock(g_dataMutex);
        g_state.cal = cal;
    }
    elog("fuel counter: %.3f ul per step (%d calibrations from the tank level)", cal.factor * 1e6, cal.calibrations);
}

void saveKept(bool doSync) {
    char cal[256];
    bool wc;
    {
        MutexLock lock(g_dataMutex);
        wc = g_state.cal.changed;
        if (wc) eng::formatCal(g_state.cal, cal, sizeof(cal));
        g_state.cal.changed = false;
    }
    if (wc && !writeFileAtomically(kCalFile, cal, doSync)) {
        MutexLock lock(g_dataMutex);
        g_state.cal.changed = true;
    }
}

#include "service.inc"
bool saveSwitch(bool on) {
    if (!writeFileAtomically(kSettingsFile, on ? "1\n" : "0\n", true)) {
        // A blocked settings replacement may still leave a writable directory.
        if (!on && !fileExists(kPausePending) && !writeFileAtomically(kPausePending, "0\n", true))
            elog("pause not durable: restart may restore previous setting");
        return false;
    }
    return unlink(kPausePending) == 0 || errno == ENOENT;
}
void saveDueFiles() {

    if (monoSec() - g_savedAt < kSaveEveryS) return;
    bool maxDirty;
    {
        MutexLock lock(g_dataMutex);
        maxDirty = g_state.maxDirty;
    }
    if (maxDirty) saveMaxima(false);
    else g_savedAt = monoSec();
    saveKept(false);
}

// ---- crash guard (EntryNav2) ----------------------------------------------------------------------------------------
void storageStartRun() {
    g_initAt = monoSec();
    g_savedAt = monoSec();
}

#ifdef GAUGE_ENTRYNAV2
// EntryNav2: count unconfirmed starts, never infer elapsed time from wall time.
// P = pending, R = render + CDS healthy, B = bypass for this kernel boot.
// A bypass buys one trial on a different boot. A failed trial goes back
// to bypass without allowing a new burst of three failing launches.
#ifndef CC_BOOT_PATH
#define CC_BOOT_PATH "/proc/sys/kernel/random/boot_id"
#endif
namespace {
bool g_stableMarked = false;
bool g_checkReady = false;
char g_boot[40];
int g_attempt;

bool validBoot(const char* s) {
    for (int i=0;i<36;++i) {
        bool dash = i==8 || i==13 || i==18 || i==23;
        if (!s[i] || (dash ? s[i]!='-' : !strchr("0123456789abcdef",s[i]))) return false;
    }
    return s[36]==0;
}

bool saveGuard(char phase) {
    char text[64];
    int n=snprintf(text,sizeof text,"%c %d %s\n",phase,g_attempt,g_boot);
    return n>0 && (size_t)n<sizeof text && writeFileAtomically(kAppGuard,text,true);
}

bool previousGuard(int& count, char& phase, bool& same) {
    FILE* f=fopen(kAppGuard,"r");
    if (!f) return errno==ENOENT;
    char b[96]={};
    size_t n=fread(b,1,sizeof b,f);
    bool ok=!ferror(f) && n && n<sizeof b && b[n-1]=='\n' && !memchr(b,0,n);
    fclose(f);
    if (!ok) return false;
    if (n==41 && strchr("PRB",b[0]) && b[1]==' ' && b[3]==' ') {
        b[40]=0;
        if (!validBoot(b+4)) return false;
        phase=b[0]; count=b[2]-'0'; same=!strcmp(b+4,g_boot);
        return count>=1 && count<=kCrashGuardMax && (phase!='B' || count==kCrashGuardMax);
    }
    // V1.0 wrote one decimal timestamp per launch. Order is unreliable.
    for (char* p=b; *p;) {
        size_t digits=strspn(p,"0123456789");
        if (!digits || digits>10 || p[digits]!='\n' || ++count>kCrashGuardMax) return false;
        p+=digits+1;
    }
    return true;
}
}

bool crashGuardAllows() {
    if (!readSmallFile(CC_BOOT_PATH,g_boot,sizeof g_boot) ||
        strlen(g_boot)!=37 || g_boot[36]!='\n') return false;
    g_boot[36]=0;
    int count=0;
    bool same=false;
    char phase='P';
    if (!validBoot(g_boot) || !previousGuard(count,phase,same)) {
        elog("guard: invalid boot or guard record");
        return false;
    }
    if (phase=='B') {
        if (same) return false;
        count=kCrashGuardMax-1;
        elog("guard: new boot, one recovery trial");
    } else if (phase=='R' && !same) {
        count=0;
    }
    if (count>=kCrashGuardMax) {
        g_attempt=kCrashGuardMax;
        if (!saveGuard('B')) elog("guard: cannot persist bypass");
        elog("guard: skip this boot after %d unconfirmed starts",count);
        return false;
    }
    g_attempt=count+1;
    if (!saveGuard('P')) return false;
    g_initAt=-1;
    g_stableMarked=false;
    g_checkReady=true;
    return true;
}

void markStableWhenDue() {
    if (g_stableMarked || g_initAt<0) return;
    long age=monoSec()-g_initAt;
    if (age<kStableAfterS) {
        if (g_checkReady && age>=10) {
            bool healthy;
            {
                MutexLock lock(g_dataMutex);
                healthy=g_state.metrics.hasRpm && g_state.metrics.hasGear;
            }
            if (healthy) {
                g_checkReady=false;
                if (!saveGuard('R')) elog("guard: readiness write failed");
            }
        }
        return;
    }
    if (unlink(kAppGuard) && errno!=ENOENT) { g_initAt=monoSec(); elog("guard reset failed"); return; }
    g_stableMarked = true;
    elog("stable for %ld s: crash guard reset", kStableAfterS);
}
#else
bool crashGuardAllows() { return true; }
void markStableWhenDue() {}
#endif

} // namespace ga
