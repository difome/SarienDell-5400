#pragma once
#include "common.h"

/* IA32_HWP_CAPABILITIES values are performance levels, not MHz. */
static int hwp_request(U64 caps, U64 prior, unsigned ceiling, U64 *out){
    unsigned hi=(unsigned)(caps&255);
    unsigned nominal=(unsigned)((caps>>8)&255);
    unsigned lo=(unsigned)((caps>>24)&255);
    if(!lo || lo>nominal || nominal>hi || hi>64 || lo>16 ||
       (prior>>32)!=0 || ceiling<lo || ceiling>26)return 0;
    if(ceiling>hi)ceiling=hi;
    /* Desired=0 for autonomous selection. Preserve the full low range. */
    unsigned epp=ceiling<=16?128:96;
    *out=((U64)epp<<24)|((U64)ceiling<<8)|lo;
    return 1;
}
static int policy_ac(const U64 *s){
    return s[0]==0 && s[1]==100 && s[2]>0 && s[2]<=6 && !s[3] && !s[4];
}
/* Permanent policy never issues legacy PERF_CTL or timer-based requests. */
static unsigned policy_limit(const U64 *s){
    unsigned top=policy_ac(s)?22:16;
    if(s[1]<=100 && s[1]<100)top=(unsigned)(16*s[1]/100);
    if(s[3] && s[3]<top*100)top=(unsigned)(s[3]/100);
    return top?top:1;
}
