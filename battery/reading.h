#pragma once
/* DSDT EC0 descriptors in the same order as the read-only whitelist. */
enum Field { ACEX, BTEX, P3B2, BCST, BCCL, BCVL, BCYL, BSFL, BSCL, BSVL, BCCY, BSSL, BSDL, FieldCount };
typedef unsigned int Word;
/* A zero-filled telemetry bank is distinct from an empty or missing pack. */
static inline int needs_first_pack(const Word *v)
{
    if (v[ACEX]>1 || v[BTEX]!=1 || v[P3B2]!=0) return 0;
    for (unsigned i=BCST;i<=BCCY;i++) if (v[i]!=0) return 0;
    return 1;
}
typedef struct {
    Word state, remaining, voltage, design, full, cycles, step;
    int rate;
    Word serial, date;
} Sample;

enum { Online=1, Draining=2, Charging=4, Critical=8 };
#define RATE_UNKNOWN (-2147483647-1)
static inline Word energy(Word mah,Word mv)
{
    return (mah*mv+500u)/1000u;
}

/* Return -1 on invalid/transient data, 0 if absent, 1 for a valid pack.
   No slot writes. Only single-battery firmware configurations are valid. */
static inline int decode_sample(const Word v[FieldCount],Sample *out)
{
    if (v[BTEX]>1 || v[P3B2]!=0 || v[ACEX]>1) return -1;
    if (!v[BTEX]) return 0;
    if (v[BCST]>7 || (v[BCST]&3)==3 || v[BCCL]>65535 ||
        v[BCVL]<5000 || v[BCVL]>20000 || v[BSVL]<5000 || v[BSVL]>20000 ||
        !v[BSCL] || v[BSCL]>30000 || !v[BSFL] || v[BSFL]>30000 ||
        v[BCYL]>v[BSFL] || v[BCCY]>65535) return -1;
    Sample s={0};
    s.state=(v[ACEX]?Online:0) | (v[BCST]<<1);
    s.voltage=v[BCVL];
    s.remaining=energy(v[BCYL],v[BSVL]);
    s.design=energy(v[BSCL],v[BSVL]);
    s.full=energy(v[BSFL],v[BSVL]);
    s.cycles=v[BCCY]==65535?0:v[BCCY];
    s.serial=v[BSSL]<65535?v[BSSL]:0;
    s.date=v[BSDL]<65535?v[BSDL]:0;
    s.step=energy(1,v[BSVL]);
    int ma=(int)v[BCCL];
    if (ma>=32768) ma-=65536;
    /* The signed current is independent of ACEX. Never infer the
       power source or charging state from the current or percentage. */
    if ((ma>0 && (s.state&Charging)) || (ma<0 && (s.state&Draining)))
        s.rate=ma*(int)s.voltage/1000;
    else if (ma || (s.state&(Charging|Draining))) s.rate=RATE_UNKNOWN;
    *out=s;
    return 1;
}

static inline Word seconds_left(const Sample *s,int requested)
{
    int rate=requested?requested:s->rate;
    if (rate>=0 || rate==RATE_UNKNOWN) return 0xffffffffu;
    return (s->remaining*3600u)/(Word)(-rate);
}
