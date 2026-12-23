/* Synthetic scan sequences only. No keyboard access. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "state.h"
static int down(const Keyboard *s,Byte code)
{
    unsigned i;
    for (i=0;i<MaxHeld;i++) if (s->held[i].physical==code) return 1;
    return 0;
}
typedef struct { Byte keys[KeyBytes],media[MediaBytes]; int fail; } Sink;
static int submit(void *arg,Byte *data,unsigned n) {
    Sink *sink=arg;
    if (sink->fail) return 0;
    assert((data[0]==1 && n==KeyBytes)||(data[0]==2 && n==MediaBytes));
    memcpy(data[0]==1?sink->keys:sink->media,data,n);
    return 1;
}
static void extended(Keyboard *s,Byte b,Tick t) {
    receive(s,0xe0,t);receive(s,b,t+1);
}
static void adaptive(void) {
    Keyboard k={0};
    Sink sink={0};
    unsigned polls=0;
    for (Tick t=0;t<60000;t+=pollDelay(&k,t)) {
        assert(serviceDue(&k,t,submit,&sink));
        ++polls;
    }
    assert(polls==20000 && !k.sent[0] && !k.consumer[0]);
    k.fastUntil=60300;
    receive(&k,0x1e,60000);
    assert(publish(&k,submit,&sink) && sink.keys[3]==4);
    assert(k.nextExpiry==61500 && pollDelay(&k,60400)==1);
    receive(&k,0x1e,60900);
    assert(publish(&k,submit,&sink) && k.nextExpiry==62400);
    assert(serviceDue(&k,61500,submit,&sink) && sink.keys[3]==4);
    sink.fail=1;
    assert(!serviceDue(&k,62400,submit,&sink));
    assert(pollDelay(&k,62400)==1 && k.retry);
    sink.fail=0;
    assert(serviceDue(&k,62401,submit,&sink) && !sink.keys[3]);
    assert(pollDelay(&k,62401)==3);
    k.fastUntil=63300;
    receive(&k,0x2a,63000);
    receive(&k,0x30,63002);
    assert(publish(&k,submit,&sink) && k.nextExpiry==64502);
    assert(serviceDue(&k,64502,submit,&sink) && !sink.keys[3] && sink.keys[1]==2);
    assert(k.nextExpiry==93000 && pollDelay(&k,64502)==1);
    assert(serviceDue(&k,93000,submit,&sink) && !sink.keys[1]);
    extended(&k,0x15,94000);
    assert(publish(&k,submit,&sink) && k.nextExpiry==95501);
    assert(serviceDue(&k,95501,submit,&sink) && !sink.media[1]);
    k.fastUntil=96300;
    receive(&k,0xe0,96000);
    assert(pollDelay(&k,96299)==1 && pollDelay(&k,96300)==3);
    receive(&k,0x1d,96303);
    assert(down(&k,0x1d));
    clearKeys(&k);
    for (unsigned i=0;i<10000;i++) {
        Tick t=97000+4*i;
        receive(&k,0x1e,t);
        assert(publish(&k,submit,&sink) && sink.keys[3]==4);
        receive(&k,0x9e,t);
        assert(publish(&k,submit,&sink) && !sink.keys[3] && !k.nextExpiry);
    }
    puts("PASS 60s synthetic idle: 20000 polls, 0 reports; expiry, failed release, 10000 taps");
}
int main(void) {
    adaptive();
    Keyboard k={0};
    Sink sink={0};
    unsigned i,j;
    receive(&k,0x1e,0); /* missing A break, B keeps repeating */
    for(i=1;i<=16;i++) receive(&k,0x30,i*100);
    assert(!down(&k,0x1e)&&down(&k,0x30));
    assert(publish(&k,submit,&sink)&&sink.keys[3]==5);
    sink.fail=1;
    receive(&k,0xb0,1601);
    assert(!publish(&k,submit,&sink)&&sink.keys[3]==5);
    sink.fail=0;
    assert(publish(&k,submit,&sink)&&!sink.keys[3]);
    extended(&k,0x15,1700);
    publish(&k,submit,&sink);assert(sink.media[1]==0x70);
    extended(&k,0x11,1800);extended(&k,0x95,1810);
    publish(&k,submit,&sink);assert(sink.media[1]==0x6f);
    expire(&k,3400);publish(&k,submit,&sink);assert(!sink.media[1]);
    receive(&k,0x3f,3401);
    publish(&k,submit,&sink);assert(sink.keys[3]==0x3e); /* Fn + F5 */
    receive(&k,0x2a,3500);receive(&k,0x36,3500);
    k.functionFirst=1;
    receive(&k,0x3f,3502);publish(&k,submit,&sink);
    assert(sink.keys[3]==0x3e&&!sink.media[1]);
    receive(&k,0xbf,3503);
    receive(&k,0x81,3504);receive(&k,0xaa,3505);receive(&k,0xb6,3505);
    extended(&k,0x15,3506);publish(&k,submit,&sink);
    assert(sink.keys[3]==0x3e&&!sink.keys[1]);
    extended(&k,0x95,3508);receive(&k,0x40,3510);
    publish(&k,submit,&sink);assert(!sink.keys[3]&&sink.media[1]==0x6f);
    receive(&k,0xc0,3511);extended(&k,0x5b,3512);
    publish(&k,submit,&sink);assert(sink.keys[1]==8);
    clearKeys(&k);assert(k.functionFirst);
    receive(&k,0xe0,4000);receive(&k,0x1d,4100);
    assert(down(&k,0x1d));receive(&k,0x9d,4101);
    receive(&k,0xe1,4102);receive(&k,0x1e,4103);assert(down(&k,0x1e));
    receive(&k,0xff,4104);assert(!down(&k,0x1e));
    for(i=2;i<14;i++) receive(&k,(Byte)i,4200);
    publish(&k,submit,&sink);assert(sink.keys[14]);
    for(i=2;i<14;i++) receive(&k,(Byte)(i|128),4300);
    publish(&k,submit,&sink);assert(!sink.keys[3]);
    for(i=0;i<256;i++) for(j=0;j<256;j++) {
        receive(&k,(Byte)i,5000);receive(&k,(Byte)j,5001);
        publish(&k,submit,&sink);
        expire(&k,40000);publish(&k,submit,&sink);
        assert(!sink.keys[1]&&!sink.keys[3]&&!sink.media[1]&&!sink.media[2]);
    }
    puts("PASS synthetic Set 1, Fn, Win, rollover, lost releases, VHF retry, 65536 byte pairs");
    return 0;
}
