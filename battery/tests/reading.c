#include "../reading.h"
#include <assert.h>
#include <stdio.h>

#include "../sampling.h"
typedef struct { Word v[FieldCount]; int calls,fail,torn; } Fake;
static int fetch(void *ctx,enum Field field,Word *value){
    Fake *f=ctx;
    ++f->calls;
    if ((int)field==f->fail) return 0;
    *value=f->v[field];
    if (f->torn && field==ACEX && f->calls>1) *value^=1;
    return 1;
}
static void cache_tests(void){
    Fake f={{1,1,0,0,0,12000,3000,3000,4000,11000,42,99,1},0,-1,0};
    PackCache c={0};
    Sample s;
    for(unsigned i=0;i<20;i++){
        f.v[BCVL]=12000+i;
        assert(sample_pack(&c,3000*i,fetch,&f,&s)==1);
        assert(s.voltage==12000+i && s.full==33000);
    }
    assert(f.calls==210);
    f.v[BSSL]=77; f.v[BSFL]=3100;
    assert(sample_pack(&c,60000-1,fetch,&f,&s)==1 && s.serial==77 && s.full==34100);
    f.v[ACEX]=0; f.v[BCST]=1; f.v[BCCL]=65536-300;
    assert(sample_pack(&c,62000,fetch,&f,&s)==1 && s.state==Draining && !c.valid);
    f.v[ACEX]=1; f.v[BCST]=2; f.v[BCCL]=300;
    assert(sample_pack(&c,65000,fetch,&f,&s)==1 && s.state==(Online|Charging) && !c.valid);
    f.v[BCST]=f.v[BCCL]=0;
    assert(sample_pack(&c,68000,fetch,&f,&s)==1 && c.valid);
    f.calls=0; f.torn=1;
    assert(sample_pack(&c,71000,fetch,&f,&s)==-1 && !c.valid);
    f.torn=0; f.fail=BSFL;
    assert(sample_pack(&c,74000,fetch,&f,&s)==-1 && !c.valid);
    f.fail=-1;
    assert(sample_pack(&c,77000,fetch,&f,&s)==1 && c.valid);
    f.v[BTEX]=0;
    assert(sample_pack(&c,80000,fetch,&f,&s)==0 && !c.valid);
    puts("PASS steady AC 210 vs 300 field reads/min, voltage, ID, AC/DC, torn data, removal");
}
static void idle_tests(void){
    Fake f={{1,1,0,0,0,12000,3000,3000,4000,11000,42,99,1},0,-1,0};
    PackCache c={0};
    Sample s={0};
    for(unsigned i=0;i<20;i++){
        f.v[BCVL]=12000+i;
        int skip=idle_unchanged(&c,3000*i,fetch,&f);
        assert(skip==(i%5!=0));
        if(!skip)assert(sample_pack(&c,3000*i,fetch,&f,&s)==1);
        assert(s.voltage==12000+i-i%5);
    }
    assert(f.calls==98);
    f.v[ACEX]=0; f.v[BCST]=1; f.v[BCCL]=65536-300;
    assert(!idle_unchanged(&c,58000,fetch,&f) && !c.valid);
    assert(sample_pack(&c,58000,fetch,&f,&s)==1 && s.state==Draining);
    assert(!idle_unchanged(&c,61000,fetch,&f));
    f.v[ACEX]=1; f.v[BCCL]=0;
    for(unsigned i=0;i<3;i++){
        f.v[BCST]=0;
        assert(sample_pack(&c,62000,fetch,&f,&s)==1);
        f.v[BCST]=1u<<i;
        assert(!idle_unchanged(&c,65000,fetch,&f) && !c.valid);
    }
    f.v[BCST]=0;
    assert(sample_pack(&c,70000,fetch,&f,&s)==1);
    f.fail=BCST;
    assert(!idle_unchanged(&c,73000,fetch,&f) && !c.valid);
    f.fail=-1;
    assert(sample_pack(&c,76000,fetch,&f,&s)==1);
    f.v[BTEX]=0;
    assert(!idle_unchanged(&c,79000,fetch,&f) && !c.valid);
    assert(sample_pack(&c,79000,fetch,&f,&s)==0);
    f.v[BTEX]=1;
    assert(sample_pack(&c,82000,fetch,&f,&s)==1);
    c.valid=0;
    assert(!idle_unchanged(&c,82050,fetch,&f));
    puts("PASS idle AC 98 vs 210 reads/min, 15 s refresh, DC, charge, critical, removal, errors and resume");
}
int main(void)
{
    cache_tests();
    idle_tests();
    Word empty_bank[FieldCount]={1,1,0};
    assert(needs_first_pack(empty_bank));
    for (unsigned i=0;i<=BCCY;i++) {
        Word old=empty_bank[i];
        empty_bank[i]=2;
        assert(!needs_first_pack(empty_bank));
        empty_bank[i]=old;
    }
    empty_bank[BTEX]=0;
    assert(!needs_first_pack(empty_bank));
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
