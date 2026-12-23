#include "../ptp.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check_layout(void) {
    unsigned size=0,count=0,id=0,bits[8]={0},depth=0;
    unsigned prev_size=0,prev_count=0,prev_id=0,pushed=0;
    for(size_t i=0;i<sizeof descriptor;) {
        unsigned tag=descriptor[i++], n=tag&3, v=0;
        if(n==3)n=4;
        assert(i+n<=sizeof descriptor);
        for(unsigned j=0;j<n;j++) v|=(unsigned)descriptor[i++]<<(8*j);
        if(tag==0xa4) {assert(!pushed);pushed=1;prev_size=size;prev_count=count;prev_id=id;}
        if(tag==0xb4) {assert(pushed);pushed=0;size=prev_size;count=prev_count;id=prev_id;}
        if(tag==0x75) size=v;
        if(tag==0x95 || tag==0x96) count=v;
        if(tag==0x85) {assert(v>0 && v<8);id=v;}
        if(tag==0x81 || tag==0xb1) bits[id]+=size*count;
        if(tag==0xa1) depth++;
        if(tag==0xc0) {assert(depth);depth--;}
    }
    assert(!depth && bits[1]==8*(PTP_BYTES-1) && bits[2]==8 && bits[6]==48 && bits[7]==8);
    assert(bits[3]==2048 && bits[4]==8 && bits[5]==8);
}
int main(void) {
    check_layout();
    uint8_t report[PTP_BYTES];
    uint8_t p[40]={0};
    Frame old={0}, f={0};
    for (unsigned n=34;n<=39;n+=5) {
        p[2]=n==34?0x5d:0x60;
        for (unsigned s=0;s<128;s++) for(unsigned info=0;info<256;info++) {
            old.active=s>>2; old.down=s&3; p[3]=(uint8_t)info;
            assert(decode(p,n,0,&old,&f));
            assert(f.active==info/8 && f.down==info%4);
            pack_ptp(&f,0xabcd,report);
            assert(report[29]==2*f.down && report[26]==205 && report[27]==171);
            unsigned k=0;
            for(unsigned i=0;i<5;i++) if((old.active|f.active)&(1u<<i)) {
                assert(report[1+5*k]==4*i+((f.active&(1u<<i))?3u:1u));
                k++;
            }
            assert(report[28]==k);
            assert(f.lifted==(old.active & ~f.active) && f.landed==(f.active & ~old.active));
            assert(f.pressed==(f.down & ~old.down) && f.released==(old.down & ~f.down));
        }
    }
    Frame saved=f;
    for(unsigned id=0;id<256;id++) for(unsigned n=0;n<=40;n++) {
        if ((id==93 && n==34)||(id==96 && n==39)) continue;
        p[2]=(uint8_t)id;
        assert(!decode(p,n,0,&old,&f) && !memcmp(&saved,&f,sizeof f));
    }
    assert(!decode(NULL,34,0,&old,&f) && !decode(p,34,0,NULL,&f) && !decode(p,34,0,&old,NULL));
    uint8_t a[34]={0,0,93,0x89,0x12,0x34,0x56,0,250,0xc6,0x3c,0x85,0,2};
    a[30]=64;
    memset(&old,0,sizeof old);
    uint8_t seq[]={0,1,3,2,0,2,3,1,0};
    for(size_t i=0;i<sizeof seq;i++) {
        a[3]=seq[i];
        assert(decode(a,34,0,&old,&f) && !f.active && f.down==seq[i]);
        old=f;
    }
    a[3]=0x89;
    assert(decode(a,34,10,&old,&f) && f.hover && f.landed==17 && f.pressed==1);
    assert(f.slot[0].x==0x134 && f.slot[0].y==1669-0x256 && f.slot[0].pressure==255);
    assert(f.slot[4].x==3132 && !f.slot[4].y && f.slot[4].pressure==12);
    old=f;
    /* Lost read, then a rejected delivery. Only committed state survives. */
    a[3]=0;
    assert(!decode(a,33,0,&old,&f));
    assert(decode(a,34,0,&old,&f) && f.released==1 && f.lifted==17);
    assert(decode(a,34,0,&old,&f) && f.released==1 && f.lifted==17);
    a[3]=0x89;
    f=old;
    a[10]++;
    assert(!decode(a,34,0,&old,&f) && !memcmp(&old,&f,sizeof f));
    a[10]--; a[11]++;
    assert(!decode(a,34,0,&old,&f));
    uint8_t b[39]={0,0,96,0x81,1,2,3,4,5};
    assert(decode(b,39,0,&old,&f) && f.lifted==1 && f.slot[0].x==0x134);
    assert(f.slot[4].x==258 && f.slot[4].y==897 && !f.pressed);
    pack_ptp(&f,0,report);
    assert(report[1]==1 && report[2]==0x34 && report[3]==1 && report[6]==19);
    b[3]=0;
    assert(decode(b,39,0,&f,&f) && f.lifted==16 && f.released==1);
    assert(decode(b,39,0,&f,&f) && !f.lifted && !f.released);
    puts("PASS synthetic ELAN 65536 transitions, malformed frames, coordinates, lifts");
}
