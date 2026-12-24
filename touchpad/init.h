#pragma once
#include "types.h"

/* A successful callback guarantees complete transfers. With both lengths
   nonzero this is one repeated-start transaction. */
typedef int (*ElanTransfer)(void *, const uint8_t *, unsigned, uint8_t *, unsigned);
typedef struct { uint8_t length, offset, pattern; } ElanInfo;
enum { SAR_PRODUCT=0xd6 };
static inline unsigned le_word(const uint8_t *b) {
    return b[0]+256u*b[1];
}
static inline int command(void *ctx,ElanTransfer io,unsigned reg,unsigned value) {
    uint8_t b[4]={(uint8_t)reg,(uint8_t)(reg>>8),(uint8_t)value,(uint8_t)(value>>8)};
    return io(ctx,b,4,NULL,0);
}
static inline int query(void *ctx,ElanTransfer io,unsigned reg,uint8_t *b,unsigned n) {
    uint8_t addr[2]={(uint8_t)reg,(uint8_t)(reg>>8)};
    return io(ctx,addr,2,b,n);
}
static inline int init_attempt(void *ctx,ElanTransfer io,void (*reset_delay)(void *),
                               ElanInfo *out,int *reset_sent) {
    ElanInfo result;
    uint8_t b[158];
    *reset_sent=0;
    if (!command(ctx,io,5,0x0100)) return 0;
    *reset_sent=1;
    reset_delay(ctx);
    if (!io(ctx,NULL,0,b,2) || le_word(b)!=0) return 0;
    /* Sarien returns 30 bytes but the first word can be zero. Like
       elan_i2c_initialize, check the transfer size, not HID semantics. */
    if (!query(ctx,io,1,b,30)) return 0;
    if (!query(ctx,io,2,b,158)) return 0;
    if (!query(ctx,io,0x100,b,2)) return 0;
    result.pattern=le_word(b)==0xffff ? 0 : b[1];
    result.length=result.pattern<=1 ? 34 : 39;
    /* Sarien only. Other products may require wake before ABS. */
    if (!query(ctx,io,0x101,b,2) || le_word(b)!=SAR_PRODUCT) return 0;
    if (!command(ctx,io,0x300,1) || !command(ctx,io,5,0x0800)) return 0;
    if (!query(ctx,io,0x106,b,2) || le_word(b)!=3132) return 0;
    if (!query(ctx,io,0x107,b,2) || le_word(b)!=1669) return 0;
    if (!query(ctx,io,0x10a,b,2)) return 0;
    result.offset=(b[0]&16) ? 0 : 25;
    *out=result;
    return 1;
}

/* Only a failed first write gets the longer readiness window. Never
   bypass reset acknowledgement, product ID or geometry validation. */
static inline int initialize_elan(void *ctx,ElanTransfer io,void (*reset_delay)(void *),
                                  ElanInfo *out,void (*before_retry)(void *,unsigned)) {
    static const unsigned delays[]={30,100,250,500};
    for (unsigned i=0;;i++) {
        int sent;
        if (init_attempt(ctx,io,reset_delay,out,&sent)) return 1;
        if (!before_retry || i>=sizeof delays/sizeof delays[0] || (sent && i>=2))
            return 0;
        before_retry(ctx,delays[i]);
    }
}
