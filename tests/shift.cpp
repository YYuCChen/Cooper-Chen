#include <cstdio>
#include <cassert>
#include "road.hpp"
#ifndef OLD
static Shift setup(){
    Shift s={};
    s.gear(100,5);
    s.read(100,5);s.read(600,5);s.read(1100,5);
    s.gear(1200,6);s.read(1300,5);
    assert(s.show(1350,6,1200)==6);
    return s;
}
void edges(){
    Shift s=setup();
    s.gear(1400,5);s.read(1450,6);
    assert(s.show(1500,5,1400)==5);
    s.read(1600,5);s.read(1700,6);
    assert(s.show(1750,5,1400)==6);
    s=setup();s.gear(2900,6);s.read(3100,5);
    assert(s.show(3200,6,2900)==6 && s.show(3201,6,2900)==5);
    s=setup();s.read(1400,7);assert(s.show(1500,6,1200)==7);
    for(int x=1;x<=3;x++){
        s=setup();s.gear(1400,x);assert(s.show(1500,x,1400)==x&&!s.previous);
        s=setup();s.read(1400,x);assert(s.show(1500,6,1200)==x&&!s.previous);
    }
    s=setup();s.gear(1400,0);assert(s.show(1500,0,-1)==5);
    s=Shift();s.read(1500,5);assert(s.show(1510,5,1500)==5);
    for(int m=20;m<=30;m+=10){
        s=setup();for(int t=1400;t<=2400;t+=500)s.read(t,m+1);
        assert(s.show(2500,6,1200)==m+1);
    }
}
#endif
int main(){
#ifndef OLD
    edges();
#endif
    Shift s={};char k;long t,bt;int b;
    while(scanf(" %c %ld %d %ld",&k,&t,&b,&bt)==4){
        if(k=='R')s=Shift();
        if(k=='C'){
#ifdef OLD
            if(b>=1&&b<=3)s=Shift();
#else
            s.gear(t,b);
#endif
        }
        if(k=='G')s.read(t,b);
        if(k=='F')printf("%d\n",s.show(t,b,bt));
    }
}
