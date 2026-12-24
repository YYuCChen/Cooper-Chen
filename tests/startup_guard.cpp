// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Temporary files are confined to a fresh directory.
#ifdef NDEBUG
#error This test requires assertions
#endif
#define GAUGE_ENTRYNAV2
#define GAUGE_DATA_DIR "."
#define CC_BOOT_PATH "./boot"
#include "../src/storage.cpp"
#include <assert.h>
#include <stdlib.h>
namespace ga {
long now;
bool fileExists(const char* path){return !access(path,F_OK);}
long monoSec(){return now;}
void elog(const char*, ...){}
AppState::AppState(){}
AppState g_state;
pthread_mutex_t g_dataMutex=PTHREAD_MUTEX_INITIALIZER;
void put(const char *p,const char *s){assert(writeFileAtomically(p,s,true));}
void boot(int n){
    char b[48];
    snprintf(b,sizeof b,"00000000-0000-0000-0000-%012d\n",n);
    put(CC_BOOT_PATH,b);
}
void stable(){
    storageStartRun();
    now+=119;markStableWhenDue();assert(!access(kAppGuard,F_OK));
    ++now;markStableWhenDue();assert(access(kAppGuard,F_OK));
}
}
static void tick(long elapsed,bool data=true) {
    using namespace ga;
    storageStartRun();
    g_state.metrics.hasRpm=data;
    g_state.metrics.hasGear=true;
    now+=elapsed;
    markStableWhenDue();
}
int main(){
    using namespace ga;
    char dir[]="/tmp/cc-guard-XXXXXX";
    assert(mkdtemp(dir) && !chdir(dir));
    for(int i=0;i<100;++i){
        boot(i);assert(crashGuardAllows());assert(g_attempt==1);tick(10+i%90);
    }
    // Same kernel, even healthy short runs must not defeat a restart loop.
    assert(crashGuardAllows());tick(12);
    assert(crashGuardAllows());tick(11);
    for(int i=0;i<10;++i)assert(!crashGuardAllows());
    boot(101);assert(crashGuardAllows());stable();
    // Three very short starts, one protected boot, one trial. Repeated
    // failed trials alternate with bypass, never loop on the same boot.
    for(int i=102;i<105;++i){boot(i);assert(crashGuardAllows());tick(9);}
    for(int i=105;i<115;i+=2){
        boot(i);assert(!crashGuardAllows());assert(!crashGuardAllows());
        boot(i+1);assert(crashGuardAllows());assert(g_attempt==3);
    }
    tick(10);boot(115);assert(crashGuardAllows());assert(g_attempt==1);stable();
    for(int i=116;i<119;++i){boot(i);assert(crashGuardAllows());tick(119,false);}
    boot(119);assert(!crashGuardAllows());
    boot(120);assert(crashGuardAllows());stable();
    put(kAppGuard,"1700000300\n1700000200\n1700000100\n");
    assert(!crashGuardAllows());assert(!crashGuardAllows());
    boot(121);assert(crashGuardAllows());stable();
    put(kAppGuard,"truncated");assert(!crashGuardAllows());
    unlink(kAppGuard);unlink(CC_BOOT_PATH);assert(!crashGuardAllows());
    assert(!chdir("/") && !rmdir(dir));
    puts("PASS 100 short cycles, HMI loops, early failures, one trial, missing CDS, 119/120s, legacy, corrupt files");
}
