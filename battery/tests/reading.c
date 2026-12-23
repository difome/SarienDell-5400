#include "../reading.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    /* Synthetic vectors, not a captured pack. */
    Word v[FieldCount]={1,1,0,0,0,12000,3000,3000,4000,11000,42};
    Sample s;
    assert(decode_sample(v,&s)==1 && s.state==Online && s.rate==0);
    assert(s.full==33000 && s.design==44000 && s.remaining==33000);
    assert(s.cycles==42 && s.step==11 && seconds_left(&s,0)==0xffffffffu);
    v[ACEX]=0; v[BCST]=1; v[BCCL]=65536-500;
    assert(decode_sample(v,&s)==1 && s.state==Draining && s.rate==-6000);
    assert(seconds_left(&s,0)==19800 && seconds_left(&s,-3000)==39600);
    v[BCST]=5; v[BCYL]=10;
    assert(decode_sample(v,&s)==1 && s.state==(Critical|Draining));
    v[ACEX]=1; v[BCST]=2; v[BCCL]=600;
    assert(decode_sample(v,&s)==1 && s.state==(Online|Charging) && s.rate==7200);
    v[BCCL]=0;
    assert(decode_sample(v,&s)==1 && s.rate==RATE_UNKNOWN);
    v[BCST]=3; assert(decode_sample(v,&s)<0);
    v[BCST]=0; v[BCYL]=65535; assert(decode_sample(v,&s)<0);
    v[BCYL]=0; assert(decode_sample(v,&s)==1 && s.remaining==0);
    v[BSFL]=0; assert(decode_sample(v,&s)<0);
    v[BTEX]=0; assert(decode_sample(v,&s)==0);
    v[P3B2]=1; assert(decode_sample(v,&s)<0);
    puts("PASS single-pack validation, power states, energy, current and runtime");
}
