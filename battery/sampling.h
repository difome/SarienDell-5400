#pragma once
#include "reading.h"

/* One passive reader. The adapter, presence, slot, state, current, voltage,
 * remaining capacity and serial are always live. Never cache across resume. */
typedef unsigned long long PackTime;
typedef struct {
    Word data[FieldCount];
    PackTime stamp;
    int valid;
} PackCache;
typedef int (*FieldReader)(void *,enum Field,Word *);

static int sample_pack(PackCache *cache,PackTime now,FieldReader read,void *arg,Sample *result)
{
    Word v[FieldCount]={0},again;
    int fresh=cache->valid && now-cache->stamp<30000;
    cache->valid=0;
    for (unsigned i=0;i<=BCYL;i++) {
        if (!read(arg,(enum Field)i,&v[i])) return -1;
        if (i==P3B2 && (!v[BTEX] || v[P3B2])) return decode_sample(v,result);
    }
    int serial=read(arg,BSSL,&v[BSSL]);
    int steady=serial && v[ACEX]==1 && v[BTEX]==1 && !v[BCST] && !v[BCCL];
    int reuse=fresh && steady && v[BCYL]==cache->data[BCYL] && v[BSSL]==cache->data[BSSL];
    for (unsigned i=BSFL;i<FieldCount;i++) {
        if (i==BSSL) continue;
        if (reuse) v[i]=cache->data[i];
        else if (!read(arg,(enum Field)i,&v[i]) && i!=BSDL) return -1;
    }
    if (!read(arg,BTEX,&again) || again!=v[BTEX] ||
        !read(arg,ACEX,&again) || again!=v[ACEX]) return -1;
    int ok=decode_sample(v,result);
    if (ok==1 && steady) {
        if (!reuse) {
            for (unsigned i=0;i<FieldCount;i++) cache->data[i]=v[i];
            cache->stamp=now;
        }
        cache->valid=1;
    }
    return ok;
}
