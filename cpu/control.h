#pragma once
#include "policy.h"

#define NCPU 8
typedef struct {
    U64 time, mperf, aperf, core, package, flags, ctl, misc, status, energy;
} Reading;
typedef struct {
    Reading cpu[NCPU];
    U64 settings[5], requested[NCPU];
} Frame;
typedef struct {
    Governor guard[NCPU];
    unsigned delay;
} Controller;

static int permitted(const U64 *s) {
    /* AC, maximum processor state, boost mode, MHz limit, battery saver. */
    return s[0]==0 && s[1]==100 && s[2]>0 && s[2]<=6 && !s[3] && !s[4];
}
static int plan(Controller *g, Frame *f, const Frame *last) {
    unsigned headroom=127, active=0;
    int allow=permitted(f->settings);
    for(unsigned i=0;i<NCPU;i++){
        Reading *r=&f->cpu[i];
        const Reading *p=&last->cpu[i];
        U64 dt=r->time-p->time;
        if(dt<10000 || dt>2500000 || r->mperf<p->mperf || r->aperf<p->aperf)return 0;
        U64 dm=r->mperf-p->mperf;
        if(dm>dt*200)return 0;
        unsigned busy=(unsigned)(100*dm/(dt*180));
        if(busy>100)busy=100;
        enum Decision d=decide(&g->guard[i],allow,allow,busy,r->core,r->package,r->flags);
        if(d==RELEASE)return 0;
        unsigned a=(unsigned)((r->core>>16)&127), b=(unsigned)((r->package>>16)&127);
        if(a<headroom)headroom=a;
        if(b<headroom)headroom=b;
        f->requested[i]=d==REQUEST_TURBO?1:0;
        if(f->requested[i])active++;
    }
    /* On this CPU even x18 can request unrestricted Turbo. */
    g->delay=active && headroom>=36 ? 2 : 0;
    for(unsigned i=0;i<NCPU;i++)
        f->requested[i]=(f->requested[i] && g->delay)?18:16;
    return 1;
}
