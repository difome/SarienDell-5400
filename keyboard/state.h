#pragma once
#include "set1.h"

/* Set 1 after controller translation. Firmware supplies separate Fn codes.
 * Never recompute a binding on release or on a typematic make. */
typedef unsigned char Byte;
typedef unsigned long long Tick;
enum { MaxHeld=24, KeyBytes=3+MaxHeld, MediaBytes=3, PrefixMs=50,
       KeyMs=1500, ModifierMs=30000, MediaMs=1500 };

typedef struct {
    Tick last;
    unsigned short media;
    Byte physical, key;
} Press;

typedef struct {
    Press held[MaxHeld];
    Tick prefixTime, nextExpiry, fastUntil;
    Byte retry;
    Byte prefix, pause, functionFirst;
    Byte sent[KeyBytes], consumer[MediaBytes];
} Keyboard;

static const Byte rowCode[12] = {
    0xea,0xe9,0xe7,0x94,0x95,0x91,0x92,0x93,0x9a,0xa0,0xae,0xb0
};
static const unsigned short actions[12] = {
    0x224,0x225,0x227,0x70,0x70,0x6f,0x29f,0,0xcd,0xe2,0xea,0xe9
};

static void clearKeys(Keyboard *s)
{
    unsigned i;
    for (i=0;i<MaxHeld;i++) s->held[i].physical=0;
    s->prefix=s->pause=0;
}

static void expire(Keyboard *s,Tick now)
{
    unsigned i;
    if (now-s->prefixTime>=PrefixMs) s->prefix=s->pause=0;
    for (i=0;i<MaxHeld;i++) {
        Press *p=&s->held[i];
        if (!p->physical) continue;
        if (now-p->last >= (Tick)(p->key>=0xe0 ? ModifierMs : p->media ? MediaMs : KeyMs))
            p->physical=0;
    }
}

static void bindKey(Press *p,Byte code,int reverse)
{
    unsigned i;
    Byte key=SarienSet1ToHid((Byte)(code&127),code>>7);
    for (i=0;i<12;i++) {
        Byte f=(Byte)(0x3a+i);
        if (code==rowCode[i] || key==f) {
            if ((code==rowCode[i])==reverse) p->key=f;
            else if (i==7) p->key=0x46; /* Print Screen */
            else p->media=actions[i];
            return;
        }
    }
    if (code==0x90) p->media=0xb6;
    else if (code==0x99) p->media=0xb5;
    else p->key=key;
}

static void receive(Keyboard *s,Byte b,Tick now)
{
    static const Byte pauseTail[]={0x1d,0x45,0xe1,0x9d,0xc5};
    Byte code;
    unsigned i;
    Press *slot=0;
    expire(s,now);
    if (!b || b==0xff) { clearKeys(s); return; }
    if (b==0xfa || b==0xfe || b==0xee) return;
    if (s->pause) {
        if (b==pauseTail[s->pause-1]) {
            s->prefixTime=now;
            if (++s->pause>sizeof(pauseTail)) s->pause=0;
            return;
        }
        s->pause=0; /* truncated Pause: parse this byte normally */
    }
    if (b==0xe0 || b==0xe1) {
        s->prefixTime=now;
        s->prefix=(Byte)(b==0xe0);
        s->pause=(Byte)(b==0xe1);
        return;
    }
    code=(Byte)((b&127)|(s->prefix?128:0));
    s->prefix=0;
    if (!(code&127) || code==0xaa || code==0xb6) return;
    for (i=0;i<MaxHeld;i++) {
        Press *p=&s->held[i];
        if (p->physical==code) {
            if (b&128) p->physical=0;
            else p->last=now;
            return;
        }
        if (!p->physical && !slot) slot=p;
    }
    if ((b&128) || !slot) return;
    slot->key=0;
    slot->media=0;
    bindKey(slot,code,s->functionFirst);
    if (!slot->key && !slot->media) return;
    slot->physical=code;
    slot->last=now;
}

typedef int (*Submit)(void *,Byte *,unsigned);
static int deliver(Byte *old,Byte *data,unsigned n,Submit send,void *arg)
{
    unsigned i;
    for (i=0;i<n;i++) if (old[i]!=data[i]) break;
    if (i==n) return 1;
    if (!send(arg,data,n)) return 0;
    for (i=0;i<n;i++) old[i]=data[i];
    return 1;
}

/* Only commit the last accepted VHF state. Retry a failed release on idle ticks. */
static int publish(Keyboard *s,Submit send,void *arg)
{
    Byte keys[KeyBytes]={1}, media[MediaBytes]={2};
    unsigned i,n=3;
    Tick newest=0;
    s->nextExpiry=0;
    int k,m;
    for (i=0;i<MaxHeld;i++) {
        const Press *p=&s->held[i];
        if (!p->physical) continue;
        Tick due=p->last+(p->key>=0xe0 ? ModifierMs : p->media ? MediaMs : KeyMs);
        if (!s->nextExpiry || due<s->nextExpiry) s->nextExpiry=due;
        if (p->media && p->last>=newest) {
            newest=p->last;
            media[1]=(Byte)p->media;
            media[2]=(Byte)(p->media>>8);
        } else if (p->key>=0xe0) keys[1]|=(Byte)(1u<<(p->key-0xe0));
        else if (p->key) {
            unsigned j;
            for (j=3;j<n && keys[j]!=p->key;j++) {}
            if (j==n) keys[n++]=p->key;
        }
    }
    k=deliver(s->sent,keys,KeyBytes,send,arg);
    m=deliver(s->consumer,media,MediaBytes,send,arg);
    s->retry=(Byte)(!k || !m);
    return !s->retry;
}

/* No work on empty polls until a release is due. A pending prefix expires
 * in receive() before another byte is decoded. Never delay a VHF retry. */
enum { ActivePollMs=1, QuietPollMs=3, TailMs=300 };
static int serviceDue(Keyboard *s,Tick now,Submit send,void *arg)
{
    if (!s->retry && (!s->nextExpiry || now<s->nextExpiry)) return 1;
    expire(s,now);
    return publish(s,send,arg);
}

static unsigned pollDelay(const Keyboard *s,Tick now)
{
    return (s->retry || s->nextExpiry || now<s->fastUntil)?ActivePollMs:QuietPollMs;
}
