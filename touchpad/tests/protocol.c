#include "../init.h"
#include "../reports.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    unsigned step,fail,corrupt,pattern,pressure,retries,offline,elapsed;
} FakeBus;

static void delay(void *ctx) {
    FakeBus *bus=ctx;
    assert(bus->step==1);
    bus->step++;
}
static int exchange(void *ctx,const uint8_t *tx,unsigned nt,uint8_t *rx,unsigned nr) {
    FakeBus *bus=ctx;
    static const unsigned reg[]={5,0,0,1,2,256,257,768,5,262,263,266};
    static const unsigned len[]={0,0,2,30,158,2,2,0,0,2,2,2};
    unsigned reply[]={0,0,0,bus->pattern ? 30u : 0u,5,bus->pattern,214,0,0,3132,1669,bus->pressure};
    unsigned i=bus->step++;
    assert(i<12 && i!=1 && nr==len[i]);
    assert(nt==(i==2 ? 0u : nr ? 2u : 4u));
    if (nt) assert(le_word(tx)==reg[i]);
    if (nt==4) assert(le_word(tx+2)==(i==0?256u:i==7?1u:2048u));
    if (bus->fail==i+1 || bus->retries<bus->offline) return 0;
    if (nr) {
        unsigned v=reply[i]+(bus->corrupt==i+1);
        memset(rx,0,nr);
        rx[0]=(uint8_t)v; rx[1]=(uint8_t)(v>>8);
    }
    return 1;
}
static void retry(void *ctx,unsigned ms) {
    FakeBus *bus=ctx;
    static const unsigned waits[]={30,100,250,500};
    assert(bus->retries<4 && ms==waits[bus->retries]);
    bus->elapsed+=ms;
    bus->step=0;
    bus->retries++;
}
static void init_tests(void) {
    for(unsigned i=0;i<=5;i++) {
        FakeBus b={.offline=i};
        ElanInfo info={99,98,97};
        assert(initialize_elan(&b,exchange,delay,&info,retry)==(i<5));
        assert(b.retries==(i<5 ? i:4));
        if(i<5) assert(info.length==34 && b.step==12);
        else assert(info.length==99 && b.elapsed==880 && b.step==1);
    }
    FakeBus mismatch={.corrupt=7};
    ElanInfo untouched={99,98,97};
    assert(!initialize_elan(&mismatch,exchange,delay,&untouched,retry));
    assert(mismatch.retries==2 && mismatch.step==7 && untouched.length==99);
    for(unsigned j=0;j<4;j++) {
        FakeBus b={.pattern=j==3 ? 65535u : j*256,.pressure=(j&1)*16};
        ElanInfo info={0};
        assert(initialize_elan(&b,exchange,delay,&info,NULL) && b.step==12);
        assert(info.length==(j==2 ? 39:34) && info.offset==((j&1)?0:25));
        assert(info.pattern==(j==3 ? 0 : j));
    }
    for(unsigned j=1;j<=12;j++) {
        if(j==2) continue;
        FakeBus b={.fail=j};
        ElanInfo info={99,98,97};
        assert(!initialize_elan(&b,exchange,delay,&info,NULL) && b.step==j);
        assert(info.length==99 && info.offset==98 && info.pattern==97);
        if(j==3 || j==7 || j==10 || j==11) {
            FakeBus bad={.corrupt=j};
            assert(!initialize_elan(&bad,exchange,delay,&info,NULL) && bad.step==j);
        }
    }
}
typedef struct { unsigned calls,fail; uint8_t data[30]; } Sink;
static int accept(void *ctx,uint8_t *b,unsigned n) {
    Sink *sink=ctx;
    assert((b[0]==6 && n==7) || (b[0]==1 && n==30));
    if(sink->fail) return 0;
    memcpy(sink->data,b,n);
    sink->calls++;
    return 1;
}
int main(void) {
    init_tests();
    Reports r={.switches=3};
    Sink s={0};
    uint8_t b[258],mode[]={4,3},mask[]={5,2};
    memset(b,0xff,sizeof b);
    assert(get_feature(&r,2,b,2) && b[1]==0x25);
    assert(!get_feature(&r,3,b,256) && get_feature(&r,3,b,257));
    for(unsigned j=1;j<=256;j++) assert(!b[j]);
    assert(b[257]==255 && !get_feature(&r,1,b,258));
    assert(get_feature(&r,4,b,2) && !b[1]);
    assert(get_feature(&r,5,b,2) && b[1]==3);
    assert(!set_feature(&r,4,mode,1,0,accept,&s));
    assert(!set_feature(&r,4,mask,2,0,accept,&s));
    Frame raw={.active=16,.down=3},up={0};
    raw.slot[4].x=38;
    assert(input_frame(&r,&raw,0,accept,&s) && s.data[0]==6 && s.data[1]==3);
    raw.slot[4].x=37;
    assert(input_frame(&r,&raw,0,accept,&s) && s.data[2]==255 && s.data[3]==255);
    s.fail=1;
    assert(!set_feature(&r,4,mode,2,0,accept,&s) && !r.mode && r.last.down==3);
    s.fail=0;
    assert(set_feature(&r,4,mode,2,0,accept,&s) && r.waitUp && !s.data[1]);
    assert(input_frame(&r,&raw,1,accept,&s) && s.calls==3);
    assert(input_frame(&r,&up,2,accept,&s) && !r.waitUp && s.calls==3);
    assert(input_frame(&r,&raw,3,accept,&s) && s.calls==4 && s.data[0]==1);
    assert(s.data[28]==1 && s.data[29]==6);
    assert(set_feature(&r,5,mask,2,4,accept,&s) && s.data[1]==17 && s.data[2]==37);
    assert(input_frame(&r,&raw,5,accept,&s) && !s.data[28] && s.data[29]==6);
    mask[1]=0;
    assert(set_feature(&r,5,mask,2,6,accept,&s) && !s.data[29]);
    assert(input_frame(&r,&raw,7,accept,&s) && s.calls==7);
    mask[1]=1;
    assert(set_feature(&r,5,mask,2,8,accept,&s));
    assert(input_frame(&r,&raw,9,accept,&s) && s.data[28]==1 && !s.data[29]);
    mode[1]=2;
    assert(set_feature(&r,4,mode,2,10,accept,&s) && !r.mode && r.waitUp);
    assert(s.data[0]==1 && s.data[1]==17 && s.calls==9);
    assert(input_frame(&r,&up,11,accept,&s));
    raw.active=17;
    assert(input_frame(&r,&raw,12,accept,&s) && !s.data[6]);
    raw.slot[0].y=raw.slot[4].y=31;
    assert(input_frame(&r,&raw,13,accept,&s) && !s.data[6] && !s.data[4]);
    raw.slot[0].y=raw.slot[4].y=62;
    assert(input_frame(&r,&raw,14,accept,&s) && s.data[6]==255 && !s.data[4]);
    raw.slot[0].y=raw.slot[4].y=0;
    assert(input_frame(&r,&raw,15,accept,&s) && s.data[6]==1);
    raw.active=1;
    assert(input_frame(&r,&raw,16,accept,&s) && !s.data[6] && !s.data[4]);
    puts("PASS simulated ELAN init, transfer failures, HID features, mouse/PTP and release");
}
