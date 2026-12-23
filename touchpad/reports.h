#pragma once
#include "ptp.h"

typedef struct {
    Frame last;                 /* accepted by VHF */
    uint8_t mode, switches, waitUp, physical;
    int scroll;
} Reports;
typedef int (*Deliver)(void *,uint8_t *,unsigned);

static inline int get_feature(const Reports *s,uint8_t id,uint8_t *b,size_t n) {
    if (!b || n<(id==3 ? 257u : 2u) || id<2 || id>5) return 0;
    b[0]=id;
    switch(id) {
    case 2: b[1]=0x25; break; /* discrete buttons, five contacts */
    case 3: /* Uncertified Windows 10+ device. */
        for (unsigned i=1;i<=256;i++) b[i]=0;
        break;
    case 4: b[1]=s->mode; break;
    case 5: b[1]=s->switches; break;
    }
    return 1;
}

static inline void mouse_report(const Frame *old,const Frame *f,uint8_t *b,int *scroll) {
    int dx=0,dy=0,wheel=0;
    unsigned count=0;
    if (f->active==old->active) {
        for (unsigned i=0;i<5;i++) if (f->active&(1u<<i)) {
            count++;
            dx+=(int)f->slot[i].x-old->slot[i].x;
            dy+=(int)f->slot[i].y-old->slot[i].y;
        }
    }
    /* Sum of both fingers, 31 units/mm. One detent per 2 mm.
       Reset on any slot change; never move the pointer during scrolling. */
    if (count==2) {
        *scroll-=dy;
        wheel=*scroll/124;
        *scroll%=124;
    } else *scroll=0;
    if (count!=1) dx=dy=0;
    b[0]=6; b[1]=f->down;
    b[2]=(uint8_t)dx; b[3]=(uint8_t)((uint16_t)dx>>8);
    b[4]=(uint8_t)dy; b[5]=(uint8_t)((uint16_t)dy>>8);
    b[6]=(uint8_t)wheel;
}

/* Caller serializes feature and input transactions. Recompute lifts from
   delivered state because selective reporting can hide physical contacts. */
static inline int send_frame(Reports *s,const Frame *raw,uint16_t tick,
                             Deliver send,void *ctx) {
    Frame f=*raw;
    uint8_t b[PTP_BYTES]={0};
    if (!(s->switches&1)) f.active=0;
    if (!(s->switches&2)) f.down=0;
    f.lifted=(uint8_t)(s->last.active & ~f.active);
    for (unsigned i=0;i<5;i++)
        if (f.lifted&(1u<<i)) f.slot[i]=s->last.slot[i];
    if (!(f.active|f.lifted|f.down|s->last.down)) return 1;
    int scroll=s->scroll;
    if (s->mode==3) pack_ptp(&f,tick,b);
    else mouse_report(&s->last,&f,b,&scroll);
    if (!send(ctx,b,s->mode==3 ? PTP_BYTES : 7)) return 0;
    s->scroll=scroll;
    s->last=f;
    return 1;
}

static inline int input_frame(Reports *s,const Frame *raw,uint16_t tick,
                              Deliver send,void *ctx) {
    s->physical=raw->active|raw->down;
    if (s->waitUp) {
        if (!s->physical) s->waitUp=0;
        return 1;
    }
    return send_frame(s,raw,tick,send,ctx);
}
static inline int set_feature(Reports *s,uint8_t id,const uint8_t *b,size_t n,
                              uint16_t tick,Deliver send,void *ctx) {
    if (!b || n<2 || b[0]!=id || (id!=4 && id!=5)) return 0;
    if (id==4) {
        uint8_t mode=b[1]==3 ? 3 : 0;
        if (mode!=s->mode) {
            Frame up={0};
            if (!send_frame(s,&up,tick,send,ctx)) return 0;
            s->mode=mode;
            s->waitUp=s->physical!=0;
        }
    } else {
        Reports next=*s;
        next.switches=b[1]&3;
        if ((s->switches & ~next.switches) &&
            !send_frame(&next,&s->last,tick,send,ctx)) return 0;
        *s=next;
    }
    return 1;
}
